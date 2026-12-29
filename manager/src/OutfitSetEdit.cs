using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;

namespace SlotsInstaller
{
    // 1.8 (the user: "we should also support editing presets to add or remove mods to it"): one mod of a preset.
    internal sealed class PresetItem
    {
        internal bool Replacement, Listed;   // Listed: by its library mod; else a copy in the preset's folder
        internal int Index;                  // in the record's list of its kind
        internal string Name = "", Character = "", Reason = "";
        internal long Bytes;                 // a copy's size
    }
    internal sealed class PresetEdit
    {
        internal string Name;                                                     // null = as it is
        internal List<PresetItem> Remove = new List<PresetItem>();
        internal List<InstalledOutfit> Outfits = new List<InstalledOutfit>();     // installed ones, on or off
        internal List<string> Mods = new List<string>();                          // replacement records, on or off
    }
    // What the last edit replaced, kept until the next one, so Undo brings back the very same preset.
    internal sealed class PresetEditUndo { internal string Previous, PreviousId; internal OutfitSetInfo Current; }

    // An edited preset is written whole as a new saved set beside the old one (its copies as hard links, so nothing is copied
    // twice), read back as any preset is, and only then takes the old one's place. A failure at any point leaves the old one.
    // The formats are 1.7's: it reads an edited preset as its own.
    internal static partial class OutfitSetStore
    {
        private const string ReplacedPrefix = "replaced-";

        private static List<PresetItem> ItemsOf(OutfitSetRecord record)
        {
            var items = new List<PresetItem>(); PresetPointers p = record.Pointers;
            if (p != null) for (int i = 0; i < p.Outfits.Count; i++) items.Add(new PresetItem { Listed = true, Index = i, Name = p.Outfits[i].Folder, Character = p.Outfits[i].Character });
            for (int i = 0; i < record.Entries.Count; i++)
            {
                string[] at = record.Entries[i].RelativePath.Split('/');
                items.Add(new PresetItem { Index = i, Name = at[1], Character = at[0], Bytes = record.Entries[i].Files.Sum(f => f.Length), Reason = p == null ? "" : CopyReason(p.CopiedOutfitReasons, i, record.Entries.Count, record.Entries[i].Managed ? "" : ManualDrop) });
            }
            items = items.OrderBy(i => i.Character, StringComparer.OrdinalIgnoreCase).ThenBy(i => i.Name, StringComparer.OrdinalIgnoreCase).ToList();
            List<OutfitSetReplacement> copies = record.Replacements == null ? new List<OutfitSetReplacement>() : record.Replacements.Mods;
            foreach (SwitchSlot s in SlotsOf(record))
                if (s.Listed != null) items.Add(new PresetItem { Replacement = true, Listed = true, Index = p.Replacements.IndexOf(s.Listed), Name = s.Name });
                else { int i = copies.IndexOf(s.Copy); items.Add(new PresetItem { Replacement = true, Index = i, Name = s.Name, Bytes = s.Copy.Mod.Files.Sum(f => f.Size), Reason = p == null ? "" : CopyReason(p.CopiedReplacementReasons, i, copies.Count, NotFound(s.Copy.Mod.SourcePath)) }); }
            return items;
        }

