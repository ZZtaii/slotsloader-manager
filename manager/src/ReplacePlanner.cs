using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // Prepares a composed selection for Replace-original installs: normalizes paths,
    // applies the compatibility fixes, and reports what the install would change.
    internal static class ReplacePlanner
    {
        private static readonly Regex ModelFolder = new Regex(@"^natives/stm/(?:streaming/)?product/model/esf/esf(\d{3})/(\d{3})/", RegexOptions.IgnoreCase | RegexOptions.Compiled);
        private static readonly Regex VersionSuffix = new Regex(@"^(?<stem>.+\.(?<ext>[a-z0-9]+))\.(?<ver>\d+)$", RegexOptions.IgnoreCase | RegexOptions.Compiled);

        // "1 file" / "2 files"; 2.4.0: "1 PAK entry" / "2 PAK entries", "1 copy" / "2 copies", "1 mesh" / "2 meshes".
        internal static string N(long n, string noun) { return n + " " + (n == 1 ? noun : Plural(noun)); }
        // "a.mesh", "a.mesh and b.mdf2", "a.mesh, b.mdf2 and 4 more" (file names, at most three).
        internal static string FileList(IList<string> paths)
        {
            var names = paths.Take(paths.Count > 3 ? 2 : 3).Select(p => Path.GetFileName(p)).ToList();
            string rest = paths.Count > 3 ? (paths.Count - 2) + " more" : names.Count > 1 ? names[names.Count - 1] : null;
            if (paths.Count <= 3 && names.Count > 1) names.RemoveAt(names.Count - 1);
            return rest == null ? names[0] : String.Join(Lang.ListComma, names) + " and " + rest;
        }
        // 2.4.1: "the same mod" = the same source archive or folder (full path, case-insensitive).
        internal static bool SameSource(string a, string b)
        {
            if (String.IsNullOrEmpty(a) || String.IsNullOrEmpty(b)) return false;
            try { return String.Equals(Path.GetFullPath(a).TrimEnd('\\', '/'), Path.GetFullPath(b).TrimEnd('\\', '/'), StringComparison.OrdinalIgnoreCase); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return String.Equals(a, b, StringComparison.OrdinalIgnoreCase); }
        }
        // "all 3 of its files", or "its only file" for one.
        // "1 replacement or tool mod", "3 replacements and tool mods" (whole phrases; N would say "replacement or tool mods").
        internal static string ReplacementsAndToolMods(int n) { return n == 1 ? "1 replacement or tool mod" : String.Format("{0} replacements and tool mods", n); }
        internal static string AllOfIts(int files) { return files == 1 ? "its only file" : "all " + files + " of its files"; }
        internal static string Plural(string noun)
        {
            if (String.IsNullOrEmpty(noun)) return noun;
            int i = noun.Length - 1;
            if (noun[i] == 'y' && i > 0 && "aeiou".IndexOf(noun[i - 1]) < 0) return noun.Substring(0, i) + "ies";
            if (noun.EndsWith("sh") || noun.EndsWith("ch") || noun.EndsWith("x") || noun.EndsWith("ss")) return noun + "es";
            return noun + "s";
        }

        // Stages the selection into `staging` (inside the store for installs, a scratch folder for checks).
        internal static ReplacePlan Prepare(CompositionPlan composition, string sevenZip, ReplaceEngine engine, string staging)
        {
            return Prepare(composition, sevenZip, engine, staging, null, null);
        }

        // cache: the automatic check keeps extracted and fixed files per package, so a re-check with the
        // same files never extracts again. updateId: the replacement being updated in place (keeps its priority).
        internal static ReplacePlan Prepare(CompositionPlan composition, string sevenZip, ReplaceEngine engine, string staging, PrepareCache cache, string updateId)
        {
            using (InstallMetrics.Measure("prepare extraction and fixes")) return PrepareCore(composition, sevenZip, engine, staging, cache, updateId, null, null);
        }
        internal static ReplacePlan PrepareCore(CompositionPlan composition, string sevenZip, ReplaceEngine engine, string staging, PrepareCache cache, string updateId, ReplaceState presetState, Func<string> reservePatch, MigrationRow migrationRow = null, string methodOverride = null, bool handoffPreview = false, ReplaceState onDisk = null)
        {
            var clock = System.Diagnostics.Stopwatch.StartNew();
            if (composition == null) throw new ArgumentNullException("composition");
            // 25 Dec 2026: the Mod Suite's all-in-one: its features alone; Slotsloader and Native Core are entries of their own (ModSuite.cs).
            var suiteItems = new List<HealthItem>();
            if (composition.Package.Suite != null)
            {
                ReplaceState now = presetState ?? engine.LoadState();
                if (!String.IsNullOrEmpty(updateId) && ModSuite.IsOffWhole(now.Find(updateId))) updateId = null;
                composition = ModSuite.Review(composition, now, engine, suiteItems);
                if (String.IsNullOrEmpty(updateId)) { ReplaceMod had = ModSuite.Record(now); if (had != null) updateId = had.Id; }
            }
            var plan = new ReplacePlan { ModName = composition.Package.Name, SourcePath = composition.Package.SourcePath, SelectedIds = composition.Layers.Select(c => c.Id).ToList(), OnlyParts = (composition.OnlyParts ?? new List<string>()).ToList(), StagingFolder = staging };
            foreach (string e in composition.Errors) plan.Items.Add(new HealthItem("error", e));
            plan.Items.AddRange(suiteItems);
            foreach (string w in composition.Warnings) plan.Items.Add(new HealthItem("info", w));
            if (composition.Package.RootFilesIgnored > 0) plan.Items.Add(new HealthItem("info", "Skipped " + N(composition.Package.RootFilesIgnored, "file") + " outside the mod's option folders."));
            // Accept the fork or an upstream package declaring Manager contract 2 or later.
            PlannedFile plugin = composition.Files.Values.FirstOrDefault(f => String.Equals(PakHash.Normalize(f.Asset.DestinationPath).TrimStart('/'), LoaderCostumePak.PluginPath, StringComparison.OrdinalIgnoreCase));
            if (plugin != null && plugin.Component != null && !LoaderCostumePak.HonoursContract(plugin.Component) && LoaderCostumePak.IsUpstreamBuild(plugin.Component.Name, plugin.Component.Version, plugin.Component.Author))
                plan.Items.Add(new HealthItem("error", "This is upstream's Slots Loader" + (String.IsNullOrEmpty(plugin.Component.Version) ? "" : " " + plugin.Component.Version) + ", not the Manager's Slotsloader Fork. Install the fork instead: Settings → Install Slotsloader " + UpdateCheck.ShortVersion(LoaderRelease.Pin.Version) + "."));
            ReplaceState state = presetState ?? engine.LoadState();
            if (presetState == null)
            {
                string block = OrderedPresetBlock(state, composition, updateId);
                if (block != null) plan.Items.Add(new HealthItem("error", block));
                string takes = composition.Package.Suite == null ? ModSuite.TakesWhole(state, composition.Files.Keys) : null;
                if (takes != null) plan.Items.Add(new HealthItem("warn", takes));
            }
            // This state is read-only throughout Prepare. Build the lookup once
            // per review, never retain it across an install or state mutation.
            var deployed = new Dictionary<string, DeployedFile>(StringComparer.OrdinalIgnoreCase);
            foreach (DeployedFile file in state.Deployed)
                if (file.Path != null && !deployed.ContainsKey(file.Path)) deployed.Add(file.Path, file);
            Func<string, DeployedFile> deployment = delegate(string path)
            {
                DeployedFile file; return deployed.TryGetValue(path, out file) ? file : null;
            };
            plan.Method = methodOverride ?? engine.CurrentMethod(state);
            GamePaks paks; GameReference reference;
            using (InstallMetrics.Measure("prepare game reference"))
            {
                paks = GamePaks.Load(engine.GameRoot);
                reference = GameReference.Load(engine.GameRoot, paks.Base, paks.Dlc); reference.UseLinks(engine.GameRoot, paks);
            }
            // The read-only handoff preview projects the verified external setup after uninstall.
            // Actual deployment always reads ownership again.
            FluffyInstalls fluffy = handoffPreview ? new FluffyInstalls() : engine.Fluffy();
            if (handoffPreview && plan.Method == ReplaceMethods.Pak && paks.Base == null && composition.Files.Keys.Any(p => p.StartsWith("natives/",StringComparison.OrdinalIgnoreCase)))
                plan.Items.Add(new HealthItem("error","The PAK method requires re_chunk_000.pak in the game folder."));
            // 1.0.1: Slotsloader still installs; 1.0.10: plain REFramework too, unless the external manager installed it.
            string externalLock = ReplaceEngine.ExternalLockReason(fluffy, composition.Files.Values.Select(f => f.Asset.DestinationPath));
            if (externalLock != null) plan.Items.Add(new HealthItem("error", externalLock));
            onDisk = onDisk ?? state;
            paks.SetModPaks(onDisk);
            if (reference.CurrentCrcs.Count == 0) plan.Items.Add(new HealthItem("warn", "Couldn't read the game's colour-file signatures (" + reference.CrcSource + "); outdated colour files are not fixed."));

            // 1. Destinations: lower-case natives paths, old texture suffixes upgraded.
            var chosen = new Dictionary<string, PlannedFile>(StringComparer.OrdinalIgnoreCase);
            var renamed = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            HashSet<string> suppliedPaths = null;
            var modPaks = new List<PlannedFile>();   // 2.5.6: PAK mods (ReplacePakMods.cs)
            int skippedLoader = 0;                   // 1.0.21: Slots Loader files the game doesn't need (ReplaceEngine.SkippedLoaderFiles)
            bool core = ReplaceEngine.HasCorePlugin(composition.Files.Keys);   // 26 Nov 2026: and Native Core's (SkippedCoreFiles)
            int skippedCore = 0;
            var refusedLoader = new List<string>();  // 1.0.21 (the user): a Slots Loader file the Manager never installs is skipped, not refused
            foreach (PlannedFile f in composition.Files.Values)
            {
                if (ReplaceEngine.IsModPak(f.Asset.DestinationPath))
                {
                    if (plugin != null) { refusedLoader.Add(PakHash.Normalize(f.Asset.DestinationPath).TrimStart('/')); continue; }   // the loader makes its own PAK at run time
                    modPaks.Add(f); continue;
                }
                string dest = PakHash.Normalize(f.Asset.DestinationPath).TrimStart('/');
                bool native = dest.StartsWith("natives/", StringComparison.OrdinalIgnoreCase);
                if (native) dest = ModFixes.NormalizeNativePath(dest);
                string upgraded = native ? ModFixes.UpgradeTexSuffix(dest, reference.TexVersion) : null;
                if (upgraded == null && native) upgraded = UpgradeVersionSuffix(dest, reference, paks, state);
                if (upgraded != null)
                {
                    if (suppliedPaths == null) suppliedPaths = new HashSet<string>(composition.Files.Keys.Select(ModFixes.NormalizeNativePath), StringComparer.OrdinalIgnoreCase);
                    if (suppliedPaths.Contains(upgraded)) { plan.Items.Add(new HealthItem("info", "Skipped " + Path.GetFileName(dest) + ": the mod also ships the current-version file.")); continue; }
                    renamed[upgraded] = dest; dest = upgraded;
                }
                if (plugin != null && ReplaceEngine.SkippedLoaderFile(dest)) { skippedLoader++; continue; }   // 1.0.21, before the program rule
                if (core && ReplaceEngine.SkippedCoreFile(dest)) { skippedCore++; continue; }
                if (ReplaceEngine.SkippedProgram(dest, engine.GameRoot)) { plan.Items.Add(new HealthItem("info", "Skipped " + dest + ": programs aren't installed into the game folder.")); continue; }
                try { ReplaceEngine.ValidateDestination(dest); }
                catch (IOException ex)
                {
                    // A file a later Slots Loader zip adds where the Manager never writes (a program, a game file): left out, the rest installs.
                    if (plugin != null) { refusedLoader.Add(dest); continue; }
                    plan.Items.Add(new HealthItem("error", ex.Message)); continue;
                }
                if (chosen.ContainsKey(dest)) { plan.Items.Add(new HealthItem("warn", "Two selected files map to " + dest + "; the later option wins.")); }
                chosen[dest] = new PlannedFile { Component = f.Component, Asset = new NativeAsset { EntryPath = f.Asset.EntryPath, DestinationPath = dest, Size = f.Asset.Size } };
            }
            if (skippedLoader + skippedCore > 0)
            {
                var kinds = new List<string>();
                if (skippedLoader > 0) kinds.Add("cover and title screen pictures, Report a bug, clean-up and audit tools");
                if (skippedCore > 0) kinds.Add("Native Core's crash report tool and News text");
                plan.Items.Add(new HealthItem("info", "Skipped " + N(skippedLoader + skippedCore, "file") + " the game doesn't need (" + String.Join("; ", kinds) + ")."));
            }
            if (refusedLoader.Count > 0) plan.Items.Add(new HealthItem("info", String.Format(refusedLoader.Count == 1 ? "Skipped {0}: the Manager doesn't install this file into the game folder; the rest of Slotsloader installs." : "Skipped {0}: the Manager doesn't install these files into the game folder; the rest of Slotsloader installs.", String.Join(", ", refusedLoader.Take(5)) + (refusedLoader.Count > 5 ? " and " + N(refusedLoader.Count - 5, "more file") : ""))));
            // 2.5.6: each .pak becomes the next patch PAK, after every patch number in use (the game reads them in order).
            if (modPaks.Count > 0)
            {
                int number = engine.NextPatchNumber(state);
                // 2.5.7: reinstalling or updating an installed PAK mod (same source, or the record being updated) keeps its numbers.
                List<string> reuse = state.Mods.Where(m => (presetState == null && !m.PresetLayer && SameSource(m.SourcePath, plan.SourcePath)) || (!String.IsNullOrEmpty(updateId) && String.Equals(m.Id, updateId, StringComparison.OrdinalIgnoreCase)))
                    .SelectMany(m => m.Files).Select(x => x.Path).Where(ReplaceEngine.IsPatchPakPath).Distinct(StringComparer.OrdinalIgnoreCase).OrderBy(ReplaceEngine.PatchNumber).ToList();
                int reused = 0;
                foreach (PlannedFile f in modPaks.OrderBy(x => x.Asset.DestinationPath, StringComparer.OrdinalIgnoreCase))
                {
                    bool same = reused < reuse.Count;
                    string dest = reservePatch != null ? reservePatch() : same ? reuse[reused++] : ReplaceEngine.PatchPakName(number++);
                    chosen[dest] = new PlannedFile { Component = f.Component, Asset = new NativeAsset { EntryPath = f.Asset.EntryPath, DestinationPath = dest, Size = f.Asset.Size } };
                    plan.Items.Add(new HealthItem("info", Path.GetFileName(f.Asset.DestinationPath) + (same ? " replaces its installed copy " + dest + " in place." : " is added as " + dest + ", after the patch PAKs already there. A PAK made for an older game version can stop SF6 from starting: uninstalling it puts the game back.")));
                }
            }
            int texRenamed = renamed.Keys.Count(k => k.Contains(".tex."));
            if (texRenamed > 0) plan.Items.Add(new HealthItem("fix", N(texRenamed, "texture") + " renamed from .tex.143230113 to .tex." + reference.TexVersion + " (current game version)."));
            if (renamed.Count > texRenamed) plan.Items.Add(new HealthItem("fix", (renamed.Count - texRenamed == 1 ? "1 mesh" : (renamed.Count - texRenamed) + " meshes") + " from an older game version renamed to the current .mesh suffix."));

            // 2. Copy and fix.
            Dictionary<string, string> hashes = null;
            Dictionary<string, PreparedFile> cached = null;
            bool useCache = cache != null && cache.Usable(composition.Package.SourcePath);
            using (var archive = cache == null && ReplaceEngine.IsLibraryArchive(plan.SourcePath) && staging.StartsWith(engine.StoreRoot(state).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase) ? File.OpenRead(plan.SourcePath) : null)
            using (var reader = new SourceReader(composition.Package.SourcePath, sevenZip, composition.Package.PreviewEntries, composition.Package.PreviewSourceStamp))
            {
                // 1.0.16 (speed): the archive's identity hash (a full read: ~140 ms for a 176 MB mod) runs beside the
                // extraction instead of before it. The archive stays open read-only meanwhile, as before, and a failed
                // hash is still the error reported, even when the extraction failed too. Only on an SSD (DriveKind): on a
                // hard drive two reads of one archive make the head jump, so it is hashed first, as before.
                System.Threading.Tasks.Task<string> archiveHash = null; long archiveSize = 0;
                if (archive != null)
                {
                    string source = plan.SourcePath;
                    Func<string> hash = () => { using (InstallMetrics.Measure("prepare archive hash")) return BundleLayout.ArchiveHash(source, out archiveSize); };
                    archiveHash = DriveKind.IsSolidState(source) ? System.Threading.Tasks.Task.Run(hash) : System.Threading.Tasks.Task.FromResult(hash());
                    plan.ArchiveStamp = SourceReader.Stamp(plan.SourcePath);
                }
                try
                {
                    foreach (PlannedFile f in chosen.Values)
                    {
                        SourceEntry entry;
                        if (!reader.Entries.TryGetValue(f.Asset.EntryPath, out entry) || entry.Size != f.Asset.Size) throw new SourceChangedException();
                    }
                    if (useCache) using (InstallMetrics.Measure("prepare copy (check cache)")) cached = cache.Stage(chosen, reader, reference, ReferenceKey(reference) + "|" + TextureLinks.State(engine.GameRoot));
                    else using (InstallMetrics.Measure("prepare copy"))
                    {
                        Directory.CreateDirectory(staging);
                        string scratch = Path.Combine(staging, ".scratch-" + Guid.NewGuid().ToString("N").Substring(0, 8));
                        Directory.CreateDirectory(scratch);
                        try { hashes = reader.CopyFiles(chosen.Values, staging, scratch); }
                        finally { try { if (Directory.Exists(scratch)) Directory.Delete(scratch, true); } catch { } }
                        if (migrationRow != null) migrationRow.CheckSourceBytes(composition,chosen,hashes,reader,staging,handoffPreview);
                    }
                }
                catch
                {
                    if (archiveHash != null) Finished(archiveHash);
                    throw;
                }
                if (archiveHash != null) { plan.ArchiveSha = Finished(archiveHash); plan.ArchiveSize = archiveSize; }
            }
            if (reference != null) reference.ModPaths = chosen.Keys.ToList();   // 7 Dec 2026: a material's shader the mod ships (MaterialUpdate.cs)
            int fixedFiles = 0;
            IDisposable fixClock = InstallMetrics.Measure("prepare fixes");
            if (cached != null)
                foreach (var pair in chosen.OrderBy(p => p.Key, StringComparer.OrdinalIgnoreCase))
                {
                    PreparedFile prepared = cached[pair.Key];
                    if (prepared.Fixes.Any(x => x.Changed)) fixedFiles++;
                    plan.Files.Add(prepared);
                }
            else foreach (var pair in chosen.OrderBy(p => p.Key, StringComparer.OrdinalIgnoreCase))
            {
                OperationContext.ThrowIfCancellationRequested();
                string staged = Safety.Under(staging, pair.Key);
                var prepared = new PreparedFile { Path = pair.Key, Source = staged, EntryPath = pair.Value.Asset.EntryPath, Component = pair.Value.Component.Name, Size = new FileInfo(staged).Length, Sha256 = hashes[pair.Key] };
                string low = pair.Key.ToLowerInvariant();
                List<FixResult> quick;
                if (prepared.Native && low.Contains(".tex.") && !TextureHalves.MayBeGameCopy(staged, reference, pair.Key) && ModFixes.TextureFileOk(staged, out quick)) prepared.Fixes = quick;   // 1.0.1: header only
                else if ((prepared.Native && (low.Contains(".user.") || low.Contains(".tex.") || (reference != null && (low.EndsWith(".scn.20") || low.EndsWith(".pfb.17") || MaterialUpdate.IsMaterial(pair.Key)))) && prepared.Size <= 256L * 1024 * 1024)   // 7 Dec 2026: materials
                    || (reference != null && ReplaceEngine.IsPatchPakPath(pair.Key) && prepared.Size <= PakModFixes.PakReadLimit))   // 25 Nov 2026: PakModFixes.cs
                {
                    byte[] data = File.ReadAllBytes(staged);
                    prepared.Fixes = ModFixes.UpgradeModFile(ref data, reference, pair.Key);
                    if (prepared.Fixes.Any(x => x.Changed))
                    {
                        File.WriteAllBytes(staged, data);
                        prepared.Sha256 = ReplaceEngine.Sha(data); prepared.Size = data.Length; fixedFiles++;
                    }
                }
                plan.Files.Add(prepared);
            }
            if (fixClock != null) fixClock.Dispose();
            plan.Fixed = fixedFiles + renamed.Count;
            // 19 Dec 2026: a sound whose codec is not the one its event bank declares (SoundBanks.cs); a warning only.
            var soundLines = new List<string>();
            try
            {
                var banks = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                foreach (PreparedFile f in plan.Files.Where(x => x.Native && SoundBanks.IsBank(x.Path))) banks[ModFixes.NormalizeNativePath(f.Path)] = f.Source;
                if (banks.Count > 0) soundLines = SoundBanks.Mismatches(banks, reference == null ? null : (Func<string, byte[]>)reference.ReadGameFile, reference == null || String.IsNullOrEmpty(reference.OfficialStamp) ? null : engine.GameRoot + "|" + reference.OfficialStamp);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); }
            foreach (string line in soundLines) plan.Items.Add(new HealthItem("warn", line));
            foreach (var group in plan.Files.SelectMany(f => f.Fixes.Select(x => new { File = f, Fix = x })).GroupBy(x => x.Fix.Kind))
            {
                var first = group.First();
                string level = group.Any(x => x.Fix.Warning) ? "warn" : "fix";
                string text = group.Key == "crc" ? N(group.Count(), "colour file") + " with an outdated type signature updated (colours now load)."
                    : group.Key == "layout" ? N(group.Count(), "colour file") + " from 2023 converted to the current layout."
                    : group.Key == "mip" ? N(group.Count(), "texture") + " with a wrong mip-table row pitch repaired."
                    : group.Key == "miprows" ? String.Format(group.Count() == 1 ? "{0} texture had mip levels sized from a rounded-up height: its mip table was repaired." : "{0} textures had mip levels sized from a rounded-up height: their mip tables were repaired.", group.Count())   // 19 Dec 2026
                    : group.Key == "badmip" ? String.Format(group.Count() == 1 ? "{0} texture has a broken mip table that could not be repaired ({1}); it may not load." : "{0} textures have a broken mip table that could not be repaired ({1}); they may not load.", group.Count(), Path.GetFileName(first.File.Path) + (group.Count() > 1 ? " …" : ""))
                    : group.Key == "stale" ? String.Format(group.Count() == 1 ? "{0} ({1} file, e.g. {2})." : "{0} ({1} files, e.g. {2}).", first.Fix.Message, group.Count(), Path.GetFileName(first.File.Path))
                    : group.Key == "swatch" ? N(group.Count(), "outdated colour swatch file") + " rebuilt for the current game (the mod's swatch colours kept)."   // 2.5.5
                    : group.Key == "swatch-stale" ? first.Fix.Message + " (" + Path.GetFileName(first.File.Path) + (group.Count() > 1 ? " …" : "") + ")."
                    // 7 Dec 2026 (MaterialUpdate.cs)
                    : group.Key == "gamecopy" ? String.Format(group.Count() == 1 ? "{0} texture was SF6's own picture at a lower resolution: SF6's sharper one is shown." : "{0} textures were SF6's own pictures at a lower resolution: SF6's sharper ones are shown.", group.Count())   // 28 Dec 2026 (TextureHalves.cs)
                    : group.Key == "material" ? N(group.Count(), "outdated material file") + " updated for the current game (" + N(group.Sum(x => x.Fix.Count), "material") + " moved to the current shader layout, the mod's settings kept)."
                    : group.Key == TextureLinks.Kind ? String.Format(group.Sum(x => x.Fix.Count) == 1 ? "{0} link of the mod's materials led nowhere (its texture pack isn't installed): it uses the game's own file now." : "{0} links of the mod's materials led nowhere (its texture pack isn't installed): they use the game's own files now.", group.Sum(x => x.Fix.Count))
                    : group.Key == "material-stale" ? first.Fix.Message + " (" + Path.GetFileName(first.File.Path) + (group.Count() > 1 ? " …" : "") + ")."
                    : first.Fix.Message;
                plan.Items.Add(new HealthItem(level, text));
            }

            // 3. What it replaces, conflicts and likely mistakes.
            var affects = new List<string>(); var newUnknownFolders = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            int newOther = 0;
            var inLoaderCache = new List<string>(); string loaderCache = null;
            var patchOwners = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (PreparedFile f in plan.Files)
            {
                plan.Bytes += f.Size;
                if (!f.Native) { plan.RootFiles++; continue; }
                Match m = ModelFolder.Match(f.Path);
                if (m.Success) { string label = reference.DescribeFolder(m.Groups[1].Value, m.Groups[2].Value); if (!affects.Contains(label)) affects.Add(label); }
                PakIndex modPak = paks.ModPakContaining(f.Path);   // 2.5.7: an installed PAK mod holds it too: it wins in game
                if (modPak != null)
                {
                    ReplaceMod pakOwner = onDisk.Find(paks.ModPakOwner(modPak).Owner);
                    plan.Items.Add(new HealthItem("warn", Path.GetFileName(f.Path) + " is also in the PAK mod '" + (pakOwner == null ? Path.GetFileName(modPak.Path) : pakOwner.Name) + "' (" + Path.GetFileName(modPak.Path) + "), which wins in game while it's installed."));
                }
                PakIndex patch = paks.PatchContaining(f.Path);
                if (patch != null && paks.IsLoaderCache(patch))   // 1.0.18: written by Slotsloader for itself (GamePaks.SlotOwned)
                {
                    string what = Path.GetFileName(f.Path) + (LoaderCostumePak.IsSlotTable(f.Path) ? " is a table Slotsloader rewrites in its outfit PAK (" + Path.GetFileName(patch.Path) + ") to add outfit slots"
                        : " belongs to one of Slotsloader's own outfit slots, in its outfit PAK (" + Path.GetFileName(patch.Path) + ")");
                    plan.Items.Add(plan.Method == ReplaceMethods.Pak
                        ? new HealthItem("error", what + ", so the game reads Slotsloader's copy while it has extra outfits: the PAK method can't replace it.")
                        : new HealthItem("warn", what + ". REFramework's loose file loader loads this mod's copy instead, so Slotsloader's extra outfits may not show while it's installed."));
                }
                else if (patch != null)
                {
                    string owner;   // 9 Dec 2026: whose PAK it is (ReplaceEngine.PatchPakOwner), read once per PAK
                    if (!patchOwners.TryGetValue(patch.Path, out owner)) patchOwners[patch.Path] = owner = engine.PatchPakOwner(patch.Path, state, fluffy);
                    plan.Items.Add(new HealthItem(plan.Method == ReplaceMethods.Pak ? "error" : "warn", f.Path + " is also in the patch PAK " + Path.GetFileName(patch.Path) + " (" + owner + ")" + (plan.Method == ReplaceMethods.Pak ? ", which is never modified: the PAK method can't replace it." : "; the loose file loader may still prefer the loose copy.")));
                }
                else
                {
                    PakIndex loaderPak = paks.LoaderCacheContaining(f.Path);   // 1.0.18: never a refusal (GamePaks.IsLoaderCache)
                    if (loaderPak != null) { loaderCache = Path.GetFileName(loaderPak.Path); inLoaderCache.Add(f.Path); }
                }
                var rows = paks.Rows(f.Path);
                DeployedFile already = deployment(f.Path);
                int heldRows = already == null ? 0 : already.Zeroed.Count;
                if (rows.Count + heldRows > 0)
                {
                    plan.VanillaReplaced++; plan.RowsToInvalidate += rows.Count + heldRows;
                    if (plan.InvalidationPreview.Count < 200) foreach (var r in rows) plan.InvalidationPreview.Add(Path.GetFileName(r.Key.Path) + " #" + r.Value + " " + f.Path);
                }
                else
                {
                    plan.NewFiles++;
                    if (m.Success && m.Groups[2].Value != "000" && !reference.CostumeByFolder.ContainsKey("esf" + m.Groups[1].Value + "/" + m.Groups[2].Value)) newUnknownFolders.Add("esf" + m.Groups[1].Value + "/" + m.Groups[2].Value);
                    else newOther++;
                    Match v = VersionSuffix.Match(f.Path);
                    string current;
                    if (v.Success && reference.Suffixes.TryGetValue(v.Groups["ext"].Value, out current) && current != v.Groups["ver"].Value && IsVanilla(paks, state, v.Groups["stem"].Value + "." + current))
                        plan.Items.Add(new HealthItem("warn", Path.GetFileName(f.Path) + " is ignored: the game loads ." + v.Groups["ext"].Value + "." + current + ", not ." + v.Groups["ext"].Value + "." + v.Groups["ver"].Value + "."));
                }
            }
            plan.Affects = affects;
            // 1.0.22: extra outfits made from a replaced outfit read its files where they don't ship their own.
            foreach (string shared in SharedOutfitFiles.Warnings(engine.GameRoot, plan.Files.Where(f => f.Native).Select(f => f.Path), reference))
                plan.Items.Add(new HealthItem("warn", shared));
            foreach (string folder in newUnknownFolders)
                plan.Items.Add(new HealthItem("warn", folder + " is not a vanilla outfit folder, so a replacement there never loads. Use Extra outfit mode, or check the folder number."));
            if (newOther > 0) plan.Items.Add(new HealthItem("info", N(newOther, "new file") + " the game doesn't ship (custom textures or materials the mod uses)."));
            // 1.0.18: Slotsloader's own costume PAK holds some of these files. It is built again from the extra outfits
            // and the game folder, so it never blocks; what the game reads afterwards depends on the loader.
            if (inLoaderCache.Count > 0)
            {
                string also = String.Format(inLoaderCache.Count == 1 ? "{0} is also in Slotsloader's outfit PAK ({1}), from an extra outfit or its last build." : "{0} are also in Slotsloader's outfit PAK ({1}), from an extra outfit or its last build.", FileList(inLoaderCache), loaderCache);
                plan.Items.Add(plan.Method != ReplaceMethods.Pak
                    ? new HealthItem("info", also + " REFramework's loose file loader loads this mod's copy.")
                    : LoaderCostumePak.KeepsLooseFiles(engine.GameRoot, onDisk)
                    ? new HealthItem("info", also + " " + (inLoaderCache.Count == 1 ? "Slotsloader builds that PAK again the next time SF6 starts and leaves this file to this mod." : "Slotsloader builds that PAK again the next time SF6 starts and leaves these files to this mod."))
                    : new HealthItem("warn", also + " Until Slotsloader is updated to " + LoaderCostumePak.KeepsLooseFilesFrom + " or later, an extra outfit's copy there can win in game."));
            }

            // Streaming twins: a small half (TextureHalves.cs) whose high-resolution copy the mod does not ship. A whole texture shows as it is (28 Dec 2026, seen in the game).
            var provided = new HashSet<string>(plan.Files.Select(f => f.Path), StringComparer.OrdinalIgnoreCase);
            var twins = plan.Files.Where(f => f.Native && f.Path.StartsWith("natives/stm/product/", StringComparison.OrdinalIgnoreCase) && f.Path.Contains(".tex.") && !f.Fixes.Any(x => x.Kind == "gamecopy") && TextureHalves.SmallHalf(f.Source))
                .Select(f => "natives/stm/streaming/" + f.Path.Substring("natives/stm/".Length)).Where(t => !provided.Contains(t) && IsVanilla(paks, state, t)).ToList();
            if (twins.Count > 0) plan.Items.Add(new HealthItem("warn", String.Format(twins.Count == 1 ? "{0} replaced texture has a high-res streaming copy the mod doesn't ship (e.g. {1}); up close, SF6 may show the original texture." : "{0} replaced textures have a high-res streaming copy the mod doesn't ship (e.g. {1}); up close, SF6 may show the original texture.", twins.Count, Path.GetFileName(twins[0]))));

            // Fluffy ownership, one line per Fluffy mod (named, so the footer shows which one).
            foreach (var group in plan.Files.Select(f => new { File = f, Owner = deployment(f.Path) == null ? fluffy.Owner(f.Path) : null }).Where(x => x.Owner != null).GroupBy(x => x.Owner.Name, StringComparer.OrdinalIgnoreCase))
            {
                int count = group.Count();
                plan.Items.Add(new HealthItem("error", count == 1 ? String.Format("1 file belongs to the mod '{0}' (e.g. {1}), installed by an external mod manager. Disable it there, then check again.", group.Key, Path.GetFileName(group.First().File.Path))
                    : String.Format("{0} files belong to the mod '{1}' (e.g. {2}), installed by an external mod manager. Disable it there, then check again.", count, group.Key, Path.GetFileName(group.First().File.Path))));
            }
            // Loose files already in the game folder that neither this app nor Fluffy installed.
            plan.UnknownLoose = plan.Files.Where(f => f.Native && deployment(f.Path) == null && fluffy.Owner(f.Path) == null && File.Exists(engine.GamePath(f.Path))).Select(f => f.Path).ToList();
            if (plan.UnknownLoose.Count > 0)
                plan.Items.Add(new HealthItem("info", plan.UnknownLoose.Count == 1 ? String.Format("1 file is already in the game folder, not installed by the Manager (e.g. {0}): backed up now, put back on uninstall.", Path.GetFileName(plan.UnknownLoose[0]))
                    : String.Format("{0} files are already in the game folder, not installed by the Manager (e.g. {1}): backed up now, put back on uninstall.", plan.UnknownLoose.Count, Path.GetFileName(plan.UnknownLoose[0]))));
            // Other installed replacements: same files, same outfit or both.
            plan.ConflictList = AnalyzeConflicts(plan.Files.Select(f => f.Path), state, updateId, reference, plan.SourcePath, plan.SelectedIds);
            if (composition.Package.Suite != null) plan.ConflictList.RemoveAll(c => c.Shared == 0);   // its plugins stand beside Slotsloader's and Native Core's in the same folders
            plan.Conflicts = plan.ConflictList.Where(x => x.Enabled).Sum(x => x.Shared);
            foreach (ReplaceConflict conflict in plan.ConflictList) plan.Items.Add(new HealthItem(conflict.Level, conflict.Text));
            // 2.4.1: one neutral line for the switch (another variant of this mod replaces the installed one in place).
            // The record being updated (Update, a SlotsLoader from another zip) is named too: the line says what happens.
            List<ReplaceMod> sameSource = state.Mods.Where(m => !m.PresetLayer && SameSource(m.SourcePath, plan.SourcePath) && !(composition.Package.Suite != null && ModSuite.IsOffWhole(m))).ToList();
            ReplaceMod updating = String.IsNullOrEmpty(updateId) ? null : state.Find(updateId);
            if (updating != null && !sameSource.Contains(updating)) sameSource.Insert(0, updating);
            if (sameSource.Count > 0) plan.Items.Add(new HealthItem("info", "Replaces installed: " + String.Join(", ", sameSource.Select(m => m.Name)) + (sameSource.Count > 1 ? " (they become one)" : "")));

            // Root/tool files.
            if (plan.RootFiles > 0)
            {
                int existing = plan.Files.Count(f => !f.Native && File.Exists(engine.GamePath(f.Path)) && deployment(f.Path) == null);
                string rootFolders = String.Join(", ", plan.Files.Where(f => !f.Native).Select(f => f.Path.Split('/')[0]).Distinct(StringComparer.OrdinalIgnoreCase).Take(4));
                plan.Items.Add(new HealthItem("info", (plan.RootFiles == 1 ? String.Format("1 file goes to the game folder ({0}).", rootFolders) : String.Format("{0} files go to the game folder ({1}).", plan.RootFiles, rootFolders))
                    + (existing > 0 ? " " + (existing == 1 ? "1 existing file is backed up and restored on uninstall." : String.Format("{0} existing files are backed up and restored on uninstall.", existing)) : "")));
                if (plan.Files.Any(f => f.Path.Equals("amd_ags_x64.dll", StringComparison.OrdinalIgnoreCase))) plan.Items.Add(new HealthItem("info", "Slotsloader: the game's own amd_ags_x64.dll is backed up and restored on uninstall."));
                if (plan.Files.Any(f => f.Path.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase))) plan.Items.Add(new HealthItem("info", "REFramework: any existing dinput8.dll is backed up and restored on uninstall."));
            }
            plan.Kind = plan.RootFiles == 0 ? "Replacement" : plan.RootFiles == plan.Files.Count ? "Tool" : "Mixed";
            if (plan.Files.Count > 0 && plan.Files.All(x => ReplaceEngine.IsPatchPakPath(x.Path))) plan.Kind = "Pak";   // 2.5.6
            if (plan.Files.Any(f => f.Native))
            {
                string detail; LooseLoaderState loader = LooseLoader.State(engine.GameRoot, out detail);
                if (plan.Method == ReplaceMethods.Loose && loader != LooseLoaderState.Enabled)
                    // 2.4.4: the app never installs loose files the game would ignore; it uses the PAK method instead.
                    plan.Items.Add(new HealthItem("info", (loader == LooseLoaderState.ReFrameworkMissing ? "REFramework not installed" : loader == LooseLoaderState.Unreadable ? "REFramework config unreadable" : "Loose file loader off")
                        + ": the app installs these with the PAK method instead."));
                else plan.Items.Add(new HealthItem("info", plan.Method == ReplaceMethods.Pak ? "Method: PAK method · " + N(plan.RowsToInvalidate, "PAK entry") + " to invalidate (restored exactly on uninstall)." : "Method: REFramework loose file loader · no PAK changes."));
            }
            if (plan.Files.Count == 0) plan.Items.Add(new HealthItem("error", "The selection has no files to install."));
            if (plan.CanInstall) plan.Items.AddRange(FitCheck.Notes(composition, sevenZip, engine.GameRoot, state, sameSource).Select(n => new HealthItem("warn", n)));
            if (plan.CanInstall && plan.Files.Any(f => f.Fixes.Any(x => x.Moved != null)))
            {
                // 28 Dec 2026 (TextureLinks.cs): the installed mod whose picture stands where the game kept this texture; a mod that ships the game's own picture replaced nothing.
                GameReference tables = GameReference.Tables(engine.GameRoot);
                Func<string, string> replacedBy = delegate(string bare)
                {
                    string file = MaterialCheck.GameFile(bare, tables);
                    foreach (string path in new[] { file, file.Replace("natives/stm/", "natives/stm/streaming/") })
                    {
                        PakIndex modPak = paks.ModPakContaining(path); DeployedFile there = modPak != null ? paks.ModPakOwner(modPak) : deployment(path);
                        ReplaceMod owner = there == null ? null : onDisk.Find(there.Owner);
                        if (owner != null && (owner.Id == updateId || sameSource.Any(m => m.Id == owner.Id))) continue;
                        FluffyMod external = owner == null ? fluffy.Owner(path) : null;
                        if (owner == null && external == null || modPak == null && IsGamePicture(engine.GamePath(path), path, reference)) continue;
                        return owner != null ? owner.Name : external.Name;
                    }
                    return null;
                };
                FitCheck.Safely(delegate { plan.Items.AddRange(TextureLinks.ReplacedNotes(plan.Files.SelectMany(f => f.Fixes), chosen.Keys, replacedBy).Select(n => new HealthItem("warn", n))); return null; });
            }
            plan.Milliseconds = clock.ElapsedMilliseconds;
            return plan;
        }

        // The file in the game folder is the game's own, byte for byte (its row may be turned off for it)
        internal static bool IsGamePicture(string file, string path, GameReference reference)
        {
            if (!File.Exists(file) || new FileInfo(file).Length > 64L * 1024 * 1024) return false;
            byte[] own = File.ReadAllBytes(file), game = reference.GameFile == null ? null : reference.GameFile(path);
            return game != null && game.SequenceEqual(own) || reference.TurnedOffGameFiles != null && reference.TurnedOffGameFiles(path).Any(b => b != null && b.SequenceEqual(own));
        }
        // A background step's result, or its own exception (not wrapped).
        private static T Finished<T>(System.Threading.Tasks.Task<T> task)
        {
            try { return task.Result; }
            catch (AggregateException ex) { System.Runtime.ExceptionServices.ExceptionDispatchInfo.Capture(ex.InnerExceptions[0]).Throw(); throw; }
        }

        // Fluffy renames mesh files from old (beta) SF6 versions: only when the current-version
        // path is a vanilla file, so a new custom file is never renamed onto an unrelated path.
        private static string UpgradeVersionSuffix(string dest, GameReference reference, GamePaks paks, ReplaceState state)
        {
            Match v = VersionSuffix.Match(dest);
            string current;
            if (!v.Success || !v.Groups["ext"].Value.Equals("mesh", StringComparison.OrdinalIgnoreCase) || !reference.Suffixes.TryGetValue("mesh", out current) || current == v.Groups["ver"].Value) return null;
            string candidate = v.Groups["stem"].Value + "." + current;
            return IsVanilla(paks, state, candidate) && !IsVanilla(paks, state, dest) ? candidate : null;
        }

        // In the game: in a base/DLC PAK, or invalidated there by one of our replacements.
        private static bool IsVanilla(GamePaks paks, ReplaceState state, string path)
        {
            if (paks.Vanilla(path)) return true;
            DeployedFile d = state.Deployment(path);
            return d != null && d.Zeroed.Count > 0;
        }

        // Health check: prepare into a scratch folder and delete it afterwards.
        internal static ReplacePlan Check(CompositionPlan composition, string sevenZip, ReplaceEngine engine) { return Check(composition, sevenZip, engine, null, null); }
        internal static ReplacePlan Check(CompositionPlan composition, string sevenZip, ReplaceEngine engine, PrepareCache cache, string updateId)
        {
            string scratch = Path.Combine(Path.GetTempPath(), "sf6-health-" + Guid.NewGuid().ToString("N").Substring(0, 10));
            try { return Prepare(composition, sevenZip, engine, scratch, cache, updateId); }
            finally { try { if (Directory.Exists(scratch)) Directory.Delete(scratch, true); } catch { } }
        }

        internal static bool IsReFrameworkComposition(CompositionPlan composition)
        {
            return composition != null && composition.Files.Keys.Any(k => String.Equals(PakHash.Normalize(k).TrimStart('/'), "dinput8.dll", StringComparison.OrdinalIgnoreCase));
        }
        // 1.0.8: the record a REFramework install replaces in place: the one whose dinput8.dll is in the game (highest
        // priority), when it and the new package are plain REFramework (dinput8.dll and its revision note). A mod that
        // bundles dinput8.dll with scripts or plugins is never replaced: the new build goes above it, and the bundle's
        // files stay (its dinput8.dll comes back if the new one is uninstalled). Null = a normal install.
        private static readonly string[] ReFrameworkFiles = { "dinput8.dll", "reframework_revision.txt" };
        private static bool PlainReFramework(IEnumerable<string> paths)
        {
            return paths.All(p => ReFrameworkFiles.Contains(PakHash.Normalize(p ?? "").TrimStart('/'), StringComparer.OrdinalIgnoreCase));
        }
        // 1.0.10: dinput8.dll with at most its revision note: installs past the external-manager lockout (ReplaceEngine).
        internal static bool IsPlainReFramework(IEnumerable<string> paths)
        {
            List<string> list = (paths ?? new string[0]).ToList();
            return list.Any(p => String.Equals(PakHash.Normalize(p ?? "").TrimStart('/'), "dinput8.dll", StringComparison.OrdinalIgnoreCase)) && PlainReFramework(list);
        }
        internal static string ReFrameworkUpdateTarget(IEnumerable<ReplaceMod> mods, IEnumerable<string> newFiles)
        {
            if (!PlainReFramework(newFiles)) return null;
            ReplaceMod refw = mods.FirstOrDefault(m => m.Files != null && m.Files.Any(x => String.Equals(PakHash.Normalize(x.Path ?? "").TrimStart('/'), "dinput8.dll", StringComparison.OrdinalIgnoreCase)));
            return refw != null && PlainReFramework(refw.Files.Select(x => x.Path)) ? refw.Id : null;
        }
        internal static bool IsLoaderComposition(CompositionPlan composition)
        {
            return composition != null && composition.Files.Keys.Any(k => String.Equals(PakHash.Normalize(k).TrimStart('/'), LoaderCostumePak.PluginPath, StringComparison.OrdinalIgnoreCase));
        }

        // Install: prepare inside the store, then publish through the engine.
        // Options of this archive installed from an ordered preset (ReplaceEngine.ImportLayers) are separate records in
        // preset order: a library install can't fold them into one. The health check says so before Install.
        internal static string OrderedPresetBlock(ReplaceState current, CompositionPlan composition, string replaceId)
        {
            List<ReplaceMod> same = current.Mods.Where(m => !m.Test && SameSource(m.SourcePath, composition.Package.SourcePath)).ToList();
            var ordered = same.Where(m => m.PresetLayer).ToList();
            ReplaceMod target = String.IsNullOrEmpty(replaceId) ? null : current.Find(replaceId);
            if (ordered.Count == 0 && (target == null || !target.PresetLayer)) return null;
            bool wholeMod = ordered.Count == 1 && same.Count == 1 && (String.IsNullOrEmpty(replaceId) || replaceId == ordered[0].Id) &&
                composition.Package.Components.Count(c => !c.IsDummy && c.HasFiles(true)) == 1 &&
                ordered[0].SelectedIds.SequenceEqual(composition.Layers.Select(c => c.Id), StringComparer.OrdinalIgnoreCase);
            return wholeMod ? null : "This archive has options installed from an ordered preset. Reimport the preset to update them, or uninstall the archive from the library before switching options.";
        }
        internal static ReplaceMod PrepareAndInstall(CompositionPlan composition, string sevenZip, ReplaceEngine engine, string name, bool test, string replaceId, out ReplacePlan plan) { return PrepareAndInstall(composition, sevenZip, engine, name, test, replaceId, false, out plan); }
        // 1.0.18: keepPlace: the record keeps its priority (ReplaceEngine.Install); otherwise it goes to the top.
        internal static ReplaceMod PrepareAndInstall(CompositionPlan composition, string sevenZip, ReplaceEngine engine, string name, bool test, string replaceId, bool keepPlace, out ReplacePlan plan)
        {
            plan = null;
            if (!test && ModSuite.InstallsTools(composition, engine)) return ModSuite.Install(composition, sevenZip, engine, name, replaceId, keepPlace, out plan);
            PreparedInstall prepared = PrepareInstall(composition, sevenZip, engine, test, replaceId);
            prepared.KeepPlace = keepPlace;
            try
            {
                plan = prepared.Plan;
                ReplaceMod installed = CommitInstall(prepared, engine, name, test, null);
                foreach (ReplaceMod extra in prepared.Others) engine.UninstallForGood(extra.Id, DriftChoice.Ask, null);   // 1.0.1: no kept copy
                return installed;
            }
            finally { Discard(prepared); }
        }

        // 1.0.16 (PR #22 review, F2): PrepareAndInstall in its two steps, so a main mod's addon records are staged and
        // checked (a changed archive, a plan error, a refused health check) before the main record is written, and go in
        // afterwards. Others: the other records of that source the switch uninstalls (left to the caller). Discard always.
        internal sealed class PreparedInstall { internal ReplacePlan Plan; internal string ReplaceId, Staging; internal bool KeepPlace; internal bool? SuiteOffline; internal byte[] SuiteSettings; internal List<ReplaceMod> Others = new List<ReplaceMod>(); }
        internal static void Discard(PreparedInstall prepared)
        {
            if (prepared == null) return;
            try { if (Directory.Exists(prepared.Staging)) Directory.Delete(prepared.Staging, true); } catch { }
        }
        internal static ReplaceMod CommitInstall(PreparedInstall prepared, ReplaceEngine engine, string name, bool test, string aboveId)
        {
            ReplaceMod installed;
            using (InstallMetrics.Measure("engine install")) installed = engine.Install(prepared.Plan, name, test, prepared.ReplaceId, aboveId, prepared.KeepPlace);
            if (LoaderCostumePak.IsLoaderMod(installed)) SwapRepairFlag.Ensure(engine.GameRoot);
            ModSuite.WriteOffline(engine.GameRoot, prepared.SuiteOffline);
            ModSuite.WriteFirstSettings(engine, installed, prepared.SuiteSettings);
            return installed;
        }
        // beside (1.8, presets): a record of its own next to the mod's other installed versions, which stay as they are.
        internal static PreparedInstall PrepareInstall(CompositionPlan composition, string sevenZip, ReplaceEngine engine, bool test, string replaceId, bool beside = false)
        {
            string root = engine.StoreRoot(engine.LoadState());
            Directory.CreateDirectory(root);
            string staging = Path.Combine(root, ".staging-" + Guid.NewGuid().ToString("N"));
            // 2.4.1: installing a mod that is already installed (same source archive or folder, any options) is a switch:
            // the highest-priority record is replaced in place (priority, enabled state and method kept) and any other
            // records of that source are uninstalled recoverably, so one record remains. Test installs never collapse.
            List<ReplaceMod> others = new List<ReplaceMod>();
            if (!test && !beside)
            {
                ReplaceState current = engine.LoadState();
                List<ReplaceMod> same = current.Mods.Where(m => SameSource(m.SourcePath, composition.Package.SourcePath)).ToList();
                if (composition.Package.Suite != null)   // the same zip put in whole by a Manager up to 1.6, turned off: left alone
                {
                    same.RemoveAll(ModSuite.IsOffWhole);
                    if (!String.IsNullOrEmpty(replaceId) && ModSuite.IsOffWhole(current.Find(replaceId))) replaceId = null;
                }
                string block = OrderedPresetBlock(current, composition, replaceId);
                if (block != null) throw new IOException(block);
                if (String.IsNullOrEmpty(replaceId) && same.Count > 0) replaceId = (same.FirstOrDefault(m => m.Enabled) ?? same[0]).Id;   // 1.8: never a version a preset switch turned off while another one is on
                // SlotsLoader from another zip (a newer build, a renamed copy) updates the installed SlotsLoader in place:
                // one loader record, and the backup of the game's own amd_ags_x64.dll stays with it.
                if (String.IsNullOrEmpty(replaceId) && IsLoaderComposition(composition))
                {
                    ReplaceMod loader = engine.LoadState().Mods.FirstOrDefault(LoaderCostumePak.IsLoaderMod);
                    if (loader != null) replaceId = loader.Id;
                }
                // 25 Dec 2026: a newer zip of the Mod Suite updates the installed features in place.
                if (String.IsNullOrEmpty(replaceId) && composition.Package.Suite != null)
                {
                    ReplaceMod suite = ModSuite.Record(current);
                    if (suite != null) replaceId = suite.Id;
                }
                // 1.0.8: another REFramework build (a newer pinned nightly) updates the REFramework this app installed in place.
                if (String.IsNullOrEmpty(replaceId) && IsReFrameworkComposition(composition))
                    replaceId = ReFrameworkUpdateTarget(engine.LoadState().Mods, composition.Files.Keys);
                string keep = replaceId;
                others = same.Where(m => !String.Equals(m.Id, keep, StringComparison.OrdinalIgnoreCase)).ToList();
            }
            var prepared = new PreparedInstall { ReplaceId = replaceId, Staging = staging, SuiteOffline = ModSuite.WantsOffline(composition), SuiteSettings = test ? null : ModSuite.ReadFirstSettings(composition, sevenZip, engine), Others = others };
            try
            {
                prepared.Plan = Prepare(composition, sevenZip, engine, staging, null, replaceId);
                if (!prepared.Plan.CanInstall) throw new IOException(String.Join(" ", prepared.Plan.Errors));
                return prepared;
            }
            catch { Discard(prepared); throw; }
        }

        // Game facts that change what the fixers write; part of every cache key.
        internal static string ReferenceKey(GameReference r)
        {
            return "swap1|" + r.OfficialStamp + "|" + r.TexVersion + "|" + r.CrcSource + "|" + String.Join(",", r.CurrentCrcs.OrderBy(kv => kv.Key).Select(kv => kv.Key.ToString("X8") + ":" + kv.Value.ToString("X8")));
        }

        // The area a file belongs to. Outfit folders (esfNNN/CCC) and non-costume folders are "slots":
        // two mods for one slot replace the same thing in game. A character's shared parts (CCC = 000)
        // are used by every outfit, so sharing only those is reported as an override, not a slot clash.
        internal static string AreaKey(string path, out bool slot)
        {
            string p = PakHash.Normalize(path ?? "").TrimStart('/').ToLowerInvariant();
            Match m = ModelFolder.Match(p);
            if (m.Success) { slot = m.Groups[2].Value != "000"; return "esf" + m.Groups[1].Value + "/" + m.Groups[2].Value; }
            slot = true;
            string[] parts = p.Split('/');
            if (parts.Length == 1) return "game folder";
            if (parts[0] == "natives") return String.Join("/", parts.Take(Math.Min(5, parts.Length - 1)));
            return String.Join("/", parts.Take(Math.Min(2, parts.Length - 1)));
        }
        internal static HashSet<string> SlotAreas(IEnumerable<string> paths)
        {
            var set = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (string p in paths) { bool slot; string key = AreaKey(p, out slot); if (slot) set.Add(key); }
            return set;
        }
        internal static string AreaLabel(string key, GameReference reference)
        {
            Match m = Regex.Match(key ?? "", @"^esf(\d{3})/(\d{3})$");
            if (m.Success) return (reference ?? GameReference.FromCmd(null)).DescribeFolder(m.Groups[1].Value, m.Groups[2].Value);
            if (key == "game folder") return "the game folder";
            return Lang.IsEnglish ? key + " files" : Lang.T("files in {0}", key);   // 1.3: not the count "{0} files"
        }
        // "Cammy Outfit 2" from "Cammy Outfit 2 (esf009/002)".
        internal static string ShortArea(string label) { int at = (label ?? "").IndexOf(" ("); return at > 0 ? label.Substring(0, at) : label ?? ""; }

        internal static string When(string utc)
        {
            DateTime when;
            if (!DateTime.TryParse(utc ?? "", System.Globalization.CultureInfo.InvariantCulture, System.Globalization.DateTimeStyles.RoundtripKind, out when)) return "";
            return when.ToLocalTime().ToString("d MMM HH:mm", System.Globalization.CultureInfo.InvariantCulture);
        }

        // Every installed replacement that shares files or a slot with `paths`. A new install goes to the
        // top of the list, so it wins every shared file; an update in place keeps its own priority.
        // The same source with the same options is not a conflict: Install offers to update it in place.
        // 1.0.18: the plan for a record that holds only some parts of its options (ReplaceMod.OnlyParts): exactly those
        // options' files cut to the parts, as the recipe installed it. `whole` (the mod's own plan) when no parts are named.
        internal static CompositionPlan WithParts(ModPackage package, List<string> ids, IList<string> parts, string sevenZip, CompositionPlan whole)
        {
            if (parts == null || parts.Count == 0) return whole;
            CompositionPlan cut = Installer.SelectionFiles(package, ids, parts.ToList(), sevenZip); cut.ReplaceMode = true;
            return cut;
        }
        internal static List<ReplaceConflict> AnalyzeConflicts(IEnumerable<string> paths, ReplaceState state, string updateId, GameReference reference) { return AnalyzeConflicts(paths, state, updateId, reference, null, null); }
        internal static List<ReplaceConflict> AnalyzeConflicts(IEnumerable<string> paths, ReplaceState state, string updateId, GameReference reference, string sourcePath, IEnumerable<string> selectedIds)
        {
            var selection = selectedIds == null ? null : new HashSet<string>(selectedIds, StringComparer.OrdinalIgnoreCase);
            var mine = new HashSet<string>(paths, StringComparer.OrdinalIgnoreCase);
            var mySlots = SlotAreas(mine);
            int updateIndex = String.IsNullOrEmpty(updateId) ? -1 : state.Mods.FindIndex(m => String.Equals(m.Id, updateId, StringComparison.OrdinalIgnoreCase));
            var result = new List<ReplaceConflict>();
            for (int i = 0; i < state.Mods.Count; i++)
            {
                ReplaceMod other = state.Mods[i];
                if (i == updateIndex) continue;
                // 2.4.1: the same source (another variant or option set of this mod) is a switch, not a conflict:
                // Install replaces it in place (PrepareAndInstall), so it never warns or offers an Uninstall link.
                if (!String.IsNullOrEmpty(sourcePath) && !other.PresetLayer && SameSource(other.SourcePath, sourcePath)) continue;
                var shared = other.Files.Select(f => f.Path).Where(mine.Contains).OrderBy(p => p, StringComparer.OrdinalIgnoreCase).ToList();
                var common = SlotAreas(other.Files.Select(f => f.Path)); common.IntersectWith(mySlots);
                if (shared.Count == 0 && common.Count == 0) continue;
                var c = new ReplaceConflict { ModId = other.Id, ModName = other.Name, InstalledUtc = other.InstalledUtc, Enabled = other.Enabled, Priority = i + 1, TheirFiles = other.Files.Count, Shared = shared.Count, SharedPaths = shared, NewWins = updateIndex < 0 || updateIndex < i };
                if (common.Count > 0) { c.Kind = shared.Count > 0 ? "slot" : "stack"; c.Areas = common.OrderBy(a => a, StringComparer.OrdinalIgnoreCase).Select(a => AreaLabel(a, reference)).ToList(); }
                else
                {
                    c.Kind = "files";
                    c.Areas = shared.Select(p => { bool slot; return AreaKey(p, out slot); }).Distinct(StringComparer.OrdinalIgnoreCase).Select(a => AreaLabel(a, reference)).ToList();
                }
                c.Level = c.Kind == "stack" ? "info" : "warn";
                c.Text = ConflictText(c);
                result.Add(c);
            }
            return result.OrderBy(x => x.Kind == "slot" ? 0 : x.Kind == "files" ? 1 : 2).ThenBy(x => x.Priority).ToList();
        }

        // A few words for queued action titles: "overrides 1 of 2 files of 'Cammy Alt'".
        internal static string ConflictBrief(ReplaceConflict c)
        {
            // 1.3: whole sentences, so each language words them (the English is as before).
            if (c.Kind == "stack") return String.Format("stacks with '{0}' (no shared files)", c.ModName);
            if (!c.Enabled) return String.Format(c.Shared == 1 ? "shares 1 file with disabled '{1}'" : "shares {0} files with disabled '{1}'", c.Shared, c.ModName);
            if (!c.NewWins) return String.Format(c.Shared == 1 ? "'{1}' keeps 1 shared file" : "'{1}' keeps {0} shared files", c.Shared, c.ModName);
            if (c.TheirFiles == 1) return String.Format("overrides the only file of '{0}'", c.ModName);
            return c.Shared == c.TheirFiles ? String.Format("overrides all {0} files of '{1}'", c.TheirFiles, c.ModName) : String.Format("overrides {0} of {1} files of '{2}'", c.Shared, c.TheirFiles, c.ModName);
        }

        internal static string ConflictText(ReplaceConflict c)
        {
            string area = c.Areas.Count == 0 ? "This outfit" : ShortArea(c.Areas[0]) + (c.Areas.Count > 1 ? " (+" + (c.Areas.Count - 1) + ")" : "");
            string when = When(c.InstalledUtc);
            string facts = (c.Enabled ? "enabled" : "disabled") + (when.Length > 0 ? ", installed " + when : "") + ", " + N(c.TheirFiles, "file");
            int rest = c.TheirFiles - c.Shared;
            if (c.Kind == "stack")
                return "Also on " + area + ": '" + c.ModName + "' (" + (c.Enabled ? "enabled" : "disabled") + ", no shared files), so both stay installed.";
            if (c.Kind == "files")
            {
                string where = c.Areas.Count == 0 ? "" : " · " + String.Join(", ", c.Areas.Take(2).Select(ShortArea));
                if (!c.Enabled) return "'" + c.ModName + "' (disabled) shares " + N(c.Shared, "file") + " with this install" + where + ".";
                return c.NewWins ? "Overrides " + N(c.Shared, "file") + " from '" + c.ModName + "' (this install wins)" + where + "."
                    : "'" + c.ModName + "' keeps " + N(c.Shared, "shared file") + " (higher in the list; change the order on the Installed page)" + where + ".";
            }
            if (!c.Enabled)
                return area + " also has '" + c.ModName + "' (" + facts + ") · " + N(c.Shared, "shared file") + (rest > 0 ? (rest == 1 ? "; if re-enabled, its other file would mix in." : String.Format("; if re-enabled, its other {0} files would mix in.", rest)) : "; it stays hidden below this one.");
            if (!c.NewWins)
                return area + " already has '" + c.ModName + "' (" + facts + ") · it is higher in the list and keeps " + N(c.Shared, "shared file") + "; change the order on the Installed page.";
            return area + " already has '" + c.ModName + "' (" + facts + ") · this install overrides " + (rest == 0 ? AllOfIts(c.TheirFiles) : rest == 1 ? String.Format("{0} of its {1} files; its other file stays active (the outfit may mix both mods)", c.Shared, c.TheirFiles)
                : String.Format("{0} of its {1} files; its other {2} stay active (the outfit may mix both mods)", c.Shared, c.TheirFiles, rest)) + ".";
        }

        // 1.0.8 (the user: easier to read, two paragraphs where the text is ours): the inspector's REPLACES note as a short
        // headline (what is there) and the details (its state and what this install does). Report and Assistant keep Text.
        internal static string[] ConflictParagraphs(ReplaceConflict c)
        {
            string area = c.Areas.Count == 0 ? "This outfit" : ShortArea(c.Areas[0]) + (c.Areas.Count > 1 ? " (+" + (c.Areas.Count - 1) + ")" : "");
            string when = When(c.InstalledUtc), name = "'" + c.ModName + "'";
            string facts = (c.Enabled ? "Enabled" : "Disabled") + (when.Length > 0 ? " · installed " + when : "") + " · " + N(c.TheirFiles, "file");
            int rest = c.TheirFiles - c.Shared;
            if (c.Kind == "stack")
                return new[] { "Also on " + area + ": " + name + ".", (c.Enabled ? "Enabled" : "Disabled") + " · no shared files, so both stay installed." };
            if (c.Kind == "files")
            {
                string where = c.Areas.Count == 0 ? "" : " · " + String.Join(", ", c.Areas.Take(2).Select(ShortArea));
                if (!c.Enabled) return new[] { "Shares " + N(c.Shared, "file") + " with " + name + ".", "It is disabled" + where + "." };
                return c.NewWins ? new[] { "Overrides " + N(c.Shared, "file") + " from " + name + ".", "This install wins" + where + "." }
                    : new[] { name + " keeps " + N(c.Shared, "shared file") + ".", "It is higher in the list; change the order on the Installed page" + where + "." };
            }
            if (!c.Enabled)
                return new[] { area + " also has " + name + ".", facts + " · " + N(c.Shared, "shared file") + ". " + (rest > 0 ? (rest == 1 ? "If re-enabled, its other file would mix in." : String.Format("If re-enabled, its other {0} files would mix in.", rest)) : "It stays hidden below this one.") };
            if (!c.NewWins)
                return new[] { area + " already has " + name + ", higher in the list.", facts + ". It keeps " + N(c.Shared, "shared file") + "; change the order on the Installed page." };
            return new[] { area + " already has " + name + ".", facts + ". This install overrides " + (rest == 0 ? AllOfIts(c.TheirFiles) + "." : rest == 1 ? String.Format("{0} of them; the other one stays active, so the outfit may mix both mods.", c.Shared)
                : String.Format("{0} of them; the other {1} stay active, so the outfit may mix both mods.", c.Shared, rest)) };
        }

        internal static string Report(ReplacePlan plan)
        {
            var lines = new List<string>();
            lines.Add((plan.CanInstall ? "Ready to install" : "Cannot install") + " · " + plan.ModName);
            lines.Add("Replaces: " + plan.AffectsText);
            lines.Add(N(plan.Files.Count, "file") + " · " + Utilities.FriendlyBytes(plan.Bytes) + " · " + (plan.VanillaReplaced == 1 ? "1 replaces a game file, " : plan.VanillaReplaced + " replace game files, ") + plan.NewFiles + " new" + (plan.RootFiles > 0 ? ", " + plan.RootFiles + " in the game folder" : "") + " · " + plan.Fixed + " auto-fixed");
            foreach (HealthItem i in plan.Items.OrderBy(i => i.Level == "error" ? 0 : i.Level == "warn" ? 1 : i.Level == "fix" ? 2 : 3)) lines.Add((i.Level == "error" ? "ERROR " : i.Level == "warn" ? "WARN  " : i.Level == "fix" ? "FIX   " : "INFO  ") + i.Text);
            return String.Join(Environment.NewLine, lines);
        }
    }

    // Extracted and fixed files for the automatic health check of one package. Keyed by entry, size,
    // destination and the game facts the fixers use; cleared when the archive changes on disk.
    internal sealed class PrepareCache : IDisposable
    {
        private sealed class Item { internal string File, Sha256; internal long Size; internal List<FixResult> Fixes; }
        private readonly object gate = new object();
        private readonly Dictionary<string, Item> items = new Dictionary<string, Item>(StringComparer.OrdinalIgnoreCase);
        private string stamp;
        private int counter;
        internal readonly string Folder;
        internal int Hits, Misses, Extractions, Extracted;   // Extracted (2.4.2): files copied or extracted into the cache
        internal PrepareCache() { Folder = Path.Combine(Path.GetTempPath(), "sf6-check-cache-" + Guid.NewGuid().ToString("N").Substring(0, 10)); }

        // 2.4.2: folder sources too: each file is keyed by its size and write time, so a re-check copies only the
        // files that changed (2.0.1 copied a folder source again on every check). Archives: a changed size/date clears it.
        internal bool Usable(string source)
        {
            if (String.IsNullOrEmpty(source)) return false;
            if (Directory.Exists(source)) return true;
            if (!System.IO.File.Exists(source)) return false;
            string now = SourceReader.Stamp(source);
            lock (gate)
            {
                if (stamp != null && stamp != now) Clear();
                stamp = now;
            }
            return true;
        }

        internal Dictionary<string, PreparedFile> Stage(Dictionary<string, PlannedFile> chosen, SourceReader reader, GameReference reference, string referenceKey)
        {
            lock (gate)
            {
                var result = new Dictionary<string, PreparedFile>(StringComparer.OrdinalIgnoreCase);
                var missing = new List<KeyValuePair<string, PlannedFile>>();
                if (reference != null) reference.ModPaths = chosen.Keys.ToList();   // 7 Dec 2026: a material's shader the mod ships (MaterialUpdate.cs)
                // 7 Dec 2026: a material's repair depends on the shaders the selection ships (MaterialUpdate.cs), so they are in its key.
                string shaders = String.Join(",", chosen.Keys.Select(k => k.ToLowerInvariant()).Where(k => k.Contains(".mmtr.") || k.Contains(".mmtrs.") || TextureLinks.InPackFolder(k)).OrderBy(k => k, StringComparer.Ordinal));
                Func<KeyValuePair<string, PlannedFile>, string> key = delegate(KeyValuePair<string, PlannedFile> p) { SourceEntry e; long ticks = reader.Entries.TryGetValue(p.Value.Asset.EntryPath, out e) ? e.WriteTicks : 0; return referenceKey + "|" + p.Value.Asset.EntryPath + "|" + p.Value.Asset.Size + "|" + ticks + "|" + p.Key + (MaterialUpdate.IsMaterial(p.Key) ? "|" + shaders : ""); };
                foreach (var pair in chosen)
                {
                    Item item;
                    if (items.TryGetValue(key(pair), out item) && System.IO.File.Exists(item.File)) { result[pair.Key] = Prepared(pair, item); Hits++; }
                    else missing.Add(pair);
                }
                if (missing.Count == 0) return result;
                Misses += missing.Count; Extractions++;
                if (items.Values.Sum(i => i.Size) > 4L * 1024 * 1024 * 1024) Clear();
                Directory.CreateDirectory(Folder);
                var synthetic = new List<KeyValuePair<KeyValuePair<string, PlannedFile>, PlannedFile>>();
                foreach (var pair in missing)
                {
                    string leaf = Regex.Replace(Path.GetFileName(pair.Key), @"[^A-Za-z0-9._-]", "_");
                    synthetic.Add(new KeyValuePair<KeyValuePair<string, PlannedFile>, PlannedFile>(pair, new PlannedFile { Component = pair.Value.Component, Asset = new NativeAsset { EntryPath = pair.Value.Asset.EntryPath, DestinationPath = "f" + (++counter) + "/" + leaf, Size = pair.Value.Asset.Size } }));
                }
                string scratch = Path.Combine(Folder, ".scratch-" + Guid.NewGuid().ToString("N").Substring(0, 8));
                Directory.CreateDirectory(scratch);
                // 2.4.2: each file enters the cache as soon as it is complete, so a check cancelled by a newer request
                // (opening the Installed page, saving Settings, another option) keeps what it already extracted.
                var byDestination = synthetic.ToDictionary(s => s.Value.Asset.DestinationPath, s => s.Key, StringComparer.OrdinalIgnoreCase);
                try
                {
                    reader.CopyFilesEach(synthetic.Select(s => s.Value), Folder, scratch, delegate(PlannedFile copied, string sha)
                    {
                        KeyValuePair<string, PlannedFile> pair = byDestination[copied.Asset.DestinationPath];
                        string file = Safety.Under(Folder, copied.Asset.DestinationPath);
                        var item = new Item { File = file, Sha256 = sha, Size = new FileInfo(file).Length, Fixes = new List<FixResult>() };
                        string low = pair.Key.ToLowerInvariant();
                        List<FixResult> quick;
                        if (low.StartsWith("natives/") && low.Contains(".tex.") && !TextureHalves.MayBeGameCopy(file, reference, pair.Key) && ModFixes.TextureFileOk(file, out quick)) item.Fixes = quick;   // 1.0.1: header only
                        else if ((low.StartsWith("natives/") && (low.Contains(".user.") || low.Contains(".tex.") || (reference != null && (low.EndsWith(".scn.20") || low.EndsWith(".pfb.17") || MaterialUpdate.IsMaterial(pair.Key)))) && item.Size <= 256L * 1024 * 1024)   // 7 Dec 2026: materials
                            || (reference != null && ReplaceEngine.IsPatchPakPath(pair.Key) && item.Size <= PakModFixes.PakReadLimit))   // 25 Nov 2026: PakModFixes.cs
                        {
                            byte[] data = System.IO.File.ReadAllBytes(file);
                            item.Fixes = ModFixes.UpgradeModFile(ref data, reference, pair.Key);
                            if (item.Fixes.Any(x => x.Changed)) { System.IO.File.WriteAllBytes(file, data); item.Sha256 = ReplaceEngine.Sha(data); item.Size = data.Length; }
                        }
                        items[key(pair)] = item; Extracted++;
                        result[pair.Key] = Prepared(pair, item);
                    }, true);
                }
                finally
                {
                    try { if (Directory.Exists(scratch)) Directory.Delete(scratch, true); } catch { }
                    if (disposed) Clear();
                }
                return result;
            }
        }

        private static PreparedFile Prepared(KeyValuePair<string, PlannedFile> pair, Item item)
        {
            return new PreparedFile { Path = pair.Key, Source = item.File, EntryPath = pair.Value.Asset.EntryPath, Component = pair.Value.Component.Name, Size = item.Size, Sha256 = item.Sha256, Fixes = item.Fixes };
        }

        private void Clear()
        {
            items.Clear();
            try { if (Directory.Exists(Folder)) Directory.Delete(Folder, true); } catch (Exception ex) { Program.Log(ex); }
        }
        private volatile bool disposed;
        // Never blocks the UI: if a check is still extracting, the folder is removed when it finishes.
        public void Dispose()
        {
            disposed = true;
            if (!System.Threading.Monitor.TryEnter(gate)) return;
            try { Clear(); } finally { System.Threading.Monitor.Exit(gate); }
        }
    }
}
