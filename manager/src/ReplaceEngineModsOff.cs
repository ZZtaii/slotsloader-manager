using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace SlotsInstaller
{
    // 1.0.18 (user request): "Turn outfit mods off" in Settings, to play vanilla for a while and get everything back.
    // Outfit mods only: every enabled replacement and PAK mod is disabled in one change (the game's own files come
    // back, as Disable does), and tool mods stay. Extra outfits are not moved or renamed: the Manager's Slotsloader
    // record is disabled (its few files leave the game folder) and the costume pak it generated is taken out of the
    // row, so the game shows no extra slots; costume_mods and the slot numbers in registry.json stay as they are.
    // The record of what was switched off is saved with the state, so turning back on enables exactly those again,
    // also after the app was closed. Slotsloader builds its pak again at the next SF6 start.
    internal sealed partial class ReplaceEngine
    {
        // A tool mod that also replaces outfit files ("Mixed") is one record: it can't be half off, so it stays on.
        internal static bool IsOutfitMod(ReplaceMod m) { return m != null && !LoaderCostumePak.IsLoaderMod(m) && m.Kind != "Tool" && m.Kind != "Mixed"; }

        internal string SetModsOff(bool off)
        {
            if (off)
            {
                ModsOffRecord record = null;
                string result = Change("Turn outfit mods off", true, delegate(ReplaceState s)
                {
                    if (s.ModsOff != null) throw new IOException("Outfit mods are already off.");
                    record = new ModsOffRecord { SinceUtc = DateTime.UtcNow.ToString("o") };
                    foreach (ReplaceMod m in s.Mods.Where(m => m.Enabled))
                    {
                        if (LoaderCostumePak.IsLoaderMod(m)) { record.LoaderId = m.Id; m.Enabled = false; }
                        else if (IsOutfitMod(m)) { record.ReplacementIds.Add(m.Id); m.Enabled = false; }
                        else if (m.Kind == "Mixed") record.KeptOn.Add(m.Name);
                    }
                    s.ModsOff = record; return s;
                }, false, null);
                string pak = record.LoaderId.Length > 0 ? AfterLoaderRemoved() : "";
                var notes = new List<string>();
                if (record.LoaderId.Length == 0 && LoaderCostumePak.LoaderPresent(GameRoot)) notes.Add("Slotsloader was not installed by this Manager, so extra outfits stay on.");
                if (record.KeptOn.Count > 0) notes.Add(String.Format(record.KeptOn.Count == 1 ? "Left on, because it is also a tool mod: {0}." : "Left on, because they are also a tool mod: {0}.", String.Join(", ", record.KeptOn)));
                return String.Join(" ", new[] { result, pak }.Concat(notes).Where(t => !String.IsNullOrWhiteSpace(t)));
            }
            int back = 0, gone = 0; bool loader = false;
            int taken;
            int renumbered = RenumberTakenPaks(null, out taken);
            string on = Change("Turn outfit mods back on", true, delegate(ReplaceState s)
            {
                if (s.ModsOff == null) throw new IOException("Outfit mods are not off.");
                foreach (string id in s.ModsOff.ReplacementIds) { ReplaceMod m = s.Find(id); if (m == null) gone++; else if (!m.Enabled) { m.Enabled = true; back++; } }
                // Only one Slotsloader may be on: another one installed meanwhile wins and the earlier record stays off.
                ReplaceMod own = s.ModsOff.LoaderId.Length > 0 ? s.Find(s.ModsOff.LoaderId) : null;
                if (own != null && !s.Mods.Any(m => m.Enabled && LoaderCostumePak.IsLoaderMod(m))) { own.Enabled = true; loader = true; }
                s.ModsOff = null; return s;
            }, false, null);
            var said = new List<string> { on };
            if (renumbered > 0) said.Add(renumbered == 1 ? "Another PAK took the patch number of 1 PAK mod file meanwhile, so it moved to the next free number."
                : String.Format(taken == 1 ? "Another PAK took the patch number of 1 PAK mod file meanwhile, so {1} PAK mod files moved to the next free numbers (their order stays)." : "Other PAKs took the patch numbers of {0} PAK mod files meanwhile, so {1} PAK mod files moved to the next free numbers (their order stays).", taken, renumbered));
            if (loader) said.Add("Slotsloader builds its costume pak again when SF6 starts.");
            if (gone > 0) said.Add(String.Format(gone == 1 ? "{0} mod uninstalled meanwhile was skipped." : "{0} mods uninstalled meanwhile were skipped.", gone));
            return String.Join(" ", said.Where(t => !String.IsNullOrWhiteSpace(t)));
        }

        // 1.5 review: Clean up game files takes every patch PAK, the placeholders too, so while mods are off Slotsloader or
        // another tool may write its PAK at a number a turned-off PAK mod holds. Turning back on would then refuse the whole
        // change ("already used by another PAK"). Before it, such PAK files move up to the next free numbers (the stored
        // copy and the record), in their order, and so does every turned-off PAK file above the first one that moves, so
        // their order among themselves stays. A copy of the mod's own PAK put back at its number (from the Recycle Bin) counts
        // as taken too: the change refuses any file there it didn't write. Returns how many moved; taken: how many were taken.
        // `which` (1.8, a preset switch): the records about to be turned on; null = those SetModsOff turned off.
        private int RenumberTakenPaks(ICollection<string> which, out int taken)
        {
            taken = 0;
            using (Lock())
            {
                if (JournalPending) return 0;   // the change itself refuses
                ReplaceState state = LoadState();
                if (which == null && state.ModsOff == null) return 0;
                var ids = new HashSet<string>(which ?? state.ModsOff.ReplacementIds, StringComparer.OrdinalIgnoreCase);
                var files = state.Mods.Where(m => !m.Enabled && ids.Contains(m.Id))
                    .SelectMany(m => m.Files.Where(f => IsPatchPakPath(f.Path)).Select(f => new KeyValuePair<ReplaceMod, ModFile>(m, f)))
                    .OrderBy(p => PatchNumber(p.Value.Path)).ToList();
                int first = files.FindIndex(p => PakNumberTaken(p.Value));
                if (first < 0) return 0;
                taken = files.Skip(first).Count(p => PakNumberTaken(p.Value));
                int next = NextPatchNumber(state);
                var moves = new List<KeyValuePair<string, string>>();   // stored copy: from, to
                var renamed = new List<KeyValuePair<ModFile, string>>();   // the record's file, its old path
                try
                {
                    foreach (KeyValuePair<ReplaceMod, ModFile> p in files.Skip(first))
                    {
                        string name = PatchPakName(next++);
                        string from = StoreFile(state, p.Key, p.Value), to = Safety.Under(Safety.Under(StoreRoot(state), p.Key.Id), name);
                        // An earlier attempt that stopped before the record was saved already moved this copy: kept as it is.
                        bool movedBefore = !File.Exists(from) && File.Exists(to) && p.Value.Sha256.Length > 0 && String.Equals(ShaOrNull(to), p.Value.Sha256, StringComparison.OrdinalIgnoreCase);
                        if (!movedBefore)
                        {
                            if (File.Exists(to)) throw new IOException("The stored copy of " + p.Key.Name + " can't move to " + name + ": a file is there.");
                            if (!File.Exists(from)) throw new IOException("The stored copy of " + p.Key.Name + " (" + p.Value.Path + ") is missing: reinstall it from its source.");
                            File.Move(from, to); moves.Add(new KeyValuePair<string, string>(from, to));
                        }
                        renamed.Add(new KeyValuePair<ModFile, string>(p.Value, p.Value.Path));
                        Program.LogLine("Turn mods back on: " + p.Key.Name + " " + p.Value.Path + " is taken by another PAK, so it moves to " + name + ".");
                        p.Value.Path = name;
                    }
                    state.Generation++; DurableFile.WriteJson(StatePath, state);
                    return renamed.Count;
                }
                catch
                {
                    foreach (KeyValuePair<ModFile, string> r in renamed) r.Key.Path = r.Value;
                    foreach (KeyValuePair<string, string> m in Enumerable.Reverse(moves))
                    {
                        try { File.Move(m.Value, m.Key); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
                    }
                    throw;
                }
            }
        }
        // A non-empty PAK holds its patch number (the mod is off, so it is not the mod's own deployment).
        private bool PakNumberTaken(ModFile f)
        {
            string full = GamePath(f.Path);
            return File.Exists(full) && !IsFluffyDummy(full);
        }
    }
}
