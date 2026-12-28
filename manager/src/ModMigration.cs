using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace SlotsInstaller
{
    public sealed class MigrationRow
    {
        public string Name, Section, Type, Source, Component, Stamp, Problem;
        // 18 Dec 2026: a mod the user left out of the migration. It is uninstalled in the other manager with the rest and
        // not installed here. It stays in Rows: until that uninstall its files are in the game, so it still decides winners.
        public bool Skipped;
        public List<string> Files = new List<string>();
        public Dictionary<string,string> PayloadHashes = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);

        // Keep hashes under the original installed names, before suffix upgrades or byte repairs.
        internal void CheckSourceBytes(CompositionPlan payload, Dictionary<string,PlannedFile> chosen, Dictionary<string,string> staged,
            SourceReader reader, string staging, bool preview)
        {
            var byEntry = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
            foreach (var p in chosen) byEntry[p.Value.Asset.EntryPath] = staged[p.Key];
            var hashes = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
            var skipped = new List<PlannedFile>();
            foreach (var file in payload.Files.Values)
            {
                string hash;
                if (byEntry.TryGetValue(file.Asset.EntryPath,out hash)) hashes[FluffyInstalls.Key(file.Asset.DestinationPath)] = hash;
                else skipped.Add(file);
            }
            // Both an obsolete and a current file may be installed externally, but only the current one is staged.
            if (skipped.Count > 0)
            {
                string scratch = Safety.NewFolder(staging,".migration-");
                try
                {
                    foreach (var file in reader.CopyFiles(skipped,Path.Combine(scratch,"files"),scratch))
                        hashes[FluffyInstalls.Key(file.Key)] = file.Value;
                }
                finally { Directory.Delete(scratch,true); }
            }
            if (preview) { PayloadHashes = hashes; return; }
            string expected;
            if (PayloadHashes == null || hashes.Count != PayloadHashes.Count ||
                hashes.Any(f => !PayloadHashes.TryGetValue(f.Key,out expected) || f.Value != expected))
                throw new IOException("A download changed since the review: " + Source);
        }
    }

    public sealed class ModMigration
    {
        public string Id, Root, Game, ManifestHash;
        public bool CompatibilityChecked;
        public List<MigrationRow> Rows = new List<MigrationRow>();
        public Dictionary<string,string> Originals = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        private ILookup<string,MigrationRow> owners;
        // Every row listing a file, in install order (the last one's copy is in the game), by RecordedName.
        private ILookup<string,MigrationRow> Owners
        {
            get
            {
                return owners ?? (owners = Rows.SelectMany(r => r.Files.Select(f => new { File=RecordedName(f), Row=r }))
                    .ToLookup(p => p.File,p => p.Row,StringComparer.OrdinalIgnoreCase));
            }
        }
        private MigrationRow Winner(string path) { return Owners[RecordedName(path)].LastOrDefault(); }
        // The rows that move here, in install order; LoadLayers returns one layer for each.
        internal List<MigrationRow> Active { get { return Rows.Where(r => !r.Skipped).ToList(); } }

        internal const string UninstallThere = "Open your other mod manager, choose Uninstall all mods for Street Fighter 6, then close it. This window continues on its own.";

        internal static string Pending(ReplaceEngine e) { return Path.Combine(e.DataDir,"pending-migration.json"); }

        // The other manager installs these old suffixes under the current ones and lists the new names
        // (its install code renames them before writing installed.ini). Matching compares both sides by this name.
        private static readonly string[][] SuffixRenames = { new[] { ".mesh.220721329", ".mesh.230110883" }, new[] { ".tex.143230113", ".tex.241101895" }, new[] { ".tex.36", ".tex.241101895" } };
        internal static string RecordedName(string path)
        {
            string key = FluffyInstalls.Key(path);
            foreach (string[] rename in SuffixRenames)
                if (key.EndsWith(rename[0],StringComparison.OrdinalIgnoreCase)) return key.Substring(0,key.Length - rename[0].Length) + rename[1];
            return key;
        }
        private static HashSet<string> RecordedNames(IEnumerable<string> paths) { return new HashSet<string>(paths.Select(RecordedName),StringComparer.OrdinalIgnoreCase); }

        internal static bool Supports(string type)
        {
            var m = new FluffyMod { InstallType = type };
            return m.CopiedFiles || String.Equals(type,"invalidate",StringComparison.OrdinalIgnoreCase);
        }

        private static List<FluffyMod> ReadActive(ReplaceEngine e, string savedRoot, out Dictionary<string,string> manifests)
        {
            var external = e.Fluffy();
            if (external.Warnings.Count > 0) throw new IOException(String.Join(" ",external.Warnings));
            manifests = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
            var mods = new List<FluffyMod>();
            foreach (string root in external.Roots.Concat(new[] {savedRoot}).Where(r => r != null).Distinct(StringComparer.OrdinalIgnoreCase))
            {
                byte[] bytes = FluffyInstalls.ReadShared(Path.Combine(root,"installed.ini"),true);
                if (bytes == null) continue;
                // An entry listing no file (the other manager's placeholder entries) has nothing in the game to move or
                // uninstall: it neither blocks migration nor keeps it waiting.
                var parsed = FluffyInstalls.Parse(FluffyInstalls.DecodeIni(bytes),root,true).Where(m => m.Files.Count > 0).ToList();
                if (parsed.Count == 0) continue;
                manifests.Add(root,ReplaceEngine.Sha(bytes));
                mods.AddRange(parsed);
            }
            return mods;
        }

        internal static ModMigration Scan(ReplaceEngine e, List<LibraryEntry> library, string sevenZip)
        {
            Dictionary<string,string> manifests;
            var mods = ReadActive(e,null,out manifests);
            if (manifests.Count != 1) throw new IOException(manifests.Count == 0 ? "Your other mod manager lists no active SF6 mods. If it has some, add its Mods folder under Settings → General → Mod libraries." :
                "Two mod manager folders list active mods, so their combined install order is unknown. Uninstall the mods in one of them first.");
            string root = mods[0].Root;
            var entries = mods.Select(m => new FluffyPresetEntry { Section=m.Section, ModName=m.Name, ModId=m.ModId, Order=m.Index }).ToList();
            var matches = FluffyPresets.Map(entries,library,sevenZip);
            var plan = new ModMigration { Id=Guid.NewGuid().ToString("N"), Root=root, Game=e.GameRoot, ManifestHash=manifests[root] };
            for (int i=0; i<mods.Count; i++)
            {
                var m = mods[i];
                var row = new MigrationRow { Name=m.Name, Section=m.Section, Type=m.InstallType,
                    Files=m.Files.Select(FluffyInstalls.Key).Distinct(StringComparer.OrdinalIgnoreCase).ToList() };
                plan.Rows.Add(row);
                if (String.Equals(row.Type,"pakcopy_reengine_invalidate",StringComparison.OrdinalIgnoreCase) || row.Files.Any(ReplaceEngine.IsModPak))
                    row.Problem = "Installed as a numbered patch PAK, which can't be moved safely. Uninstall it in your other mod manager first, then install it here yourself.";
                else if (!Supports(row.Type)) row.Problem = "Installed with a method this Manager doesn't use (" + row.Type + "). Uninstall it in your other mod manager first, then install it here yourself.";
                else if (matches[i].IsSuite) row.Problem = SuiteProblem;
                else if (matches[i].Package != null) Match(row,matches[i].Package,entries[i].ExplicitIds);
                else if (matches[i].Ambiguous) MatchOneOf(row,matches[i].Choices);
                else row.Problem = "Not found in your mod libraries.";
            }
            return plan;
        }

        // Several downloads matched by name: the one whose options install exactly the recorded files wins.
        private static void MatchOneOf(MigrationRow row, List<PresetMapping> choices)
        {
            var found = new List<MigrationRow>();
            foreach (PresetMapping choice in choices ?? new List<PresetMapping>())
            {
                if (choice.Package == null) continue;
                var candidate = new MigrationRow { Name=row.Name, Section=row.Section, Type=row.Type, Files=row.Files };
                Match(candidate,choice.Package,choice.OptionIds);
                if (candidate.Problem == null) found.Add(candidate);
            }
            if (found.Count == 1) { row.Source = found[0].Source; row.Component = found[0].Component; row.Stamp = found[0].Stamp; row.Problem = null; return; }
            row.Source = null;
            row.Problem = "Several downloads in your mod libraries match it.";
        }

        private const string SuiteProblem = "The SF6 Mod Suite can't be moved: here each feature has a box. Uninstall it in your other mod manager first, then install REFramework and the suite here yourself.";
        internal static void Match(MigrationRow row, ModPackage package, List<string> suggested)
        {
            if (!Supports(row.Type) || row.Files.Any(ReplaceEngine.IsModPak)) return;
            if (package.Suite != null) { row.Source = null; row.Problem = SuiteProblem; return; }
            var recorded = RecordedNames(row.Files);
            var choices = package.Components.Where(c => !c.IsDummy && c.HasFiles(true) &&
                recorded.SetEquals(RecordedNames(c.Assets.Concat(c.RootAssets).Select(a => a.DestinationPath)))).ToList();
            if (choices.Count > 1)
                choices = choices.Where(c => suggested != null ? suggested.Contains(c.Id,StringComparer.OrdinalIgnoreCase) :
                    String.Equals(c.Name,row.Name,StringComparison.OrdinalIgnoreCase) ||
                    String.Equals(c.Id.Split('/').Last(),row.Section,StringComparison.OrdinalIgnoreCase)).ToList();
            row.Source = null;
            row.Problem = choices.Count == 1 ? null : "No option of this download installs exactly the files your other mod manager installed for it.";
            if (choices.Count != 1) return;
            row.Source = package.SourcePath; row.Component = choices[0].Id; row.Stamp = MainForm.SourceStamp(row.Source);
        }

        internal string SharedDetails(MigrationRow row, bool beforeMove = true)
        {
            var lines = row.Files.Where(p => Owners[RecordedName(p)].Count() > 1).Select(p => p + "  →  " + Winner(p).Name + (Winner(p).Skipped ? " (skipped)" : "")).ToList();
            if (beforeMove && row.Files.Any(p => Winner(p) != row))
                lines.Add("A later mod covers this one's copy, so the Manager checks it against your other mod manager's Mods folder instead of the game.");
            return String.Join(Environment.NewLine,lines);
        }

        // The section names the archive or folder in the other manager's Mods folder, maybe followed by the option's folder.
        private bool SectionNames(string section, string source, string component)
        {
            string mods = Path.GetFullPath(Path.Combine(Root,"Mods")).TrimEnd(Path.DirectorySeparatorChar);
            string full = Path.GetFullPath(source).TrimEnd(Path.DirectorySeparatorChar);
            var bases = new List<string> { Path.GetFileName(full) };
            if (Within(full,mods) && full.Length > mods.Length) bases.Add(full.Substring(mods.Length + 1));
            if (File.Exists(full)) bases.AddRange(bases.ToList().Select(b => b.Substring(0,b.Length - Path.GetExtension(b).Length)));
            var names = new List<string>(bases);
            if (!String.IsNullOrEmpty(component))
            {
                string last = component.Split('/').Last();
                names.Add(component); names.Add(last);
                foreach (string b in bases) { names.Add(b + "/" + component); names.Add(b + "/" + last); }
            }
            Func<string,string> norm = s => s.Replace('\\','/').Trim('/');
            return names.Any(n => String.Equals(norm(n),norm(section),StringComparison.OrdinalIgnoreCase));
        }

        // A winning loose file proves nothing about the version of a layer underneath it.
        // Resolve that layer independently in the external library, even after a manual Locate.
        // failed: collect each mod's problem and go on (Start migration), else the first one stops (Restore).
        private void VerifyCoveredSources(string sevenZip, Dictionary<MigrationRow,string> failed = null)
        {
            var covered = Active.Where(r => (failed == null || !failed.ContainsKey(r)) && r.Files.Any(f => Winner(f) != r)).ToList();
            if (covered.Count == 0) return;
            var entries = covered.Select(r => new FluffyPresetEntry { Section=r.Section, ModName=r.Name }).ToList();
            var library = Library.Scan(new[] {Path.Combine(Root,"Mods")},sevenZip);
            var matches = FluffyPresets.Map(entries,library,sevenZip);
            for (int i=0; i<covered.Count; i++)
            {
                var row = covered[i]; var match = matches[i];
                try
                {
                // 17 Dec 2026 (review): several copies of one download in that folder (a "Test 1" beside a "Test 2") matched by
                // name and were refused as missing. Each copy installing exactly the listed files is a candidate.
                var candidates = new List<KeyValuePair<MigrationRow,ModPackage>>();
                var mappings = match.Package != null ? new List<PresetMapping> { match } : match.Ambiguous ? match.Choices ?? new List<PresetMapping>() : new List<PresetMapping>();
                foreach (PresetMapping mapping in mappings)
                {
                    if (mapping.Package == null) continue;
                    var reference = new MigrationRow { Section=row.Section, Name=row.Name, Type=row.Type, Files=row.Files };
                    Match(reference,mapping.Package,mapping == match ? entries[i].ExplicitIds : mapping.OptionIds);
                    if (reference.Source != null && SectionNames(row.Section,reference.Source,reference.Component))
                        candidates.Add(new KeyValuePair<MigrationRow,ModPackage>(reference,mapping.Package));
                }
                if (candidates.Count == 0)
                    throw new IOException("Can't check " + row.Name + ": a later mod covers its files, and its download isn't in your other mod manager's Mods folder to compare with. Put it back there, then try again.");
                // The download picked is one of them, or a copy elsewhere with the same bytes as one of them.
                if (candidates.Any(c => ReplacePlanner.SameSource(row.Source,c.Key.Source) && row.Component == c.Key.Component)) continue;
                string differs = null;
                foreach (var candidate in candidates)
                {
                    differs = CoveredDifference(row,candidate.Key,candidate.Value,sevenZip);
                    if (differs == null) break;
                }
                if (differs != null)
                    throw new IOException(row.Name + ": the download you picked differs from the one in your other mod manager's Mods folder (" + differs + "). Locate that one instead: " +
                        String.Join(" or ",candidates.Select(c => c.Key.Source)));
                }
                catch (Exception ex) { if (failed == null || !Recoverable(ex)) throw; failed[row] = ex.Message; }
            }
        }

        // A problem with one mod's download or files: Start migration marks that mod and checks the rest.
        private static bool Recoverable(Exception ex) { return ex is IOException || ex is InvalidDataException || ex is UnauthorizedAccessException; }

        // The first covered file whose bytes in the reference copy differ from the picked download's, or null when all match.
        private string CoveredDifference(MigrationRow row, MigrationRow reference, ModPackage package, string sevenZip)
        {
            var original = new PresetLayer { Package=package, Id=reference.Component, Name=row.Name };
            var files = original.Payload().Files.Values.Where(f => Winner(f.Asset.DestinationPath) != row);
            var selected = row.PayloadHashes.GroupBy(p => RecordedName(p.Key),StringComparer.OrdinalIgnoreCase)
                .ToDictionary(g => g.Key,g => new HashSet<string>(g.Select(p => p.Value)),StringComparer.OrdinalIgnoreCase);
            string scratch = Safety.NewFolder(Path.GetTempPath(),"slm-");
            try
            {
                using (var reader = new SourceReader(reference.Source,sevenZip))
                    foreach (var file in reader.CopyFiles(files,Path.Combine(scratch,"files"),scratch))
                    {
                        HashSet<string> expected;
                        if (!selected.TryGetValue(RecordedName(file.Key),out expected) || !expected.Contains(file.Value)) return file.Key;
                    }
            }
            finally { Directory.Delete(scratch,true); }
            return null;
        }

        private void RequireSnapshot(ReplaceEngine e)
        {
            Dictionary<string,string> manifests;
            ReadActive(e,Root,out manifests);
            string hash;
            if (manifests.Count != 1 || !manifests.TryGetValue(Root,out hash) || hash != ManifestHash)
                throw new IOException("Your other mod manager's list of mods changed. Close this window and open it again to review the new list.");
        }

        private static bool Within(string path,string root)
        {
            string prefix = Path.GetFullPath(root).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            return (Path.GetFullPath(path).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar).StartsWith(prefix,StringComparison.OrdinalIgnoreCase);
        }

        internal string InstallMethod(ReplaceEngine e, ReplaceState state)
        {
            string method = e.CurrentMethod(state);
            var active = Active;
            if (!active.Any(r => r.Files.Any(f => f.StartsWith("natives/",StringComparison.OrdinalIgnoreCase)))) return method;
            bool automatic = String.IsNullOrEmpty(e.Settings.Method) && state.Mods.Count == 0 && state.Deployed.Count == 0;
            // External uninstall can temporarily remove the DLL while its enabled config remains.
            if ((automatic || method == ReplaceMethods.Loose) && active.Any(r => r.Files.Contains("dinput8.dll",StringComparer.OrdinalIgnoreCase)) &&
                String.Equals(LooseLoader.Read(Game,LooseLoader.EnabledKey),"true",StringComparison.OrdinalIgnoreCase))
                return ReplaceMethods.Loose;
            if (e.LooseLoaderOffFor(true))
                throw new IOException("Enable the loose file loader or choose the PAK method in Game files & replacements before migrating.");
            return method;
        }

        // One layer per Active row. failed: a row whose download can't be used gets its problem there and a null layer (Start
        // migration); without it the first problem stops (Restore).
        private List<PresetLayer> LoadLayers(ReplaceEngine e,string sevenZip,Dictionary<MigrationRow,string> failed = null)
        {
            if (!String.Equals(Game,e.GameRoot,StringComparison.OrdinalIgnoreCase)) throw new IOException("This migration is for the game in " + Game + ". Select that folder in Settings first.");
            var state = e.LoadState();
            var layers = new List<PresetLayer>();
            var packages = new Dictionary<string,ModPackage>(StringComparer.OrdinalIgnoreCase);
            foreach (var r in Active)
            {
                try { layers.Add(LoadLayer(e,sevenZip,state,r,layers.Where(l => l != null).ToList(),packages,layers.Count)); }
                catch (Exception ex) { if (failed == null || !Recoverable(ex)) throw; failed[r] = ex.Message; layers.Add(null); }
            }
            return layers;
        }

        private PresetLayer LoadLayer(ReplaceEngine e, string sevenZip, ReplaceState state, MigrationRow r, List<PresetLayer> layers, Dictionary<string,ModPackage> packages, int order)
        {
            if (Within(r.Source,Game) || Within(Game,r.Source) || Within(r.Source,e.DataDir) || Within(r.Source,Path.Combine(Root,"Backup")) || Within(r.Source,e.StoreRoot(state)))
                throw new IOException("Choose a download outside the game, backups and Manager data: " + r.Source);
            ModPackage p;
            if (!packages.TryGetValue(r.Source,out p))
            {
                if (String.IsNullOrEmpty(r.Stamp) || r.Stamp.StartsWith("unreadable:") || MainForm.SourceStamp(r.Source) != r.Stamp)
                    throw new IOException("A download changed or went missing since the review: " + r.Source);
                packages[r.Source] = p = PackageReader.Load(r.Source,sevenZip);
            }
            var layer = new PresetLayer { Package=p, Name=r.Name, Id=r.Component, Order=order, Stamp=r.Stamp };
            var payload = layer.Payload();
            if (!RecordedNames(r.Files).SetEquals(RecordedNames(payload.Files.Keys)))
                throw new IOException(r.Name + ": the download no longer has the reviewed files.");
            if (layers.Any(l => l.Package == p && l.Id == r.Component) || state.Mods.Any(m => ReplacePlanner.SameSource(m.SourcePath,r.Source)) ||
                (ReplacePlanner.IsLoaderComposition(payload) && (state.Mods.Any(LoaderCostumePak.IsLoaderMod) || layers.Any(l => ReplacePlanner.IsLoaderComposition(l.Payload())))) ||
                (ReplacePlanner.IsReFrameworkComposition(payload) && (ReplacePlanner.ReFrameworkUpdateTarget(state.Mods,payload.Files.Keys) != null || layers.Any(l => ReplacePlanner.IsReFrameworkComposition(l.Payload())))))
                throw new IOException(r.Name + " overlaps a mod or tool this Manager already has installed, or another mod in the list. Uninstall it here first.");
            return layer;
        }

        // 17 Dec 2026 (a user's report: a migrated mod's Options tab ticked none of the options in use, and they could not be
        // changed there): the other manager lists one entry per option, so a download came over as one preset layer per
        // option. A download's options now join into one ordinary record, as the Mod library installs them, at the place of
        // its last option, when that is the same install: the joined selection installs exactly the files the layers did,
        // and every file the other manager listed keeps its winner. Otherwise the download's layers stay apart, as before.
        // Layers and Active are parallel (LoadLayers); each returned layer carries its migration row.
        internal List<PresetLayer> JoinOptions(List<PresetLayer> layers)
        {
            var active = Active;
            var joinedAt = new Dictionary<int,PresetLayer>();
            var members = new HashSet<int>();
            foreach (var group in Enumerable.Range(0,layers.Count).GroupBy(i => layers[i].Package.SourcePath,StringComparer.OrdinalIgnoreCase))
            {
                var at = group.ToList();
                PresetLayer joined = Join(layers,at,active);
                if (joined == null) continue;
                joinedAt[at.Last()] = joined;
                members.UnionWith(at);
            }
            var result = new List<PresetLayer>();
            for (int i=0; i<layers.Count; i++)
            {
                PresetLayer joined;
                if (joinedAt.TryGetValue(i,out joined)) { joined.Order = result.Count; result.Add(joined); }
                else if (!members.Contains(i)) { layers[i].Row = active[i]; layers[i].Order = result.Count; result.Add(layers[i]); }
            }
            return result;
        }

        // A path without its version ending (".241101895"), lower case: the old and current names of one game file match.
        private static string VersionStem(string path)
        {
            string p = path.Replace('\\','/').TrimStart('/').ToLowerInvariant();
            int dot = p.LastIndexOf('.');
            return dot > p.LastIndexOf('/') && dot + 1 < p.Length && p.Substring(dot + 1).All(Char.IsDigit) ? p.Substring(0,dot) : p;
        }

        private PresetLayer Join(List<PresetLayer> layers, List<int> at, List<MigrationRow> rows)
        {
            ModPackage package = layers[at[0]].Package;
            var payloads = at.Select(i => layers[i].Payload()).ToList();
            // Slotsloader and REFramework keep their own update path (ImportLayers).
            if (payloads.Any(p => ReplacePlanner.IsLoaderComposition(p) || ReplacePlanner.IsReFrameworkComposition(p))) return null;
            var layered = new Dictionary<string,PlannedFile>(StringComparer.OrdinalIgnoreCase);
            foreach (CompositionPlan payload in payloads) foreach (var f in payload.Files) layered[f.Key] = f.Value;
            // Options shipping one game file under different version endings (an old .tex.143230113 beside a current
            // .tex.241101895, or two old ones) are one file to the installer, which keeps only one copy (PrepareCore renames
            // and skips after this check): maybe not the copy that won in the other manager. Such options stay apart.
            if (layered.GroupBy(f => VersionStem(f.Key),StringComparer.OrdinalIgnoreCase)
                .Any(g => g.Select(f => f.Value.Component.Id).Distinct(StringComparer.OrdinalIgnoreCase).Count() > 1)) return null;
            var ids = at.Select(i => layers[i].Id).ToList();
            CompositionPlan joined = Composer.Plan(package,ids,true);
            if (!joined.CanInstall) return null;
            // The record keeps the options as saved (SavedOptionChoices). Several picks of one guessed choose-one group (the
            // other manager installed alternatives one over another, e.g. "Edit" then "Edit - No wraps") are saved as the last
            // pick: kept only when its files covered the others' entirely, so the game showed nothing else.
            string note;
            List<string> stored;
            try { stored = Composer.RestoreSelection(package,joined.Layers.Select(c => c.Id),out note); }
            catch (IOException) { return null; }
            CompositionPlan kept = Composer.Plan(package,stored,true);
            stored = kept.Layers.Select(c => c.Id).ToList();
            // Checked in install order and in the order the record keeps and Payload installs.
            foreach (CompositionPlan plan in new[] { joined, kept, Composer.Plan(package,stored,true) })
            {
                if (!plan.CanInstall || plan.Files.Count != layered.Count) return null;
                foreach (var f in plan.Files)
                {
                    PlannedFile was;
                    if (!layered.TryGetValue(f.Key,out was) || !String.Equals(was.Asset.EntryPath,f.Value.Asset.EntryPath,StringComparison.OrdinalIgnoreCase) ||
                        !String.Equals(was.Component.Id,f.Value.Component.Id,StringComparison.OrdinalIgnoreCase)) return null;
                }
            }
            // Reopening the saved options gives the same selection, so the same files.
            try { if (!new HashSet<string>(Composer.RestoreSelection(package,stored,out note),StringComparer.OrdinalIgnoreCase).SetEquals(stored)) return null; }
            catch (IOException) { return null; }
            // The joined record sits where the last option did: no other mod's file may change winner by that.
            int last = at.Last();
            var joinedRows = new HashSet<int>(at);
            Func<IEnumerable<int>,Dictionary<string,int>> winners = order =>
            {
                var won = new Dictionary<string,int>(StringComparer.OrdinalIgnoreCase);
                foreach (int k in order) foreach (string file in rows[k].Files) won[RecordedName(file)] = k;
                return won;
            };
            var before = winners(Enumerable.Range(0,rows.Count));
            var after = winners(Enumerable.Range(0,rows.Count).OrderBy(k => joinedRows.Contains(k) ? last : k).ThenBy(k => k));
            if (before.Any(w => after[w.Key] != w.Value)) return null;
            var row = new MigrationRow { Name=rows[last].Name, Section=rows[at[0]].Section, Type=rows[last].Type, Source=rows[last].Source, Stamp=rows[last].Stamp };
            foreach (int k in at)
            {
                foreach (string file in rows[k].Files) if (!row.Files.Contains(file,StringComparer.OrdinalIgnoreCase)) row.Files.Add(file);
                foreach (var hash in rows[k].PayloadHashes) row.PayloadHashes[hash.Key] = hash.Value;   // a later option's copy wins, as in the game
            }
            string name = PresetInstaller.CleanName(package.Name);
            return new PresetLayer { Package=package, Joined=true, Ids=stored, Row=row, Stamp=layers[last].Stamp,
                Name=at.Count == 1 || name.Length == 0 ? layers[last].Name : name };
        }

        internal void SaveHandoff(ReplaceEngine e,string sevenZip)
        {
            var active = Active;
            if (Rows.Any(r => !r.Skipped && (r.Problem != null || r.Source == null))) throw new IOException("Resolve or skip every mod that needs attention before starting migration.");
            if (active.Count == 0) throw new IOException("Every mod is skipped, so there is nothing to move here.");
            RequireSnapshot(e);
            // 18 Dec 2026 (user report): the first mod these checks refused stopped Start migration as an error line, and the mod
            // wasn't marked in the list. Each refused mod now gets its problem (listed first, to locate or skip) and the rest
            // are still checked, so one pass shows them all.
            var failed = new Dictionary<MigrationRow,string>();
            var layers = LoadLayers(e,sevenZip,failed);
            var state = e.LoadState();
            string method = InstallMethod(e,state);
            Originals.Clear();
            for (int i=0; i<layers.Count; i++)
            {
                var layer = layers[i];
                if (layer == null) continue;
                OperationContext.Report("Checking " + layer.Name, i, layers.Count);
                var scratch = Directory.CreateDirectory(Path.Combine(Path.GetTempPath(),"slm-" + Guid.NewGuid().ToString("N"))).FullName;
                try
                {
                    foreach (string key in active[i].Files)
                    {
                        if (ReplaceEngine.SkippedProgram(key,e.GameRoot) || ReplaceEngine.IsModPak(key))
                            throw new IOException("This migration cannot verify the installed program or numbered PAK: " + key);
                        ReplaceEngine.ValidateDestination(key);
                    }
                    var check = ReplacePlanner.PrepareCore(layer.Payload(),sevenZip,e,scratch,null,null,state,null,active[i],method,true);
                    if (!check.CanInstall) throw new IOException(layer.Name + ": " + String.Join(" ",check.Errors));
                    foreach (var deployed in check.Files.Where(f => !Owners.Contains(RecordedName(f.Path)) && !Originals.ContainsKey(f.Path)))
                    {
                        string path = e.GamePath(deployed.Path);
                        Safety.NoReparseChain(path);
                        Originals.Add(deployed.Path,File.Exists(path) ? ReplaceEngine.Sha(path) : null);
                    }
                    // The other manager may have installed the raw file or repaired it as this Manager does: either matches.
                    var repaired = check.Files.GroupBy(f => RecordedName(f.Path),StringComparer.OrdinalIgnoreCase).ToDictionary(g => g.Key,g => g.First().Sha256,StringComparer.OrdinalIgnoreCase);
                    var installed = active[i].Files.GroupBy(RecordedName,StringComparer.OrdinalIgnoreCase).ToDictionary(g => g.Key,g => g.First(),StringComparer.OrdinalIgnoreCase);
                    foreach (var group in active[i].PayloadHashes.GroupBy(p => RecordedName(p.Key),StringComparer.OrdinalIgnoreCase))
                    {
                        string key, fixedSha;
                        if (!installed.TryGetValue(group.Key,out key) || Winner(key) != active[i]) continue;
                        var accepted = new HashSet<string>(group.Select(p => p.Value));
                        if (repaired.TryGetValue(group.Key,out fixedSha)) accepted.Add(fixedSha);
                        string live = e.GamePath(key);
                        Safety.NoReparseChain(live);
                        if (!File.Exists(live) || !accepted.Contains(ReplaceEngine.Sha(live)))
                            throw new IOException(layer.Name + ": the download doesn't match the file in the game (" + key + "). Locate the one it was installed from.");
                        Originals[key] = OriginalAfterUninstall(e,key);
                    }
                }
                catch (Exception ex) { if (!Recoverable(ex)) throw; failed[active[i]] = ex.Message; }
                finally { Directory.Delete(scratch,true); }
            }
            // A file a skipped mod wins is that mod's copy in the game, so the mod moving here under it is checked against the
            // other manager's Mods folder (VerifyCoveredSources), and the file must be back to its original before installing.
            foreach (string key in active.SelectMany(r => r.Files).Where(k => Winner(k).Skipped && !Originals.ContainsKey(k)).Distinct(StringComparer.OrdinalIgnoreCase).ToList())
                Originals[key] = OriginalAfterUninstall(e,key);
            VerifyCoveredSources(sevenZip,failed);
            if (failed.Count > 0)
            {
                foreach (var f in failed) f.Key.Problem = f.Value;
                throw new IOException(failed.Count == 1 ? "1 mod needs attention after checking it against the game. It is listed first: locate its download or skip it, then start again." :
                    failed.Count + " mods need attention after checking them against the game. They are listed first: locate each download or skip it, then start again.");
            }
            using (e.Lock())
            {
                if (File.Exists(Pending(e))) throw new IOException("A saved migration already exists. Reopen migration to resume it.");
                RequireSnapshot(e);
                CompatibilityChecked = true;
                Directory.CreateDirectory(e.DataDir); DurableFile.WriteJson(Pending(e),this);
            }
        }

        // What the other manager puts back when it uninstalls: its backup of the file, else none (it added the file).
        private string OriginalAfterUninstall(ReplaceEngine e, string key)
        {
            string live = e.GamePath(key);
            Safety.NoReparseChain(live);
            string backup = Safety.Under(Path.Combine(Root,"Backup"),key);
            string sibling = Path.Combine(Path.GetDirectoryName(live),Path.GetFileNameWithoutExtension(live) + "_FMMBACKUP" + Path.GetExtension(live));
            return File.Exists(backup) ? ReplaceEngine.Sha(backup) : File.Exists(sibling) ? ReplaceEngine.Sha(sibling) : null;
        }

        internal static readonly TimeSpan UnfinishedSave = TimeSpan.FromSeconds(10);

        internal string Waiting(ReplaceEngine e)
        {
            if (!String.Equals(Game,e.GameRoot,StringComparison.OrdinalIgnoreCase)) return "This migration is for the game in " + Game + ". Select that folder in Settings to continue.";
            if (GameProcesses.Probe.IsGameRunning()) return "Close Street Fighter 6 to continue.";
            if (!Directory.Exists(Root)) return "Can't find your other mod manager's folder: " + Root + ". Reconnect its drive to continue.";
            // A save in progress. A file left over from a save that never finished (the other manager closed, the file older
            // than a few seconds) is ignored: installed.ini is read as it is, and Restore still checks every game file.
            string saving = Path.Combine(Root,"installed.ini.new");
            if (File.Exists(saving) && (GameProcesses.Probe.IsFluffyRunning() || DateTime.UtcNow - File.GetLastWriteTimeUtc(saving) < UnfinishedSave))
                return "Waiting for your other mod manager to finish saving.";
            Dictionary<string,string> manifests;
            List<FluffyMod> active;
            // The other manager rewrites its list while it uninstalls: a read that fails now is retried at the next check.
            try { active = ReadActive(e,Root,out manifests); }
            catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; return "Waiting to read your other mod manager's list of mods: " + ex.Message; }
            if (active.Count > 0)
            {
                if (!CompatibilityChecked) throw new IOException("This plan predates the compatibility checks. Keep the remaining mods installed. Forget this plan and review the full setup again before uninstalling.");
                return UninstallThere;
            }
            if (GameProcesses.Probe.IsFluffyRunning()) return "Close your other mod manager. This window continues on its own.";
            return null;
        }

        private void RequireSavedPlan(ReplaceEngine e)
        {
            if (!File.Exists(Pending(e)) || ReplaceEngine.ReadJsonShared<ModMigration>(Pending(e)).Id != Id)
                throw new IOException("The saved migration has changed. Reopen migration.");
        }

        internal void Forget(ReplaceEngine e)
        {
            using (e.Lock()) { RequireSavedPlan(e); File.Delete(Pending(e)); }
        }

        // A saved plan that can't be read (damaged, or from another build) is deleted without reading it.
        internal static void Discard(ReplaceEngine e)
        {
            using (e.Lock()) if (File.Exists(Pending(e))) File.Delete(Pending(e));
        }

        internal void Restore(ReplaceEngine e,string sevenZip)
        {
            using (e.Lock())
            {
                if (!String.Equals(Game,e.GameRoot,StringComparison.OrdinalIgnoreCase)) throw new IOException("This migration is for the game in " + Game + ". Select that folder in Settings to continue.");
                if (!File.Exists(Pending(e)) && e.LoadState().LastMigration == Id) return;
                RequireSavedPlan(e);
                if (e.JournalPending) { GameProcesses.RequireIdle("resume migration"); e.Recover(); }
                if (e.LoadState().LastMigration != Id)
                {
                    string wait = Waiting(e);
                    if (wait != null) throw new IOException(wait);
                    foreach (var f in Originals)
                    {
                        string path = e.GamePath(f.Key); Safety.NoReparseChain(path);
                        if ((File.Exists(path) ? ReplaceEngine.Sha(path) : null) != f.Value)
                            throw new IOException("This game file isn't back to its original yet: " + f.Key + ". In your other mod manager, uninstall all mods again, then choose Retry migration.");
                    }
                    List<string> where;
                    if (e.OrphanedRows(out where) > 0) throw new IOException("Game archive entries still need repair. Review them on Installed, then resume migration.");
                    GameProcesses.RequireIdle("migrate mods");
                    var layers = LoadLayers(e,sevenZip);
                    VerifyCoveredSources(sevenZip);
                    e.ImportLayers(JoinOptions(layers),sevenZip,this);
                }
                File.Delete(Pending(e));
            }
        }
    }
}