        // What is installed (on or off) and not in the preset as it is. `mods` empty without an engine.
        internal static void Addable(string costumeRoot, OutfitSetInfo preset, ReplaceEngine engine, out List<InstalledOutfit> outfits, out List<ReplaceMod> mods)
        {
            string root = Root(costumeRoot), text; OutfitSetRecord record = ReadForEdit(root, preset, out text);
            List<InstalledOutfit> free = Installer.ListInstalled(root);
            foreach (PresetOutfitPointer p in record.Pointers == null ? new List<PresetOutfitPointer>() : record.Pointers.Outfits)
            {
                InstalledOutfit o = p.Mode == ModeComposed ? free.Where(x => IsOutfit(x, p)).OrderBy(x => x.Enabled ? 0 : 1).FirstOrDefault() : free.FirstOrDefault(x => !x.Managed && AtPlace(x, p.Character, p.Folder));
                if (o != null) free.Remove(o);
            }
            foreach (OutfitSetItem item in record.Entries) { InstalledOutfit o = InstalledCopy(preset.Folder, item, free); if (o != null) free.Remove(o); }
            outfits = free; mods = new List<ReplaceMod>();
            if (engine == null) return;
            List<ReplaceMod> all = engine.LoadState().Mods.Where(m => m.Files != null && m.Files.Count > 0 && !LoaderCostumePak.IsLoaderMod(m)).ToList();
            List<SwitchSlot> slots = SlotsOf(record); MatchSlots(slots, all);
            mods = all.Where(m => !slots.Any(s => s.Id == m.Id)).ToList();
        }
        // The presets' ids and names, newest first, read from their records alone (a menu).
        internal static List<KeyValuePair<string, string>> PresetNames(string costumeRoot)
        {
            var found = new List<KeyValuePair<string, OutfitSetRecord>>();
            try
            {
                string container = Container(Root(costumeRoot), OutfitSetKind.Preset); Safety.NoReparseChain(container);
                if (System.IO.Directory.Exists(container))
                    foreach (string folder in System.IO.Directory.EnumerateDirectories(container))
                        try { OutfitSetRecord r = Json.Read<OutfitSetRecord>(System.IO.Path.Combine(folder, RecordName)); if (r != null && !String.IsNullOrWhiteSpace(r.Name) && r.Id == System.IO.Path.GetFileName(folder)) found.Add(new KeyValuePair<string, OutfitSetRecord>(r.Id, r)); }
                        catch (Exception ex) { if (Fatal(ex)) throw; Program.Log(ex); }
            }
            catch (IOException ex) { Program.Log(ex); }
            return found.OrderByDescending(p => p.Value.CreatedUtc, StringComparer.Ordinal).Select(p => new KeyValuePair<string, string>(p.Key, p.Value.Name)).ToList();
        }
        private static OutfitSetRecord ReadForEdit(string root, OutfitSetInfo preset, out string text)
        {
            if (preset == null || preset.Kind != OutfitSetKind.Preset) throw new IOException("Select a preset.");
            OutfitSetRecord record = Read(root, preset.Folder, OutfitSetKind.Preset, false, out text);
            if (record.Id != preset.Id || text != preset.ManifestText) throw new IOException("This preset changed. Try again.");
            return record;
        }
#if CHECKS
        internal static void VerifyForTest(string costumeRoot, OutfitSetInfo preset) { string text; Read(Root(costumeRoot), preset.Folder, preset.Kind, true, out text); }
#endif
        private static void CheckName(string root, string name, string exceptId)
        {
            if (List(root).Entries.Any(e => e.Kind == OutfitSetKind.Preset && e.Id != exceptId && String.Equals(e.Name, name, StringComparison.OrdinalIgnoreCase))) throw new IOException("A preset with that name already exists. Choose another name.");
        }

