using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace SlotsInstaller
{
    // 1.8: a replacement a preset switch puts in: prepared from its library mod (Plan) or a copy the preset holds (Copy).
    internal sealed class SwitchInstall
    {
        internal string Key, Name;            // Key stands for it in the order until it has an id
        internal ReplacePlan Plan;
        internal ReplaceMod Copy; internal Action<string> Stage;   // Stage copies the preset's files into the store folder
    }
    // 1.8: which replacements were on and their order, for the switch's Undo.
    internal sealed class SwitchSnapshot
    {
        internal readonly List<string> Order = new List<string>();
        internal readonly HashSet<string> On = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    }

    // 1.8: "Switch to it" on the replacement side (OutfitSetSwitch.cs): everything in one change, so SF6 never sees half a
    // preset and a failure leaves the game as it was. Nothing is uninstalled: what the preset lacks is turned off.
    internal sealed partial class ReplaceEngine
    {
        internal const string SwitchChange = "Switch presets", SwitchUndoChange = "Undo the preset switch";

        // Runs `body` on the current state under the game lock (OutfitSetEdit.cs copies store files in it).
        internal T WithState<T>(Func<ReplaceState, T> body)
        {
            using (Lock())
            {
                if (JournalPending) throw new IOException("An interrupted game-file change is pending. Refresh the Installed page, then try again.");
                return body(LoadState());
            }
        }

        internal static SwitchSnapshot SnapshotOf(ReplaceState state)
        {
            var s = new SwitchSnapshot();
            foreach (ReplaceMod m in state.Mods) { s.Order.Add(m.Id); if (m.Enabled) s.On.Add(m.Id); }
            return s;
        }
        // REFramework, Slotsloader, Native Core: a switch never turns one off.
        private static readonly string[] EssentialFiles = { "dinput8.dll", LoaderFlags.CorePlugin, LoaderCostumePak.PluginPath };
        internal static List<string> EssentialsIn(IEnumerable<string> paths)
        {
            var have = new HashSet<string>((paths ?? new string[0]).Select(p => PakHash.Normalize(p ?? "").TrimStart('/')), StringComparer.OrdinalIgnoreCase);
            return EssentialFiles.Where(have.Contains).ToList();
        }
        internal static bool IsEssential(ReplaceMod m) { return m != null && EssentialsIn((m.Files ?? new List<ModFile>()).Select(f => f.Path)).Count > 0; }

        // `order` (ids and install keys, highest priority first): these stand in it afterwards, in the places they hold
        // together; the others keep theirs. `created`: install key -> the new record's id.
        internal string ApplySwitch(ICollection<string> on, ICollection<string> off, IList<SwitchInstall> installs, IList<string> order, IDictionary<string, string> created)
        {
            if (on.Count + off.Count + installs.Count == 0)
            {
                List<string> now = LoadState().Mods.Select(m => m.Id).ToList();
                if (InOrder(now, order).SequenceEqual(now)) return "";
            }
            GameProcesses.RequireGameClosed("switch presets");
            int taken; RenumberTakenPaks(on, out taken);
            var stores = new List<string>(); var made = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase); bool committed = false;
            try
            {
                string result = Change(SwitchChange, true, delegate(ReplaceState s)
                {
                    foreach (string id in on) Need(s, id).Enabled = true;
                    foreach (string id in off) Need(s, id).Enabled = false;
                    // Lowest first, each on top, so a PAK mod higher in the preset gets the higher patch number (the game reads it last).
                    for (int i = installs.Count - 1; i >= 0; i--)
                    {
                        SwitchInstall add = installs[i];
                        ReplaceMod mod; string store;
                        if (add.Plan != null)
                        {
                            AllocatePreparedPaks(add.Plan, s, null, null);
                            mod = PublishPrepared(add.Plan, add.Name, false, s, out store);
                            stores.Add(store);
                        }
                        else mod = PublishCopy(add, s, stores);
                        s.Mods.Insert(0, mod); made[add.Key] = mod.Id;
                    }
                    if (String.IsNullOrEmpty(s.StoreRoot)) s.StoreRoot = StoreRoot(s);
                    Dictionary<string, ReplaceMod> byId = s.Mods.ToDictionary(m => m.Id, StringComparer.OrdinalIgnoreCase);
                    List<string> next = InOrder(s.Mods.Select(m => m.Id).ToList(), order.Select(k => made.ContainsKey(k) ? made[k] : k).ToList());
                    s.Mods.Clear(); s.Mods.AddRange(next.Select(id => byId[id]));
                    return s;
                }, false, null);
                committed = true;
                foreach (KeyValuePair<string, string> m in made) created[m.Key] = m.Value;
                return result;
            }
            finally { if (!committed) DropUnusedStores(stores); }
        }

        private ReplaceMod PublishCopy(SwitchInstall add, ReplaceState s, List<string> stores)
        {
            ReplaceMod source = add.Copy;
            var mod = new ReplaceMod
            {
                Id = Guid.NewGuid().ToString("N"), Name = source.Name, SourcePath = source.SourcePath ?? "", Kind = source.Kind ?? "", InstalledUtc = DateTime.UtcNow.ToString("o"), PresetLayer = source.PresetLayer,
                Description = source.Description ?? "", SelectedIds = (source.SelectedIds ?? new List<string>()).ToList(), Enabled = true, Affects = source.Affects ?? "", Notes = (source.Notes ?? new List<string>()).ToList(),
                Files = source.Files.Select(f => new ModFile { Path = f.Path, Sha256 = f.Sha256, Size = f.Size, Fixes = f.Fixes ?? "" }).ToList()
            };
            foreach (ModFile f in mod.Files) ValidateDestination(f.Path);
            string store = Safety.Under(StoreRoot(s), mod.Id);
            if (Directory.Exists(store) || File.Exists(store)) throw new IOException("The replacement store already holds " + store + ".");
            stores.Add(store); add.Stage(store);
            foreach (ModFile f in mod.Files)
            {
                string stored = Safety.Under(store, f.Path);
                if (!File.Exists(stored) || new FileInfo(stored).Length != f.Size) throw new IOException("The restored copy of " + f.Path + " is missing or changed.");
            }
            // A PAK whose saved patch number belongs to another record or PAK now moves to the next free one.
            var claimed = new HashSet<string>(s.Mods.SelectMany(m => m.Files).Select(f => f.Path), StringComparer.OrdinalIgnoreCase);
            int next = NextPatchNumber(s);
            foreach (ModFile f in mod.Files.Where(f => IsPatchPakPath(f.Path)).OrderBy(f => PatchNumber(f.Path)))
            {
                if (!claimed.Contains(f.Path) && !PakNumberTaken(f)) continue;
                next = Math.Max(next, mod.Files.Select(x => PatchNumber(x.Path)).Max() + 1);
                string name = PatchPakName(next++);
                File.Move(Safety.Under(store, f.Path), Safety.Under(store, name)); f.Path = name;
            }
            return mod;
        }

        // Exactly what was on, off and in which order before the switch; what it installed leaves again.
        internal string UndoSwitch(SwitchSnapshot before, ICollection<string> created)
        {
            GameProcesses.RequireGameClosed("undo the switch");
            ReplaceState now = LoadState();
            int taken; RenumberTakenPaks(now.Mods.Where(m => !m.Enabled && before.On.Contains(m.Id)).Select(m => m.Id).ToList(), out taken);
            return Change(SwitchUndoChange, true, delegate(ReplaceState s)
            {
                s.Mods.RemoveAll(m => created.Contains(m.Id));
                foreach (ReplaceMod m in s.Mods) if (before.Order.Contains(m.Id, StringComparer.OrdinalIgnoreCase)) m.Enabled = before.On.Contains(m.Id);
                Dictionary<string, ReplaceMod> byId = s.Mods.ToDictionary(m => m.Id, StringComparer.OrdinalIgnoreCase);
                List<string> order = InOrder(s.Mods.Select(m => m.Id).ToList(), before.Order);
                s.Mods.Clear(); s.Mods.AddRange(order.Select(id => byId[id]));
                return s;
            }, false, null);
        }

        // `ids` with those named in `order` in that order, in the places they hold together.
        internal static List<string> InOrder(List<string> ids, IList<string> order)
        {
            var have = new HashSet<string>(ids, StringComparer.OrdinalIgnoreCase); var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            List<string> wanted = order.Where(id => id != null && have.Contains(id) && seen.Add(id)).ToList();
            int next = 0;
            return ids.Select(id => seen.Contains(id) ? wanted[next++] : id).ToList();
        }
        private void DropUnusedStores(List<string> stores)
        {
            if (stores.Count == 0) return;
            try
            {
                var kept = new HashSet<string>(LoadState().Mods.Select(m => m.Id), StringComparer.OrdinalIgnoreCase);
                foreach (string dir in stores.Where(d => !kept.Contains(Path.GetFileName(d)) && Directory.Exists(d))) Directory.Delete(dir, true);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
        }
    }
}
