using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 25 Nov 2026 (the user: "since we use wael's slotsloader now ... we can install stages as extra"): the suite-line
    // Slots Loader (Wael3rd/SF6-ModSuite, stages/README.md) reads stage mods from reframework\stage_mods\ and makes each
    // option a variant of the stage it changes (UP / DOWN on the stage select) or a stage of its own (a "tile"), with the
    // original kept. Extra stage puts the ticked options of a stage mod there as one folder per mod, one sub-folder per
    // option (a modinfo.ini and its natives tree or .pak each: the loader's collect_options reads a folder holding several
    // options as one option per sub-folder). The folder's ".slotsloader-manager.json" (the loader skips nothing inside a
    // mod's folder, but a dot file is no option) says the Manager made it: only such folders are listed and uninstalled.
    public sealed class StageInstallRecord
    {
        public string Format = StageMods.RecordFormat;
        public string Name, SourcePath, InstalledUtc;
        public List<string> OptionIds = new List<string>(), OptionNames = new List<string>();
        public int Files;
        public long Bytes;
        // 19 Dec 2026: REFramework scripts this install put in the game folder (game-relative, "reframework/autorun/x.lua")
        // and the SHA-256 each had when written; uninstall removes a script only while it still has that content.
        public List<string> Scripts = new List<string>(), ScriptHashes = new List<string>();
        // 19 Dec 2026 (review): scripts that were already in the game folder with the same content (another stage's or the
        // user's). This install never removes them; when the stage that wrote one goes, the script is handed to this one.
        public List<string> UsedScripts = new List<string>();
        // 19 Dec 2026: music options put in with a stage option's folder (StageMods.MusicHosts) and that option's name.
        public List<string> Music = new List<string>(), MusicWith = new List<string>(), MusicIds = new List<string>();
        internal int Variants { get { return Math.Max(1, OptionIds.Count - Music.Count); } }
    }

    internal sealed class StageInstall
    {
        internal string Folder;
        internal StageInstallRecord Record;
        internal string Name { get { return String.IsNullOrWhiteSpace(Record.Name) ? Path.GetFileName(Folder) : Record.Name; } }
        internal DateTime InstalledUtc
        {
            get { DateTime t; return DateTime.TryParse(Record.InstalledUtc, null, System.Globalization.DateTimeStyles.RoundtripKind, out t) ? t.ToUniversalTime() : DateTime.MinValue; }
        }
    }

    // What an opened mod is to Extra stage: the stages it changes (ModCategories.StageKey, "other"), read from its natives
    // paths or, for a mod that is only .pak files, from the PAK's path hashes against the loader's stage_paths.txt.
    internal sealed class StageInfo
    {
        internal List<string> Keys = new List<string>();
        internal bool FromPak;
    }

    internal static class StageMods
    {
        internal const string RecordFormat = "slotsloader-stage-install-v1";
        internal const string MarkerName = ".slotsloader-manager.json";
        internal const string FolderRelative = @"reframework\stage_mods";
        internal const string StagePathsRelative = @"reframework\data\SF6_StageSlots_Data\loader\stage_paths.txt";
        internal const string LoaderDll = "amd_ags_x64.dll";
        private const long LoaderDllMinimum = 200 * 1024;   // the suite's proxy is ~1 MB; AMD's own is ~60 KB (ToolStatus uses the same line)
        private const int PakReadLimit = 256 * 1024 * 1024;

        // The game folder the library listing classifies PAK mods against (MainForm sets it; null in the command line).
        internal static Func<string> LibraryGameRoot;

        internal static string Root(string gameRoot) { return Path.Combine(gameRoot ?? "", FolderRelative); }

        // The suite-line loader is in the game folder: its stage data and its proxy DLL. Off without them (Extra stage
        // then says why; the fork never reads stage_mods).
        internal static bool LoaderReady(string gameRoot)
        {
            if (String.IsNullOrWhiteSpace(gameRoot)) return false;
            try
            {
                var dll = new FileInfo(Path.Combine(gameRoot, LoaderDll));
                return File.Exists(Path.Combine(gameRoot, StagePathsRelative)) && dll.Exists && dll.Length > LoaderDllMinimum;
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }

        // ---- The loader's stage path list: hash -> stage key
        private static readonly object TableLock = new object();
        private static string tableKey;
        private static Dictionary<ulong, string> table;

        // Null when the game folder has no stage_paths.txt (the suite loader is not installed). Read again when it changes.
        internal static Dictionary<ulong, string> Table(string gameRoot)
        {
            if (String.IsNullOrWhiteSpace(gameRoot)) return null;
            string path = Path.Combine(gameRoot, StagePathsRelative);
            try
            {
                var info = new FileInfo(path);
                if (!info.Exists) return null;
                string key = info.FullName + "|" + info.Length + "|" + info.LastWriteTimeUtc.Ticks;
                lock (TableLock)
                {
                    if (key == tableKey) return table;
                    var read = new Dictionary<ulong, string>();
                    foreach (string raw in File.ReadAllLines(path, Encoding.UTF8))
                    {
                        string line = raw.Trim().Replace('\\', '/');
                        if (line.Length == 0 || line.StartsWith("#") || line.StartsWith(";")) continue;
                        string after = line.StartsWith("natives/", StringComparison.OrdinalIgnoreCase) ? line.Substring(8) : line;
                        string stage = ModCategories.StageOf(after, false) ?? ModCategories.OtherStage;
                        read[PakHash.PathHash(line.StartsWith("natives/", StringComparison.OrdinalIgnoreCase) ? line : "natives/" + line)] = stage;
                    }
                    table = read; tableKey = key;
                    return table;
                }
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return null; }
        }
        internal static Dictionary<ulong, string> LibraryTable()
        {
            Func<string> root = LibraryGameRoot;
            return root == null ? null : Table(root());
        }

        // The path hashes of a KPKA v4 PAK held in memory (header and entry table only); empty for an encrypted or
        // extended table, which the Manager does not read.
        internal static List<ulong> PakHashes(byte[] pak)
        {
            var result = new List<ulong>();
            if (pak == null || pak.Length < PakIndex.HeaderSize || pak[0] != (byte)'K' || pak[1] != (byte)'P' || pak[2] != (byte)'K' || pak[3] != (byte)'A') return result;
            if (pak[4] != 4 || BitConverter.ToUInt16(pak, 6) != 0) return result;
            long count = BitConverter.ToUInt32(pak, 8);
            if (PakIndex.HeaderSize + count * PakIndex.EntrySize > pak.Length) return result;
            for (int i = 0; i < count; i++)
            {
                ulong h = BitConverter.ToUInt64(pak, PakIndex.HeaderSize + i * PakIndex.EntrySize);
                if (h != 0) result.Add(h);
            }
            return result;
        }
        internal static List<string> PakStages(byte[] pak, Dictionary<ulong, string> stages)
        {
            if (stages == null) return new List<string>();
            var keys = new HashSet<string>(StringComparer.Ordinal);
            foreach (ulong h in PakHashes(pak)) { string key; if (stages.TryGetValue(h, out key)) keys.Add(key); }
            return Sorted(keys);
        }
        internal static List<string> Sorted(IEnumerable<string> keys) { return keys.Distinct(StringComparer.Ordinal).OrderBy(s => s == ModCategories.OtherStage ? "~" : s, StringComparer.Ordinal).ToList(); }

        // The stages of the .pak files of a library listing (entries outside natives); empty when none is a stage PAK.
        internal static List<string> PakStagesOf(SourceReader reader, Dictionary<ulong, string> stages)
        {
            var keys = new List<string>();
            if (reader == null || stages == null) return keys;
            foreach (SourceEntry e in reader.Entries.Values.Where(e => e.Path.EndsWith(".pak", StringComparison.OrdinalIgnoreCase) && e.Size <= PakReadLimit && !e.Path.Split('/').Any(p => p.Equals("natives", StringComparison.OrdinalIgnoreCase) || p.Equals("__MACOSX", StringComparison.OrdinalIgnoreCase))).ToList())
            {
                OperationContext.ThrowIfCancellationRequested();
                try { keys.AddRange(PakStages(reader.ReadBytes(e.Path, PakReadLimit), stages)); }
                catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); }
            }
            return Sorted(keys);
        }

        // An opened mod as a stage mod, else null: no fighter files and stage content (natives paths of a stage, or a mod
        // of .pak files only whose PAKs hold stage paths). A mod shown with its addons is never one. `reader`: needed only
        // for a PAK mod (its PAKs are read); null leaves a PAK mod undecided (null).
        internal static StageInfo Detect(ModPackage p, SourceReader reader, string gameRoot)
        {
            if (p == null || p.MergedFrom != null || (p.CharacterCodes != null && p.CharacterCodes.Count > 0)) return null;
            var real = p.Components.Where(c => !c.IsDummy).ToList();
            List<NativeAsset> natives = real.SelectMany(c => c.Assets).ToList(), roots = real.SelectMany(c => c.RootAssets).ToList();
            if (natives.Count == 0 && roots.Count == 0) return null;
            // Game-folder files other than .pak (a plugin, a DLL): a tool mod, never a stage. 19 Dec 2026: an autorun script
            // beside stage files keeps it a stage mod (IsStageScript); a mod of scripts alone has no stage key below.
            if (roots.Any(a => !ReplaceEngine.IsModPak(a.DestinationPath) && !IsStageScript(a.DestinationPath))) return null;
            var keys = new HashSet<string>(StringComparer.Ordinal);
            foreach (NativeAsset a in natives)
            {
                string after = a.DestinationPath.StartsWith("natives/", StringComparison.OrdinalIgnoreCase) ? a.DestinationPath.Substring(8) : a.DestinationPath;
                if (Library.FighterCodes("/" + after).Any() || ModCategories.FighterArtCode(after) != null) return null;
                string stage = ModCategories.StageOf(after, false);
                if (stage != null) keys.Add(stage);
            }
            bool fromPak = false;
            if (roots.Count > 0 && reader != null)
            {
                Dictionary<ulong, string> stages = Table(gameRoot);
                foreach (NativeAsset a in roots.Where(x => ReplaceEngine.IsModPak(x.DestinationPath)))
                {
                    SourceEntry e;
                    if (!reader.Entries.TryGetValue(a.EntryPath, out e) || e.Size > PakReadLimit) continue;
                    try { foreach (string k in PakStages(reader.ReadBytes(a.EntryPath, PakReadLimit), stages)) { keys.Add(k); fromPak = true; } }
                    catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); }
                }
            }
            return keys.Count == 0 ? null : new StageInfo { Keys = Sorted(keys), FromPak = fromPak };
        }

        // The options an install can take: ticked, not a menu title, with files (natives, or the .pak files of a PAK mod).
        internal static List<ModComponent> Options(ModPackage p, IEnumerable<string> ids)
        {
            var wanted = new HashSet<string>(ids ?? new string[0], StringComparer.OrdinalIgnoreCase);
            return p.Components.Where(c => wanted.Contains(c.Id) && !c.IsDummy && (c.Assets.Count > 0 || c.RootAssets.Any(a => ReplaceEngine.IsModPak(a.DestinationPath)))).ToList();
        }

        // 19 Dec 2026 (player reports: Mass Effect Virmire, Dotonbori At Night V2): a stage mod may ship a REFramework
        // script beside its stage files, here a movie screen that a Lua script plays and that only acts on its own stage's
        // objects. The loader reads stage_mods for game files only, so the script goes to the game's reframework\autorun,
        // is listed in the stage folder's record and leaves with it. A file already there that this install did not put
        // there is never overwritten or removed: the same file is used as it is, a different one is kept and named.
        internal static bool IsStageScript(string path)
        {
            string n = (path ?? "").Replace('\\', '/').TrimStart('/');
            return n.StartsWith("reframework/autorun/", StringComparison.OrdinalIgnoreCase) && n.EndsWith(".lua", StringComparison.OrdinalIgnoreCase) && n.Split('/').Length >= 3;
        }
        // The scripts of the ticked options (a script-only option counts when ticked), first one of a path wins.
        internal static List<NativeAsset> Scripts(ModPackage p, IEnumerable<string> ids)
        {
            var wanted = new HashSet<string>(ids ?? new string[0], StringComparer.OrdinalIgnoreCase);
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            return p.Components.Where(c => wanted.Contains(c.Id) && !c.IsDummy).SelectMany(c => c.RootAssets).Where(a => IsStageScript(a.DestinationPath) && seen.Add(ScriptPath(a.DestinationPath))).ToList();
        }
        private static string ScriptPath(string path) { return Safety.ArchivePath((path ?? "").Replace('\\', '/').TrimStart('/')); }

        // 19 Dec 2026 (player report: SiRN Training Room, its "Choose Stage BGM" options): the loader takes an option of music
        // files only out of the stage's variants for its music list (stage_classify stage_music_only), and adds nothing when
        // the option has no song of its own (a music container that points the stage at one of the game's songs). Such an
        // option, ticked with the stage option it belongs to, goes into that option's folder instead, so its music plays on
        // that stage (the loader keeps a variant's own music). One with a music bank stays apart: the loader adds its song.
        private static readonly string[] MusicNames = { "bgm_", "snd_bgm_", "snd_cnt_bgm_", "snd_pac_bgm_", "cnt_bgm", "el_bgm", "pac_bgm", "snd_prefab_bgm" };
        internal static bool MusicFile(string path)
        {
            string p = (path ?? "").Replace('\\', '/').ToLowerInvariant();
            int at = p.IndexOf("/product/sound/", StringComparison.Ordinal);
            return at >= 0 && p.Substring(at + "/product/sound/".Length).Split('/').Any(part => MusicNames.Any(n => part.StartsWith(n, StringComparison.Ordinal)));
        }
        private static bool SongBank(string path)
        {
            string p = (path ?? "").Replace('\\', '/').ToLowerInvariant();
            return p.Contains("/product/sound/wwise/") && p.Contains(".sbnk.");
        }
        internal static int VariantCount(ModPackage p, List<ModComponent> options)
        {
            List<string> clash;
            return options.Count - MusicHosts(p, options, out clash).Count;
        }
        internal static bool MusicPick(ModComponent c)
        {
            return c != null && !c.IsDummy && c.Assets.Count > 0 && !c.RootAssets.Any(a => ReplaceEngine.IsModPak(a.DestinationPath))
                && c.Assets.All(a => MusicFile(a.DestinationPath)) && !c.Assets.Any(a => SongBank(a.DestinationPath));
        }
        // Each ticked music pick -> the ticked option above it (through its groups) that is not one. Picks of one option that
        // write the same file (two songs ticked for one stage) stay apart, named in `clash`: which one plays is not ours to pick.
        internal static Dictionary<ModComponent, ModComponent> MusicHosts(ModPackage p, List<ModComponent> options, out List<string> clash)
        {
            clash = new List<string>();
            var hosts = new Dictionary<ModComponent, ModComponent>();
            var byId = new Dictionary<string, ModComponent>(StringComparer.OrdinalIgnoreCase);
            foreach (ModComponent c in p.Components) if (!byId.ContainsKey(c.Id)) byId[c.Id] = c;
            var ticked = new HashSet<ModComponent>(options);
            foreach (ModComponent c in options.Where(MusicPick))
            {
                var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                ModComponent up = c;
                while (!String.IsNullOrEmpty(up.ParentId) && seen.Add(up.ParentId) && byId.TryGetValue(up.ParentId, out up))
                    if (ticked.Contains(up) && !MusicPick(up)) { hosts[c] = up; break; }
            }
            foreach (var g in hosts.GroupBy(h => h.Value).ToList())
            {
                var picks = g.Select(h => h.Key).ToList();
                bool overlap = picks.SelectMany(c => c.Assets.Select(a => a.DestinationPath).Distinct(StringComparer.OrdinalIgnoreCase))
                    .GroupBy(x => x, StringComparer.OrdinalIgnoreCase).Any(x => x.Count() > 1);
                if (!overlap) continue;
                foreach (ModComponent c in picks) hosts.Remove(c);
                clash.Add(String.Format(" {0} change the same music of {1}: tick one of them to have it play on that stage.", String.Join(" and ", picks.Select(c => c.Name)), g.Key.Name));
            }
            return hosts;
        }
        // A Replace original mod (the Manager's replace-state.json) deploys this game path: never removed from here.
        private static bool ReplaceOwns(string gameRoot, string relative)
        {
            try
            {
                string state = Path.Combine(AppConfig.DataDir, "replace-state.json");
                if (!File.Exists(state)) return false;
                ReplaceState read = Json.Read<ReplaceState>(state);
                if (read == null || read.Deployed == null) return false;
                if (!String.IsNullOrWhiteSpace(read.GameRoot) && !SamePath(read.GameRoot, gameRoot)) return false;
                string want = PakHash.Normalize(relative).TrimStart('/');
                return read.Deployed.Any(d => String.Equals(PakHash.Normalize(d.Path ?? "").TrimStart('/'), want, StringComparison.OrdinalIgnoreCase));
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return true; }   // unreadable: keep the file
        }
        // The installed stage (not `self`) whose own script this is, with the content `hash`; null if none.
        private static StageInstall OwnerOf(string gameRoot, string rel, string hash, string self)
        {
            foreach (StageInstall s in List(gameRoot))
            {
                if (SamePath(s.Folder, self)) continue;
                int i = s.Record.Scripts.FindIndex(x => String.Equals(x, rel, StringComparison.OrdinalIgnoreCase));
                if (i >= 0 && i < s.Record.ScriptHashes.Count && String.Equals(s.Record.ScriptHashes[i], hash, StringComparison.OrdinalIgnoreCase)) return s;
            }
            return null;
        }
        // Removes the scripts a record lists that still have the content written (and no Replace original mod deploys);
        // `keep` paths stay. A script another installed stage lists too (it found the same file there) stays and is handed
        // to that stage, so its uninstall removes it later (19 Dec 2026 review). `folder` is the record's own stage folder,
        // left out of that search. A script that can't be removed goes to `stuck` with its hash for the caller to keep in a
        // record; with no `stuck` list the error is thrown. Returns the ones left in place because they changed.
        private static List<string> RemoveScripts(string gameRoot, StageInstallRecord record, ICollection<string> keep, string folder, List<KeyValuePair<string, string>> stuck)
        {
            var changed = new List<string>();
            if (record == null || record.Scripts == null) return changed;
            List<StageInstall> others = null;
            Func<List<string>, string, bool> lists = (list, rel) => list != null && list.Any(x => String.Equals(x, rel, StringComparison.OrdinalIgnoreCase));
            for (int i = 0; i < record.Scripts.Count; i++)
            {
                string rel = record.Scripts[i];
                if (keep != null && keep.Contains(rel)) continue;
                string hash = record.ScriptHashes != null && i < record.ScriptHashes.Count ? record.ScriptHashes[i] : "";
                string full;
                try { full = Safety.Under(gameRoot, ScriptPath(rel)); } catch (IOException) { continue; }
                try
                {
                    if (!File.Exists(full)) continue;
                    Safety.NoReparseChain(full);
                    if (!String.Equals(SafeHttp.HashFile(full), hash, StringComparison.OrdinalIgnoreCase) || ReplaceOwns(gameRoot, rel)) { changed.Add(rel); continue; }
                    if (others == null) others = List(gameRoot).Where(s => !SamePath(s.Folder, folder)).ToList();
                    StageInstall user = others.FirstOrDefault(s => lists(s.Record.Scripts, rel) || lists(s.Record.UsedScripts, rel));
                    if (user != null)
                    {
                        if (!lists(user.Record.Scripts, rel))
                        {
                            user.Record.UsedScripts.RemoveAll(x => String.Equals(x, rel, StringComparison.OrdinalIgnoreCase));
                            user.Record.Scripts.Add(rel); user.Record.ScriptHashes.Add(hash);
                            Json.Write(Path.Combine(user.Folder, MarkerName), user.Record);
                        }
                        continue;
                    }
                    // The stage's own content: a read-only mark does not keep it (19 Dec 2026 review).
                    if ((File.GetAttributes(full) & FileAttributes.ReadOnly) != 0) File.SetAttributes(full, File.GetAttributes(full) & ~FileAttributes.ReadOnly);
                    File.Delete(full);
                }
                catch (Exception ex)
                {
                    if (ex is OutOfMemoryException) throw;
                    Program.Log(ex);
                    if (stuck == null) throw new IOException(String.Format("Couldn't remove {0} from the game folder, so the stage stays installed: {1} Close what has the file open, then uninstall again.", rel.Replace('/', '\\'), ex.Message.TrimEnd()), ex);
                    stuck.Add(new KeyValuePair<string, string>(rel, hash)); continue;
                }
                // An empty folder of its own under autorun goes with it (autorun itself stays).
                try
                {
                    string autorun = Safety.Under(gameRoot, "reframework/autorun");
                    for (string dir = Path.GetDirectoryName(full); dir != null && dir.Length > autorun.Length && dir.StartsWith(autorun + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase); dir = Path.GetDirectoryName(dir))
                    {
                        if (Directory.EnumerateFileSystemEntries(dir).Any()) break;
                        Directory.Delete(dir);
                    }
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            }
            return changed;
        }

        // ---- Installed stages
        internal static List<StageInstall> List(string gameRoot)
        {
            var result = new List<StageInstall>();
            if (String.IsNullOrWhiteSpace(gameRoot)) return result;
            string root = Root(gameRoot);
            try
            {
                if (!Directory.Exists(root)) return result;
                foreach (string dir in Directory.EnumerateDirectories(root))
                {
                    string name = Path.GetFileName(dir);
                    if (name.StartsWith(".")) continue;
                    StageInstallRecord record = ReadRecord(dir);
                    if (record != null) result.Add(new StageInstall { Folder = Path.GetFullPath(dir), Record = record });
                }
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            return result.OrderBy(s => s.Name, StringComparer.OrdinalIgnoreCase).ToList();
        }
        private static StageInstallRecord ReadRecord(string folder)
        {
            try
            {
                string marker = Path.Combine(folder, MarkerName);
                if (!File.Exists(marker)) return null;
                Safety.NoReparse(folder);
                var r = Json.Read<StageInstallRecord>(marker);
                if (r == null || r.Format != RecordFormat) return null;
                if (r.OptionIds == null) r.OptionIds = new List<string>();
                if (r.OptionNames == null) r.OptionNames = new List<string>();
                if (r.Scripts == null) r.Scripts = new List<string>();
                if (r.ScriptHashes == null) r.ScriptHashes = new List<string>();
                if (r.Music == null) r.Music = new List<string>();
                if (r.MusicWith == null) r.MusicWith = new List<string>();
                if (r.MusicIds == null) r.MusicIds = new List<string>();
                if (r.UsedScripts == null) r.UsedScripts = new List<string>();
                return r;
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return null; }
        }
        internal static List<StageInstall> Of(string gameRoot, string source)
        {
            if (String.IsNullOrWhiteSpace(source)) return new List<StageInstall>();
            return List(gameRoot).Where(s => SamePath(s.Record.SourcePath, source)).ToList();
        }
        private static bool SamePath(string a, string b)
        {
            if (String.IsNullOrWhiteSpace(a) || String.IsNullOrWhiteSpace(b)) return false;
            try { return String.Equals(Path.GetFullPath(a), Path.GetFullPath(b), StringComparison.OrdinalIgnoreCase); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }

        // A folder or file name from a mod or option name: what Windows refuses becomes a space, runs of spaces one,
        // no dot or space at the end, at most 60 characters; "Stage mod" when nothing is left.
        internal static string FolderName(string name, string fallback)
        {
            string s = Regex.Replace(new string((name ?? "").Select(ch => ch < 32 || Path.GetInvalidFileNameChars().Contains(ch) ? ' ' : ch).ToArray()), @"\s+", " ").Trim();
            if (s.Length > 60) s = s.Substring(0, 60).Trim();
            s = s.TrimEnd('.', ' ').TrimStart('.', ' ');
            if (s.Length == 0 || Regex.IsMatch(s, @"^(con|prn|aux|nul|com[0-9]|lpt[0-9])(?:\.|$)", RegexOptions.IgnoreCase)) s = fallback;
            return s;
        }
        private static string IniValue(string s) { return Regex.Replace(s ?? "", @"[\r\n]+", " ").Trim(); }

        // Installs the ticked options as stage_mods\<mod name>\<option>\: each option's natives tree or .pak, its preview
        // picture (screenshot=) and a modinfo.ini naming it (a mod of one option is named after the mod). The same source
        // installed before is replaced in its own folder (its variant choices in the game keep their place). Everything
        // is written into a dot folder first (the loader skips those), then moved into place.
        internal static InstallResult Install(ModPackage p, IEnumerable<string> selectedIds, string gameRoot, string sevenZip, string modName)
        {
            if (p == null) throw new IOException("Open a stage mod first.");
            if (!LoaderReady(gameRoot)) throw new IOException("Extra stage needs Wael's Slots Loader in the game folder (its stage data was not found). Install it, or use Replace original.");
            List<ModComponent> options = Options(p, selectedIds);
            if (options.Count == 0) throw new IOException("Tick at least one option to install.");
            List<NativeAsset> scriptAssets = Scripts(p, selectedIds);
            string root = Root(gameRoot);
            Directory.CreateDirectory(root);
            Safety.NoReparseChain(root);
            string name = FolderName(String.IsNullOrWhiteSpace(modName) ? p.Name : modName, "Stage mod");
            List<StageInstall> mine = Of(gameRoot, p.SourcePath);
            if (mine.Count > 1) throw new IOException("More than one stage folder came from this mod. Uninstall the extra ones on the Installed page first.");
            StageInstall previous = mine.SingleOrDefault();
            string dest = previous != null ? previous.Folder : Free(root, name);
            string temp = Safety.NewFolder(root, ".stage-");
            string scratch = Safety.NewFolder(Path.GetFullPath(Path.GetTempPath()), "slm-stage-");
            string old = null, scriptNote = "";
            List<string> musicClash;
            Dictionary<ModComponent, ModComponent> musicHosts = MusicHosts(p, options, out musicClash);
            List<ModComponent> foldered = options.Where(c => !musicHosts.ContainsKey(c)).ToList();
            try
            {
                var planned = new List<PlannedFile>(); var folders = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                var infos = new List<KeyValuePair<string, ModComponent>>();
                using (var reader = new SourceReader(p.SourcePath, sevenZip))
                {
                    foreach (ModComponent c in foldered)
                    {
                        string folder = FolderName(foldered.Count == 1 ? name : c.Name, "Option");
                        for (int n = 2; !folders.Add(folder); n++) folder = FolderName((foldered.Count == 1 ? name : c.Name), "Option") + " (" + n + ")";
                        // Its music picks' files go in with its own, over its own copy of the same file.
                        List<ModComponent> picks = options.Where(x => musicHosts.ContainsKey(x) && musicHosts[x] == c).ToList();
                        var picked = new HashSet<string>(picks.SelectMany(x => x.Assets).Select(a => a.DestinationPath), StringComparer.OrdinalIgnoreCase);
                        foreach (NativeAsset a in c.Assets.Where(a => !picked.Contains(a.DestinationPath)))
                            planned.Add(new PlannedFile { Component = c, Asset = new NativeAsset { EntryPath = a.EntryPath, DestinationPath = folder + "/" + a.DestinationPath, Size = a.Size, Crc = a.Crc } });
                        foreach (ModComponent m in picks)
                            foreach (NativeAsset a in m.Assets)
                                planned.Add(new PlannedFile { Component = m, Asset = new NativeAsset { EntryPath = a.EntryPath, DestinationPath = folder + "/" + a.DestinationPath, Size = a.Size, Crc = a.Crc } });
                        foreach (NativeAsset a in c.RootAssets.Where(a => ReplaceEngine.IsModPak(a.DestinationPath)))
                            planned.Add(new PlannedFile { Component = c, Asset = new NativeAsset { EntryPath = a.EntryPath, DestinationPath = folder + "/" + Path.GetFileName(a.DestinationPath.Replace('/', '\\')), Size = a.Size, Crc = a.Crc } });
                        string picture = null; SourceEntry preview;
                        if (!String.IsNullOrEmpty(c.PreviewEntry) && reader.Entries.TryGetValue(c.PreviewEntry, out preview))
                        {
                            picture = "screenshot" + Path.GetExtension(preview.Path).ToLowerInvariant();
                            planned.Add(new PlannedFile { Component = c, Asset = new NativeAsset { EntryPath = preview.Path, DestinationPath = folder + "/" + picture, Size = preview.Size, Crc = preview.ZipChecksum ?? preview.ListedCrc } });
                        }
                        infos.Add(new KeyValuePair<string, ModComponent>(folder + "|" + (picture ?? ""), c));
                    }
                    // Scripts are read with the rest into a dot folder of the new stage folder and moved to the game below.
                    foreach (NativeAsset a in scriptAssets)
                        planned.Add(new PlannedFile { Component = options[0], Asset = new NativeAsset { EntryPath = a.EntryPath, DestinationPath = ScriptStaging + "/" + ScriptPath(a.DestinationPath), Size = a.Size, Crc = a.Crc } });
                    // A path two options both write would be one file: refused (never seen; options live in their own folders).
                    var twice = planned.GroupBy(f => f.Asset.DestinationPath, StringComparer.OrdinalIgnoreCase).FirstOrDefault(g => g.Count() > 1);
                    if (twice != null) throw new IOException("Two files of this mod would land on " + twice.Key + ".");
                    reader.CopyFiles(planned, temp, scratch);
                }
                // 25 Nov 2026 (PakModFixes.cs, the Aokigahara session): documented outdated type signatures in the copied
                // .pak files and loose scenes are moved to the game's current one, only where a game file confirms it.
                // Without readable game files (a fixture, a moved game) nothing is fixed and the install goes on.
                List<FixResult> fixes = new List<FixResult>();
                GameReference reference = null;
                try { reference = PakModFixes.Reference(gameRoot); }
                catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); }
                if (reference != null) fixes = PakModFixes.FixFolder(temp, reference);
                // 19 Dec 2026: loose textures get the mip table repairs Replace original makes (ModFixes.TextureMipCheck),
                // so the loader does not leave out a texture whose table only needs one of them.
                int textures = RepairTextures(temp);
                foreach (var info in infos)
                {
                    string[] parts = info.Key.Split('|'); ModComponent c = info.Value;
                    var ini = new StringBuilder();
                    ini.Append("name=").Append(IniValue(foldered.Count == 1 ? name : c.Name)).Append("\r\n");
                    if (!String.IsNullOrWhiteSpace(c.Author)) ini.Append("author=").Append(IniValue(c.Author)).Append("\r\n");
                    if (!String.IsNullOrWhiteSpace(c.Version)) ini.Append("version=").Append(IniValue(c.Version)).Append("\r\n");
                    if (!String.IsNullOrWhiteSpace(c.Description)) ini.Append("description=").Append(IniValue(c.Description)).Append("\r\n");
                    if (parts[1].Length > 0) ini.Append("screenshot=").Append(parts[1]).Append("\r\n");
                    ini.Append("nameAsBundle=").Append(IniValue(name)).Append("\r\n");
                    File.WriteAllText(Safety.Under(temp, parts[0] + "/modinfo.ini"), ini.ToString(), new UTF8Encoding(false));
                }
                long bytes = Directory.GetFiles(temp, "*", SearchOption.AllDirectories).Sum(f => new FileInfo(f).Length);
                var record = new StageInstallRecord { Name = name, SourcePath = Path.GetFullPath(p.SourcePath), InstalledUtc = DateTime.UtcNow.ToString("o"),
                    OptionIds = options.Select(c => c.Id).ToList(), OptionNames = options.Select(c => c.Name).ToList(), Files = planned.Count, Bytes = bytes,
                    Music = options.Where(musicHosts.ContainsKey).Select(c => c.Name).ToList(), MusicWith = options.Where(musicHosts.ContainsKey).Select(c => musicHosts[c].Name).ToList(),
                    MusicIds = options.Where(musicHosts.ContainsKey).Select(c => c.Id).ToList() };
                // What happens to each script: written (new, or this install's own from before, unchanged), already there
                // with the same content (used, not ours), or a different file there (kept, not ours). 19 Dec 2026 (review):
                // a different file that is another installed stage's own script (an older version of this mod under another
                // archive name) is used as it is too, so it stays when that stage goes; installing again then writes ours.
                var writes = new List<KeyValuePair<string, string>>(); var kept = new List<string>(); var used = new List<string>();
                var keptFrom = new List<KeyValuePair<string, string>>(); var leftChanged = new List<string>(); int written = 0;
                StageInstallRecord before = previous != null ? previous.Record : null;
                string staging = Safety.Under(temp, ScriptStaging);
                foreach (NativeAsset a in scriptAssets)
                {
                    string rel = ScriptPath(a.DestinationPath);
                    string source = Safety.Under(staging, rel), target = Safety.Under(gameRoot, rel), hash = SafeHttp.HashFile(source);
                    if (File.Exists(target))
                    {
                        Safety.NoReparseChain(target);
                        string now = SafeHttp.HashFile(target);
                        int recorded = before == null ? -1 : before.Scripts.FindIndex(x => String.Equals(x, rel, StringComparison.OrdinalIgnoreCase));
                        bool ours = recorded >= 0 && recorded < before.ScriptHashes.Count && String.Equals(before.ScriptHashes[recorded], now, StringComparison.OrdinalIgnoreCase) && !ReplaceOwns(gameRoot, rel);
                        if (!ours)
                        {
                            StageInstall owner = String.Equals(now, hash, StringComparison.OrdinalIgnoreCase) ? null : OwnerOf(gameRoot, rel, now, previous == null ? null : previous.Folder);
                            bool changedOwn = recorded >= 0 && (recorded >= before.ScriptHashes.Count || !String.Equals(before.ScriptHashes[recorded], now, StringComparison.OrdinalIgnoreCase));
                            if (String.Equals(now, hash, StringComparison.OrdinalIgnoreCase)) used.Add(rel);
                            else if (changedOwn) { }   // this stage's own script, changed since: the update leaves it and says so (RemoveScripts)
                            else if (owner != null) { used.Add(rel); keptFrom.Add(new KeyValuePair<string, string>(rel, owner.Name)); }
                            else kept.Add(rel);
                            continue;
                        }
                    }
                    writes.Add(new KeyValuePair<string, string>(rel, hash));
                }
                record.UsedScripts = used;
                Json.Write(Path.Combine(temp, MarkerName), record);
                OperationContext.ThrowIfCancellationRequested();
                using (OperationContext.NonCancellable())
                {
                    if (previous != null && Directory.Exists(dest))
                    {
                        if (ReadRecord(dest) == null) throw new IOException(Path.GetFileName(dest) + " in stage_mods is no longer the Manager's. Rename it first.");
                        old = Safety.Under(root, ".old-" + Guid.NewGuid().ToString("N").Substring(0, 8));
                        Installer.MoveDirectory(dest, old);
                    }
                    // The staged scripts leave the folder before it moves into place (the loader never sees them).
                    string scriptsTemp = null;
                    if (Directory.Exists(staging)) { scriptsTemp = Safety.NewFolder(root, ".scripts-"); Directory.Delete(scriptsTemp); Directory.Move(staging, scriptsTemp); }
                    try
                    {
                        try { Installer.MoveDirectory(temp, dest); }
                        catch { if (old != null && !Directory.Exists(dest)) { Installer.MoveDirectory(old, dest); old = null; } throw; }
                        temp = null;
                        // An update: the scripts of the last install that this one no longer writes go (if unchanged). One
                        // that can't be removed stays listed in the new record, so a later uninstall still removes it.
                        if (before != null)
                        {
                            var stuck = new List<KeyValuePair<string, string>>();
                            leftChanged = RemoveScripts(gameRoot, before, writes.Select(w => w.Key).ToList(), dest, stuck);
                            foreach (var left in stuck) { record.Scripts.Add(left.Key); record.ScriptHashes.Add(left.Value); }
                        }
                        foreach (var w in writes)
                        {
                            string target = Safety.Under(gameRoot, w.Key);
                            try
                            {
                                Directory.CreateDirectory(Path.GetDirectoryName(target));
                                Safety.NoReparseChain(Path.GetDirectoryName(target));
                                File.Copy(Safety.Under(scriptsTemp, w.Key), target, true);
                                record.Scripts.Add(w.Key); record.ScriptHashes.Add(w.Value); written++;
                            }
                            catch (Exception ex)
                            {
                                if (ex is OutOfMemoryException) throw; Program.Log(ex); kept.Add(w.Key);
                                // The last install's own script still in place (the copy failed): it stays this stage's.
                                int b = before == null ? -1 : before.Scripts.FindIndex(x => String.Equals(x, w.Key, StringComparison.OrdinalIgnoreCase));
                                try
                                {
                                    if (b >= 0 && b < before.ScriptHashes.Count && File.Exists(target) && String.Equals(SafeHttp.HashFile(target), before.ScriptHashes[b], StringComparison.OrdinalIgnoreCase))
                                    { record.Scripts.Add(w.Key); record.ScriptHashes.Add(before.ScriptHashes[b]); }
                                }
                                catch (Exception again) { if (again is OutOfMemoryException) throw; Program.Log(again); }
                            }
                        }
                        if (record.Scripts.Count > 0 || record.UsedScripts.Count > 0) Json.Write(Path.Combine(dest, MarkerName), record);
                    }
                    finally { if (scriptsTemp != null) try { Safety.DeleteGenerated(scriptsTemp, root); } catch (Exception ex) { Program.Log(ex); } }
                }
                scriptNote = ScriptNote(written, kept, keptFrom)
                    + String.Concat(leftChanged.Select(c => " " + String.Format("Left {0} in the game folder: it changed after the install.", c.Replace('/', '\\'))));
                scriptNote = String.Concat(options.Where(musicHosts.ContainsKey).Select(m => String.Format(" {0} goes in with {1}, so it plays on that stage.", m.Name, musicHosts[m].Name)))
                    + String.Concat(musicClash) + scriptNote;
                string what = foldered.Count == 1 ? "1 variant" : foldered.Count + " variants";
                string fixNote = String.Concat(fixes.Where(x => x.Changed || x.Warning).Select(x => " " + x.Message.TrimEnd('.') + "."));
                if (textures > 0) fixNote += " " + (textures == 1 ? "Repaired the mip table of 1 texture." : String.Format("Repaired the mip tables of {0} textures.", textures));
                return new InstallResult { Folder = dest, FileCount = planned.Count, Bytes = bytes, PartsNote = (fixNote + scriptNote).Trim(),
                    Message = String.Format(previous != null ? "Updated {0} as an extra stage ({1})." : "Installed {0} as an extra stage ({1}).", name, what) + fixNote + scriptNote + " Restart SF6, then pick it with UP / DOWN on the stage select." };
            }
            finally
            {
                if (temp != null) try { Safety.DeleteGenerated(temp, root); } catch (Exception ex) { Program.Log(ex); }
                if (old != null) try { Safety.DeleteGenerated(old, root); } catch (Exception ex) { Program.Log(ex); }
                try { Safety.DeleteGenerated(scratch, Path.GetFullPath(Path.GetTempPath())); } catch { }
            }
        }
        private const string ScriptStaging = ".scripts";
        private static int RepairTextures(string folder)
        {
            int count = 0;
            foreach (string file in Directory.EnumerateFiles(folder, "*", SearchOption.AllDirectories).Where(f => Regex.IsMatch(Path.GetFileName(f), @"\.tex\.\d+$", RegexOptions.IgnoreCase)).ToList())
            {
                OperationContext.ThrowIfCancellationRequested();
                List<FixResult> quick;
                if (ModFixes.TextureFileOk(file, out quick)) continue;   // nothing to repair (header only)
                byte[] data = File.ReadAllBytes(file);
                int repaired; ModFixes.TextureMipCheck(data, true, out repaired);
                if (repaired > 0) { File.WriteAllBytes(file, data); count++; }
            }
            return count;
        }
        // " Added its REFramework script to reframework\autorun." and the scripts kept as they were, each its own sentence.
        private static string ScriptNote(int written, List<string> kept, List<KeyValuePair<string, string>> keptFrom)
        {
            var b = new StringBuilder();
            if (written == 1) b.Append(" Added its REFramework script to reframework\\autorun.");
            else if (written > 1) b.Append(String.Format(" Added its {0} REFramework scripts to reframework\\autorun.", written));
            foreach (string k in kept.Distinct(StringComparer.OrdinalIgnoreCase))
                b.Append(String.Format(" Kept the {0} already in the game folder: another mod's file, so it was not replaced.", k.Replace('/', '\\')));
            foreach (var k in keptFrom)
                b.Append(" " + String.Format("Kept the {0} of the installed stage {1}: uninstall that stage, then install this one again to use its own version.", k.Key.Replace('/', '\\'), k.Value));
            return b.ToString();
        }
        private static string Free(string root, string name)
        {
            for (int n = 1; n < 100; n++)
            {
                string candidate = Safety.Under(root, n == 1 ? name : name + " (" + n + ")");
                if (!Directory.Exists(candidate) && !File.Exists(candidate)) return candidate;
            }
            throw new IOException("stage_mods already has many folders named " + name + ".");
        }

        // Deletes one folder the Manager made (its record must still be there). Nothing else in stage_mods changes.
        internal static string Uninstall(string gameRoot, string folder)
        {
            string root = Root(gameRoot);
            string full = Path.GetFullPath(folder);
            if (!String.Equals(Path.GetDirectoryName(full.TrimEnd(Path.DirectorySeparatorChar)), Path.GetFullPath(root).TrimEnd(Path.DirectorySeparatorChar), StringComparison.OrdinalIgnoreCase))
                throw new IOException("That folder is not in the game's stage_mods folder.");
            if (!Directory.Exists(full)) return "It was already gone.";
            StageInstallRecord record = ReadRecord(full);
            if (record == null) throw new IOException(Path.GetFileName(full) + " was not installed by the Manager, so it is left as it is.");
            List<string> changed = RemoveScripts(gameRoot, record, null, full, null);
            Safety.DeleteGenerated(full, root);
            return String.Join(" ", changed.Select(c => String.Format("Left {0} in the game folder: it changed after the install.", c.Replace('/', '\\'))));
        }
    }
}