        internal static OutfitSetInfo Edit(string costumeRoot, OutfitSetInfo preset, PresetEdit edit, ReplaceEngine engine, List<LibraryMod> library, out PresetEditUndo undo)
        {
            using (Installer.AcquireMutation(costumeRoot))
            {
                string root = Root(costumeRoot), text; OutfitSetRecord record = ReadForEdit(root, preset, out text);
                string name = edit.Name == null ? record.Name : SetName(edit.Name);
                if (edit.Name != null) CheckName(root, name, record.Id);
                OutfitSetInfo made = Rewrite(root, record, preset.Folder, name, record.CreatedUtc, edit, engine, library);
                undo = Replace(root, preset, made);
                return made;
            }
        }
        // A new preset of the chosen installed mods (the Installed page's Add to preset → New preset).
        internal static OutfitSetInfo CreateFrom(string costumeRoot, string name, PresetEdit edit, ReplaceEngine engine, List<LibraryMod> library)
        {
            using (Installer.AcquireMutation(costumeRoot))
            {
                string root = Root(costumeRoot); name = SetName(name); CheckName(root, name, null);
                var record = new OutfitSetRecord { Format = FormatV3, Kind = OutfitSetKind.Preset.ToString(), Pointers = new PresetPointers() };
                return Rewrite(root, record, null, name, DateTime.UtcNow.ToString("o", CultureInfo.InvariantCulture), edit, engine, library);
            }
        }
        // "Update to what's on now": the kinds the preset holds, saved again under its name.
        internal static OutfitSetInfo UpdateToNow(string costumeRoot, OutfitSetInfo preset, ReplaceEngine engine, List<LibraryMod> library, out PresetEditUndo undo)
        {
            using (Installer.AcquireMutation(costumeRoot))
            {
                string root = Root(costumeRoot), text; ReadForEdit(root, preset, out text);
                OutfitSetInfo made = CreatePreset(root, preset.Name, preset.Scope, engine, true, library, preset.Id);
                undo = Replace(root, preset, made);
                return made;
            }
        }
        // The edited preset is there and readable: the old one leaves the list, kept for Undo until the next edit.
        private static PresetEditUndo Replace(string root, OutfitSetInfo old, OutfitSetInfo made)
        {
            DropReplaced(root);
            string kept = Safety.Under(Staging(root), ReplacedPrefix + Guid.NewGuid().ToString("N"));
            try { System.IO.Directory.CreateDirectory(Staging(root)); using (OperationContext.NonCancellable()) MoveEntry(old.Folder, kept, true); }
            catch (Exception ex)
            {
                if (ex is OutOfMemoryException) throw;
                Cleanup(made.Folder, Container(root, OutfitSetKind.Preset));
                throw new IOException("The preset couldn't be changed: " + ex.Message, ex);
            }
            return new PresetEditUndo { Previous = kept, PreviousId = old.Id, Current = made };
        }
        internal static void UndoEdit(string costumeRoot, PresetEditUndo undo)
        {
            using (Installer.AcquireMutation(costumeRoot))
            using (OperationContext.NonCancellable())
            {
                string root = Root(costumeRoot), container = Container(root, OutfitSetKind.Preset);
                if (!System.IO.Directory.Exists(undo.Previous)) throw new IOException("The earlier version of the preset is gone.");
                MoveEntry(undo.Previous, Safety.Under(container, undo.PreviousId), true);
                if (System.IO.Directory.Exists(undo.Current.Folder)) Safety.DeleteGenerated(undo.Current.Folder, container);
            }
        }
        // The replaced versions no Undo needs any more (also one a closed app left).
        internal static void DropReplaced(string costumeRoot)
        {
            try
            {
                using (Installer.AcquireMutation(costumeRoot))
                {
                    string staging = Staging(Root(costumeRoot)); Safety.NoReparseChain(staging);
                    if (!System.IO.Directory.Exists(staging)) return;
                    foreach (string old in System.IO.Directory.EnumerateDirectories(staging, ReplacedPrefix + "*").ToList()) Cleanup(old, staging);
                }
            }
            catch (IOException ex) { Program.Log(ex); }
            catch (UnauthorizedAccessException ex) { Program.Log(ex); }
        }

