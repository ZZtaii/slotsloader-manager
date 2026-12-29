using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 1.8 (the user: "if one wants, they can switch to x preset instead of presets being additive"): what a switch to a preset
    // does, for the question and for the switch itself. Only the kinds the preset holds (and the chosen part of them) count.
    internal sealed class SwitchLine { internal string Name = "", Why = ""; }
    internal sealed class PresetSwitchPlan
    {
        internal string Name = "";
        internal readonly List<SwitchLine> TurnsOn = new List<SwitchLine>(), TurnsOff = new List<SwitchLine>(), Installs = new List<SwitchLine>(), Missing = new List<SwitchLine>(), StaysOn = new List<SwitchLine>();
        internal readonly List<SwitchLine> ToolsOn = new List<SwitchLine>();   // on, not in the preset: they stay unless the user ticks otherwise
        internal string Blocker;         // why the replacement side can't change now
        internal bool Reorders, Natives; // Natives: replacements go on that the loose file loader has to read
        internal bool Changes { get { return TurnsOn.Count + TurnsOff.Count + Installs.Count > 0 || Reorders; } }
        // Switching to it would change nothing and it is complete.
        internal bool InUse { get { return !Changes && Missing.Count == 0 && !partly; } }
        internal bool partly;            // something of it is on in another version

        // What the switch works from.
        internal readonly List<InstalledOutfit> OutfitsOn = new List<InstalledOutfit>(), OutfitsOff = new List<InstalledOutfit>();
        internal readonly List<PresetOutfitPointer> NewOutfits = new List<PresetOutfitPointer>();
        internal readonly List<OutfitSetItem> NewCopies = new List<OutfitSetItem>();
        internal readonly List<string> ModsOn = new List<string>(), ModsOff = new List<string>(), Tools = new List<string>();
        internal readonly List<SwitchSlot> Slots = new List<SwitchSlot>();
        internal bool ChangesReplacements { get { return ModsOn.Count + ModsOff.Count > 0 || Reorders || Slots.Any(s => s.Install); } }
    }
    // One saved replacement in priority order: installed already (Id), to install, or neither (missing).
    internal sealed class SwitchSlot { internal PresetReplacementPointer Listed; internal OutfitSetReplacement Copy; internal string Id; internal bool Install; internal string Name { get { return Listed != null ? Listed.Name : Copy.Mod.Name; } } }

    internal sealed class PresetSwitchUndo
    {
        internal string Name = "";
        internal readonly Dictionary<string, bool> Outfits = new Dictionary<string, bool>(StringComparer.OrdinalIgnoreCase);   // managed outfits: id -> was on
        internal readonly List<string> NewPlaces = new List<string>(), NewMods = new List<string>();
        internal SwitchSnapshot Mods;    // null: replacements were not touched
    }
    internal sealed class PresetSwitchResult
    {
        internal int On, Off, Installed;
        internal bool OutfitsChanged, ReplacementsChanged;
        internal readonly List<string> Missing = new List<string>();   // names of what isn't on now
        internal readonly List<string> Notes = new List<string>();
        internal string Message = "";
        internal PresetSwitchUndo Undo;
    }

    internal static partial class OutfitSetStore
    {
        internal const string NoSourceWhy = "not in your libraries any more", TakenWhy = "another mod is in its place", KeptWhy = "in another version; the preset's isn't in your libraries",
            ManualWhy = "added by hand", AllVariantsWhy = "installed with all variants", ToolWhy = "tool mod", OtherWhy = "installed with other options than the preset's";

        // ---- What is installed of a preset

        private static List<SwitchSlot> SlotsOf(OutfitSetRecord record)
        {
            List<OutfitSetReplacement> copies = record.Replacements == null || record.Replacements.Mods == null ? new List<OutfitSetReplacement>() : record.Replacements.Mods;
            if (record.Pointers == null) return copies.Select(c => new SwitchSlot { Copy = c }).ToList();
            return SavedReplacementOrder(record).Select(x => x.Key ? new SwitchSlot { Listed = record.Pointers.Replacements[x.Value] } : new SwitchSlot { Copy = copies[x.Value] }).ToList();
        }
        // The installed record that is this saved one: same mod, options and parts (or, for a copy, the same files).
        private static bool IsSlot(ReplaceMod m, SwitchSlot slot)
        {
            if (slot.Listed == null) return m.PresetLayer == slot.Copy.Mod.PresetLayer && SameContents(m, slot.Copy.Mod);
            PresetReplacementPointer p = slot.Listed;
            return m.PresetLayer == p.PresetLayer && (ReplacePlanner.SameSource(m.SourcePath, p.SourcePath) || (p.ArchiveSha != null && p.ArchiveSha == m.ArchiveSha)) && SameIds(m.SelectedIds, p.SelectedIds) && SameIds(m.OnlyParts, p.OnlyParts);
        }
        // ReplaceEngine.SameFiles, but a PAK mod's patch number may have changed.
        private static bool SameContents(ReplaceMod a, ReplaceMod b)
        {
            if (a.Files == null || b.Files == null || a.Files.Count != b.Files.Count) return false;
            Func<ReplaceMod, HashSet<string>> set = m => new HashSet<string>(m.Files.Select(f => (ReplaceEngine.IsPatchPakPath(f.Path) ? "pak" : f.Path) + "|" + f.Sha256), StringComparer.OrdinalIgnoreCase);
            return set(a).SetEquals(set(b));
        }
        // Each saved replacement's installed record, one for one: the preset's own archive first, then one that is on.
        private static void MatchSlots(List<SwitchSlot> slots, List<ReplaceMod> mods)
        {
            var claimed = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (SwitchSlot slot in slots)
            {
                ReplaceMod m = mods.Where(x => !claimed.Contains(x.Id) && IsSlot(x, slot)).OrderBy(x => slot.Listed == null || slot.Listed.ArchiveSha == null || slot.Listed.ArchiveSha == x.ArchiveSha ? 0 : 1).ThenBy(x => x.Enabled ? 0 : 1).FirstOrDefault();
                if (m != null) { slot.Id = m.Id; claimed.Add(m.Id); }
            }
        }
        private static bool SamePartList(List<PartGraft> parts, List<PresetPartPointer> saved)
        {
            List<PartGraft> have = (parts ?? new List<PartGraft>()).Where(p => p != null).ToList();
            return have.Count == saved.Count && !have.Where((p, i) => !ReplacePlanner.SameSource(p.SourcePath, saved[i].SourcePath) || !SameIds(p.SelectedIds, saved[i].SelectedIds)).Any();
        }
        private static bool AtPlace(InstalledOutfit o, string character, string folder) { return String.Equals(o.Character, character, StringComparison.OrdinalIgnoreCase) && String.Equals(o.Managed ? o.Name : System.IO.Path.GetFileName(o.Folder), folder, StringComparison.OrdinalIgnoreCase); }
        // The Manager's outfit (on or off) that is this listed one.
        private static bool IsOutfit(InstalledOutfit o, PresetOutfitPointer p)
        {
            return p.Mode == ModeComposed && o.Managed && AtPlace(o, p.Character, p.Folder) && ReplacePlanner.SameSource(o.SourcePath, p.SourcePath) && SameIds(o.SelectedIds, p.SelectedIds) && SamePartList(o.Parts, p.Parts);
        }
        private static bool SameLength(string a, string b)
        {
            try { var x = new FileInfo(a); var y = new FileInfo(b); return x.Exists && y.Exists && x.Length == y.Length; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }
        // A copied outfit that is installed already. Never hashed: the Manager's own by its record, a manual one by its files' sizes.
        private static InstalledOutfit InstalledCopy(string presetFolder, OutfitSetItem item, IEnumerable<InstalledOutfit> free)
        {
            string[] at = item.RelativePath.Split('/');
            if (!item.Managed)
            {
                InstalledOutfit there = free.FirstOrDefault(o => !o.Managed && AtPlace(o, at[0], at[1]));
                try { return there != null && Matches(Inventory(there.Folder, item.Directory, false), item, false) ? there : null; }
                catch (IOException) { return null; }
            }
            InstallManifest saved;
            try { saved = Json.Read<InstallManifest>(System.IO.Path.Combine(Payload(presetFolder, item), ".slots-installer.json")); }
            catch (Exception ex) { if (Fatal(ex)) throw; saved = null; }
            return free.Where(o => o.Managed && AtPlace(o, at[0], at[1]) && (saved == null ? o.Id == item.ManagedId : SameVersion(o, saved, o.Id == item.ManagedId))).OrderBy(o => o.Id == item.ManagedId ? 0 : 1).ThenBy(o => o.Enabled ? 0 : 1).FirstOrDefault();
        }

        // The options and added parts a copy was saved with. The mod too; `sameId`: or the same files (it was renamed in the library since).
        private static bool SameVersion(InstalledOutfit o, InstallManifest saved, bool sameId)
        {
            List<PartGraft> a = o.Parts ?? new List<PartGraft>(), b = saved.Parts ?? new List<PartGraft>();
            if (!SameIds(o.SelectedIds, saved.SelectedIds) || a.Count != b.Count || a.Where((p, i) => !SameIds(p.SelectedIds, b[i].SelectedIds) || !SameIds(p.Parts, b[i].Parts)).Any()) return false;
            if (ReplacePlanner.SameSource(o.SourcePath, saved.SourcePath)) return true;
            if (!sameId || saved.Sha256 == null) return false;
            try
            {
                Dictionary<string, string> now = Json.Read<InstallManifest>(System.IO.Path.Combine(o.Folder, ".slots-installer.json")).Sha256; string sha;
                return now != null && now.Count == saved.Sha256.Count && now.All(f => saved.Sha256.TryGetValue(f.Key, out sha) && String.Equals(sha, f.Value, StringComparison.OrdinalIgnoreCase));
            }
            catch (Exception ex) { if (Fatal(ex)) throw; Program.Log(ex); return false; }
        }
        // The installed outfit (on or off) a copy was made of, when it isn't that version any more (InstalledCopy found none). Editing
        // an outfit keeps its id, and two outfits never have one id, so the copy can't go in beside it.
        private static InstalledOutfit OtherVersion(OutfitSetItem item, IEnumerable<InstalledOutfit> outfits) { return item.Managed ? outfits.FirstOrDefault(o => o.Managed && o.Id == item.ManagedId) : null; }
        private static string OutfitLabel(OutfitSetItem item) { return item.RelativePath.Replace("/", " · "); }

        // ---- The plan. `quick`: only whether it is in use (no mod is opened).

        internal static PresetSwitchPlan PlanSwitch(string costumeRoot, OutfitSetInfo selected, PresetScope scope, ReplaceEngine engine, string sevenZip = null)
        {
            string root = Root(costumeRoot), text;
            if (selected == null || selected.Kind != OutfitSetKind.Preset) throw new IOException("Select a preset.");
            OutfitSetRecord record = Read(root, selected.Folder, OutfitSetKind.Preset, false, out text);
            if (text != selected.ManifestText) throw new IOException("This preset changed. Try again.");
            scope = PresetScopes.Limit(scope, selected.Scope);
            return PlanSwitch(root, selected.Folder, record, scope, engine, SevenZip(sevenZip), Installer.ListInstalled(root), PresetScopes.Replacements(scope) ? NeedEngine(engine).LoadState() : null, false);
        }
        private static ReplaceEngine NeedEngine(ReplaceEngine engine) { if (engine == null) throw new IOException("Replacements can't change without the game folder."); return engine; }

        private static PresetSwitchPlan PlanSwitch(string root, string folder, OutfitSetRecord record, PresetScope scope, ReplaceEngine engine, string sevenZip, List<InstalledOutfit> outfits, ReplaceState state, bool quick)
        {
            var plan = new PresetSwitchPlan { Name = record.Name };
            if (PresetScopes.Outfits(scope)) PlanOutfits(plan, root, folder, record, outfits);
            if (PresetScopes.Replacements(scope) && state != null) PlanMods(plan, record, engine, sevenZip, state, quick);
            return plan;
        }
        private static void PlanOutfits(PresetSwitchPlan plan, string root, string folder, OutfitSetRecord record, List<InstalledOutfit> outfits)
        {
            var claimed = new HashSet<InstalledOutfit>();
            Func<IEnumerable<InstalledOutfit>> free = () => outfits.Where(o => !claimed.Contains(o));
            Func<string, string, string> label = (character, name) => character + " · " + name;
            List<PresetOutfitPointer> listed = record.Pointers == null ? new List<PresetOutfitPointer>() : record.Pointers.Outfits;
            var places = new HashSet<string>(listed.Select(p => FullPath(Safety.Under(root, p.Character + "/" + p.Folder))), StringComparer.OrdinalIgnoreCase);
            // An installed one is claimed, turned on when it is off. One that has to go in needs its place free of manual mods.
            Action<InstalledOutfit> have = delegate(InstalledOutfit o)
            {
                claimed.Add(o); if (o.Enabled) return;
                if (outfits.Any(x => x.Enabled && !x.Managed && AtPlace(x, o.Character, o.Name))) { plan.Missing.Add(new SwitchLine { Name = label(o.Character, o.Name), Why = TakenWhy }); return; }
                plan.OutfitsOn.Add(o); plan.TurnsOn.Add(new SwitchLine { Name = label(o.Character, o.Name) });
            };
            var wanted = new List<PresetOutfitPointer>();
            foreach (PresetOutfitPointer p in listed)
            {
                InstalledOutfit o = p.Mode == ModeComposed ? free().Where(x => IsOutfit(x, p)).OrderBy(x => x.Enabled ? 0 : 1).FirstOrDefault()
                    : free().FirstOrDefault(x => !x.Managed && AtPlace(x, p.Character, p.Folder) && ((x.WholeArchive && ReplacePlanner.SameSource(x.SourcePath, p.SourcePath)) || SameLength(x.Folder, p.SourcePath)));
                if (o == null) { wanted.Add(p); continue; }
                have(o);
                if (p.Mode == ModeAllVariants && o.WholeArchive && !SameIds(o.AddonSources, p.AddonSources)) { plan.partly = true; plan.StaysOn.Add(new SwitchLine { Name = label(o.Character, p.Folder), Why = "with other add-ons than the preset's" }); }
            }
            foreach (PresetOutfitPointer p in wanted)
            {
                // The same archive installed with all variants under another name (never one that is another saved outfit's).
                InstalledOutfit other = p.Mode != ModeAllVariants ? null : free().FirstOrDefault(x => x.WholeArchive && String.Equals(x.Character, p.Character, StringComparison.OrdinalIgnoreCase) && ReplacePlanner.SameSource(x.SourcePath, p.SourcePath) && !places.Contains(FullPath(x.Folder)));
                if (other != null) { claimed.Add(other); continue; }
                string name = label(p.Character, p.Folder);
                InstalledOutfit there = free().FirstOrDefault(x => x.Enabled && AtPlace(x, p.Character, p.Folder));
                if (there != null && !there.Managed) plan.Missing.Add(new SwitchLine { Name = name, Why = TakenWhy });
                else if (SourceExists(p.SourcePath)) { plan.NewOutfits.Add(p); plan.Installs.Add(new SwitchLine { Name = name }); }
                else if (there != null) { claimed.Add(there); plan.partly = true; plan.StaysOn.Add(new SwitchLine { Name = name, Why = KeptWhy }); }
                else plan.Missing.Add(new SwitchLine { Name = name, Why = NoSourceWhy });
            }
            foreach (OutfitSetItem item in record.Entries)
            {
                InstalledOutfit o = InstalledCopy(folder, item, free());
                if (o != null) { have(o); continue; }
                InstalledOutfit other = OtherVersion(item, outfits);
                if (other != null)
                {
                    plan.partly = true; var line = new SwitchLine { Name = OutfitLabel(item), Why = OtherWhy };
                    if (claimed.Add(other) && other.Enabled) plan.StaysOn.Add(line); else plan.Missing.Add(line);
                    continue;
                }
                string[] at = item.RelativePath.Split('/');
                if (free().Any(x => x.Enabled && !x.Managed && AtPlace(x, at[0], at[1]))) plan.Missing.Add(new SwitchLine { Name = label(at[0], at[1]), Why = TakenWhy });
                else { plan.NewCopies.Add(item); plan.Installs.Add(new SwitchLine { Name = label(at[0], at[1]) }); }
            }
            foreach (InstalledOutfit o in free().Where(x => x.Enabled).ToList())
            {
                if (o.Managed) { plan.OutfitsOff.Add(o); plan.TurnsOff.Add(new SwitchLine { Name = label(o.Character, o.Name) }); }
                else plan.StaysOn.Add(new SwitchLine { Name = label(o.Character, o.Name), Why = o.WholeArchive ? AllVariantsWhy : ManualWhy });
            }
        }
        private static void PlanMods(PresetSwitchPlan plan, OutfitSetRecord record, ReplaceEngine engine, string sevenZip, ReplaceState state, bool quick)
        {
            List<ReplaceMod> mods = state.Mods.Where(m => !LoaderCostumePak.IsLoaderMod(m)).ToList();
            plan.Slots.AddRange(SlotsOf(record)); MatchSlots(plan.Slots, mods);
            var claimed = new HashSet<string>(plan.Slots.Where(s => s.Id != null).Select(s => s.Id), StringComparer.OrdinalIgnoreCase);
            foreach (SwitchSlot slot in plan.Slots)
            {
                ReplaceMod m = slot.Id == null ? null : state.Find(slot.Id);
                List<string> essentials = slot.Copy != null ? ReplaceEngine.EssentialsIn(slot.Copy.Mod.Files.Select(f => f.Path)) : new List<string>();
                if (m == null && slot.Listed != null && slot.Listed.SelectedIds.Any(id => (id ?? "").StartsWith(ModSuite.Prefix, StringComparison.OrdinalIgnoreCase)))
                {
                    // The Mod Suite has one entry: the present one stands for it, with its own features.
                    m = ModSuite.Record(state);
                    if (m != null && claimed.Add(m.Id)) { slot.Id = m.Id; if (m.Enabled) plan.StaysOn.Add(new SwitchLine { Name = m.Name, Why = "with its own features" }); }
                    else m = null;
                }
                if (m != null)
                {
                    if (m.Enabled) continue;
                    // A second REFramework or Native Core never goes over the one in the game.
                    essentials = ReplaceEngine.EssentialsIn(m.Files.Select(f => f.Path));
                    if (essentials.Count > 0 && essentials.All(p => File.Exists(engine.GamePath(p)))) { slot.Id = null; continue; }
                    plan.ModsOn.Add(m.Id); plan.TurnsOn.Add(new SwitchLine { Name = m.Name }); plan.Natives |= m.Kind != "Tool" && m.Kind != "Pak";
                    continue;
                }
                if (essentials.Count > 0 && essentials.All(p => File.Exists(engine.GamePath(p)))) continue;
                bool found = slot.Listed == null || SourceExists(slot.Listed.SourcePath);
                if (slot.Listed != null && slot.Listed.Kind == "Tool")
                {
                    essentials = EssentialsOf(slot.Listed, found, sevenZip);
                    if (essentials.Count > 0 && essentials.All(p => File.Exists(engine.GamePath(p)))) continue;
                }
                if (!found && !quick && slot.Listed.ArchiveSha != null)
                {
                    string moved = engine.FindPointerArchive(slot.Listed);
                    if (moved != null) { slot.Listed.SourcePath = moved; found = true; }
                }
                if (found) { slot.Install = true; plan.Installs.Add(new SwitchLine { Name = slot.Name }); string kind = slot.Listed != null ? slot.Listed.Kind : slot.Copy.Mod.Kind; plan.Natives |= kind != "Tool" && kind != "Pak"; continue; }
                // Its archive is gone: another version of the mod that is on stays on.
                ReplaceMod present = mods.FirstOrDefault(x => x.Enabled && !claimed.Contains(x.Id) && x.PresetLayer == slot.Listed.PresetLayer && (ReplacePlanner.SameSource(x.SourcePath, slot.Listed.SourcePath) || SameName(x.Name, slot.Name)));
                if (present != null) { slot.Id = present.Id; claimed.Add(present.Id); plan.partly = true; plan.StaysOn.Add(new SwitchLine { Name = slot.Name, Why = KeptWhy }); }
                else plan.Missing.Add(new SwitchLine { Name = slot.Name, Why = NoSourceWhy });
            }
            foreach (ReplaceMod m in mods.Where(x => x.Enabled && !claimed.Contains(x.Id) && !ReplaceEngine.IsEssential(x)))
                if (ReplaceEngine.IsOutfitMod(m)) { plan.ModsOff.Add(m.Id); plan.TurnsOff.Add(new SwitchLine { Name = m.Name }); }
                else { plan.Tools.Add(m.Id); plan.ToolsOn.Add(new SwitchLine { Name = m.Name, Why = ToolWhy }); }
            List<string> ids = state.Mods.Select(m => m.Id).ToList();
            plan.Reorders = !ReplaceEngine.InOrder(ids, plan.Slots.Select(s => s.Id).ToList()).SequenceEqual(ids);
            if (!quick && plan.ChangesReplacements) plan.Blocker = SwitchBlocker(engine, state, plan);
        }
        // REFramework or Native Core among a tool mod's files, by its archive (read once per version), or by name when that is gone.
        private static readonly Dictionary<string, List<string>> toolEssentials = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
        private static List<string> EssentialsOf(PresetReplacementPointer p, bool found, string sevenZip)
        {
            if (!found)
            {
                string named = p.Name + " " + System.IO.Path.GetFileName(p.SourcePath);
                return Regex.IsMatch(named, "reframework", RegexOptions.IgnoreCase) ? new List<string> { "dinput8.dll" } : Regex.IsMatch(named, "native.?core|sf6core", RegexOptions.IgnoreCase) ? new List<string> { LoaderFlags.CorePlugin } : new List<string>();
            }
            string key = p.SourcePath + "|" + MainForm.SourceStamp(p.SourcePath) + "|" + String.Join("|", p.SelectedIds); List<string> have;
            lock (toolEssentials) if (toolEssentials.TryGetValue(key, out have)) return have;
            try
            {
                ModPackage package = PackageReader.Load(p.SourcePath, SevenZip(sevenZip));
                have = ReplaceEngine.EssentialsIn(p.SelectedIds.Select(id => package.Find(id)).Where(c => c != null).SelectMany(c => c.Assets.Concat(c.RootAssets)).Select(a => a.DestinationPath));
            }
            catch (Exception ex) { if (Fatal(ex)) throw; Program.Log(ex); return new List<string>(); }
            lock (toolEssentials) toolEssentials[key] = have;
            return have;
        }
        // Refusals that come before anything changes (and before the question).
        private static string SwitchBlocker(ReplaceEngine engine, ReplaceState state, PresetSwitchPlan plan)
        {
            if (GameProcesses.Probe.IsGameRunning()) return "Close SF6 to switch presets.";
            if (engine.JournalPending) return "An interrupted game-file change is pending. Refresh the Installed page, then try again.";
            if (state.ModsOff != null) return "Outfit mods are turned off. Turn them back on first.";
            if (plan.ModsOn.Count > 0 || plan.Slots.Any(s => s.Install)) { string locked = engine.ExternalLockReason(); if (locked != null) return locked; }
            if (GameProcesses.Probe.IsFluffyRunning() && engine.CurrentMethod(state) == ReplaceMethods.Pak) return GameProcesses.FluffyPakMessage("switch presets");
            return null;
        }

        // The presets that are what is on now: switching to one would change nothing. `engine` null: extra outfits only.
        internal static HashSet<string> InUse(string costumeRoot, IEnumerable<OutfitSetInfo> presets, ReplaceEngine engine)
        {
            string root = Root(costumeRoot); var result = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            List<InstalledOutfit> outfits = Installer.ListInstalled(root); ReplaceState state = null;
            try { if (engine != null) state = engine.LoadState(); } catch (IOException ex) { Program.Log(ex); }
            foreach (OutfitSetInfo e in presets.Where(x => x.Kind == OutfitSetKind.Preset))
            {
                OperationContext.ThrowIfCancellationRequested();
                if (PresetScopes.Replacements(e.Scope) && state == null) continue;
                try { if (PlanSwitch(root, e.Folder, Json.Serializer().Deserialize<OutfitSetRecord>(e.ManifestText), e.Scope, engine, null, outfits, state, true).InUse) result.Add(e.Id); }
                catch (Exception ex) { if (Fatal(ex)) throw; Program.Log(ex); }
            }
            return result;
        }

        // ---- The switch. Missing mods go in first, then the replacements change in one step, then outfits turn on and, last,
        // off. A cancel or a refused change puts everything back; a mod that can't go in is named and the rest goes ahead.
        internal static PresetSwitchResult Switch(string costumeRoot, OutfitSetInfo selected, PresetScope scope, ReplaceEngine engine, bool toolsOff, string sevenZip = null)
        {
            using (Installer.AcquireMutation(costumeRoot))
            using (History.Together(HistoryKinds.PresetSwitch))
            {
                string root = Root(costumeRoot), text;
                if (selected == null || selected.Kind != OutfitSetKind.Preset) throw new IOException("Select a preset.");
                OutfitSetRecord record = Read(root, selected.Folder, OutfitSetKind.Preset, false, out text);   // every copied file is checked while it is copied
                if (text != selected.ManifestText) throw new IOException("This preset changed. Try again.");
                scope = PresetScopes.Limit(scope, selected.Scope); sevenZip = SevenZip(sevenZip);
                List<InstalledOutfit> outfits = Installer.ListInstalled(root);
                ReplaceState state = PresetScopes.Replacements(scope) ? NeedEngine(engine).LoadState() : null;
                PresetSwitchPlan plan = PlanSwitch(root, selected.Folder, record, scope, engine, sevenZip, outfits, state, false);
                if (toolsOff && plan.Tools.Count > 0) { plan.ModsOff.AddRange(plan.Tools); plan.TurnsOff.AddRange(plan.ToolsOn); plan.Blocker = SwitchBlocker(engine, state, plan); }
                if (plan.Blocker != null) throw new IOException(plan.Blocker);
                var result = new PresetSwitchResult { Undo = new PresetSwitchUndo { Name = record.Name } };
                foreach (InstalledOutfit o in outfits.Where(o => o.Managed)) result.Undo.Outfits[o.Id] = o.Enabled;
                foreach (SwitchLine line in plan.Missing) { result.Missing.Add(line.Name); result.Notes.Add(line.Name + ": " + line.Why + "."); }
                foreach (SwitchLine line in plan.StaysOn.Where(l => l.Why == KeptWhy || l.Why == OtherWhy)) result.Notes.Add(line.Name + ": " + line.Why + ".");
                try
                {
                    var waiting = new List<Action>();   // those whose place an outfit that goes off still holds
                    foreach (PresetOutfitPointer p in plan.NewOutfits)
                    {
                        PresetOutfitPointer item = p;
                        PutIn(root, plan, result, waiting, p.Character, p.Folder, delegate { var notes = new List<string>(); string where = InstallPointer(root, item, Installer.ListInstalled(root), sevenZip, notes); if (notes.Count > 0) result.Notes.Add(item.Character + " · " + item.Folder + ": " + String.Join("; ", notes) + "."); return where; });
                    }
                    foreach (OutfitSetItem copy in plan.NewCopies)
                    {
                        var one = new List<OutfitSetItem> { copy }; string[] at = copy.RelativePath.Split('/');
                        PutIn(root, plan, result, waiting, at[0], at[1], delegate { RestoreOutfits(root, selected, record, one, one, new OutfitSetRestoreResult()); return null; });
                    }
                    if (plan.ChangesReplacements) SwitchMods(selected.Folder, plan, state, engine, sevenZip, result);
                    foreach (Action next in waiting) next();
                    OperationContext.ThrowIfCancellationRequested();
                    using (OperationContext.NonCancellable())
                    {
                        foreach (InstalledOutfit o in plan.OutfitsOn)
                        {
                            // Two versions of one outfit share its place, so the one that is on leaves first.
                            InstalledOutfit there = plan.OutfitsOff.FirstOrDefault(x => AtPlace(x, o.Character, o.Name));
                            if (there != null && !Toggle(root, there, false, result)) { NotOn(result, o.Character + " · " + o.Name, null); continue; }
                            if (there != null) plan.OutfitsOff.Remove(there);
                            if (Toggle(root, o, true, result)) result.On++;
                            else { result.Missing.Add(o.Character + " · " + o.Name); if (there != null && Toggle(root, there, true, result)) result.Off--; }
                        }
                        foreach (InstalledOutfit o in plan.OutfitsOff) Toggle(root, o, false, result);
                    }
                }
                catch (Exception ex)
                {
                    if (ex is OutOfMemoryException) throw;
                    string left = "";
                    using (OperationContext.NonCancellable()) try { left = PutBack(root, result.Undo, engine, null); } catch (Exception back) { if (back is OutOfMemoryException) throw; Program.Log(back); left = back.Message; }
                    if (left.Length > 0) throw new IOException(ex.Message.TrimEnd('.') + ". Not everything could be put back: " + left, ex);
                    throw;
                }
                result.OutfitsChanged = PresetScopes.Outfits(scope);
                RecordSwitch(record.Name, plan, result);
                return result;
            }
        }
        private static void NotOn(PresetSwitchResult result, string name, string why) { result.Missing.Add(name); if (why != null) result.Notes.Add(name + ": " + why); }
        // Installs one outfit into its place (`install` returns where it went, null: there); when an outfit that goes off holds it, that one leaves then, and returns on a failure.
        private static void PutIn(string root, PresetSwitchPlan plan, PresetSwitchResult result, List<Action> waiting, string character, string folder, Func<string> install)
        {
            string name = character + " · " + folder, place = Safety.Under(root, character + "/" + folder);
            Func<bool> put = delegate
            {
                OperationContext.ThrowIfCancellationRequested();
                result.Undo.NewPlaces.Add(place);   // before the install: a cancel halfway takes it away again
                try { string where = install(); if (where != null) result.Undo.NewPlaces.Add(where); result.Installed++; return true; }
                catch (Exception ex) { if (Fatal(ex)) throw; Program.Log(ex); NotOn(result, name, ex.Message); if (!Exists(place)) result.Undo.NewPlaces.Remove(place); return false; }
            };
            InstalledOutfit there = plan.OutfitsOff.FirstOrDefault(o => AtPlace(o, character, folder));
            if (there == null) { put(); return; }
            waiting.Add(delegate
            {
                if (!Toggle(root, there, false, result)) { NotOn(result, name, null); plan.OutfitsOff.Remove(there); return; }
                plan.OutfitsOff.Remove(there);
                if (!put() && Toggle(root, there, true, result)) { result.Off--; result.Notes.Add(name + ": the installed version stays on."); }
            });
        }
        // Turns the Manager's outfit with this id on or off, wherever it is now. A failure is noted.
        private static bool Toggle(string root, InstalledOutfit o, bool on, PresetSwitchResult result)
        {
            try
            {
                InstalledOutfit now = Installer.ListInstalled(root).FirstOrDefault(x => x.Managed && x.Id == o.Id);
                if (now == null) throw new IOException("it isn't installed any more.");
                Installer.SetEnabled(now, root, on);
                if (!on && result != null) result.Off++;
                return true;
            }
            catch (Exception ex)
            {
                if (Fatal(ex)) throw; Program.Log(ex);
                if (result != null) result.Notes.Add(String.Format(on ? "{0} couldn't be turned on: {1}" : "{0} couldn't be turned off: {1}", o.Character + " · " + o.Name, ex.Message));
                return false;
            }
        }
        private static void SwitchMods(string presetFolder, PresetSwitchPlan plan, ReplaceState state, ReplaceEngine engine, string sevenZip, PresetSwitchResult result)
        {
            result.Undo.Mods = ReplaceEngine.SnapshotOf(state);
            var installs = new List<SwitchInstall>(); var prepared = new List<ReplacePlanner.PreparedInstall>(); var order = new List<string>(); var created = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                int done = 0, total = plan.Slots.Count(s => s.Install);
                for (int i = 0; i < plan.Slots.Count; i++)
                {
                    SwitchSlot slot = plan.Slots[i];
                    if (!slot.Install) { if (slot.Id != null) order.Add(slot.Id); continue; }
                    OperationContext.ThrowIfCancellationRequested();
                    OperationContext.Report("Preparing " + slot.Name, done++, total);
                    string key = "new:" + i;
                    if (slot.Copy != null)
                    {
                        OutfitSetReplacement copy = slot.Copy;
                        installs.Add(new SwitchInstall { Key = key, Name = slot.Name, Copy = copy.Mod, Stage = delegate(string store) { Copy(ReplacementPayload(presetFolder, copy), store, ReplacementItem(copy)); } });
                        order.Add(key); continue;
                    }
                    try
                    {
                        PresetLayer layer; CompositionPlan composition = PointerPlan(slot.Listed, engine, sevenZip, out layer);
                        // An ordered preset's option, the Mod Suite and the base tools have an install of their own (one entry each).
                        if (layer != null || composition.Package.Suite != null || ReplaceEngine.EssentialsIn(composition.Files.Keys).Count > 0)
                        {
                            ReplacePlan own; string id;
                            if (layer != null) id = engine.ImportLayers(new List<PresetLayer> { layer }, sevenZip).Single().Id;
                            else id = ReplacePlanner.PrepareAndInstall(composition, sevenZip, engine, slot.Name, false, null, out own).Id;
                            order.Add(id); result.Installed++; continue;
                        }
                        ReplacePlanner.PreparedInstall ready = ReplacePlanner.PrepareInstall(composition, sevenZip, engine, false, null, true);
                        prepared.Add(ready); installs.Add(new SwitchInstall { Key = key, Name = slot.Name, Plan = ready.Plan }); order.Add(key);
                        string changed = ChangedNote(slot.Listed.SourceStamp, slot.Listed.SourcePath); if (changed != null) result.Notes.Add(slot.Name + ": " + changed + ".");
                    }
                    catch (Exception ex)
                    {
                        if (Fatal(ex)) throw; Program.Log(ex);
                        NotOn(result, slot.Name, ex.Message);
                        // The version that is on stays rather than nothing.
                        ReplaceMod present = state.Mods.FirstOrDefault(m => plan.ModsOff.Contains(m.Id) && ReplacePlanner.SameSource(m.SourcePath, slot.Listed.SourcePath));
                        if (present != null) { plan.ModsOff.Remove(present.Id); order.Add(present.Id); result.Notes.Add(slot.Name + ": the installed version stays on."); }
                    }
                }
                OperationContext.ThrowIfCancellationRequested();
                result.Message = engine.ApplySwitch(plan.ModsOn, plan.ModsOff, installs, order, created);
                result.On += plan.ModsOn.Count; result.Off += plan.ModsOff.Count; result.Installed += installs.Count; result.ReplacementsChanged = true;
            }
            finally
            {
                foreach (ReplacePlanner.PreparedInstall p in prepared) ReplacePlanner.Discard(p);
                try { result.Undo.NewMods.AddRange(engine.LoadState().Mods.Select(m => m.Id).Except(result.Undo.Mods.Order, StringComparer.OrdinalIgnoreCase)); } catch (IOException ex) { Program.Log(ex); }
            }
        }
        private static void RecordSwitch(string name, PresetSwitchPlan plan, PresetSwitchResult r)
        {
            var parts = new List<string>();
            if (r.On > 0) parts.Add(String.Format("{0} turned on", r.On));
            if (r.Off > 0) parts.Add(String.Format("{0} turned off", r.Off));
            if (r.Installed > 0) parts.Add(String.Format("{0} installed", r.Installed));
            History.Record(null, new HistoryEvent { Kind = HistoryKinds.PresetSwitch, Name = name, Detail = String.Join(", ", parts) });
        }

        // ---- Undo: what was on, off and in which order before the switch; what it installed leaves.
        internal static string UndoSwitch(string costumeRoot, PresetSwitchUndo undo, ReplaceEngine engine, IRecycleBin bin)
        {
            using (Installer.AcquireMutation(costumeRoot))
            using (History.Together(HistoryKinds.PresetSwitch))
                return PutBack(Root(costumeRoot), undo, engine, bin);
        }
        // `bin` null: a switch that didn't finish takes its own new copies away.
        private static string PutBack(string root, PresetSwitchUndo undo, ReplaceEngine engine, IRecycleBin bin)
        {
            if (undo.Mods != null)
            {
                ReplaceState now = NeedEngine(engine).LoadState();
                if (undo.NewMods.Count > 0 || !now.Mods.Select(m => m.Id).SequenceEqual(undo.Mods.Order) || now.Mods.Any(m => m.Enabled != undo.Mods.On.Contains(m.Id))) engine.UndoSwitch(undo.Mods, undo.NewMods);
            }
            var problems = new PresetSwitchResult();
            foreach (string place in undo.NewPlaces.Distinct(StringComparer.OrdinalIgnoreCase))
            {
                InstalledOutfit o = Installer.ListInstalled(root).FirstOrDefault(x => x.Enabled && String.Equals(FullPath(x.Folder), FullPath(place), StringComparison.OrdinalIgnoreCase));
                if (o == null || (o.Managed && undo.Outfits.ContainsKey(o.Id))) continue;
                try
                {
                    if (bin == null) { if (System.IO.Directory.Exists(place)) Safety.DeleteGenerated(place, System.IO.Path.GetDirectoryName(place)); else File.Delete(place); continue; }
                    List<string> kept = UninstallOutfits(root, new[] { o }, bin).Kept;
                    if (kept.Count > 0 && !(o.Managed && Toggle(root, o, false, null))) problems.Notes.AddRange(kept);
                }
                catch (Exception ex) { if (Fatal(ex)) throw; Program.Log(ex); problems.Notes.Add(o.Name + ": " + ex.Message); }
            }
            List<InstalledOutfit> outfits = Installer.ListInstalled(root).Where(o => o.Managed && undo.Outfits.ContainsKey(o.Id) && undo.Outfits[o.Id] != o.Enabled).ToList();
            foreach (InstalledOutfit o in outfits.OrderBy(o => o.Enabled ? 0 : 1)) Toggle(root, o, !o.Enabled, problems);
            return String.Join(" ", problems.Notes);
        }
    }
}
