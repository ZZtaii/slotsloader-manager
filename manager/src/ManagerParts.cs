using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace SlotsInstaller
{
    // 1.0.19 (13 Nov 2026, the user's in-game costume options: the parts added with "Add to outfit" are to be switched
    // in the game too). "Add to outfit" copies a part's files into the outfit's own folder, so the loader cannot tell a
    // part from the outfit. For a Slots Loader of the SF6 Mod Suite line that this Manager installed, while the switch
    // "Costume options in the game" is on (LoaderFlags.cs), the Manager says which is which in
    //   <game>\reframework\data\SF6_Costumes_Data\manager_parts.json     the list (format "sf6-manager-parts-1")
    //   <game>\reframework\data\SF6_Costumes_Data\manager_parts\<outfit>\<part id>\natives\...   every file of a part
    //   <game>\reframework\data\SF6_Costumes_Data\manager_parts\<outfit>\base\natives\...        the outfit's own files
    //                                                                    that a part which is on replaced
    // as the loader's docs/MANAGER_CONTRACT.md has it ("added parts as in-game options"). The loader then offers every
    // listed part as On / Off in the game's costume options. What holds, and what the loader checks by file size: the
    // outfit's folder is the outfit's own files with the parts that are on laid over them in the listed order.
    //
    // Kept in step where the loader's other settings are (LoaderFlags.Apply: after every committed change of the game
    // files, at start-up, at every refresh, which follows every change of an outfit, and when the switch changes).
    // Not wanted (the switch off, no such loader, SF6_Costumes_Data not there): the list and the folder are removed,
    // and nothing else, so the game folder is as it was. Never fails a change: a problem is logged once and that
    // outfit is not listed.
    //
    // Where the files come from. A file of a part that is on and that no later part replaced is in the outfit's
    // folder: copied from there (so it has the size the loader checks). Everything else is read from the mods the
    // install record names: the files of a part that is off, a file a later part replaced, and the outfit's own file
    // under a part (base). The outfit's own file list is its mod read again with the options of the record; it is
    // trusted only when it and the files of the parts that are on give exactly the files the record lists, each of
    // the outfit's own files that is still in the folder at the mod's size (a rebuilt colour swatch aside). A mod that
    // is gone or no longer matches leaves its outfit out of the list. Nothing is guessed.
    //
    // A second sync touches nothing: each outfit's folder keeps built.json (what was made, from what), and a file
    // that is already the right one is neither copied again nor given a new date (the loader's fingerprint holds the
    // path, size and date of these files; a new date would rebuild the game's outfits at its next start).
    // What ManagerParts keeps beside an outfit's folders (built.json): the entry as written and the files it stands on,
    // each with what it was made from.
    public sealed class ManagerPartsBuilt
    {
        public string Stamp = "", Entry = "";
        public Dictionary<string, ManagerPartsFile> Files = new Dictionary<string, ManagerPartsFile>();
        // The mods the files were read from (the outfit's own and its parts'), each with its stamp then
        // (ManagerParts.SourceStamp). A mod that changed since makes the outfit again; one that is not there keeps it.
        public Dictionary<string, string> Sources;
    }
    public sealed class ManagerPartsFile { public long Size; public string From = ""; }

    internal static class ManagerParts
    {
        internal const string Format = "sf6-manager-parts-1", FileName = "manager_parts.json", FolderName = "manager_parts", BuiltName = "built.json", BaseName = "base";
        private const string Builder = "2";   // raised when the rules below change: every outfit is then made again
        internal static string FilePath(string gameRoot) { return Path.Combine(ManagerInstalls.Folder(gameRoot), FileName); }
        internal static string FolderPath(string gameRoot) { return Path.Combine(ManagerInstalls.Folder(gameRoot), FolderName); }
        // Checks: outfits read from their mods again (not taken from built.json), and files copied, since the start.
        internal static int Builds, Copies;
        // 7-Zip for a part kept in a RAR or 7Z archive: the one of the settings, asked for only when a mod is read.
        internal static Func<string> SevenZip = delegate
        {
            try { return File.Exists(Path.Combine(AppConfig.DataDir, "settings.json")) ? AppConfig.Load().SevenZipPath ?? "" : ""; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return ""; }
        };
        private static readonly HashSet<string> said = new HashSet<string>(StringComparer.OrdinalIgnoreCase);


        // "Hair B from Hair Bundle"; a part that is its whole mod is named once; "· Hair only" for a part of the options.
        // The Installed page's list of added parts shows the same words (MainFormAddParts.cs).
        internal static string Title(PartGraft g)
        {
            string mod = String.IsNullOrEmpty(g.Mod) ? Path.GetFileNameWithoutExtension(g.SourcePath ?? "") : g.Mod;
            bool whole = g.Options == null || g.Options.Count == 0 || (g.Options.Count == 1 && String.Equals(g.Options[0], mod, StringComparison.OrdinalIgnoreCase));
            return (whole ? mod : Installer.GraftText(g)) + (g.Parts != null && g.Parts.Count > 0 ? " · " + OutfitParts.Labels(g.Parts) + " only" : "");
        }

        // A part's name in the list: 8 hex digits made from what the part is (its mod's file name, its options, the
        // parts taken of them), never from its place, its name or its outfit, so the choice a player made in the game
        // follows it through a reorder, a rename of the outfit and a moved library. `whole`: with the mod's full path
        // (two mods of one file name on one outfit).
        internal static string Id(PartGraft g, bool whole)
        {
            string source = (g.SourcePath ?? "").TrimEnd('\\', '/');
            string key = (whole ? source : Path.GetFileName(source)).ToLowerInvariant()
                + "\n" + String.Join("\n", (g.SelectedIds ?? new List<string>()).Select(s => (s ?? "").ToLowerInvariant()).OrderBy(s => s, StringComparer.Ordinal))
                + "\n#" + String.Join(",", (g.Parts ?? new List<string>()).Select(s => (s ?? "").ToLowerInvariant()).OrderBy(s => s, StringComparer.Ordinal));
            return ReplaceEngine.Sha(Encoding.UTF8.GetBytes(key)).Substring(0, 8);
        }
        internal static string[] Ids(IList<PartGraft> parts)
        {
            var ids = new string[parts.Count];
            var taken = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            for (int i = 0; i < parts.Count; i++)
            {
                string id = Id(parts[i], false);
                if (taken.Contains(id)) id = Id(parts[i], true);
                for (int n = 2; taken.Contains(id); n++) id = Id(parts[i], true) + "-" + n;
                taken.Add(id); ids[i] = id;
            }
            return ids;
        }

        // The parts in the order applied, each with whether it is on: the record's Parts as they are, a part that is off
        // where it was when it was turned off (PartGraft.Place: so many parts that are on before it; unknown = last).
        internal static List<KeyValuePair<PartGraft, bool>> Ordered(InstallManifest m)
        {
            var list = (m.Parts ?? new List<PartGraft>()).Where(g => g != null && g.Files != null && g.Files.Count > 0).Select(g => new KeyValuePair<PartGraft, bool>(g, true)).ToList();
            foreach (PartGraft off in (m.OffParts ?? new List<PartGraft>()).Where(g => g != null))
            {
                if (list.Any(p => Installer.SamePart(p.Key, off))) continue;   // on again: the record of "off" is stale
                int at = list.Count;
                if (off.Place >= 0)
                {
                    int before = 0;
                    for (at = 0; at < list.Count && (before < off.Place || !list[at].Value); at++) if (list[at].Value) before++;
                }
                list.Insert(at, new KeyValuePair<PartGraft, bool>(off, false));
            }
            return list;
        }

        // 28 Dec 2026: a part the loader can offer in the game has a file of a model or its colours. One with effects alone is worn with the
        // outfit and is not listed: the loader would find no costume file in its folder and offer none of the outfit's parts.
        internal static bool Offered(PartGraft g) { return g.Files == null || g.Files.Count == 0 || g.Files.Any(f => !Installer.ForEffects(Norm(f))); }

        // 3 Dec 2026 (InGameChoices.cs): options of the outfit's own mod recorded to be switched in the game.
        internal static bool HasMenu(InstallManifest m) { return m != null && m.MenuIds != null && m.MenuIds.Count > 0; }

        // The list and the folders follow the installed outfits; true when something in the game folder changed.
        // `wanted`: a suite-line loader of this Manager is installed and "Costume options in the game" is on.
        internal static bool Apply(string gameRoot, bool wanted) { bool held; return Apply(gameRoot, wanted, out held); }
        // `held`: another task is changing the costume folder, so nothing was done.
        private static bool Apply(string gameRoot, bool wanted, out bool held)
        {
            held = false;
            try
            {
                if (String.IsNullOrEmpty(gameRoot)) return false;
                string data = ManagerInstalls.Folder(gameRoot), costumes = Path.Combine(gameRoot, "reframework", "costume_mods");
                if (!Directory.Exists(data)) return false;
                if (!wanted || !Directory.Exists(costumes)) return Remove(gameRoot);
                IDisposable hold;
                try { hold = Installer.AcquireMutation(costumes); }
                catch (IOException) { held = true; return false; }   // an outfit is being changed right now: the refresh after it comes here again
                using (hold) return Write(gameRoot, costumes);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.LogLine(FileName + " not written (" + ex.GetType().Name + ": " + ex.Message + ")."); return false; }
        }

        // Apply on a background thread (a box ticked in Settings: the window stays responsive while mods are read). One
        // run at a time; a call made while one runs is done after it, with the newest values only. While another task
        // holds the costume folder it is tried again for a while (that task's refresh comes here too).
        private static readonly object laterGate = new object();
        private static bool laterRunning, laterAgain, laterWanted;
        private static string laterRoot;
        internal static void ApplyLater(string gameRoot, bool wanted)
        {
            lock (laterGate)
            {
                laterRoot = gameRoot; laterWanted = wanted;
                if (laterRunning) { laterAgain = true; return; }
                laterRunning = true;
            }
            System.Threading.ThreadPool.QueueUserWorkItem(delegate
            {
                while (true)
                {
                    string root; bool want;
                    lock (laterGate) { root = laterRoot; want = laterWanted; laterAgain = false; }
                    try
                    {
                        bool held;
                        for (int tries = 0; tries < 40; tries++) { Apply(root, want, out held); if (!held) break; System.Threading.Thread.Sleep(250); }
                    }
                    catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
                    lock (laterGate) { if (!laterAgain) { laterRunning = false; return; } }
                }
            });
        }

        private static bool Remove(string gameRoot)
        {
            string data = ManagerInstalls.Folder(gameRoot), file = FilePath(gameRoot), folder = FolderPath(gameRoot);
            bool changed = false;
            if (File.Exists(file)) { Safety.NoReparseChain(file); File.Delete(file); changed = true; }
            if (Directory.Exists(folder)) { Safety.DeleteGenerated(folder, data); changed = true; }
            return changed;
        }

        private sealed class Listed { internal string Source, Key, Entry; }

        private static bool Write(string gameRoot, string costumes)
        {
            string root = Path.GetFullPath(costumes).TrimEnd('\\') + "\\", folder = FolderPath(gameRoot), file = FilePath(gameRoot);
            // The Manager's own outfits that are enabled (a folder two levels below costume_mods) and have a part
            var outfits = new List<KeyValuePair<Installer.ManagedManifestSnapshot, string>>();
            foreach (Installer.ManagedManifestSnapshot s in Installer.ManagedManifests(costumes))
            {
                string dir = Path.GetDirectoryName(Path.GetFullPath(s.File));
                if (!dir.StartsWith(root, StringComparison.OrdinalIgnoreCase)) continue;   // a disabled outfit is no folder of costume_mods
                string rel = dir.Substring(root.Length).Replace('\\', '/');
                if (rel.Split('/').Length != 2 || (!Ordered(s.Manifest).Any(p => Offered(p.Key)) && !HasMenu(s.Manifest))) continue;
                outfits.Add(new KeyValuePair<Installer.ManagedManifestSnapshot, string>(s, rel));
            }
            // Short folder names keep deep texture paths under Windows' limit; two outfits with the same first 12 digits
            // of their id (never seen) get the whole id.
            Func<string, string> shortId = id => id.Length > 12 ? id.Substring(0, 12) : id;   // an Id is 32 digits; a shorter one (edited by hand) is used whole
            outfits.RemoveAll(o => String.IsNullOrEmpty(o.Key.Manifest.Id));
            var shortIds = outfits.GroupBy(o => shortId(o.Key.Manifest.Id), StringComparer.OrdinalIgnoreCase).ToDictionary(g => g.Key, g => g.Count(), StringComparer.OrdinalIgnoreCase);
            bool changed = false;
            var listed = new List<Listed>();
            // Folders of outfits whose build failed this time: kept as they are (not listed unless the last build still
            // stands), so the files that are right keep their dates for the next try (the loader's fingerprint holds them).
            var failed = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            string sevenZip = null;
            Func<string> zip = delegate { return sevenZip ?? (sevenZip = SevenZip() ?? ""); };
            // 7 Dec 2026: the game reference for the outdated-material repair, read once when a build needs it (MaterialUpdate.cs).
            GameReference reference = null; bool referenceRead = false;
            Func<GameReference> game = delegate
            {
                if (referenceRead) return reference;
                referenceRead = true;
                try
                {
                    if (Installer.MaterialReference != null) reference = Installer.MaterialReference(costumes);   // tests
                    else { GamePaks paks = GamePaks.Load(gameRoot); reference = GameReference.Load(gameRoot, paks.Base, paks.Dlc); }
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); reference = null; }
                return reference;
            };
            foreach (var o in outfits.OrderBy(x => x.Value, StringComparer.OrdinalIgnoreCase))
            {
                InstallManifest m = o.Key.Manifest;
                string key = shortIds[shortId(m.Id)] == 1 ? shortId(m.Id) : m.Id, home = Path.Combine(folder, key);
                ManagerPartsBuilt before = null; string stamp = null; bool touched = false;
                Func<bool> intact = delegate { return before != null && before.Stamp == stamp && !String.IsNullOrEmpty(before.Entry) && before.Files != null && before.Files.Count > 0 && before.Files.All(f => f.Value != null && SizeOf(Safety.Under(home, f.Key)) == f.Value.Size); };
                try
                {
                    stamp = ReplaceEngine.Sha(Encoding.UTF8.GetBytes(Builder + "|" + o.Value + "|" + key + "|" + ReplaceEngine.Sha(o.Key.Before)));
                    before = ReadBuilt(home);
                    // The mods the files came from must be as they were too (a mod that is not there now keeps the build)
                    if (intact() && SourcesAsBuilt(before))
                    { listed.Add(new Listed { Source = o.Value, Key = key, Entry = before.Entry }); continue; }
                    ManagerPartsBuilt made = Build(o.Key, o.Value, home, key, stamp, before, zip, game, ref touched);
                    listed.Add(new Listed { Source = o.Value, Key = key, Entry = made.Entry });
                }
                catch (Exception ex)
                {
                    if (ex is OutOfMemoryException) throw;
                    // Said once per run and reason. Nothing of the folder is deleted here.
                    bool first; lock (said) first = said.Add(m.Id + "|" + ex.Message);
                    if (first) Program.LogLine("Added parts of " + o.Value + " are not offered in the game (" + FileName + "): " + ex.Message.TrimEnd('.') + ".");
                    if (Directory.Exists(home)) failed.Add(key);
                    try
                    {
                        // Only a mod changed and nothing in the folder was touched: the last build still stands (tried again next time)
                        if (!touched && intact()) { Json.Write(Path.Combine(home, BuiltName), before); listed.Add(new Listed { Source = o.Value, Key = key, Entry = before.Entry }); }
                    }
                    catch (Exception keep) { if (keep is OutOfMemoryException) throw; Program.Log(keep); }
                }
                finally { changed |= touched; }
            }
            // Folders of outfits that are gone, off, disabled or without parts now
            if (Directory.Exists(folder))
            {
                var keep = new HashSet<string>(listed.Select(l => l.Key).Concat(failed), StringComparer.OrdinalIgnoreCase);
                foreach (string entry in Directory.EnumerateFileSystemEntries(folder).ToList())
                {
                    if (keep.Contains(Path.GetFileName(entry))) continue;
                    Safety.NoReparse(entry);
                    if (Directory.Exists(entry)) Safety.DeleteGenerated(entry, folder); else File.Delete(entry);
                    changed = true;
                }
            }
            if (listed.Count == 0 && failed.Count == 0) return Remove(gameRoot) || changed;
            if (listed.Count == 0) { if (File.Exists(file)) { Safety.NoReparseChain(file); File.Delete(file); changed = true; } return changed; }
            string text = "{\n  \"format\": " + Quote(Format) + ",\n  \"outfits\": [\n" + String.Join(",\n", listed.Select(l => l.Entry)) + "\n  ]\n}\n";
            if (File.Exists(file) && File.ReadAllText(file, Encoding.UTF8) == text) return changed;
            Safety.NoReparseChain(file);
            DurableFile.Write(file, new UTF8Encoding(false).GetBytes(text));
            return true;
        }

        private static long SizeOf(string file) { var info = new FileInfo(file); return info.Exists ? info.Length : -1; }
        // A mod's stamp: an archive's size and date; a folder's file count and newest file date; null when it is not there.
        internal static string SourceStamp(string path)
        {
            try
            {
                if (String.IsNullOrEmpty(path)) return null;
                if (File.Exists(path)) return SourceReader.Stamp(path);
                if (!Directory.Exists(path)) return null;
                int count = 0; long newest = 0;
                foreach (string f in Directory.EnumerateFiles(path, "*", SearchOption.AllDirectories)) { count++; newest = Math.Max(newest, File.GetLastWriteTimeUtc(f).Ticks); }
                return "folder:" + count + ":" + newest;
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return null; }
        }
        // Each mod a build read is as it was then, or not there now (its files in the folder are then all there is).
        // A build of an earlier Manager build has no list: made again once (files that are right keep their dates).
        private static bool SourcesAsBuilt(ManagerPartsBuilt built)
        {
            if (built.Sources == null) return false;
            foreach (var kv in built.Sources) { string now = SourceStamp(kv.Key); if (now != null && now != kv.Value) return false; }
            return true;
        }
        private static ManagerPartsBuilt ReadBuilt(string home)
        {
            try { string file = Path.Combine(home, BuiltName); return File.Exists(file) ? Json.Read<ManagerPartsBuilt>(file) : null; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return null; }
        }
        private static string Norm(string path) { return (path ?? "").Replace('\\', '/').TrimStart('/'); }

        private sealed class Opened { internal SourceReader Reader; internal ModPackage Package; internal bool Folder; internal string Stamp; }
        // One file to have under the outfit's folder: from the outfit's folder (Copy) or from a mod (Planned of Source).
        private sealed class Want { internal string Rel, Target, From, Copy; internal long Size; internal PlannedFile Planned; internal Opened Source; internal string Group; internal bool Material; }   // 7 Dec 2026: Material = an own-mod material file the repair goes over

        private static ManagerPartsBuilt Build(Installer.ManagedManifestSnapshot snapshot, string rel, string home, string key, string stamp, ManagerPartsBuilt before, Func<string> sevenZip, Func<GameReference> game, ref bool changed)
        {
            Builds++;
            InstallManifest m = snapshot.Manifest;
            string outfit = Path.GetDirectoryName(Path.GetFullPath(snapshot.File));
            List<KeyValuePair<PartGraft, bool>> parts = Ordered(m);
            // The mods' stamps before they are read: a change while they are read makes the outfit again next time
            var sources = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (string path in new[] { m.SourcePath }.Concat(parts.Select(p => p.Key.SourcePath)))
            { string s = SourceStamp(path); if (s != null && !sources.ContainsKey(path)) sources[path] = s; }
            var recorded = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var kv in m.Sha256) recorded[Norm(kv.Key)] = kv.Value ?? "";
            string[] ids = null;
            var owner = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
            var menuParts = new HashSet<PartGraft>();   // 3 Dec 2026: options of the outfit's own mod (InGameChoices.cs)
            var menuIds = new HashSet<string>(HasMenu(m) ? m.MenuIds : new List<string>(), StringComparer.OrdinalIgnoreCase);

            var open = new Dictionary<string, Opened>(StringComparer.OrdinalIgnoreCase);
            try
            {
                Func<string, string, Opened> source = delegate(string path, string whose)
                {
                    Opened o;
                    if (String.IsNullOrEmpty(path) || (!File.Exists(path) && !Directory.Exists(path))) throw new IOException(whose + " is no longer where it was (" + Path.GetFileName(path ?? "") + ")");
                    if (open.TryGetValue(path, out o)) return o;
                    o = new Opened { Folder = Directory.Exists(path) };
                    o.Reader = new SourceReader(path, o.Folder || Path.GetExtension(path).Equals(".zip", StringComparison.OrdinalIgnoreCase) ? "" : sevenZip());
                    open[path] = o;
                    o.Package = PackageReader.Load(path, o.Reader, false);
                    o.Stamp = o.Folder ? "" : SourceReader.Stamp(path);
                    return o;
                };
                Func<Opened, PlannedFile, string> from = delegate(Opened o, PlannedFile f)
                {
                    return "mod|" + o.Reader.Source.ToLowerInvariant() + "|" + f.Asset.EntryPath + "|" + f.Asset.Size + "|" + (o.Folder ? o.Reader.Entries[f.Asset.EntryPath].WriteTicks.ToString() : o.Stamp);
                };
                var wants = new Dictionary<string, Want>(StringComparer.OrdinalIgnoreCase);
                // 7 Dec 2026: a material file of the outfit's own mod (its options switched in the game, its files under a
                // part) gets the outdated-material repair, as at install; its origin names the game it was repaired for.
                string ownSource = String.IsNullOrEmpty(m.SourcePath) ? null : Path.GetFullPath(m.SourcePath);
                string materialStamp = null;
                Func<string> materialFor = delegate
                {
                    if (materialStamp != null) return materialStamp;
                    GameReference g = game();
                    return materialStamp = g == null ? "" : "|material|" + ReplaceEngine.Sha(Encoding.UTF8.GetBytes(g.OfficialStamp)).Substring(0, 16);
                };
                Action<string, string, Opened, PlannedFile> fromMod = delegate(string dir, string path, Opened o, PlannedFile f)
                {
                    string r = dir + "/" + path;
                    bool material = ownSource != null && MaterialUpdate.IsMaterial(path) && String.Equals(Path.GetFullPath(o.Reader.Source), ownSource, StringComparison.OrdinalIgnoreCase) && materialFor().Length > 0;
                    wants[r] = new Want { Rel = r, Target = Safety.Under(home, r), From = from(o, f) + (material ? materialFor() : ""), Size = f.Asset.Size, Planned = f, Source = o, Group = dir + "|" + o.Reader.Source, Material = material };
                };

                // 3 Dec 2026: the options switched in the game are parts of the outfit's own mod, laid over its other
                // options in the order of its install (before the parts added from other mods), all of them on.
                if (menuIds.Count > 0)
                {
                    Opened own = source(m.SourcePath, "the outfit's own mod");
                    if (m.SelectedIds == null || m.SelectedIds.Any(id => own.Package.Find(id) == null) || menuIds.Any(id => !m.SelectedIds.Contains(id, StringComparer.OrdinalIgnoreCase)))
                        throw new IOException("the outfit's own mod no longer has the options it was installed with");
                    var menu = new List<KeyValuePair<PartGraft, bool>>();
                    foreach (ModComponent c in Composer.Plan(own.Package, m.SelectedIds, false, FighterSplit.CodeOf(m.Character)).Layers.Where(c => menuIds.Contains(c.Id)))
                    {
                        var g = new PartGraft { SourcePath = m.SourcePath, Mod = own.Package.Name ?? "", SelectedIds = new List<string> { c.Id }, Options = new List<string> { c.Name }, Files = c.Assets.Select(a => a.DestinationPath).Distinct(StringComparer.OrdinalIgnoreCase).ToList() };
                        menuParts.Add(g); menu.Add(new KeyValuePair<PartGraft, bool>(g, true));
                    }
                    if (menu.Count != menuIds.Count) throw new IOException("the outfit's own mod no longer has the options it was installed with");
                    parts = menu.Concat(parts).ToList();
                }
                ids = Ids(parts.Select(p => p.Key).ToList());
                // The last part that is on and wrote a path is the one whose file the folder holds
                for (int k = 0; k < parts.Count; k++) if (parts[k].Value) foreach (string path in parts[k].Key.Files) owner[Norm(path)] = k;

                // The outfit's own files (only asked for when a part is on: only then can a file of it be under a part)
                string baseDir = null;
                if (owner.Count > 0)
                {
                    Opened own = source(m.SourcePath, "the outfit's own mod");
                    List<string> selected = m.SelectedIds == null || m.SelectedIds.Count == 0 ? Composer.DefaultSelection(own.Package, false) : m.SelectedIds;
                    if (selected.Any(id => own.Package.Find(id) == null)) throw new IOException("the outfit's own mod no longer has the options it was installed with");
                    selected = selected.Where(id => !menuIds.Contains(id)).ToList();   // the options switched in the game are parts
                    if (selected.Count == 0) throw new IOException("every option of the outfit is switched in the game, none is its own");
                    CompositionPlan plan = Composer.Plan(own.Package, selected, false, FighterSplit.CodeOf(m.Character));
                    var ownFiles = new Dictionary<string, PlannedFile>(StringComparer.OrdinalIgnoreCase);
                    foreach (var kv in plan.Files) ownFiles[Norm(kv.Key)] = kv.Value;
                    if (ownFiles.Count == 0 || !new HashSet<string>(recorded.Keys, StringComparer.OrdinalIgnoreCase).SetEquals(ownFiles.Keys.Concat(owner.Keys)))
                        throw new IOException("the outfit's own mod no longer gives the files of the install record");
                    foreach (var kv in ownFiles.Where(f => !owner.ContainsKey(f.Key)))
                    {
                        long size = SizeOf(Safety.Under(outfit, kv.Key));
                        bool rebuilt = (m.RebuiltSwatches != null && m.RebuiltSwatches.Keys.Any(s => String.Equals(Norm(s), kv.Key, StringComparison.OrdinalIgnoreCase)))
                            || (m.RebuiltMaterials != null && m.RebuiltMaterials.Keys.Any(s => String.Equals(Norm(s), kv.Key, StringComparison.OrdinalIgnoreCase)));   // 7 Dec 2026
                        if (size < 0 || (size != kv.Value.Asset.Size && !rebuilt)) throw new IOException("the outfit's own mod changed since the install (" + Path.GetFileName(kv.Key) + ")");
                    }
                    foreach (var kv in ownFiles.Where(f => owner.ContainsKey(f.Key) && !Installer.ForEffects(f.Key))) { baseDir = BaseName; fromMod(BaseName, kv.Key, own, kv.Value); }
                }

                for (int k = 0; k < parts.Count; k++)
                {
                    PartGraft g = parts[k].Key; bool on = parts[k].Value;
                    if (!Offered(g)) continue;
                    string label = "the mod of the part " + Title(g);
                    Dictionary<string, PlannedFile> files = null;   // the part's files in its mod, read when one is needed
                    Func<Dictionary<string, PlannedFile>> read = delegate
                    {
                        if (files != null) return files;
                        Opened o = source(g.SourcePath, label);
                        CompositionPlan selection = Installer.SelectionFiles(o.Package, g.SelectedIds);
                        if (selection.Errors.Count == 0 && g.Parts != null && g.Parts.Count > 0) OutfitParts.Keep(selection, g.Parts, o.Reader);
                        if (selection.Errors.Count > 0) throw new IOException(label + " no longer has what was added (" + String.Join(" ", selection.Errors).TrimEnd('.') + ")");
                        selection = Installer.WithoutOtherSlots(selection, g.ForSlots, Installer.SceneOn(outfit), Installer.TexturesIn(selection, o.Reader), g.Files);   // 21 Dec 2026: a part cut for this outfit
                        files = new Dictionary<string, PlannedFile>(StringComparer.OrdinalIgnoreCase);
                        foreach (var kv in selection.Files) files[Norm(kv.Key)] = kv.Value;
                        return files;
                    };
                    if (!on) { foreach (var kv in read().Where(f => !Installer.IsEffect(f.Key))) fromMod(ids[k], kv.Key, open[g.SourcePath], kv.Value); continue; }
                    foreach (string raw in g.Files)
                    {
                        string path = Norm(raw), r = ids[k] + "/" + path;
                        if (Installer.IsEffect(path)) continue;   // the outfit's folder has it; no option switches it
                        if (owner[path] == k)
                        {
                            string inOutfit = Safety.Under(outfit, path), sha;
                            long size = SizeOf(inOutfit);
                            if (size < 0 || !recorded.TryGetValue(path, out sha)) throw new IOException("the outfit's folder no longer has " + Path.GetFileName(path) + " of the part " + Title(g));
                            wants[r] = new Want { Rel = r, Target = Safety.Under(home, r), From = "outfit|" + sha.ToLowerInvariant(), Size = size, Copy = inOutfit };
                        }
                        else
                        {
                            PlannedFile f;
                            if (!read().TryGetValue(path, out f)) throw new IOException(label + " no longer has " + Path.GetFileName(path));
                            fromMod(ids[k], path, open[g.SourcePath], f);
                        }
                    }
                }
                if (wants.Count == 0) throw new IOException("its parts have no files");
                LongPaths.Check(wants.Values.Select(w => w.Target));

                // What is there and not wanted goes; what is wanted and already the right file stays as it is
                Directory.CreateDirectory(home);
                Safety.NoReparseChain(home);
                foreach (string existing in Directory.EnumerateFiles(home, "*", SearchOption.AllDirectories).ToList())
                {
                    string r = existing.Substring(home.TrimEnd('\\').Length + 1).Replace('\\', '/');
                    if (wants.ContainsKey(r)) continue;
                    File.Delete(existing);
                    if (!r.Equals(BuiltName, StringComparison.OrdinalIgnoreCase)) changed = true;
                }
                var make = new List<Want>();
                foreach (Want w in wants.Values)
                {
                    ManagerPartsFile was;
                    if (before != null && before.Files != null && before.Files.TryGetValue(w.Rel, out was) && was != null && was.From == w.From && (w.Material ? SizeOf(w.Target) == was.Size : was.Size == w.Size && SizeOf(w.Target) == w.Size)) { if (w.Material) w.Size = was.Size; continue; }   // a repaired material keeps its own size
                    make.Add(w);
                }
                if (make.Count > 0)
                {
                    string stage = Safety.NewFolder(Path.GetDirectoryName(home), ".t");   // beside the outfits' folders: the shortest paths
                    try
                    {
                        List<string> own = make.Where(x => x.Copy != null).Select(x => x.Copy.Substring(outfit.TrimEnd('\\').Length + 1)).ToList();
                        using (own.Count > 0 ? OutfitLinks.PaksLock.For(outfit) : null)   // 25 Dec 2026: never a copy of an emptied texture
                        {
                        if (own.Count > 0) OutfitLinks.MakeWhole(outfit, null, own);
                        foreach (Want w in make.Where(x => x.Copy != null))
                        {
                            Directory.CreateDirectory(Path.GetDirectoryName(w.Target));
                            string temporary = Path.Combine(stage, "c");
                            File.Copy(w.Copy, temporary, true);   // keeps the date of the outfit's file
                            if (SizeOf(temporary) != w.Size) throw new IOException("the outfit's folder changed while its parts were read");
                            if (File.Exists(w.Target)) File.Delete(w.Target);
                            File.Move(temporary, w.Target);
                            Copies++;
                        }
                        }
                        int n = 0;
                        foreach (var group in make.Where(x => x.Copy == null).GroupBy(x => x.Group, StringComparer.OrdinalIgnoreCase))
                        {
                            string to = Path.Combine(stage, "g" + n), scratch = Path.Combine(stage, "s" + n++);
                            Directory.CreateDirectory(to); Directory.CreateDirectory(scratch);
                            group.First().Source.Reader.CopyFiles(group.Select(x => x.Planned), to, scratch);
                            foreach (Want w in group)
                            {
                                string got = Safety.Under(to, w.Planned.Asset.DestinationPath);
                                if (SizeOf(got) != w.Size) throw new IOException("a mod changed while its part was read");
                                if (w.Material) w.Size = RepairMaterial(got, w.Planned.Asset.DestinationPath, game(), m);
                                Directory.CreateDirectory(Path.GetDirectoryName(w.Target));
                                if (File.Exists(w.Target)) File.Delete(w.Target);
                                File.Move(got, w.Target);
                                Copies++;
                            }
                        }
                    }
                    finally { try { Safety.DeleteGenerated(stage, Path.GetDirectoryName(home)); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); } }
                    changed = true;
                }
                PruneEmpty(home);

                var entry = new StringBuilder();
                entry.Append("    {\n      \"source\": ").Append(Quote(rel)).Append(",\n      \"base\": ").Append(baseDir == null ? "null" : Quote(FolderName + "/" + key + "/" + BaseName)).Append(",\n      \"parts\": [\n");
                int last = parts.FindLastIndex(p => Offered(p.Key));
                for (int k = 0; k <= last; k++)
                    if (Offered(parts[k].Key)) entry.Append("        { \"id\": ").Append(Quote(ids[k])).Append(", \"name\": ").Append(Quote(menuParts.Contains(parts[k].Key) ? parts[k].Key.Options[0] : Title(parts[k].Key))).Append(", \"on\": ").Append(parts[k].Value ? "true" : "false")
                         .Append(", \"dir\": ").Append(Quote(FolderName + "/" + key + "/" + ids[k])).Append(" }").Append(k < last ? ",\n" : "\n");
                entry.Append("      ]\n    }");
                var built = new ManagerPartsBuilt { Stamp = stamp, Entry = entry.ToString(), Sources = sources };
                foreach (Want w in wants.Values) built.Files[w.Rel] = new ManagerPartsFile { Size = w.Size, From = w.From };
                Json.Write(Path.Combine(home, BuiltName), built);
                return built;
            }
            finally { foreach (Opened o in open.Values) if (o.Reader != null) o.Reader.Dispose(); }
        }

        // 7 Dec 2026: the outdated-material repair over a copied own-mod material file (never a reason the build fails); its size.
        private static long RepairMaterial(string file, string path, GameReference reference, InstallManifest m)
        {
            try
            {
                if (reference != null && new FileInfo(file).Length <= 256L * 1024 * 1024)
                {
                    byte[] data = File.ReadAllBytes(file);
                    reference.ModPaths = m.Sha256 == null ? null : m.Sha256.Keys.ToList();
                    List<FixResult> fixes = MaterialUpdate.Repair(ref data, reference, path, reference.ModPaths);
                    if (fixes.Any(x => x.Changed)) { File.WriteAllBytes(file, data); Program.LogLine(path + " (costume option or part): " + fixes.First(x => x.Changed).Message); }
                }
            }
            catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); }
            return SizeOf(file);
        }
        private static void PruneEmpty(string folder)
        {
            foreach (string child in Directory.EnumerateDirectories(folder).ToList())
            {
                Safety.NoReparse(child);
                PruneEmpty(child);
                if (!Directory.EnumerateFileSystemEntries(child).Any()) Directory.Delete(child);
            }
        }
        // As ManagerInstalls writes its texts: only `"`, `\` and control characters escaped, the rest as UTF-8.
        private static string Quote(string s)
        {
            var sb = new StringBuilder("\"");
            foreach (char c in s ?? "")
            {
                if (c == '"' || c == '\\') sb.Append('\\').Append(c);
                else if (c < 0x20) sb.Append("\\u").Append(((int)c).ToString("x4", System.Globalization.CultureInfo.InvariantCulture));
                else sb.Append(c);
            }
            return sb.Append('"').ToString();
        }
    }
}