        private static OutfitSetInfo Rewrite(string root, OutfitSetRecord record, string from, string name, string created, PresetEdit edit, ReplaceEngine engine, List<LibraryMod> library)
        {
            if (edit.Mods.Count == 0) return Rewrite(root, record, from, name, created, edit, engine, null, library);
            return NeedEngine(engine).WithState(state => Rewrite(root, record, from, name, created, edit, engine, state, library));
        }
        private sealed class NewCopy { internal string From, Reason = ""; internal bool Link; internal OutfitSetItem Item; internal ReplaceMod Mod; internal OutfitSetReplacement Replacement; }
        private static OutfitSetInfo Rewrite(string root, OutfitSetRecord record, string from, string name, string created, PresetEdit edit, ReplaceEngine engine, ReplaceState state, List<LibraryMod> library)
        {
            PresetPointers old = record.Pointers;
            Func<bool, bool, int, bool> gone = (replacement, listed, index) => edit.Remove.Any(x => x.Replacement == replacement && x.Listed == listed && x.Index == index);
            List<PresetOutfitPointer> outfits = old == null ? new List<PresetOutfitPointer>() : old.Outfits.Where((p, i) => !gone(false, true, i)).ToList();
            List<NewCopy> entries = record.Entries.Select((item, i) => new { item, i }).Where(x => !gone(false, false, x.i))
                .Select(x => new NewCopy { From = Payload(from, x.item), Link = true, Item = x.item, Reason = old == null ? "" : CopyReason(old.CopiedOutfitReasons, x.i, record.Entries.Count, x.item.Managed ? "" : ManualDrop) }).ToList();
            List<OutfitSetReplacement> savedCopies = record.Replacements == null ? new List<OutfitSetReplacement>() : record.Replacements.Mods;
            var copies = new Dictionary<SwitchSlot, NewCopy>();
            var slots = new List<SwitchSlot>();
            foreach (SwitchSlot s in SlotsOf(record))
            {
                int i = s.Listed != null ? old.Replacements.IndexOf(s.Listed) : savedCopies.IndexOf(s.Copy);
                if (gone(true, s.Listed != null, i)) continue;
                slots.Add(s);
                if (s.Copy != null) copies[s] = new NewCopy { From = ReplacementPayload(from, s.Copy), Link = true, Replacement = s.Copy, Reason = old == null ? "" : CopyReason(old.CopiedReplacementReasons, i, savedCopies.Count, NotFound(s.Copy.Mod.SourcePath)) };
            }
            // ---- New outfits; one in the place of a saved one takes its place.
            var hashes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase); List<InstalledOutfit> installed = edit.Outfits.Count == 0 ? null : Installer.ListInstalled(root);
            foreach (InstalledOutfit wanted in edit.Outfits)
            {
                InstalledOutfit o = installed.FirstOrDefault(x => String.Equals(FullPath(x.Folder), FullPath(wanted.Folder), StringComparison.OrdinalIgnoreCase) && x.Id == wanted.Id);
                if (o == null) throw new IOException(wanted.Name + " changed. Refresh the Installed list.");
                outfits.RemoveAll(p => AtPlace(o, p.Character, p.Folder));
                entries.RemoveAll(e => AtPlace(o, e.Item.RelativePath.Split('/')[0], e.Item.RelativePath.Split('/')[1]));
                string why; PresetOutfitPointer listed = OutfitPointer(o, out why) ?? IdenticalArchivePointer(root, o, library, hashes);
                if (listed != null) { outfits.Add(listed); continue; }
                SourceItem copy = Prepare(root, new[] { o }).Single(); copy.Item.Enabled = true;   // a preset holds it as on, in its own place
                entries.Add(new NewCopy { From = o.Folder, Item = copy.Item, Reason = why });
            }
            // ---- New replacements: beside the neighbours they have in the load order; another version of a saved mod takes its place.
            if (state != null)
            {
                MatchSlots(slots, state.Mods);
                foreach (string id in edit.Mods.OrderBy(id => state.Mods.FindIndex(m => m.Id == id)))
                {
                    ReplaceMod m = state.Find(id);
                    if (m == null) throw new IOException("A mod changed. Refresh the Installed list.");
                    if (LoaderCostumePak.IsLoaderMod(m)) throw new IOException("A preset can't hold Slotsloader.");
                    if (slots.Any(s => s.Id == m.Id)) continue;
                    string why; var slot = new SwitchSlot { Id = m.Id, Listed = ReplacementPointer(m, out why) };
                    if (slot.Listed == null)
                    {
                        slot.Copy = new OutfitSetReplacement { Mod = SavedCopy(m) }; slot.Copy.Mod.Enabled = true;
                        copies[slot] = new NewCopy { Mod = m, Replacement = slot.Copy, Reason = why };
                    }
                    int version = m.PresetLayer ? -1 : slots.FindIndex(s => s.Listed != null && !s.Listed.PresetLayer && ReplacePlanner.SameSource(s.Listed.SourcePath, m.SourcePath));
                    if (version >= 0) { slots[version] = slot; continue; }
                    int at = state.Mods.IndexOf(m);
                    Func<int, int> slotOf = k => slots.FindIndex(s => s.Id == state.Mods[k].Id);
                    int above = Enumerable.Range(0, at).Reverse().Select(slotOf).Where(k => k >= 0).DefaultIfEmpty(-1).First();
                    int below = Enumerable.Range(at + 1, state.Mods.Count - at - 1).Select(slotOf).Where(k => k >= 0).DefaultIfEmpty(0).First();
                    slots.Insert(above >= 0 ? above + 1 : below, slot);
                }
            }
            if (outfits.Count + entries.Count + slots.Count == 0) throw new IOException("A preset needs at least one mod. Delete the preset instead.");

            // ---- The record: 1.0.8's list as soon as one mod is listed; a full copy that only lost mods stays one.
            List<NewCopy> replacementCopies = slots.Where(s => s.Copy != null).Select(s => copies[s]).ToList();
            var next = new OutfitSetRecord { Id = Guid.NewGuid().ToString("N"), Name = name, Kind = OutfitSetKind.Preset.ToString(), CreatedUtc = created, Entries = entries.Select(e => e.Item).ToList() };
            bool list = old != null || outfits.Count > 0 || slots.Any(s => s.Listed != null);
            string method = record.Replacements != null && !String.IsNullOrEmpty(record.Replacements.Method) ? record.Replacements.Method : state == null ? "" : engine.CurrentMethod(state);
            if (slots.Count > 0) next.Replacements = new OutfitSetReplacements { Method = method, Mods = replacementCopies.Select(c => c.Replacement).ToList() };
            next.Format = list ? FormatV3 : slots.Count > 0 ? FormatV2 : FormatV1;
            if (list)
            {
                for (int i = 0; i < slots.Count; i++) if (slots[i].Listed != null) slots[i].Listed.Order = i;
                next.Pointers = new PresetPointers { Outfits = outfits, Replacements = slots.Where(s => s.Listed != null).Select(s => s.Listed).ToList(), CopiedOutfitReasons = entries.Select(e => e.Reason).ToList(), CopiedReplacementReasons = replacementCopies.Select(c => c.Reason).ToList() };
            }
            next.Scope = PresetScopes.Code(PresetScopes.Of(outfits.Count + entries.Count > 0, slots.Count > 0));

            string stage = NewStage(root), container = Container(root, OutfitSetKind.Preset), final = Safety.Under(container, next.Id); bool published = false, good = false;
            try
            {
                string payload = System.IO.Path.Combine(stage, "payload"); System.IO.Directory.CreateDirectory(payload);
                for (int i = 0; i < entries.Count; i++)
                {
                    NewCopy e = entries[i]; e.Item.Storage = i.ToString("D6", CultureInfo.InvariantCulture); string to = Safety.Under(payload, e.Item.Storage);
                    if (e.Link) LinkTree(e.From, to, e.Item); else Copy(e.From, to, e.Item);
                }
                if (replacementCopies.Count > 0) System.IO.Directory.CreateDirectory(System.IO.Path.Combine(stage, ReplacementsFolder));
                for (int i = 0; i < replacementCopies.Count; i++)
                {
                    NewCopy c = replacementCopies[i]; c.Replacement.Storage = i.ToString("D6", CultureInfo.InvariantCulture); string to = ReplacementPayload(stage, c.Replacement);
                    if (c.Link) LinkTree(c.From, to, ReplacementItem(c.Replacement)); else CopyReplacement(c.Mod, (m, f) => engine.ReadPayload(state, m, f), to, ReplacementItem(c.Replacement));
                }
                Json.Write(System.IO.Path.Combine(stage, RecordName), next);
                OperationContext.ThrowIfCancellationRequested();
                using (OperationContext.NonCancellable())
                {
                    Safety.NoReparseChain(final); System.IO.Directory.CreateDirectory(container);
                    Installer.MoveDirectory(stage, final); published = true;
                    string text; OutfitSetRecord read = Read(root, final, OutfitSetKind.Preset, false, out text);
                    good = true; return Info(final, read, text);
                }
            }
            finally { if (!published) Cleanup(stage, Staging(root)); else if (!good) Cleanup(final, container); }
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] private static extern bool CreateHardLink(string link, string existing, IntPtr security);
        // A saved copy goes into the edited preset as hard links (both folders are in reframework\); copied where that can't be done.
        private static void LinkTree(string from, string to, OutfitSetItem item)
        {
            Safety.NoReparseChain(from); Safety.NoReparseChain(to);
            if (item.Directory) { System.IO.Directory.CreateDirectory(to); foreach (string d in item.Directories.OrderBy(d => d.Length)) System.IO.Directory.CreateDirectory(Safety.Under(to, d)); }
            foreach (OutfitSetFile f in item.Files)
            {
                OperationContext.ThrowIfCancellationRequested();
                string a = item.Directory ? Safety.Under(from, f.Path) : from, b = item.Directory ? Safety.Under(to, f.Path) : to;
                Safety.NoReparseChain(a);
                if (!CreateHardLink(b, a, IntPtr.Zero)) File.Copy(a, b, false);
            }
        }
    }
}
