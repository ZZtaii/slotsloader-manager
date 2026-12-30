using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

namespace SlotsInstaller
{
    // The game's PAKs: base, DLC (both may be invalidated) and patch PAKs (never modified).
    internal sealed class GamePaks
    {
        internal PakIndex Base;
        internal List<PakIndex> Dlc = new List<PakIndex>();
        internal List<PakIndex> Patches = new List<PakIndex>();
        internal IEnumerable<PakIndex> Writable { get { if (Base != null) yield return Base; foreach (var p in Dlc) yield return p; } }

        internal static GamePaks Load(string gameRoot, bool refreshWritable = false)
        {
            var paks = new GamePaks();
            paks.gameRoot = gameRoot;
            paks.LoaderRebuilds = LoaderCostumePak.Rebuilds(gameRoot);
            string basePath = Path.Combine(gameRoot, "re_chunk_000.pak");
            if (File.Exists(basePath)) paks.Base = Cached(basePath, refreshWritable);
            string dlc = Path.Combine(gameRoot, "dlc");
            if (Directory.Exists(dlc)) foreach (string f in Directory.GetFiles(dlc, "*.pak").OrderBy(x => x, StringComparer.OrdinalIgnoreCase)) paks.Dlc.Add(Cached(f, refreshWritable));
            // 2.5.6: a patch PAK that can't be read (a PAK mod's, say) is skipped, never a reason every change fails.
            if (Directory.Exists(gameRoot))
                foreach (string f in Directory.GetFiles(gameRoot, "re_chunk_000.pak.patch_*.pak").OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
                    // Patch numbers are reused. A copied replacement can preserve both size and timestamp.
                    try { paks.Patches.Add(PakIndex.Open(f)); }
                    catch (Exception ex) { if (!(ex is IOException || ex is InvalidDataException || ex is UnauthorizedAccessException)) throw; Program.LogLine("Unreadable patch PAK skipped: " + Path.GetFileName(f) + " (" + ex.Message + ")"); }
            return paks;
        }

        private static readonly object cacheLock = new object();
        private static readonly Dictionary<string, PakIndex> cache = new Dictionary<string, PakIndex>(StringComparer.OrdinalIgnoreCase);
        internal static PakIndex Cached(string path, bool refresh = false)
        {
            var info = new FileInfo(path);
            string key = Path.GetFullPath(path);
            lock (cacheLock)
            {
                PakIndex found;
                if (!refresh && cache.TryGetValue(key, out found) && found.Length == info.Length && found.LastWriteUtc == info.LastWriteTimeUtc) return found;
            }
            PakIndex index = PakIndex.Open(path);
            lock (cacheLock) { if (cache.Count > 16) cache.Clear(); cache[key] = index; }
            return index;
        }
        internal static void Forget(string path) { lock (cacheLock) cache.Remove(Path.GetFullPath(path)); }

        // Rows in base/DLC PAKs whose (non-zero) hash is this path's hash.
        internal List<KeyValuePair<PakIndex, int>> Rows(string relativePath)
        {
            ulong h = PakHash.PathHash(relativePath);
            var rows = new List<KeyValuePair<PakIndex, int>>();
            foreach (PakIndex p in Writable) foreach (int i in p.Find(h)) rows.Add(new KeyValuePair<PakIndex, int>(p, i));
            return rows;
        }
        // 2.5.7: the Manager's own PAK mods (patch PAKs it installed) are not the game's patch PAKs: a replacement of a file
        // one of them also holds is an overlap between two mods (the PAK mod wins in game), never a reason to refuse.
        private readonly Dictionary<string, DeployedFile> deployedPaks = new Dictionary<string, DeployedFile>(StringComparer.OrdinalIgnoreCase);
        private readonly Dictionary<PakIndex, bool> verifiedPaks = new Dictionary<PakIndex, bool>();
        internal void SetModPaks(ReplaceState state)
        {
            foreach (DeployedFile d in state.Deployed.Where(d => ReplaceEngine.IsPatchPakPath(d.Path)))
            {
                ReplaceMod owner = state.Find(d.Owner);
                if (owner != null && owner.Enabled && owner.Files.Any(f => String.Equals(f.Path, d.Path, StringComparison.OrdinalIgnoreCase) && f.Sha256 == d.Sha256))
                    deployedPaks[d.Path] = d;
            }
        }
        internal DeployedFile ModPakOwner(PakIndex pak)
        {
            DeployedFile d;
            if (!deployedPaks.TryGetValue(Path.GetFileName(pak.Path), out d) || d.Size != pak.Length) return null;
            bool verified;
            if (!verifiedPaks.TryGetValue(pak, out verified))
                verifiedPaks[pak] = verified = ReplaceEngine.Sha(pak.Path) == d.Sha256;
            return verified ? d : null;
        }
        internal PakIndex ModPakContaining(string relativePath)
        {
            ulong h = PakHash.PathHash(relativePath);
            return Patches.FirstOrDefault(p => p.Contains(h) && ModPakOwner(p) != null);
        }
        // 1.0.18: Slotsloader's own costume PAK (its marker, as the loader recognises it; LoaderCostumePak) is not a
        // patch PAK the game was given: with the loader installed it is built again at SF6 start from the extra
        // outfits and the game folder, so whatever it holds now is never a reason to refuse a replacement. It held
        // an outfit's copy of a shared path (Sakura as Ryu's DriveTech mesh, 04/11) after that outfit was
        // uninstalled, and for as long as the outfit and a replacement of that path were both installed; every
        // change of such a replacement was refused. Slotsloader 1.10.9 leaves such a path to the replacement's
        // loose file and rebuilds when it changes (loader_core.cpp add_unrelocated_dependencies). Without the
        // loader nothing rebuilds it (an orphan PAK, or the loader incomplete: LoaderCostumePak.Rebuilds), and it is a
        // patch PAK like any other. What Slotsloader writes for itself (SlotOwned: the slot tables, its slot scenes and
        // slot folders) stays refused: its copy always wins while it has extra outfits, and a turned-off table row would
        // leave the loader without the game's own table to build from.
        internal bool LoaderRebuilds;
        private string gameRoot;
        private List<string> slotFolders;
        private static readonly ulong CostumeMarkerHash = PakHash.PathHash(LoaderCostumePak.CostumeMarker), StageMarkerHash = PakHash.PathHash(LoaderCostumePak.StageMarker);
        internal bool IsLoaderCache(PakIndex p) { return LoaderRebuilds && p.Contains(CostumeMarkerHash) && !p.Contains(StageMarkerHash) && ModPakOwner(p) == null; }
        internal bool SlotOwned(string relativePath)
        {
            if (LoaderCostumePak.IsSlotTable(relativePath) || LoaderCostumePak.IsCostumeScene(relativePath)) return true;
            if (slotFolders == null) slotFolders = LoaderCostumePak.SlotFolders(gameRoot);
            string p = PakHash.Normalize(relativePath ?? "").TrimStart('/');
            return slotFolders.Any(f => p.StartsWith(f, StringComparison.OrdinalIgnoreCase));
        }
        internal PakIndex LoaderCacheContaining(string relativePath)
        {
            ulong h = PakHash.PathHash(relativePath);
            PakIndex cache = Patches.FirstOrDefault(p => p.Contains(h) && IsLoaderCache(p));
            return cache == null || SlotOwned(relativePath) ? null : cache;
        }
        internal PakIndex PatchContaining(string relativePath)
        {
            ulong h = PakHash.PathHash(relativePath);
            return Patches.FirstOrDefault(p => p.Contains(h) && ModPakOwner(p) == null && (!IsLoaderCache(p) || SlotOwned(relativePath)));
        }
        internal bool Vanilla(string relativePath) { ulong h = PakHash.PathHash(relativePath); return Writable.Any(p => p.Contains(h)); }
    }

    internal sealed partial class ReplaceEngine
    {
        internal readonly string GameRoot, DataDir;
        internal readonly ReplaceSettings Settings;
        internal AppConfig SourceConfig;
        internal Func<FluffyInstalls> FluffyProvider;
        // Test hooks: simulate a crash after N completed steps (no in-process rollback).
        internal static int CrashAfterStep = -1;
        internal static Action BeforeArchivePayloads;   // 1.0.16 checks: a game file changing after Reconcile read it
        internal sealed class SimulatedCrashException : Exception { internal SimulatedCrashException() : base("Simulated crash for a recovery test.") { } }

        internal ReplaceEngine(string gameRoot, string dataDir, ReplaceSettings settings)
        {
            GameRoot = Path.GetFullPath(gameRoot).TrimEnd(Path.DirectorySeparatorChar);
            DataDir = Path.GetFullPath(dataDir);
            Settings = settings ?? new ReplaceSettings();
        }

        internal static ReplaceEngine ForConfig(AppConfig config)
        {
            var settings = ReplaceSettings.Load();
            var engine = new ReplaceEngine(config.GameRoot, AppConfig.DataDir, settings);
            engine.SourceConfig = config;
            engine.FluffyProvider = delegate { return FluffyInstalls.Load(FluffyInstalls.DetectRoots(config.Libraries, settings.FluffyRoots)); };
            return engine;
        }

        internal string StatePath { get { return Path.Combine(DataDir, "replace-state.json"); } }
        internal string JournalPath { get { return Path.Combine(DataDir, "replace-journal.json"); } }
        internal string BackupDir { get { return Path.Combine(DataDir, "replace-backups"); } }
        internal string PakBackupDir { get { return Path.Combine(DataDir, "pak-backups"); } }
        internal string ConfigBackupDir { get { return Path.Combine(DataDir, "refw-config-backups"); } }
        internal string StoreRoot(ReplaceState state) { return !String.IsNullOrEmpty(state.StoreRoot) && state.Mods.Count > 0 ? state.StoreRoot : Settings.StoreRoot(DataDir); }
        internal string GamePath(string relative) { return Safety.Under(GameRoot, relative); }

        internal FluffyInstalls Fluffy() { return FluffyProvider == null ? new FluffyInstalls() : FluffyProvider(); }

        // ---- State
        internal ReplaceState LoadState() { RelocationReport report; return LoadState(out report); }
        internal ReplaceState LoadState(out RelocationReport relocation)
        {
            relocation = new RelocationReport(DataDir);
            if (!StateFileExists()) return new ReplaceState { GameRoot = GameRoot };
            ReplaceState s = ReadState(StatePath);   // 2.4.2: shared with a concurrent commit (ReplaceEngineRecovery.cs)
            if (s == null || s.Format != "sf6-replace-state-v1") throw new IOException("replace-state.json is unreadable. Move it aside only if you know the game files are clean.");
            if (Loaded(s, ref relocation)) return s;   // 1.8 (ReplaceReadOnce.cs)
            if (s.Mods == null) s.Mods = new List<ReplaceMod>(); if (s.Deployed == null) s.Deployed = new List<DeployedFile>();
            if (s.Originals == null) s.Originals = new List<OriginalBackup>(); if (s.Paks == null) s.Paks = new List<PakStamp>(); if (s.CreatedDirs == null) s.CreatedDirs = new List<string>();
            if (s.KeptChanged == null) s.KeptChanged = new List<string>();
            if (s.Released == null) s.Released = new List<ReleasedFile>(); if (s.ForeignCopies == null) s.ForeignCopies = new List<ForeignCopy>();
            if (s.PreviousStoreRoots == null) s.PreviousStoreRoots = new List<string>();
            if ((s.Mods.Count > 0 || s.Deployed.Count > 0) && !String.Equals(Path.GetFullPath(s.GameRoot ?? "").TrimEnd(Path.DirectorySeparatorChar), GameRoot, StringComparison.OrdinalIgnoreCase))
                throw new IOException("Replacements are recorded for another game folder (" + s.GameRoot + "). Switch Settings back to that folder and restore it first.");
            s.GameRoot = GameRoot;
            relocation = RelocateState(s);
            return Noted(s, relocation);
        }

        // ---- Relocation (2.1.0): the app folder may move with its Data (see DataRelocation).
        // Recorded backups and the default store are read from the current Data folder when their
        // recorded location is gone; the corrected paths are saved by the next state write.
        private RelocationReport RelocateState(ReplaceState s)
        {
            var report = new RelocationReport(DataDir);
            // An empty record keeps its store path although no store folder may exist: not "missing".
            var quiet = new RelocationReport(DataDir);
            s.StoreRoot = DataRelocation.Rebase(s.StoreRoot, DataDir, s.Mods.Count > 0 ? report : quiet, GameRoot);
            report.AddRebased(quiet);
            s.PreviousStoreRoots = s.PreviousStoreRoots.Select(r => DataRelocation.Rebase(r, DataDir, null, GameRoot)).ToList();   // 2.4.2, informational
            foreach (OriginalBackup o in s.Originals) o.Backup = DataRelocation.Rebase(o.Backup, DataDir, report, GameRoot);
            foreach (ReleasedFile r in s.Released) if (r.Original != null) r.Original.Backup = DataRelocation.Rebase(r.Original.Backup, DataDir, report, GameRoot);
            foreach (ForeignCopy c in s.ForeignCopies) c.Copy = DataRelocation.Rebase(c.Copy, DataDir, report, GameRoot);
            foreach (PakStamp p in s.Paks) p.Backup = DataRelocation.Rebase(p.Backup, DataDir, report, GameRoot);
            if (s.BaseAtInstall != null) s.BaseAtInstall.Backup = DataRelocation.Rebase(s.BaseAtInstall.Backup, DataDir, report, GameRoot);
            DataRelocation.Log(report, StatePath);
            return report;
        }

        // Journal sources (stored copies, original backups) and the paths it creates or cleans up.
        // Targets that do not exist yet (a removed copy's .removed folder) follow their parent folder.
        private void RelocateJournal(ReplaceJournal j)
        {
            var report = new RelocationReport(DataDir);
            var quiet = new RelocationReport(DataDir);
            foreach (JournalOp op in j.Ops ?? new List<JournalOp>())
            {
                op.BeforeSource = DataRelocation.Rebase(op.BeforeSource, DataDir, report, GameRoot);
                op.AfterSource = DataRelocation.Rebase(op.AfterSource, DataDir, report, GameRoot);
            }
            j.CreatedPaths = (j.CreatedPaths ?? new List<string>()).Select(p => DataRelocation.RebaseTarget(p, DataDir, quiet, GameRoot)).ToList();
            j.CleanupAfterCommit = (j.CleanupAfterCommit ?? new List<string>()).Select(p => DataRelocation.RebaseTarget(p, DataDir, quiet, GameRoot)).ToList();
            foreach (TrashMove move in j.TrashAfterCommit ?? new List<TrashMove>())
            {
                move.From = DataRelocation.RebaseTarget(move.From, DataDir, quiet, GameRoot);
                move.To = DataRelocation.RebaseTarget(move.To, DataDir, quiet, GameRoot);
            }
            report.AddRebased(quiet);
            DataRelocation.Log(report, JournalPath);
        }

        // Saves rebased paths right away: replace-state.json, pak-backups\*.json and a custom store
        // location that was inside the moved Data folder. Only Data records are written, under the
        // game lock; a pending journal is left to Recover(). Returns a message, or null when nothing moved.
        internal string PersistRelocation()
        {
            if (!RelocationPending()) return null;
            using (ReadFresh())
            using (Lock())
            {
                if (JournalPending) return null;
                int saved = 0; var roots = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                if (File.Exists(StatePath))
                {
                    RelocationReport report; ReplaceState s = LoadState(out report);
                    if (report.Rebased > 0) { DurableFile.WriteJson(StatePath, s); saved += report.Rebased; roots.UnionWith(report.OldRoots); }
                }
                if (Directory.Exists(PakBackupDir))
                    foreach (string meta in Directory.GetFiles(PakBackupDir, "*.json"))
                    {
                        try
                        {
                            PakStamp stamp = Json.Read<PakStamp>(meta);
                            if (stamp == null) continue;
                            var report = new RelocationReport(DataDir);
                            string backup = DataRelocation.Rebase(stamp.Backup, DataDir, report, GameRoot);
                            if (report.Rebased == 0) continue;
                            stamp.Backup = backup; DurableFile.WriteJson(meta, stamp); saved++; roots.UnionWith(report.OldRoots);
                        }
                        catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
                    }
                if (Settings.Relocated && String.Equals(DataRelocation.Normalize(DataDir), DataRelocation.Normalize(AppConfig.DataDir), StringComparison.OrdinalIgnoreCase))
                {
                    // Saved from a fresh read: in-memory overrides (the CLI's --method) are not persisted.
                    ReplaceSettings stored = ReplaceSettings.Load();
                    if (stored.Relocated) { stored.Save(); saved++; }
                    Settings.Relocated = false;
                }
                if (saved == 0) return null;
                string message = "Manager folder moved: " + ReplacePlanner.N(saved, "recorded path") + " updated to " + DataDir + (roots.Count > 0 ? " (from " + String.Join(", ", roots) + ")" : "") + ".";
                DataRelocation.WriteLog(DataDir, "Relocation saved: " + message);
                return message;
            }
        }

        // Lock-free pre-check: does any record still name a moved Data folder?
        private bool RelocationPending()
        {
            if (JournalPending) return false;
            if (Settings.Relocated) return true;
            try
            {
                if (File.Exists(StatePath)) { RelocationReport report; LoadState(out report); if (report.Rebased > 0) return true; }
                if (Directory.Exists(PakBackupDir))
                    foreach (string meta in Directory.GetFiles(PakBackupDir, "*.json"))
                    {
                        PakStamp stamp = Json.Read<PakStamp>(meta);
                        var report = new RelocationReport(DataDir);
                        if (stamp != null) DataRelocation.Rebase(stamp.Backup, DataDir, report, GameRoot);
                        if (report.Rebased > 0) return true;
                    }
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; }   // unreadable records are reported by their own readers
            return false;
        }

        private ReplaceState Clone(ReplaceState s) { return Json.Serializer().Deserialize<ReplaceState>(Json.Serializer().Serialize(s)); }

        internal string CurrentMethod(ReplaceState state)
        {
            if (state.Mods.Count > 0 || state.Deployed.Count > 0) return String.IsNullOrEmpty(state.Method) ? ReplaceMethods.Pak : state.Method;
            return DesiredMethod();
        }
        internal string DesiredMethod()
        {
            if (Settings.Method == ReplaceMethods.Loose || Settings.Method == ReplaceMethods.Pak) return Settings.Method;
            // 2.4.1: Automatic picks the method that works now: the loose file loader only when it is on; otherwise the
            // Fluffy PAK method, which invalidates the PAK entries so SF6 reads the loose files without the loader.
            // (2.4.0 picked loose whenever REFramework was installed, so with the loader off the game ignored them.)
            string detail;
            return ToolStatus.Detect(GameRoot).ReFramework && LooseLoader.State(GameRoot, out detail) == LooseLoaderState.Enabled ? ReplaceMethods.Loose : ReplaceMethods.Pak;
        }

        // ---- Locking
        internal IDisposable Lock()
        {
            IDisposable held = TryLock();
            if (held == null) throw new IOException("Another Manager task is changing the game folder. Try again when it finishes.");
            return held;
        }
        private IDisposable TryLock()
        {
            if (LinuxPlatform.IsLinux) { LinuxPlatform.Status(); LinuxPlatform.CanonicalRoot(GameRoot, "game"); }
            Mutex data = TryMutex("data", DataDir.TrimEnd(Path.DirectorySeparatorChar));
            if (data == null) return null;
            try
            {
                Mutex game = TryMutex("game", GameRoot);
                if (game == null) return null;
                var held = new Releaser(data, game);
                data = null;  // ownership transferred to the releaser
                Interlocked.Increment(ref activeLocks);
                return held;
            }
            finally { if (data != null) { data.ReleaseMutex(); data.Dispose(); } }
        }
        private static Mutex TryMutex(string scope, string path)
        {
            string key;
            using (var sha = FastHash.Sha256()) key = BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(path.ToUpperInvariant()))).Replace("-", "");
            var mutex = new Mutex(false, "Local\\SF6SlotsInstaller-" + scope + "-" + key);
            bool acquired;
            try { acquired = mutex.WaitOne(0); } catch (AbandonedMutexException) { acquired = true; }
            if (!acquired) { mutex.Dispose(); return null; }
            return mutex;
        }
        // 2.3.0: game locks held in this process (the portrait reader waits while a change runs).
        private static int activeLocks;
        internal static int ActiveLocks { get { return Thread.VolatileRead(ref activeLocks); } }
        private sealed class Releaser : IDisposable
        {
            private Mutex data, game;
            internal Releaser(Mutex data, Mutex game) { this.data = data; this.game = game; }
            public void Dispose()
            {
                if (game == null) return;
                game.ReleaseMutex(); game.Dispose(); game = null;
                data.ReleaseMutex(); data.Dispose(); data = null;
                Interlocked.Decrement(ref activeLocks);
            }
        }

        // ---- Hash helpers
        internal static string Sha(string file)
        {
            using (var sha = FastHash.Sha256())
            using (var s = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete, 1 << 16))
                return BitConverter.ToString(sha.ComputeHash(s)).Replace("-", "").ToLowerInvariant();
        }
        internal static string Sha(byte[] data) { using (var sha = FastHash.Sha256()) return BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "").ToLowerInvariant(); }
        private static string ShaOrNull(string file) { return File.Exists(file) ? Sha(file) : null; }
        private static string Hex(byte[] b) { return BitConverter.ToString(b).Replace("-", ""); }
        private static byte[] Unhex(string s) { var b = new byte[s.Length / 2]; for (int i = 0; i < b.Length; i++) b[i] = Convert.ToByte(s.Substring(2 * i, 2), 16); return b; }
        private static readonly byte[] Zero8 = new byte[8];
        private HashSet<string> removableDirs = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        private bool deferRenames;

        // ---- Recovery
        // Completes or rolls back an interrupted operation. Returns a message, or null when none was pending.
        internal string Recover(bool deferIfBusy = false)
        {
            if (!File.Exists(JournalPath)) return null;
            using (IDisposable held = deferIfBusy ? TryLock() : Lock())
            {
                if (held == null || !File.Exists(JournalPath)) return null;
                return RecoverLocked();
            }
        }
        private string RecoverLocked()
        {
            LinuxPlatform.RequireClosed("recover an interrupted change");
            ReplaceJournal journal = ReadJsonShared<ReplaceJournal>(JournalPath);
            if (journal == null || journal.Format != "sf6-replace-journal-v1") throw new IOException("The replacement journal is unreadable: " + JournalPath + ". Nothing was changed; inspect it before continuing.");
            RequireJournalGame(journal);
            RelocateJournal(journal);
            ReplaceState state = LoadState();
            if (state.Generation >= journal.NewGeneration)
            {
                Cleanup(journal.CleanupAfterCommit);
                string trash = FinishTrash(journal.TrashAfterCommit);
                File.Delete(JournalPath);
                RecordRecovery(journal, true);
                return "Interrupted change '" + journal.Description + "' had finished; leftovers cleaned up." + (trash == null ? "" : " " + trash);
            }
            removableDirs = new HashSet<string>(state.CreatedDirs, StringComparer.OrdinalIgnoreCase);
            Rollback(journal);
            File.Delete(JournalPath);
            RecordRecovery(journal, false);
            return "Interrupted change '" + journal.Description + "' rolled back; game files match the last saved state.";
        }

        private void RequireJournalGame(ReplaceJournal journal)
        {
            string owner = journal.GameRoot;
            if (String.IsNullOrEmpty(owner) && StateFileExists())
            {
                // Old journals did not store the game root. An active pre-change state pins its
                // game, as does the state actually committed by this journal. An empty prior state does not.
                var saved = ReadJsonShared<ReplaceState>(StatePath);
                if (saved != null && saved.Format == "sf6-replace-state-v1" &&
                    (saved.Generation == journal.NewGeneration || (saved.Mods != null && saved.Mods.Count > 0) || (saved.Deployed != null && saved.Deployed.Count > 0)))
                    owner = saved.GameRoot;
            }
            if (String.IsNullOrEmpty(owner))
                throw new IOException("This older replacement journal does not identify its game folder. Recovery needs a verified game folder for " + JournalPath + ". The journal was kept.");
            if (!String.Equals(Path.GetFullPath(owner).TrimEnd(Path.DirectorySeparatorChar), GameRoot, StringComparison.OrdinalIgnoreCase))
                throw new IOException("The interrupted replacement belongs to " + owner + ". Select that game folder to recover it.");
        }

        internal bool JournalPending { get { return File.Exists(JournalPath); } }
        private bool PendingJournalTouchesPak()
        {
            if (!JournalPending) return false;
            try { ReplaceJournal j = ReadJsonShared<ReplaceJournal>(JournalPath); return j == null || j.Ops == null || j.Ops.Any(o => o.Kind == "pak"); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return true; }
        }

        private void Rollback(ReplaceJournal journal)
        {
            var errors = new List<string>();
            foreach (string d in journal.CreatedDirs ?? new List<string>()) removableDirs.Add(d);
            for (int i = journal.Ops.Count - 1; i >= 0; i--)
            {
                try { Undo(journal.Ops[i]); }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; errors.Add(ex.Message); }
            }
            if (errors.Count > 0) throw new IOException("Rolling back '" + journal.Description + "' could not restore everything: " + String.Join(" ", errors) + " The journal is kept in " + JournalPath + "; the Manager retries at next start.");
            foreach (string created in journal.CreatedPaths.AsEnumerable().Reverse()) DeleteCreated(created);
        }

        private void DeleteCreated(string path)
        {
            try
            {
                if (!IsUnder(path, DataDir) && !IsUnder(path, Settings.StoreRoot(DataDir)) && !IsStorePath(path)) return;
                if (File.Exists(path)) File.Delete(path);
                else if (Directory.Exists(path)) Directory.Delete(path, true);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
        }
        private bool IsStorePath(string path)
        {
            try { ReplaceState s = File.Exists(StatePath) ? LoadState() : null; return s != null && !String.IsNullOrEmpty(s.StoreRoot) && IsUnder(path, s.StoreRoot); } catch { return false; }
        }
        private static bool IsUnder(string path, string root)
        {
            if (String.IsNullOrEmpty(path) || String.IsNullOrEmpty(root)) return false;
            string r = Path.GetFullPath(root).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            return Path.GetFullPath(path).StartsWith(r, StringComparison.OrdinalIgnoreCase);
        }
        private void Cleanup(IEnumerable<string> paths) { foreach (string p in paths ?? new string[0]) DeleteCreated(p); }

        // ---- Operations (forward / undo; both idempotent)
        private void Do(JournalOp op)
        {
            if (op.Kind == "file") SetFile(op.Path, op.BeforeSha, op.AfterSha, op.AfterSource);
            else if (op.Kind == "move") Move(op.Path, op.Target);
            else if (op.Kind == "pak") WriteRows(op, false);
            else throw new IOException("Unknown journal operation " + op.Kind);
        }
        private void Undo(JournalOp op)
        {
            if (op.Kind == "file") SetFile(op.Path, op.AfterSha, op.BeforeSha, op.BeforeSource);
            else if (op.Kind == "move") Move(op.Target, op.Path);
            else if (op.Kind == "pak") WriteRows(op, true);
        }

        private void SetFile(string relative, string fromSha, string toSha, string toSource)
        {
            string full = GamePath(relative);
            Safety.NoReparseChain(full);
            string now = CurrentSha(relative, full);
            if (now == toSha) return;
            if (now != fromSha) throw new IOException(relative + " changed outside this operation; left as it is.");
            if (IsPatchPakPath(relative)) DropLoaderUndo(full);   // ReplacePakMods.cs: never a stale loader undo over this PAK
            if (toSha == null)
            {
                // 2.5.6: a PAK mod's patch PAK below another one becomes an empty placeholder: the game reads patch PAKs
                // as an unbroken row from patch_001, so a gap would hide every PAK after it.
                if (IsPatchPakPath(relative) && HigherPatchPakExists(relative))
                {
                    if (!IsFluffyDummy(full)) { string dummy = full + ".slotsinstaller-" + Guid.NewGuid().ToString("N").Substring(0, 8) + ".tmp"; File.WriteAllBytes(dummy, FluffyDummyPak); try { DurableFile.Publish(dummy, full); } finally { DurableFile.Discard(dummy, full, true); } }
                    return;
                }
                File.Delete(full);
                RemoveEmptyParents(full, relative.StartsWith("natives/", StringComparison.OrdinalIgnoreCase));
                return;
            }
            if (String.IsNullOrEmpty(toSource) || !File.Exists(toSource)) throw new IOException("The copy needed for " + relative + " is missing: " + toSource);
            Directory.CreateDirectory(Path.GetDirectoryName(full));
            string tmp = full + ".slotsinstaller-" + Guid.NewGuid().ToString("N").Substring(0, 8) + ".tmp";
            bool complete = false;
            try
            {
                using (var input = new FileStream(toSource, FileMode.Open, FileAccess.Read, FileShare.Read))
                using (var output = new FileStream(tmp, FileMode.CreateNew, FileAccess.Write, FileShare.None, 1 << 16))
                { input.CopyTo(output, 1 << 16); output.Flush(true); }
                if (Sha(tmp) != toSha) throw new IOException("The stored copy of " + relative + " does not match its recorded hash.");
                complete = true;
                // 1.0.11: a scanner holding the game file for a moment failed Enable/Disable ("Unable to remove the file to
                // be replaced"); it is retried (DurableFile.Publish). A replace that already removed the target leaves
                // the new copy in its place, which the journal's rollback recognises.
                DurableFile.Publish(tmp, full);
            }
            finally { DurableFile.Discard(tmp, full, complete); }
        }

        // natives folders are always cleaned up when empty; other folders only when this app created them.
        private void RemoveEmptyParents(string file, bool natives)
        {
            string stop = GameRoot.TrimEnd(Path.DirectorySeparatorChar);
            string dir = Path.GetDirectoryName(file);
            while (!String.IsNullOrEmpty(dir) && dir.Length > stop.Length && IsUnder(dir, stop))
            {
                if (Directory.EnumerateFileSystemEntries(dir).Any()) break;
                if (!natives && !removableDirs.Contains(RelativeToGame(dir))) break;
                Directory.Delete(dir);
                dir = Path.GetDirectoryName(dir);
            }
        }

        private void Move(string from, string to)
        {
            string a = GamePath(from), b = GamePath(to);
            Safety.NoReparseChain(a); Safety.NoReparseChain(b);
            if (!File.Exists(a) && File.Exists(b)) return;
            if (File.Exists(a) && !File.Exists(b)) { File.Move(a, b); return; }
            throw new IOException("Cannot rename " + from + " to " + to + ": unexpected files present.");
        }

        private void WriteRows(JournalOp op, bool undo)
        {
            string pak = GamePath(op.Pak);
            Safety.NoReparseChain(pak);
            var writes = op.Rows.Select(r => new PakHashWrite { Index = r.Index, Expected = Unhex(undo ? r.After : r.Before), Value = Unhex(undo ? r.Before : r.After) }).ToList();
            PakWriter.WriteHashes(pak, op.PakLength, Unhex(op.PakHeader), writes);
            GamePaks.Forget(pak);
        }

        // ---- Transactions
        private void Execute(ReplaceState current, ReplaceState next, ReplaceJournal journal, GamePaks paks)
        {
            journal.NewGeneration = current.Generation + 1;
            next.Generation = journal.NewGeneration;
            next.UpdatedUtc = DateTime.UtcNow.ToString("o");
            Directory.CreateDirectory(DataDir);
            removableDirs = new HashSet<string>(current.CreatedDirs.Concat(journal.CreatedDirs), StringComparer.OrdinalIgnoreCase);
            try { using (InstallMetrics.Measure("journal write")) DurableFile.WriteJson(JournalPath, journal); }
            catch
            {
                // An ordered import already has a preparation journal. Only the newly published
                // deployment journal can take ownership of this pass's backups.
                try
                {
                    if (!JournalPending) Cleanup(journal.CreatedPaths);
                    else
                    {
                        var published = ReadJsonShared<ReplaceJournal>(JournalPath);
                        if (published != null && published.Format == journal.Format && !String.IsNullOrEmpty(published.OperationId) && published.OperationId != journal.OperationId)
                            Cleanup(journal.CreatedPaths.Except(published.CreatedPaths ?? new List<string>(), StringComparer.OrdinalIgnoreCase));
                    }
                }
                catch (Exception readError) { if (readError is OutOfMemoryException) throw; Program.Log(readError); }
                throw;
            }
            int step = 0;
            using (OperationContext.NonCancellable())
            {
                try
                {
                    foreach (JournalOp op in journal.Ops)
                    {
                        if (CrashAfterStep == step) throw new SimulatedCrashException();
                        OperationContext.Report("Applying game file changes", step, journal.Ops.Count);
                        using (InstallMetrics.Enabled ? InstallMetrics.Measure("execute " + op.Kind + " op") : null) Do(op);
                        step++;
                    }
                    if (CrashAfterStep == step) throw new SimulatedCrashException();
                    using (InstallMetrics.Measure("post-commit PAK stamps")) StampPaks(next);
                    next.CreatedDirs = next.CreatedDirs.Concat(journal.CreatedDirs).Distinct(StringComparer.OrdinalIgnoreCase).Where(d => Directory.Exists(GamePath(d))).ToList();
                    using (InstallMetrics.Measure("durable state commit")) DurableFile.WriteJson(StatePath, next);
                    if (CrashAfterStep == step + 1) throw new SimulatedCrashException();
                }
                catch (SimulatedCrashException) { throw; }
                catch (Exception ex)
                {
                    if (ex is OutOfMemoryException) throw;
                    try { Rollback(journal); File.Delete(JournalPath); }
                    catch (Exception rollback) { throw new IOException(ex.Message + " " + rollback.Message, ex); }
                    throw;
                }
                Cleanup(journal.CleanupAfterCommit);
                trashWarning = FinishTrash(journal.TrashAfterCommit) ?? trashWarning;
                File.Delete(JournalPath);
            }
            using (InstallMetrics.Measure("manager installs")) ManagerInstalls.Write(GameRoot, next);   // never throws
            LoaderFlags.Apply(GameRoot, DataDir, next);   // 1.0.19: the suite loader's updater and menu settings follow the state (never throws)
        }

        // Recoverable uninstall: the removed mod's stored files and its record move to <store>\.removed.
        // 2.4.2: a move that fails is remembered and retried (RetryTrash) and the returned warning reaches the
        // result message; before, it was only logged and the UI said the copy was kept.
        private string FinishTrash(IEnumerable<TrashMove> moves)
        {
            string warning = null;
            foreach (TrashMove move in moves ?? new TrashMove[0])
            {
                try { MoveToRemoved(move); }
                catch (Exception ex)
                {
                    if (ex is OutOfMemoryException) throw;
                    Program.Log(ex); RememberTrash(move);
                    if (warning == null) warning = TrashFailedText(TrashReason(ex));
                }
            }
            return warning;
        }

        // Record each PAK we hold rows in: identity ignoring hash fields, and its full table hash now.
        private void StampPaks(ReplaceState next)
        {
            var names = next.Deployed.SelectMany(d => d.Zeroed).Select(z => z.Pak).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
            var stamps = new List<PakStamp>();
            string basePath = Path.Combine(GameRoot, "re_chunk_000.pak");
            // 1.0.16 (speed): the base PAK is read once, from disk (never a cached copy), for both its stamp and
            // BaseAtInstall, and each of its two hashes is computed once (before: two reads, four hashes, ~25 ms).
            PakStamp baseNow = null;
            foreach (string name in names)
            {
                string full = GamePath(name);
                PakStamp old = next.Paks.FirstOrDefault(s => String.Equals(s.Pak, name, StringComparison.OrdinalIgnoreCase));
                bool isBase = String.Equals(Path.GetFullPath(full), Path.GetFullPath(basePath), StringComparison.OrdinalIgnoreCase) && File.Exists(basePath);
                if (isBase && baseNow == null) { GamePaks.Forget(basePath); PakIndex b = GamePaks.Cached(basePath); baseNow = new PakStamp { Length = b.Length, Fingerprint = b.Fingerprint, LayoutSha = b.LayoutSha256(), TocSha = b.TocSha256() }; }
                PakIndex p = isBase ? null : PakIndex.Open(full, false);
                stamps.Add(isBase ? new PakStamp { Pak = name, Length = baseNow.Length, Fingerprint = baseNow.Fingerprint, LayoutSha = baseNow.LayoutSha, TocSha = baseNow.TocSha, Backup = old == null ? "" : old.Backup }
                    : new PakStamp { Pak = name, Length = p.Length, Fingerprint = p.Fingerprint, LayoutSha = p.LayoutSha256(), TocSha = p.TocSha256(), Backup = old == null ? "" : old.Backup });
            }
            next.Paks = stamps;
            if (File.Exists(basePath))
            {
                if (baseNow != null) next.BaseAtInstall = new PakStamp { Pak = "re_chunk_000.pak", Length = baseNow.Length, Fingerprint = baseNow.Fingerprint, LayoutSha = baseNow.LayoutSha, TocSha = baseNow.TocSha };
                else
                {
                    PakIndex b = GamePaks.Cached(basePath);
                    next.BaseAtInstall = new PakStamp { Pak = "re_chunk_000.pak", Length = b.Length, Fingerprint = b.Fingerprint, LayoutSha = b.LayoutSha256(), TocSha = b.TocSha256() };
                }
            }
        }

        // 1.0.19: the files of Slotsloader Fork 1.10.9 (SF6_Slotsloader_Fork_v1.10.9.zip) that the suite-line Slots Loader
        // does not ship, by path and SHA-256 (read from that zip). A takeover removes them only with exactly these bytes.
        internal static class ForkLeftovers
        {
            internal static readonly Dictionary<string, string[]> Table = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase)
            {
                { "reframework/autorun/SlotsloaderOpponentOutfitSummary.lua", new[] { "601CD2DE240470A700285CBDFC1F91CB9B922A20F11D8A40E0A91438243BBF49" } },
                { "reframework/costume_mods/README.txt", new[] { "F2FD37C94B6FDAE506FE996DC7DE8563E4EBDFC807968699C9E5354C7745C54A" } },
                { "README.txt", new[] { "F2FD37C94B6FDAE506FE996DC7DE8563E4EBDFC807968699C9E5354C7745C54A" } },
            };
            internal static readonly Dictionary<string, string[]> Extra = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase);   // checks add fixture files
            internal static IEnumerable<KeyValuePair<string, string[]>> All() { return Table.Concat(Extra); }
        }

        // 1.0.19: the game's AMD AGS library and the genuine copy a Slotsloader keeps beside its proxy.
        internal const string AgsPath = "amd_ags_x64.dll", AgsRealPath = "amd_ags_x64_real.dll";
        // amd_ags_x64.dll is the proxy of a Slotsloader installed outside the Manager: a known proxy build, or the loader's
        // plugin in the game folder; either way with an amd_ags_x64_real.dll that is not the same file.
        private bool OutsideLoaderProxy(string actual)
        {
            string real = GamePath(AgsRealPath);
            if (!File.Exists(real)) return false;
            string name = KnownBuilds.Name(actual), realSha = Sha(real);
            if (realSha == actual) return false;
            bool proxy = (name != null && name.IndexOf("proxy", StringComparison.OrdinalIgnoreCase) >= 0) || File.Exists(GamePath(LoaderCostumePak.PluginPath));
            // 1.0.22: a proxy of a build not in the table, with the plugin gone (a "Restore to vanilla" removes it), was
            // taken for the game's own file and put back when Slotsloader was turned off: SF6 then could not start
            // (a proxy without its amd_ags_x64_real.dll). The genuine AMD library beside a file that is not one decides.
            return proxy || (IsGenuineAgs(real, realSha) && !IsGenuineAgs(GamePath(AgsPath), actual));
        }

        // The game's AMD GPU Services library: the known release, or any build AMD describes as that library.
        internal static bool IsGenuineAgs(string file, string sha)
        {
            string name = sha == null ? null : KnownBuilds.Name(sha);
            if (name != null) return name.IndexOf("game's own", StringComparison.OrdinalIgnoreCase) >= 0;
            try
            {
                if (String.IsNullOrEmpty(file) || !File.Exists(file)) return false;
                string description = System.Diagnostics.FileVersionInfo.GetVersionInfo(file).FileDescription ?? "";
                return description.IndexOf("AMD GPU Services", StringComparison.OrdinalIgnoreCase) >= 0;
            }
            catch (Exception ex) { if (ex is IOException || ex is UnauthorizedAccessException || ex is ArgumentException) return false; throw; }
        }

        // 1.0.22: removing a Slotsloader record's amd_ags_x64.dll must leave the genuine library. A record installed
        // over an outside Slotsloader may hold that loader's proxy as "the original" (or no original): the genuine
        // amd_ags_x64_real.dll still in the game folder is put back instead. Null when the original is fine.
        private string GenuineAgsInstead(OriginalBackup original, ReplaceJournal journal)
        {
            if (original != null && IsGenuineAgs(original.Backup, original.Sha256)) return null;
            string real = GamePath(AgsRealPath);
            if (!File.Exists(real)) return null;
            string realSha = Sha(real);
            if (!IsGenuineAgs(real, realSha)) return null;
            string copy = Path.Combine(BackupDir, "ags-" + Guid.NewGuid().ToString("N") + ".bin");
            journal.CreatedPaths.Add(copy);
            Directory.CreateDirectory(BackupDir); File.Copy(real, copy);
            if (Sha(copy) != realSha) throw new IOException("Could not keep an exact copy of " + AgsRealPath + ".");
            journal.CleanupAfterCommit.Add(copy);
            Program.LogLine("Slotsloader removed: " + AgsPath + " is put back from the genuine " + AgsRealPath + (original == null ? " (no original was kept)." : " (the kept original, SHA-256 " + original.Sha256 + ", is not AMD's library)."));
            return copy;
        }
        // Full TOC copy (header + entry table) before the first change of each PAK identity.
        internal string EnsureTocBackup(PakIndex pak)
        {
            Directory.CreateDirectory(PakBackupDir);
            string layout = pak.LayoutSha256();
            string stem = Path.GetFileName(pak.Path) + "-" + pak.Length + "-" + pak.Fingerprint.ToString("X8") + "-" + layout.Substring(0, 12);
            string toc = Path.Combine(PakBackupDir, stem + ".toc"), meta = Path.Combine(PakBackupDir, stem + ".json");
            if (File.Exists(toc) && File.Exists(meta)) return toc;
            byte[] bytes = pak.Header.Concat(pak.Table).ToArray();
            DurableFile.Write(toc, bytes);
            DurableFile.WriteJson(meta, new PakStamp { Pak = Path.GetFileName(pak.Path), Length = pak.Length, Fingerprint = pak.Fingerprint, LayoutSha = layout, TocSha = pak.TocSha256(), Backup = toc });
            return toc;
        }

        private string RelativeToGame(string full)
        {
            string root = GameRoot + Path.DirectorySeparatorChar;
            if (!full.StartsWith(root, StringComparison.OrdinalIgnoreCase)) throw new IOException("Path outside the game folder: " + full);
            return full.Substring(root.Length).Replace('\\', '/');
        }

        internal string StoreFile(ReplaceState state, ReplaceMod mod, ModFile file) { return Safety.Under(Safety.Under(StoreRoot(state), mod.Id), file.Path); }

        // Builds the journal that turns the game files of `current` into those of `next`.
        // Pre-existing files we overwrite are backed up now (and recorded in next.Originals).
        // 2.2.0: files another tool changed after this app installed them follow options.Choice (see DriftChoice);
        // the changer (a Fluffy mod, a known SlotsLoader/AGS build or "another tool") is named in every message.
        internal bool BenchmarkUncachedLayouts; // fixture comparison only; never set by application callers
        internal static int PreHashedFiles;     // checks: files the last pass hashed in parallel

        // 1.0.16 (speed, the user): on an SSD the pass's game files are hashed by several threads first (DriveKind.HashThreads:
        // cores minus one, at most 4; on a hard drive or a weak CPU nothing changes). Links are checked first, in the
        // pass's order and with a set of their own; a path whose check or hash fails is left to the pass, which then
        // refuses it or reports its error at the same point and with the same message as before. Null: not used.
        private Dictionary<string, string> PreHash(List<string> ordered)
        {
            PreHashedFiles = 0;
            int threads = DriveKind.HashThreads(GameRoot);
            if (threads < 2 || ordered.Count < 2) return null;
            var todo = new List<KeyValuePair<string, string>>();
            var folders = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (string path in ordered)
            {
                string full = GamePath(path);
                try { Safety.NoReparseChain(full, folders); }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; continue; }
                todo.Add(new KeyValuePair<string, string>(path, full));
            }
            var hashed = new System.Collections.Concurrent.ConcurrentDictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            using (InstallMetrics.Measure("reconcile current SHA (parallel)"))
                System.Threading.Tasks.Parallel.ForEach(todo, new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = threads, CancellationToken = OperationContext.Token }, item =>
                {
                    try { hashed[item.Key] = CurrentSha(item.Key, item.Value); }
                    catch (Exception ex) { if (ex is OutOfMemoryException) throw; }   // the pass reads it again and reports it
                });
            PreHashedFiles = hashed.Count;
            return new Dictionary<string, string>(hashed, StringComparer.OrdinalIgnoreCase);
        }
        // observed (1.0.16): each game path's SHA-256 as this pass read it (null: no file), for PrepareArchivePayloads.
        private void Reconcile(ReplaceJournal journal, ReplaceState current, ReplaceState next, string method, GamePaks paks, FluffyInstalls fluffy, ChangeOptions options, List<string> messages, Dictionary<string, string> observed)
        {
            paks.SetModPaks(current);
            next.Method = method;
            next.StoreRoot = StoreRoot(current);
            RememberStoreRoot(current, next);   // 2.4.2: the store moved in Settings: its .removed copies stay listed
            var desired = new Dictionary<string, KeyValuePair<ReplaceMod, ModFile>>(StringComparer.OrdinalIgnoreCase);
            foreach (ReplaceMod mod in next.Mods.Where(m => m.Enabled))
                foreach (ModFile f in mod.Files)
                    if (!desired.ContainsKey(f.Path)) desired[f.Path] = new KeyValuePair<ReplaceMod, ModFile>(mod, f);
            var paths = new HashSet<string>(desired.Keys, StringComparer.OrdinalIgnoreCase);
            foreach (DeployedFile d in current.Deployed) paths.Add(d.Path);
            foreach (ReleasedFile r in current.Released) paths.Add(r.Path);
            var restoreRows = new Dictionary<PakIndex, List<JournalRow>>();
            var zeroRows = new Dictionary<PakIndex, List<JournalRow>>();
            var fileOps = new List<JournalOp>();
            var deployed = new List<DeployedFile>();
            var originals = current.Originals.Select(o => o).ToList();
            var keptReleased = new List<ReleasedFile>();
            var foreignCopies = current.ForeignCopies.Select(c => c).ToList();
            var drift = new List<DriftItem>();
            int staleDropped = 0;
            // Each PakIndex owns an immutable header/table snapshot. Keep this memo
            // local to the reconcile: no pathname, timestamp or cross-operation trust.
            var layouts = new Dictionary<PakIndex, string>();
            Func<PakIndex, string> layout = delegate(PakIndex p)
            {
                string hash;
                if (!BenchmarkUncachedLayouts && layouts.TryGetValue(p, out hash)) return hash;
                using (InstallMetrics.Measure("reconcile layout hash")) hash = p.LayoutSha256();
                layouts[p] = hash;
                return hash;
            };
            Func<string, PakIndex> pakByName = delegate(string name) { string full = GamePath(name); return paks.Writable.FirstOrDefault(p => String.Equals(p.Path, full, StringComparison.OrdinalIgnoreCase)); };
            Func<ZeroedRow, bool> rowValid = delegate(ZeroedRow z)
            {
                PakIndex p = pakByName(z.Pak);
                PakStamp stamp = current.Paks.FirstOrDefault(s => String.Equals(s.Pak, z.Pak, StringComparison.OrdinalIgnoreCase));
                return p != null && stamp != null && p.Length == stamp.Length && p.Fingerprint == stamp.Fingerprint && layout(p) == stamp.LayoutSha && z.Index >= 0 && z.Index < p.Count;
            };
            var rowsAdded = new HashSet<Tuple<object, PakIndex, int>>();   // 1.0.16 (speed): was a scan of the list per row
            Action<Dictionary<PakIndex, List<JournalRow>>, PakIndex, JournalRow> addRow = delegate(Dictionary<PakIndex, List<JournalRow>> map, PakIndex p, JournalRow r)
            {
                List<JournalRow> list; if (!map.TryGetValue(p, out list)) map[p] = list = new List<JournalRow>();
                if (rowsAdded.Add(Tuple.Create((object)map, p, r.Index))) list.Add(r);
            };
            var checkedFolders = new HashSet<string>(StringComparer.OrdinalIgnoreCase);   // 1.0.16 (speed): this pass only
            // 1.0.16 (speed): the lookups below were linear searches per path (10,270 files: ~2.7 s of the 6.6 s pass).
            // `current` is read-only here; each map keeps the first entry per path, as FirstOrDefault did.
            var deployedAt = new Dictionary<string, DeployedFile>(StringComparer.OrdinalIgnoreCase);
            foreach (DeployedFile d in current.Deployed) if (d.Path != null && !deployedAt.ContainsKey(d.Path)) deployedAt.Add(d.Path, d);
            var releasedAt = new Dictionary<string, ReleasedFile>(StringComparer.OrdinalIgnoreCase);
            foreach (ReleasedFile r in current.Released) if (r.Path != null && !releasedAt.ContainsKey(r.Path)) releasedAt.Add(r.Path, r);
            var filesOf = new Dictionary<ReplaceMod, Dictionary<string, ModFile>>();
            Func<ReplaceMod, string, ModFile> fileOf = delegate(ReplaceMod mod, string p)
            {
                Dictionary<string, ModFile> map;
                if (!filesOf.TryGetValue(mod, out map))
                {
                    filesOf[mod] = map = new Dictionary<string, ModFile>(StringComparer.OrdinalIgnoreCase);
                    foreach (ModFile f in mod.Files) if (f.Path != null && !map.ContainsKey(f.Path)) map.Add(f.Path, f);
                }
                ModFile found; return map.TryGetValue(p, out found) ? found : null;
            };

            // 1.0.19: the Slotsloader records in the next state (their files at pre-existing paths are taken over, not backed up).
            var loaderIds = new HashSet<string>(next.Mods.Where(LoaderCostumePak.IsLoaderMod).Select(m => m.Id), StringComparer.OrdinalIgnoreCase);
            int takenOver = 0;
            List<string> ordered = paths.OrderBy(x => x, StringComparer.OrdinalIgnoreCase).ToList();
            Dictionary<string, string> preHashed = PreHash(ordered);
            foreach (string path in ordered)
            {
                OperationContext.ThrowIfCancellationRequested();
                DeployedFile was; deployedAt.TryGetValue(path, out was);
                KeyValuePair<ReplaceMod, ModFile> want; bool wanted = desired.TryGetValue(path, out want);
                string full = GamePath(path);
                using (InstallMetrics.Measure("reconcile path safety")) Safety.NoReparseChain(full, checkedFolders);
                string actual;
                if (preHashed == null || !preHashed.TryGetValue(path, out actual))
                    using (InstallMetrics.Measure("reconcile current SHA", InstallMetrics.Enabled && File.Exists(full) ? new FileInfo(full).Length : 0)) actual = CurrentSha(path, full); // empty placeholder counts as no file
                if (observed != null) observed[path] = actual;
                string expected;
                if (options.MigrationOriginals != null && options.MigrationOriginals.TryGetValue(path,out expected) && actual != expected)
                {
                    throw new IOException("The original game file changed during migration: " + path);
                }
                OriginalBackup original = originals.FirstOrDefault(o => String.Equals(o.Path, path, StringComparison.OrdinalIgnoreCase));
                DriftChoice choice = options.Choice;
                string beforeSource = null;

                // A file kept earlier with "Keep current file": left alone unless Reapply takes it back, or its
                // genuine original is restored (Restore original game file / restore-all).
                ReleasedFile rel; releasedAt.TryGetValue(path, out rel);
                if (rel != null)
                {
                    // 1.0.15: a migrated layer takes the path back like Reapply: it won it in the other manager.
                    bool retakeFor = wanted && options.RetakeReleasedFor != null && options.RetakeReleasedFor.Contains(want.Key.Id);
                    bool retake = wanted && (options.Choice == DriftChoice.Repair || retakeFor) && fluffy.Owner(path) == null && !IsPatchPakPath(path);   // 1.0.1: never over another tool's PAK
                    bool askedOriginal = options.RestoreReleased != null && options.RestoreReleased.Contains(path);
                    bool restore = !wanted && rel.Original != null && (askedOriginal || (options.IncludeReleased && options.Choice == DriftChoice.RestoreOriginal));
                    if (!wanted && rel.Original != null && options.IncludeReleased && options.Choice == DriftChoice.Ask && actual != rel.Original.Sha256 && !askedOriginal)
                    { drift.Add(new DriftItem { Path = path, Changer = rel.Changer, Missing = actual == null, HasOriginal = true, Kept = true }); keptReleased.Add(rel); continue; }
                    if (!retake && !restore) { if (wanted || rel.Original != null) keptReleased.Add(rel); continue; }
                    if (rel.Original != null && original == null) { original = rel.Original; originals.Add(original); }
                    choice = DriftChoice.RestoreOriginal;   // the other tool's file is kept in Data
                }

                if (wanted && was == null && rel == null)
                {
                    FluffyMod fluffyOwner = fluffy.Owner(path);
                    if (fluffyOwner != null) throw new IOException(path + " belongs to the mod '" + fluffyOwner.Name + "', installed by an external mod manager. Disable it there, then install again.");
                }
                ReleasedFile release = null;   // "Keep current file" decided now
                if (actual != null)
                {
                    ReplaceMod owner = was == null ? null : current.Find(was.Owner);
                    ModFile ownerFile = owner == null ? null : fileOf(owner, path);
                    if (was != null && actual == was.Sha256 && ownerFile != null && ownerFile.Sha256 == actual) beforeSource = StoreFile(current, owner, ownerFile);
                    else if (original != null && actual == original.Sha256) beforeSource = original.Backup;
                    else if (was != null && actual == was.Sha256)
                    {
                        // Our own deployment whose stored copy was refreshed since: a temporary copy recreates it on rollback.
                        string own = Path.Combine(BackupDir, "deployed-" + Guid.NewGuid().ToString("N") + ".bin");
                        journal.CreatedPaths.Add(own);
                        Directory.CreateDirectory(BackupDir); File.Copy(full, own);
                        journal.CleanupAfterCommit.Add(own); beforeSource = own;
                    }
                    else if (was == null && original == null && rel == null)
                    {
                        // 2.5.6: a PAK mod never takes over a patch number another PAK uses (it would hide that PAK).
                        if (wanted && IsPatchPakPath(path)) throw new IOException(path + " is already used by another PAK now. Uninstall this PAK mod and install it again: it gets the next free number.");
                        bool loaderFile = wanted && loaderIds.Contains(want.Key.Id);
                        // 25 Dec 2026: REFramework is not one of them (an all-in-one entry of a Manager up to 1.6 has one): the player's comes back.
                        if (loaderFile && !path.Equals(AgsPath, StringComparison.OrdinalIgnoreCase) && !path.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase))
                        {
                            // 1.0.19: a Slotsloader taking over one installed outside the Manager (by hand or another tool):
                            // files at the loader's own paths are replaced and never kept as originals to put back later
                            // (the same rule as a Slotsloader record replacing another). A copy serves only a rollback.
                            string own = Path.Combine(BackupDir, "takeover-" + Guid.NewGuid().ToString("N") + ".bin");
                            journal.CreatedPaths.Add(own);
                            Directory.CreateDirectory(BackupDir); File.Copy(full, own);
                            if (Sha(own) != actual) throw new IOException("Could not keep an exact copy of " + path + ".");
                            journal.CleanupAfterCommit.Add(own); beforeSource = own; takenOver++;
                        }
                        else if (wanted)
                        {
                            // The game's own amd_ags_x64.dll is the original. Under a Slotsloader installed outside the
                            // Manager the file there is that loader's proxy: the genuine library is its amd_ags_x64_real.dll.
                            string from = full;
                            if (loaderFile && OutsideLoaderProxy(actual)) from = GamePath(AgsRealPath);
                            string backup = Path.Combine(BackupDir, Guid.NewGuid().ToString("N") + ".bin");
                            journal.CreatedPaths.Add(backup);
                            Directory.CreateDirectory(BackupDir); File.Copy(from, backup);
                            string backupSha = Sha(backup);
                            if (backupSha != (from == full ? actual : Sha(from))) throw new IOException("Could not back up " + path + " exactly.");
                            original = new OriginalBackup { Path = path, Backup = backup, Sha256 = backupSha, Size = new FileInfo(backup).Length };
                            originals.Add(original); beforeSource = backup;
                            if (from != full)
                            {
                                string own = Path.Combine(BackupDir, "takeover-" + Guid.NewGuid().ToString("N") + ".bin");
                                journal.CreatedPaths.Add(own); File.Copy(full, own);
                                if (Sha(own) != actual) throw new IOException("Could not keep an exact copy of " + path + ".");
                                journal.CleanupAfterCommit.Add(own); beforeSource = own; takenOver++;
                            }
                        }
                    }
                    else if (rel == null && LeftAsChanged(current, was))
                    {
                        // 1.0.22: the mod rewrote its own data file (IsModData), or the user chose Keep changes for this
                        // file or mod (KeepsChanges). The same shipped file wanted again (Reapply,
                        // a reinstall, another change, another record shipping the same bytes): the mod's version stays.
                        if (wanted && want.Value.Sha256 == was.Sha256)
                        {
                            deployed.Add(String.Equals(was.Owner, want.Key.Id, StringComparison.OrdinalIgnoreCase) ? was : new DeployedFile { Path = path, Owner = want.Key.Id, Sha256 = was.Sha256, Size = was.Size, Zeroed = was.Zeroed });
                            continue;
                        }
                        // Removed (uninstall, disable) or replaced by another shipped file: no question. The copy only
                        // serves a rollback of this change (PurgeForeignCopies), as for any uninstalled file.
                        string keep = Path.Combine(BackupDir, "changed-" + Guid.NewGuid().ToString("N") + ".bin");
                        journal.CreatedPaths.Add(keep);
                        Directory.CreateDirectory(BackupDir); File.Copy(full, keep);
                        if (Sha(keep) != actual) throw new IOException("Could not keep an exact copy of " + path + ".");
                        foreignCopies.Add(new ForeignCopy { Path = path, Copy = keep, Sha256 = actual, Size = new FileInfo(keep).Length, Changer = OwnDataChanger, KeptUtc = DateTime.UtcNow.ToString("o") });
                        beforeSource = keep;
                    }
                    else
                    {
                        // Changed by another tool after this app installed it.
                        string changer = rel != null && !String.IsNullOrEmpty(rel.Changer) ? rel.Changer : KnownBuilds.Changer(path, actual, fluffy);
                        // An uninstall or restore only decides about the files it changes; another mod's changed file
                        // that keeps its owner is left as it is (the banner still reports it).
                        bool affected = rel != null || was == null || !wanted || !String.Equals(was.Owner, want.Key.Id, StringComparison.OrdinalIgnoreCase) || want.Value.Sha256 != was.Sha256;
                        if (!affected && (choice == DriftChoice.Ask || choice == DriftChoice.RestoreOriginal || choice == DriftChoice.KeepCurrent)) { deployed.Add(was); continue; }
                        // 1.0.1: another PAK at this patch number belongs to another tool: Reapply never overwrites it and
                        // Restore original never deletes it (either would break that tool's mods); the Manager lets go.
                        if (IsPatchPakPath(path) && (choice == DriftChoice.Repair || choice == DriftChoice.RestoreOriginal)) choice = DriftChoice.KeepCurrent;
                        if (choice == DriftChoice.Repair || choice == DriftChoice.RestoreOriginal)
                        {
                            string keep = Path.Combine(BackupDir, "changed-" + Guid.NewGuid().ToString("N") + ".bin");
                            journal.CreatedPaths.Add(keep);
                            Directory.CreateDirectory(BackupDir); File.Copy(full, keep);
                            if (Sha(keep) != actual) throw new IOException("Could not keep an exact copy of " + path + ".");
                            foreignCopies.Add(new ForeignCopy { Path = path, Copy = keep, Sha256 = actual, Size = new FileInfo(keep).Length, Changer = changer, KeptUtc = DateTime.UtcNow.ToString("o") });
                            beforeSource = keep; messages.Add(path + " had been replaced by " + changer + "; the original is back and that tool's version was removed.");
                        }
                        else if (choice == DriftChoice.KeepCurrent)
                            release = new ReleasedFile { Path = path, ForeignSha = actual, ForeignSize = new FileInfo(full).Length, Changer = changer, ReleasedUtc = DateTime.UtcNow.ToString("o"), Original = original };
                        else { drift.Add(new DriftItem { Path = path, Changer = changer, HasOriginal = original != null }); continue; }
                    }
                }
                else if (was != null && !wanted && original != null)
                {
                    // Our file is gone (deleted by another tool or by hand). Restore original brings the genuine file back.
                    string changer = KnownBuilds.Changer(path, null, fluffy);
                    if (choice == DriftChoice.Ask) { drift.Add(new DriftItem { Path = path, Changer = changer, Missing = true, HasOriginal = true }); continue; }
                    if (choice == DriftChoice.KeepCurrent) release = new ReleasedFile { Path = path, ForeignSha = "", ForeignSize = 0, Changer = changer, ReleasedUtc = DateTime.UtcNow.ToString("o"), Original = original };
                }
                if (release == null && was != null && actual != null && actual == was.Sha256 && fluffy.Owner(path) != null && (!wanted || !String.Equals(was.Owner, want.Key.Id, StringComparison.OrdinalIgnoreCase)))
                {
                    // A Fluffy mod lists this file too (it installed the same copy over this app's): removing it would
                    // break that mod, so it stays for Fluffy; the genuine original stays restorable.
                    release = new ReleasedFile { Path = path, ForeignSha = actual, ForeignSize = new FileInfo(full).Length, Changer = KnownBuilds.Changer(path, actual, fluffy), ReleasedUtc = DateTime.UtcNow.ToString("o"), Original = original };
                }
                if (release != null)
                {
                    // Keep current file: this app stops managing the path; its PAK entries are restored unless a
                    // Fluffy mod now lists the file (Fluffy holds them for its own copy).
                    if (original != null) originals.Remove(original);
                    if (wanted || release.Original != null) keptReleased.Add(release);
                    bool fluffyHolds = fluffy.Owner(path) != null;
                    if (was != null)
                        foreach (ZeroedRow z in was.Zeroed)
                        {
                            if (!rowValid(z)) { staleDropped++; continue; }
                            PakIndex p = pakByName(z.Pak);
                            if (!fluffyHolds && p.Entry(z.Index).Zeroed) addRow(restoreRows, p, new JournalRow { Index = z.Index, Before = Hex(Zero8), After = Hex(PakWriter.HashBytes(z.Lower, z.Upper)) });
                        }
                    messages.Add(path + " stays as " + release.Changer + " left it; the Manager stops tracking it" + (release.Original != null ? " (the game's original is kept: Restore original game files puts it back)." : IsPatchPakPath(path) && wanted ? ". Reinstall the PAK mod to give it the next free number." : "."));
                    continue;
                }
                var zeroedNow = new List<ZeroedRow>();
                if (was != null)
                    foreach (ZeroedRow z in was.Zeroed)
                    {
                        if (!rowValid(z)) { staleDropped++; continue; }
                        PakIndex p = pakByName(z.Pak); var e = p.Entry(z.Index);
                        bool keepZero = wanted && method == ReplaceMethods.Pak && path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase);
                        if (keepZero)
                        {
                            // A nonzero row may have been reassigned to a different asset. Only reclaim our original hash.
                            if (!e.Zeroed && (e.HashLower != z.Lower || e.HashUpper != z.Upper)) { staleDropped++; continue; }
                            if (!e.Zeroed) addRow(zeroRows, p, new JournalRow { Index = z.Index, Before = Hex(PakWriter.HashBytes(z.Lower, z.Upper)), After = Hex(Zero8) });
                            zeroedNow.Add(z);
                        }
                        else if (e.Zeroed) addRow(restoreRows, p, new JournalRow { Index = z.Index, Before = Hex(Zero8), After = Hex(PakWriter.HashBytes(z.Lower, z.Upper)) });
                    }
                if (wanted)
                {
                    string target = StoreFile(next, want.Key, want.Value);
                    if (actual == null)
                        for (string dir = Path.GetDirectoryName(full); !String.IsNullOrEmpty(dir) && dir.Length > GameRoot.Length && !Directory.Exists(dir); dir = Path.GetDirectoryName(dir))
                        { string relDir = RelativeToGame(dir); if (!journal.CreatedDirs.Contains(relDir, StringComparer.OrdinalIgnoreCase)) journal.CreatedDirs.Add(relDir); }
                    if (actual != want.Value.Sha256) fileOps.Add(new JournalOp { Kind = "file", Path = path, BeforeSha = actual, BeforeSource = beforeSource, AfterSha = want.Value.Sha256, AfterSource = target });
                    if (method == ReplaceMethods.Pak && path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase))
                    {
                        PakIndex patch = paks.PatchContaining(path);
                        var rows = paks.Rows(path);
                        if (patch != null)
                        {
                            // Slotsloader can add this path to a patch after the replacement was installed.
                            // Carry it through an unrelated change only if neither its file nor its PAK rows need a write.
                            bool unchanged = rel == null && options.Choice != DriftChoice.Repair && CurrentMethod(current) == ReplaceMethods.Pak &&
                                was != null && String.Equals(was.Owner, want.Key.Id, StringComparison.OrdinalIgnoreCase) &&
                                actual == was.Sha256 && actual == want.Value.Sha256 && rows.Count == 0 &&
                                was.Zeroed.All(z => rowValid(z) && pakByName(z.Pak).Entry(z.Index).Zeroed);
                            if (!unchanged) throw new IOException(path + " is in the patch PAK " + Path.GetFileName(patch.Path) + " (" + PatchPakOwner(patch.Path, current, fluffy) + "), which is never modified: the PAK method can't replace it.");
                        }
                        foreach (var row in rows)
                        {
                            if (zeroedNow.Any(z => String.Equals(z.Pak, RelativeToGame(row.Key.Path), StringComparison.OrdinalIgnoreCase) && z.Index == row.Value)) continue;
                            var e = row.Key.Entry(row.Value);
                            addRow(zeroRows, row.Key, new JournalRow { Index = row.Value, Before = Hex(PakWriter.HashBytes(e.HashLower, e.HashUpper)), After = Hex(Zero8) });
                            zeroedNow.Add(new ZeroedRow { Pak = RelativeToGame(row.Key.Path), Index = row.Value, Lower = e.HashLower, Upper = e.HashUpper });
                        }
                    }
                    deployed.Add(new DeployedFile { Path = path, Owner = want.Key.Id, Sha256 = want.Value.Sha256, Size = want.Value.Size, Zeroed = zeroedNow });
                }
                else
                {
                    // 1.0.19: one Slotsloader record replacing another (an update, the fork to the suite line): a file only
                    // the old loader had is removed, never swapped back for the file that was there before the first
                    // loader install (on the maintainer's machine an old SlotsloaderOpponentOutfitSummary.lua came back and
                    // broke the new loader). An uninstall still restores every original.
                    bool dropOriginal = original != null && was != null && options.LoaderSwitchFrom != null && String.Equals(was.Owner, options.LoaderSwitchFrom, StringComparison.OrdinalIgnoreCase);
                    string targetSha = original == null || dropOriginal ? null : original.Sha256;
                    string targetSource = targetSha == null ? null : original.Backup;
                    if (!dropOriginal && was != null && path.Equals(AgsPath, StringComparison.OrdinalIgnoreCase) && LoaderCostumePak.IsLoaderMod(current.Find(was.Owner)))
                    {
                        string genuine = GenuineAgsInstead(original, journal);
                        if (genuine != null) { targetSource = genuine; targetSha = Sha(genuine); }
                    }
                    if (actual != targetSha) fileOps.Add(new JournalOp { Kind = "file", Path = path, BeforeSha = actual, BeforeSource = beforeSource, AfterSha = targetSha, AfterSource = targetSource });
                    if (dropOriginal) Program.LogLine("Slotsloader replaced: " + path + " removed with the old loader; the file from before it (" + original.Size + " bytes, SHA-256 " + original.Sha256 + ") is not put back.");
                    if (original != null) { originals.Remove(original); journal.CleanupAfterCommit.Add(original.Backup); }
                }
            }
            if (drift.Count > 0)
            {
                throw new DriftException(DriftMessage(drift, options.Choice), drift);
            }
            // 1.0.19: a takeover (a new Slotsloader record, none before) also removes what a Slotsloader Fork installed outside
            // the Manager left that the new loader does not ship, but only a file whose bytes are exactly a known fork
            // file's (a user's own edit or another file is never touched). A copy stays in the backup folder.
            if (!current.Mods.Any(LoaderCostumePak.IsLoaderMod) && next.Mods.Any(m => m.Enabled && loaderIds.Contains(m.Id) && current.Find(m.Id) == null))
            {
                string stamp = DateTime.UtcNow.ToString("yyyyMMdd-HHmmss");
                foreach (KeyValuePair<string, string[]> known in ForkLeftovers.All())
                {
                    string path = known.Key, full = GamePath(path);
                    if (paths.Contains(path) || fluffy.Owner(path) != null || !File.Exists(full)) continue;
                    Safety.NoReparseChain(full, checkedFolders);
                    string actual = Sha(full);
                    if (!known.Value.Contains(actual, StringComparer.OrdinalIgnoreCase)) continue;
                    string keep = Path.Combine(BackupDir, "takeover-leftovers", stamp, path.Replace('/', '\\'));
                    Directory.CreateDirectory(Path.GetDirectoryName(keep));
                    journal.CreatedPaths.Add(keep); File.Copy(full, keep);
                    if (Sha(keep) != actual) throw new IOException("Could not keep an exact copy of " + path + ".");
                    fileOps.Add(new JournalOp { Kind = "file", Path = path, BeforeSha = actual, BeforeSource = keep, AfterSha = null });
                    Program.LogLine("Slotsloader taken over: " + path + " (a file of Slotsloader Fork that the new loader does not ship) removed; a copy is kept at " + keep + ".");
                }
            }
            if (takenOver > 0) Program.LogLine("Slotsloader taken over: " + ReplacePlanner.N(takenOver, "file") + " of a Slotsloader installed outside the Manager replaced, not kept as originals.");
            if (staleDropped > 0) messages.Add("Dropped " + ReplacePlanner.N(staleDropped, "PAK invalidation") + " because the archive layout or entry ownership changed.");
            next.Deployed = deployed;
            // 1.0.22: a Keep changes choice ends when no installed mod ships that path any more.
            if (next.KeptChanged.Count > 0) next.KeptChanged = next.KeptChanged.Where(k => next.Mods.Any(m => m.Files.Any(x => String.Equals(x.Path, k, StringComparison.OrdinalIgnoreCase)))).ToList();
            next.Originals = originals;
            next.Released = keptReleased;
            next.ForeignCopies = foreignCopies;

            // Crash reporter rename while replacements are installed (Fluffy does the same). Deferred while SF6 or the
            // external mod manager runs: decided again on the next change with both closed.
            // 1.0.16 (user report): always on (the Settings checkbox is gone), and decided from the files, not only the state:
            // the external mod manager put CrashReport.exe back when its last mod went while this state still said renamed,
            // so no later install renamed it again.
            bool anyEnabled = next.Mods.Any(m => m.Enabled);
            string crash = GamePath(CrashReporter.Name), renamed = GamePath(CrashReporter.RenamedName);
            var moves = new List<JournalOp>();
            next.CrashReporterRenamed = current.CrashReporterRenamed;
            if (deferRenames) { }
            else if (anyEnabled && File.Exists(crash) && !File.Exists(renamed))
            { moves.Add(new JournalOp { Kind = "move", Path = CrashReporter.Name, Target = CrashReporter.RenamedName }); next.CrashReporterRenamed = true; }
            else if (anyEnabled && File.Exists(crash) && File.Exists(renamed))
            { moves.AddRange(CrashReporterOverStale()); next.CrashReporterRenamed = true; }
            else if (!anyEnabled && current.CrashReporterRenamed)
            {
                if (File.Exists(renamed) && !File.Exists(crash)) moves.Add(new JournalOp { Kind = "move", Path = CrashReporter.RenamedName, Target = CrashReporter.Name });
                next.CrashReporterRenamed = false;
            }

            // PAK changes need a TOC backup and the header/length they were planned against.
            foreach (PakIndex p in zeroRows.Keys) { string b = EnsureTocBackup(p); var stamp = next.Paks.FirstOrDefault(s => String.Equals(s.Pak, RelativeToGame(p.Path), StringComparison.OrdinalIgnoreCase)); if (stamp == null) next.Paks.Add(new PakStamp { Pak = RelativeToGame(p.Path), Backup = b }); else stamp.Backup = b; }
            Func<PakIndex, List<JournalRow>, JournalOp> pakOp = delegate(PakIndex p, List<JournalRow> rows)
            { return new JournalOp { Kind = "pak", Pak = RelativeToGame(p.Path), PakLength = p.Length, PakHeader = Hex(p.Header), Rows = rows.OrderBy(r => r.Index).ToList() }; };
            journal.Ops.AddRange(restoreRows.Select(kv => pakOp(kv.Key, kv.Value)));
            journal.Ops.AddRange(fileOps);
            journal.Ops.AddRange(moves);
            journal.Ops.AddRange(zeroRows.Select(kv => pakOp(kv.Key, kv.Value)));
        }

        // 1.0.16 (PR #22 review, F5): CrashReport.exe back beside its renamed copy (Steam "Verify integrity" or a game update
        // restores the exe and leaves the copy): the exe takes the renamed name. Sha-checked file ops, so a crash at any
        // step rolls back to both files as they were: the same bytes, the exe is dropped (the renamed copy is it); other
        // bytes, the stale copy is kept as CrashReport_FMMBACKUP.exe.old (.old2 … when taken), then the exe replaces it.
        private List<JournalOp> CrashReporterOverStale()
        {
            string crash = GamePath(CrashReporter.Name), renamed = GamePath(CrashReporter.RenamedName);
            string crashSha = Sha(crash), staleSha = Sha(renamed);
            var ops = new List<JournalOp>();
            if (crashSha != staleSha)
            {
                string aside = null;
                for (int n = 1; aside == null; n++)
                {
                    string candidate = CrashReporter.RenamedName + ".old" + (n == 1 ? "" : n.ToString());
                    string full = GamePath(candidate);
                    if (!File.Exists(full) && !Directory.Exists(full)) { aside = candidate; ops.Add(new JournalOp { Kind = "file", Path = candidate, BeforeSha = null, AfterSha = staleSha, AfterSource = renamed }); }
                    else if (File.Exists(full) && Sha(full) == staleSha) aside = candidate;   // kept by an earlier change
                }
                ops.Add(new JournalOp { Kind = "file", Path = CrashReporter.RenamedName, BeforeSha = staleSha, BeforeSource = GamePath(aside), AfterSha = crashSha, AfterSource = crash });
            }
            ops.Add(new JournalOp { Kind = "file", Path = CrashReporter.Name, BeforeSha = crashSha, BeforeSource = renamed, AfterSha = null });
            return ops;
        }

        // 1.0.22 (the user, 20 Nov 2026: MMDK rewrites its shipped "<fighter> Names.json" at every fighter load, so the
        // banner asked for Reapply after every session and Reapply put the shipped copy back): reframework/data/ is the
        // folder REFramework lets scripts write to (json.dump_file, io.open), so a file a mod ships there is that mod's
        // working data. A changed one is expected: Status does not count it, no change is refused or asks about it, and
        // it stays as the mod wrote it while the same shipped file is wanted there. It leaves with the mod (uninstall,
        // disable) and gives way to another shipped file (an update that ships new data, another mod winning the path).
        // A missing one is still reported and put back by Reapply. Everything else keeps the strict check: natives/,
        // reframework/autorun/ and plugins/, game-folder files, PAKs, and all of Slotsloader's own files.
        internal const string ModDataRoot = "reframework/data/";
        internal const string OwnDataChanger = "the mod itself";
        internal static bool IsModData(string path) { return PakHash.Normalize(path ?? "").TrimStart('/').StartsWith(ModDataRoot, StringComparison.OrdinalIgnoreCase); }
        internal static bool WritesOwnData(ReplaceState state, DeployedFile d)
        {
            if (state == null || d == null || !IsModData(d.Path)) return false;
            ReplaceMod owner = state.Find(d.Owner);
            return owner != null && !LoaderCostumePak.IsLoaderMod(owner);
        }

        // 1.0.22 (the user: "ignore the message ... move the new detected files to unmanaged"): the manual way for what
        // the rule above misses. "Keep changes" marks a changed file (ReplaceState.KeptChanged, by path) or every file
        // of a mod (ReplaceMod.KeepChanges) as left the way it is now: from then on it is treated exactly like a mod's
        // own data file. It stays the mod's file (unlike "Keep current file", which lets go of the path and leaves the
        // file behind): Reapply keeps it, uninstall and disable remove it, a different shipped file replaces it. The
        // choice follows the path through an update or reinstall and ends when no installed mod ships that path.
        // Never offered for natives/ files (the game's own files: a change there is a conflict, and their PAK entries
        // must follow the file), patch PAKs, or Slotsloader's files.
        internal static bool CanKeepChanges(ReplaceState state, DeployedFile d)
        {
            if (state == null || d == null || String.IsNullOrEmpty(d.Path)) return false;
            string p = PakHash.Normalize(d.Path).TrimStart('/');
            if (p.StartsWith("natives/", StringComparison.OrdinalIgnoreCase) || IsPatchPakPath(p)) return false;
            ReplaceMod owner = state.Find(d.Owner);
            return owner != null && !LoaderCostumePak.IsLoaderMod(owner);
        }
        internal static bool KeepsChanges(ReplaceState state, DeployedFile d)
        {
            if (!CanKeepChanges(state, d)) return false;
            return state.Find(d.Owner).KeepChanges || (state.KeptChanged != null && state.KeptChanged.Contains(d.Path, StringComparer.OrdinalIgnoreCase));
        }
        internal static bool LeftAsChanged(ReplaceState state, DeployedFile d) { return WritesOwnData(state, d) || KeepsChanges(state, d); }

        // A record edit with no game file change (like PurgeForeignCopies), under the game lock.
        private T EditState<T>(Func<ReplaceState, T> edit)
        {
            using (Lock())
            {
                if (JournalPending) throw new IOException("An interrupted change has to finish first. Refresh and try again.");
                ReplaceState s = LoadState();
                T result = edit(s);
                s.Generation++; DurableFile.WriteJson(StatePath, s);
                return result;
            }
        }
        // Keeps these installed files as they are now. Returns the paths newly marked.
        internal List<string> KeepChanges(IEnumerable<string> paths)
        {
            List<string> wanted = (paths ?? new string[0]).Select(p => PakHash.Normalize(p ?? "").TrimStart('/')).Where(p => p.Length > 0).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
            return EditState(delegate(ReplaceState s)
            {
                var added = new List<string>();
                foreach (string p in wanted)
                {
                    DeployedFile d = s.Deployment(p);
                    if (d == null) throw new IOException(p + " is not a file the Manager installed (see replace-status).");
                    if (!CanKeepChanges(s, d)) throw new IOException(p + " is always checked: " + (LoaderCostumePak.IsLoaderMod(s.Find(d.Owner)) ? "it is one of Slotsloader's files." : "it replaces a game file. Reapply, or uninstall the mod."));
                    if (s.KeptChanged.Contains(d.Path, StringComparer.OrdinalIgnoreCase)) continue;
                    s.KeptChanged.Add(d.Path); added.Add(d.Path);
                }
                return added;
            });
        }
        // Every file the status reports as changed that may be kept (the notice's Keep changes).
        internal List<string> KeepAllChanged() { return KeepChanges(GameStatus().KeepableChanged); }
        // Checks these files again (the Undo of Keep changes, replace-keep-changes --check-again). Returns the paths unmarked.
        internal List<string> CheckAgain(IEnumerable<string> paths)
        {
            List<string> wanted = (paths ?? new string[0]).Select(p => PakHash.Normalize(p ?? "").TrimStart('/')).ToList();
            return EditState(delegate(ReplaceState s)
            {
                List<string> gone = s.KeptChanged.Where(k => wanted.Contains(k, StringComparer.OrdinalIgnoreCase)).ToList();
                s.KeptChanged.RemoveAll(k => wanted.Contains(k, StringComparer.OrdinalIgnoreCase));
                return gone;
            });
        }
        // A whole mod: every file of it that may be kept, now and after an update of it.
        internal ReplaceMod SetKeepChanges(string id, bool keep)
        {
            return EditState(delegate(ReplaceState s)
            {
                ReplaceMod mod = Need(s, id);
                if (keep && LoaderCostumePak.IsLoaderMod(mod)) throw new IOException("Slotsloader's own files are always checked.");
                mod.KeepChanges = keep;
                return mod;
            });
        }

        // How one change treats files other tools changed (2.2.0) and which kept files it restores.
        private sealed class ChangeOptions
        {
            internal DriftChoice Choice = DriftChoice.Refuse;
            internal Dictionary<string,string> MigrationOriginals;
            internal HashSet<string> RetakeReleasedFor;   // mod IDs whose files take back paths kept with "Keep current file"
            internal HashSet<string> RestoreReleased;   // "Restore original game file" for these kept paths
            internal bool RecycleSurvivingFiles;
            internal bool IncludeReleased;              // restore-all: kept files are part of the question
            internal string LoaderSwitchFrom;           // 1.0.19: the Slotsloader record an Install replaces with another Slotsloader
        }

        private static string DriftMessage(List<DriftItem> items, DriftChoice choice)
        {
            DriftItem first = items[0];
            string more = items.Count > 1 ? " (" + (items.Count - 1) + " more: " + String.Join(", ", items.Skip(1).Take(4).Select(i => i.Path)) + (items.Count > 5 ? ", …" : "") + ")" : "";
            string what = first.Missing ? first.Path + " is missing: removed after the Manager installed it (" + first.Changer + ")"
                : first.Path + " was replaced by " + first.Changer + " after the Manager installed it";
            if (choice == DriftChoice.Ask)
                return what + more + ". Choose Restore original (the game file comes back; the other tool's file is removed) or Keep current file (it stays; the Manager stops tracking it, and Restore original game files can still put the original back).";
            return what + more + ". Reapply puts the installed version back (the changed file is replaced), or uninstall and choose Restore original or Keep current file.";
        }

        // "Install Cammy Alt" -> "install Cammy Alt" for "Close SF6 to …" (mod names keep their case).
        private static string ActionText(string description) { return String.IsNullOrEmpty(description) ? "" : Char.ToLowerInvariant(description[0]) + description.Substring(1); }

        // Shared frame: lock, idle checks, recovery, plan, execute.
        private string Change(string description, bool needsIdle, Func<ReplaceState, ReplaceState> mutate, bool repairDrift, string methodOverride)
        {
            return Change(description, needsIdle, mutate, new ChangeOptions { Choice = repairDrift ? DriftChoice.Repair : DriftChoice.Refuse }, methodOverride, null);
        }
        private string Change(string description, bool needsIdle, Func<ReplaceState, ReplaceState> mutate, ChangeOptions options, string methodOverride, Dictionary<string, string> trashFolders)
        {
            using (Lock())
            {
                // The Linux beta never changes live Proton files, including loose replacements.
                LinuxPlatform.RequireClosed(ActionText(description));
                bool gameRunning = false, fluffyRunning = false;
                if (needsIdle)
                {
                    // 2.1.0: an open Fluffy Mod Manager blocks only PAK edits (below); loose and tool-mod files go ahead.
                    // Fluffy's installed.ini is read again by Reconcile (Fluffy()), so its ownership is current.
                    fluffyRunning = GameProcesses.Probe.IsFluffyRunning();
                    gameRunning = GameProcesses.Probe.IsGameRunning();
                }
                if (fluffyRunning && PendingJournalTouchesPak()) throw new IOException(GameProcesses.FluffyPakMessage("finish the interrupted change"));
                if (!gameRunning) Recover();
                trashWarning = null;
                if (TrashRetryPending) { try { RetryTrashLocked(); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); } }   // 2.4.2
                ReplaceState current = LoadState();
                ReplaceState next = mutate(Clone(current));
                string method = methodOverride ?? CurrentMethod(current);
                if (current.Mods.Count == 0 && current.Deployed.Count == 0 && methodOverride == null) method = DesiredMethod();
                FluffyInstalls external = Fluffy();
                string locked = ExternalLockReason(external);   // 1.0.1: nothing the mutation staged is kept (each caller cleans up on a throw)
                if (locked != null && AddsGameFiles(current, next, options, methodOverride, CurrentMethod(current), external)) throw new IOException(locked);
                if (!gameRunning) CheckLinkedOutfits(next);   // 25 Dec 2026 (else the change is refused below)
                GamePaks paks;
                // External writers can preserve length and modification time while reassigning a row.
                // Take a fresh table snapshot under the replacement lock before planning a write.
                using (InstallMetrics.Measure("game PAK load")) paks = GamePaks.Load(GameRoot, true);
                if (method == ReplaceMethods.Pak && paks.Base == null && next.Mods.Any(m => m.Enabled && m.Files.Any(f => f.Path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase))))
                    throw new IOException("re_chunk_000.pak is missing from the game folder, so the PAK method can't be used.");
                var messages = new List<string>();
                deferRenames = gameRunning || fluffyRunning;   // the crash reporter is Fluffy's too: renamed at the next change with both closed
                var journal = new ReplaceJournal { OperationId = Guid.NewGuid().ToString("N"), GameRoot = GameRoot, Description = description, StartedUtc = DateTime.UtcNow.ToString("o") };
                var observed = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                try
                {
                    using (InstallMetrics.Measure("reconcile")) Reconcile(journal, current, next, method, paks, Fluffy(), options, messages, observed);
                    if (fluffyRunning && journal.Ops.Any(o => o.Kind == "pak"))
                    {
                        throw new IOException(GameProcesses.FluffyPakMessage(ActionText(description)));
                    }
                    if (gameRunning)
                    {
                        // Like Fluffy with REFramework's loose file loader: natives files may be re-copied while
                        // SF6 runs (quick testing). PAK edits, game-folder tools and renames still need the game closed.
                        bool looseOnly = method == ReplaceMethods.Loose && journal.Ops.All(o => o.Kind == "file" && o.Path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase));
                        if (!looseOnly || JournalPending)
                        {
                            GameProcesses.RequireIdle(ActionText(description));
                        }
                        messages.Add("Changed while SF6 runs: switch outfits or reload the match to load the new files.");
                    }
                    if (BeforeArchivePayloads != null) BeforeArchivePayloads();
                    using (InstallMetrics.Measure("archive payloads")) PrepareArchivePayloads(current, next, journal, trashFolders, options.RecycleSurvivingFiles, observed);
                    foreach (ReplaceMod gone in current.Mods.Where(m => next.Find(m.Id) == null))
                    {
                        string storeDir = Safety.Under(StoreRoot(current), gone.Id), trash;
                        if (trashFolders != null && trashFolders.TryGetValue(gone.Id, out trash))
                        {
                            var record = new ReplaceRemovedRecord { GameRoot = GameRoot, RemovedUtc = DateTime.UtcNow.ToString("o"), Index = current.Mods.IndexOf(gone), Mod = gone };
                            string folder = Path.Combine(StoreRoot(current), RemovedFolderName, trash);
                            trashFolders[gone.Id] = folder;
                            journal.TrashAfterCommit.Add(new TrashMove { From = storeDir, To = folder, RecordJson = Json.Serializer().Serialize(record) });
                        }
                        else journal.CleanupAfterCommit.Add(storeDir);
                    }
                    foreach (ReplaceMod added in next.Mods.Where(m => current.Find(m.Id) == null)) journal.CreatedPaths.Insert(0, Safety.Under(StoreRoot(next), added.Id));
                }
                catch { Cleanup(journal.CreatedPaths); throw; }
                finally { deferRenames = false; }
                using (InstallMetrics.Measure("execute")) Execute(current, next, journal, paks);
                PurgeForeignCopies();   // 1.0.1: another tool's file is kept only as this change's rollback (ReplaceEngineUninstall.cs)
                // 1.0.1: the patch row stays unbroken whatever left a gap (this change or another tool).
                if (!gameRunning && !fluffyRunning)
                    try { string gaps; using (InstallMetrics.Measure("fill patch gaps")) gaps = GapText(FillPatchGaps()); if (gaps.Length > 0) messages.Add(gaps); }
                    catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); messages.Add("A patch PAK is missing and couldn't be filled (" + ex.Message.TrimEnd('.') + "); the PAKs after it may not load."); }
                using (InstallMetrics.Measure("history")) RecordStateChange(description, current, next); // never throws
                if (trashWarning != null) messages.Add(trashWarning);   // 2.4.2: never "kept" when the copy wasn't saved
                return messages.Count == 0 ? "" : String.Join(" ", messages);
            }
        }

        // The Slotsloader this change leaves in the game folder, when it is another one than now and textures of extra outfits are
        // emptied: one that can't read them gets them back first (OutfitLinks.cs), or the change stops before it changed anything.
        private void CheckLinkedOutfits(ReplaceState next)
        {
            ReplaceMod loader = next.Mods.FirstOrDefault(m => m.Enabled && LoaderCostumePak.IsLoaderMod(m));
            ModFile dll = loader == null ? null : loader.Files.FirstOrDefault(f => f.Path.Equals(OutfitLinks.LoaderDll, StringComparison.OrdinalIgnoreCase));
            if (dll == null || !OutfitLinks.AnyEmptied(GameRoot) || Verified(GamePath(dll.Path), dll)) return;
            OutfitLinks.BeforeLoaderGoesIn(GameRoot, ReadPayload(next, loader, dll));
        }

        // ---- Public API

        // Publishes a prepared plan (files staged in plan.StagingFolder under the store root).
        internal ReplaceMod Install(ReplacePlan plan, string name, bool test, string replaceId) { return Install(plan, name, test, replaceId, null); }
        // 1.0.16 (PR #22 review, F2): aboveId: the record goes directly above that one (a main mod's addon record, new or
        // switched in place) in this same change: one Reconcile and one history entry (an in-place switch that moved is
        // still an Update), where a Move used to follow.
        // 1.0.18 (the user: "mods that are enabled last overwrite others"): a switch in place (same source with other
        // options, another build of a tool) goes to the top as a new install does, so what was installed last wins shared
        // files; Move up/down is for the exceptions. keepPlace: the same selection again (Reinstall from an edited source,
        // a Slotsloader update) stays where it is, and so does a record an ordered preset placed.
        internal ReplaceMod Install(ReplacePlan plan, string name, bool test, string replaceId, string aboveId) { return Install(plan, name, test, replaceId, aboveId, false); }
        internal ReplaceMod Install(ReplacePlan plan, string name, bool test, string replaceId, string aboveId, bool keepPlace)
        {
            if (plan == null || !plan.CanInstall) throw new IOException(plan == null ? "Nothing to install." : String.Join(" ", plan.Errors));
            ReplaceMod mod = null; string storeDir = null;
            var options = new ChangeOptions { Choice = DriftChoice.Refuse };
            try
            {
                Change("Install " + name, true, delegate(ReplaceState state)
                {
                    ReplaceMod existing = String.IsNullOrEmpty(replaceId) ? null : state.Find(replaceId);
                    if (!String.IsNullOrEmpty(replaceId) && existing == null) throw new IOException("The replacement to update no longer exists. Refresh and try again.");
                    ReplaceMod below = String.IsNullOrEmpty(aboveId) ? null : state.Find(aboveId);
                    if (!String.IsNullOrEmpty(aboveId) && below == null) throw new IOException("The main replacement for this addon no longer exists. Refresh and try again.");
                    AllocatePreparedPaks(plan, state, existing, below);
                    mod = PublishPrepared(plan, name, test, state, out storeDir);
                    string root = StoreRoot(state);
                    if (existing != null)
                    {
                        if (LoaderCostumePak.IsLoaderMod(existing) && LoaderCostumePak.IsLoaderMod(mod)) options.LoaderSwitchFrom = existing.Id;
                        int at = state.Mods.IndexOf(existing); mod.Enabled = existing.Enabled; mod.PresetLayer = existing.PresetLayer; mod.KeepChanges = existing.KeepChanges && !LoaderCostumePak.IsLoaderMod(mod);
                        if (keepPlace || existing.PresetLayer) state.Mods[at] = mod;
                        else { state.Mods.RemoveAt(at); state.Mods.Insert(0, mod); historySwitched = existing.Id; }   // still an Update in History
                    }
                    else state.Mods.Insert(0, mod);
                    if (below != null && !ReferenceEquals(below, mod)) { state.Mods.Remove(mod); state.Mods.Insert(state.Mods.IndexOf(below), mod); historySwitched = existing == null ? null : existing.Id; }
                    if (String.IsNullOrEmpty(state.StoreRoot)) state.StoreRoot = root;
                    return state;
                }, options, null, null);
            }
            catch
            {
                if (storeDir != null && Directory.Exists(storeDir) && !LoadState().Mods.Any(m => mod != null && m.Id == mod.Id)) { try { Installer.MoveDirectory(storeDir, plan.StagingFolder); } catch { } }
                throw;
            }
            finally { historySwitched = null; }
            return mod;
        }
        private string historySwitched;   // the record an Install with aboveId switched in place (HistoryHooks: an Update)

        private ReplaceMod PublishPrepared(ReplacePlan plan, string name, bool test, ReplaceState state, out string storeDir, string newId = null)
        {
            var mod = new ReplaceMod { Id = newId ?? Guid.NewGuid().ToString("N"), Name = name, SourcePath = plan.SourcePath, Kind = plan.Kind, InstalledUtc = DateTime.UtcNow.ToString("o"), SelectedIds = plan.SelectedIds.ToList(), OnlyParts = (plan.OnlyParts ?? new List<string>()).ToList(), Enabled = true, Test = test, Affects = plan.AffectsText };
            mod.ArchiveSha = plan.ArchiveSha; mod.ArchiveStamp = plan.ArchiveStamp; mod.ArchiveSize = plan.ArchiveSize;
            mod.Files = plan.Files.Select(f => new ModFile { ArchiveEntry = plan.ArchiveSha != null && !f.Fixes.Any(x => x.Changed) ? f.EntryPath : null, Path = f.Path, Sha256 = f.Sha256, Size = f.Size, Fixes = String.Join("; ", f.Fixes.Where(x => x.Changed).Select(x => x.Message)) }).ToList();
            mod.Notes = plan.Items.Where(i => i.Level == "fix" || i.Level == "warn").Select(i => i.Text).Where(x => !FitCheck.IsNote(x) && !TextureLinks.IsNote(x)).ToList();   // the fit: true only until the main mod or an addon follows
            foreach (ModFile f in mod.Files) ValidateDestination(f.Path);
            string root = StoreRoot(state);
            storeDir = Safety.Under(root, mod.Id);
            if (!IsUnder(plan.StagingFolder, root)) throw new IOException("Prepared files must be staged inside the replacement store.");
            using (InstallMetrics.Measure("store move")) Installer.MoveDirectory(plan.StagingFolder, storeDir);
            foreach (ModFile f in mod.Files)
            {
                string stored = Safety.Under(storeDir, f.Path);
                if (!File.Exists(stored) || new FileInfo(stored).Length != f.Size) throw new IOException("The stored copy of " + f.Path + " is missing or changed.");
            }
            return mod;
        }

        internal string SetEnabled(string id, bool enabled)
        {
            return Change(enabled ? "Enable replacement" : "Disable replacement", true, delegate(ReplaceState s) { ReplaceMod m = Need(s, id); m.Enabled = enabled; return s; }, false, null);
        }
        // 1.0.18: several selected rows on the Installed page, one change.
        internal string SetEnabled(IList<string> ids, bool enabled)
        {
            return Change(enabled ? "Enable replacements" : "Disable replacements", true, delegate(ReplaceState s) { foreach (string id in ids) Need(s, id).Enabled = enabled; return s; }, false, null);
        }
        internal string Move(string id, int delta)
        {
            int from = -1, target = -1;
            string result = Change("Change replacement priority", true, delegate(ReplaceState s)
            {
                ReplaceMod m = Need(s, id); int at = s.Mods.IndexOf(m), to = Math.Max(0, Math.Min(s.Mods.Count - 1, at + delta));
                from = at; target = to;
                s.Mods.RemoveAt(at); s.Mods.Insert(to, m); return s;
            }, false, null);
            RecordMove(id, from, target);   // 2.4.1 history
            return result;
        }
        // 1.0.18: the Installed page's Move up/down clicks, saved together (MainFormMove.cs): the records in this order
        // (ids no longer installed are skipped; a record missing from it keeps its index), one change, one history entry
        // per moved record.
        internal string SetOrder(IList<string> order, IEnumerable<string> moved)
        {
            var from = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase); var to = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
            var movedIds = (moved ?? new string[0]).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
            string result = Change("Change replacement priority", true, delegate(ReplaceState s)
            {
                var rank = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
                for (int i = 0; i < order.Count; i++) if (!rank.ContainsKey(order[i])) rank[order[i]] = i;
                foreach (string id in movedIds) from[id] = s.Mods.FindIndex(m => String.Equals(m.Id, id, StringComparison.OrdinalIgnoreCase));
                var listed = s.Mods.Where(m => rank.ContainsKey(m.Id)).OrderBy(m => rank[m.Id]).ToList();
                var slots = Enumerable.Range(0, s.Mods.Count).Where(i => rank.ContainsKey(s.Mods[i].Id)).ToList();
                for (int k = 0; k < slots.Count; k++) s.Mods[slots[k]] = listed[k];
                foreach (string id in movedIds) to[id] = s.Mods.FindIndex(m => String.Equals(m.Id, id, StringComparison.OrdinalIgnoreCase));
                return s;
            }, false, null);
            foreach (string id in movedIds) { int a, b; if (from.TryGetValue(id, out a) && to.TryGetValue(id, out b) && a >= 0 && b >= 0) RecordMove(id, a, b); }
            return result;
        }
        // Uninstall keeps a recoverable copy (see RestoreRemoved); a reverted test install does not.
        // 2.2.0: files another tool changed never block an uninstall: Ask throws a DriftException naming them
        // (the window and the CLI ask, then call again with RestoreOriginal or KeepCurrent).
        internal string Uninstall(string id) { return Uninstall(id, DriftChoice.Ask); }
        internal string Uninstall(string id, DriftChoice choice) { string folder; return Uninstall(id, true, out folder, choice); }
        internal string Uninstall(string id, bool recoverable, out string removedFolder) { return Uninstall(id, recoverable, out removedFolder, recoverable ? DriftChoice.Ask : DriftChoice.Refuse); }
        internal string Uninstall(string id, bool recoverable, out string removedFolder, DriftChoice choice)
        {
            var trash = recoverable ? new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) { { id, id + "-" + DateTime.UtcNow.ToString("yyyyMMddHHmmss") + "-" + Guid.NewGuid().ToString("N").Substring(0, 6) } } : null;
            bool loader = LoaderCostumePak.IsLoaderMod(LoadState().Mods.FirstOrDefault(m => m.Id == id));
            string result = Change("Uninstall replacement", true, delegate(ReplaceState s) { s.Mods.Remove(Need(s, id)); ForgetParkedLoader(s, id); return s; }, new ChangeOptions { Choice = choice }, null, trash);
            removedFolder = trash == null ? null : trash[id];
            return loader ? (result + " " + AfterLoaderRemoved()).Trim() : result;
        }

        internal const string RemovedFolderName = ".removed";

        // Removed replacements kept by Uninstall, newest first. Unreadable folders are skipped.
        internal List<RemovedReplacement> ListRemoved()
        {
            var result = new List<RemovedReplacement>();
            foreach (string root in RemovedRoots())   // 2.4.2: earlier store roots too (ReplaceEngineRecovery.cs)
            {
                string container = Path.Combine(root, RemovedFolderName);
                if (!Directory.Exists(container)) continue;
                foreach (string folder in Directory.GetDirectories(container))
                {
                    try { RemovedReplacement r = ReadRemoved(folder); if (r != null) result.Add(r); }
                    catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
                }
            }
            return result.OrderByDescending(r => r.Record.RemovedUtc, StringComparer.Ordinal).ToList();
        }

        internal RemovedReplacement ReadRemoved(string folder)
        {
            string full = Path.GetFullPath(folder);
            if (!String.Equals(Path.GetFileName(Path.GetDirectoryName(full)), RemovedFolderName, StringComparison.OrdinalIgnoreCase)) throw new IOException("Not a removed-replacement folder: " + folder);
            Safety.NoReparseChain(full);
            string recordFile = Path.Combine(full, "record.json"), files = Path.Combine(full, "files");
            if (!File.Exists(recordFile) || !Directory.Exists(files)) return null;
            ReplaceRemovedRecord record = Json.Read<ReplaceRemovedRecord>(recordFile);
            if (record == null || record.Format != "sf6-replace-removed-v1" || record.Mod == null || String.IsNullOrEmpty(record.Mod.Id) || record.Mod.Files == null) throw new IOException("Unrecognized removed-replacement record: " + recordFile);
            if (record.Mod.SelectedIds == null) record.Mod.SelectedIds = new List<string>();
            if (record.Mod.OnlyParts == null) record.Mod.OnlyParts = new List<string>();
            if (record.Mod.Notes == null) record.Mod.Notes = new List<string>();
            long bytes = 0; foreach (ModFile f in record.Mod.Files) { string p = Safety.Under(files, f.Path); if (File.Exists(p)) bytes += new FileInfo(p).Length; }
            return new RemovedReplacement { Folder = full, Record = record, Bytes = bytes };
        }

        // Puts a removed replacement back exactly: its files, enabled state and priority.
        internal string RestoreRemoved(string folder, out ReplaceMod restored)
        {
            RemovedReplacement removed = ReadRemoved(folder);
            if (removed == null) throw new IOException("That removed replacement is incomplete or was already restored.");
            if (!String.Equals(Path.GetFullPath(removed.Record.GameRoot ?? "").TrimEnd(Path.DirectorySeparatorChar), GameRoot, StringComparison.OrdinalIgnoreCase)) throw new IOException("'" + removed.Name + "' was removed from another game folder (" + removed.Record.GameRoot + ").");
            ReplaceMod mod = removed.Record.Mod;
            string files = Path.Combine(removed.Folder, "files");
            foreach (ModFile f in mod.Files)
            {
                OperationContext.ThrowIfCancellationRequested();
                string p = Safety.Under(files, f.Path);
                if (!File.Exists(p) || Sha(p) != f.Sha256) throw new IOException("The removed copy of '" + mod.Name + "' is incomplete: " + f.Path + " is missing or changed.");
            }
            string storeDir = null; bool done = false;
            try
            {
                string result = Change("Restore " + mod.Name, true, delegate(ReplaceState s)
                {
                    if (s.Find(mod.Id) != null) throw new IOException("'" + mod.Name + "' is already installed.");
                    string root = StoreRoot(s);
                    storeDir = Safety.Under(root, mod.Id);
                    if (Directory.Exists(storeDir)) throw new IOException("The replacement store already holds " + storeDir + ".");
                    foreach (ModFile f in mod.Files)
                    {
                        string target = Safety.Under(storeDir, f.Path);
                        Directory.CreateDirectory(Path.GetDirectoryName(target));
                        File.Copy(Safety.Under(files, f.Path), target);
                    }
                    s.Mods.Insert(RestoreIndex(s.Mods, removed.Record), mod);   // 2.4.2: below replacements installed since
                    if (String.IsNullOrEmpty(s.StoreRoot)) s.StoreRoot = root;
                    return s;
                }, false, null);
                done = true;
                try { Directory.Delete(removed.Folder, true); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
                restored = mod;
                return result;
            }
            finally
            {
                if (!done && storeDir != null && Directory.Exists(storeDir)) { try { if (LoadState().Find(mod.Id) == null) Directory.Delete(storeDir, true); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); } }
            }
        }

        // Permanently deletes a removed replacement's retained copy.
        internal void DeleteRemoved(string folder)
        {
            if (IsLeftoverCopy(folder)) { DiscardLeftoverCopy(folder, null); return; }   // 1.0.11: a leftover PAK's Undo copy goes to the Recycle Bin
            if (IsLeftoverFilesCopy(folder)) { DiscardLeftoverFilesCopy(folder, null); return; }   // 19 Dec 2026: removed leftover files too
            RemovedReplacement removed = ReadRemoved(folder);
            if (removed == null && !Directory.Exists(folder)) return;
            Directory.Delete(Path.GetFullPath(folder), true);
        }
        internal string KeepTest(string id)
        {
            using (Lock())
            {
                ReplaceState s = LoadState(); ReplaceMod m = Need(s, id); if (!m.Test) return "";
                m.Test = false; s.Generation++; DurableFile.WriteJson(StatePath, s); return "";
            }
        }
        // Puts every installed replacement back (re-copies files, re-invalidates entries) after
        // a game update, a Steam file check or changes made by other tools. Re-runs the fixes
        // on stored files with the current game's type signatures first.
        // 2.4.0: SlotsLoader was uninstalled by this app. Its generated costume pak would keep loading the old
        // extra outfits with no loader to rebuild it: it is taken out of the row (LoaderCostumePak.Remove) unless a
        // SlotsLoader is still in the game folder (another copy, e.g. installed with Fluffy).
        internal string AfterLoaderRemoved()
        {
            try { return LoaderCostumePak.LoaderPresent(GameRoot) ? "" : LoaderCostumePak.Remove(GameRoot); }
            catch (OutfitLinks.OnlyCopyException ex) { Program.Log(ex); return ex.Message; }
            catch (Exception ex) { Program.Log(ex); return "The costume pak Slotsloader generated could not be checked (" + ex.Message.TrimEnd('.') + ")."; }
        }
        // The Installed page's "Remove it" (and CLI loader-pak-remove): refused while SF6 runs or a loader is installed.
        internal string RemoveOrphanedCostumePak()
        {
            if (GameProcesses.Probe.IsGameRunning()) throw new IOException("Close SF6 first: it keeps its paks open.");
            if (LoaderCostumePak.LoaderPresent(GameRoot)) throw new IOException("Slotsloader is installed; its costume pak is in use. Uninstall Slotsloader to remove it.");
            string result = LoaderCostumePak.Remove(GameRoot);
            return result.Length == 0 ? "No costume pak generated by Slotsloader was found." : result;
        }

        internal string Reapply()
        {
            string refixed = RefixStore();
            string result = Change("Reapply replacements", true, delegate(ReplaceState s) { return s; }, true, null);
            return (refixed + " " + result).Trim();
        }
        internal string RestoreAll() { return RestoreAll(DriftChoice.Ask); }
        internal string RestoreAll(DriftChoice choice) { List<string> kept; return RestoreAll(choice, out kept, false); }
        // 2.4.1: the window keeps a recoverable copy of every record (RestoreRemoved puts each back at its index).
        internal string RestoreAll(DriftChoice choice, out List<string> removedFolders) { return RestoreAll(choice, out removedFolders, true); }
        private string RestoreAll(DriftChoice choice, out List<string> removedFolders, bool recoverable)
        {
            ReplaceState before = LoadState();
            bool loader = before.Mods.Any(LoaderCostumePak.IsLoaderMod);
            string stamp = DateTime.UtcNow.ToString("yyyyMMddHHmmss") + "-" + Guid.NewGuid().ToString("N").Substring(0, 6);
            var trash = recoverable ? before.Mods.ToDictionary(m => m.Id, m => m.Id + "-" + stamp, StringComparer.OrdinalIgnoreCase) : null;
            string result = Change("Restore original game files", true, delegate(ReplaceState s) { s.Mods.Clear(); return s; }, new ChangeOptions { Choice = choice, IncludeReleased = true }, null, trash);
            removedFolders = trash == null ? new List<string>() : trash.Values.ToList();
            if (loader) result = (result + " " + AfterLoaderRemoved()).Trim();
            string natives = Path.Combine(GameRoot, "natives");
            if (Directory.Exists(natives))
            {
                int left = Directory.GetFiles(natives, "*", SearchOption.AllDirectories).Length;
                result = (result + " The natives folder still has " + ReplacePlanner.N(left, "file") + " the Manager didn't install (another mod manager's or manual mods).").Trim();
            }
            return result;
        }
        internal string SwitchMethod(string method)
        {
            if (method != ReplaceMethods.Loose && method != ReplaceMethods.Pak) throw new ArgumentException("Unknown method " + method);
            return Change("Switch the replacement method", true, delegate(ReplaceState s) { return s; }, false, method);
        }

        private static ReplaceMod Need(ReplaceState s, string id)
        {
            ReplaceMod m = s.Find(id); if (m == null) throw new IOException("That replacement no longer exists. Refresh the list."); return m;
        }

        private string RefixStore()
        {
            using (Lock())
            {
                if (JournalPending)
                {
                    GameProcesses.RequireIdle("finish the interrupted replacement change");
                    Recover();
                }
                ReplaceState state = LoadState();
                if (state.Mods.Count == 0) return "";
                GamePaks paks = GamePaks.Load(GameRoot);
                GameReference reference = GameReference.Load(GameRoot, paks.Base, paks.Dlc); reference.UseLinks(GameRoot, paks);
                int changed = 0;
                var unreadable = new List<string>();
                foreach (ReplaceMod mod in state.Mods)
                {
                    // 25 Nov 2026: also a PAK mod's patch PAK and prefabs (PakModFixes.cs: outdated type signatures inside).
                    var candidates = mod.Files.Where(f => (f.Path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase) && f.Size <= 256L * 1024 * 1024 &&
                        (f.Path.IndexOf(".user.", StringComparison.OrdinalIgnoreCase) >= 0 || f.Path.IndexOf(".tex.", StringComparison.OrdinalIgnoreCase) >= 0 ||
                        f.Path.EndsWith(".scn.20", StringComparison.OrdinalIgnoreCase) || f.Path.EndsWith(".pfb.17", StringComparison.OrdinalIgnoreCase) || MaterialUpdate.IsMaterial(f.Path)))   // 7 Dec 2026: materials
                        || (IsPatchPakPath(f.Path) && f.Size <= PakModFixes.PakReadLimit)).ToList();
                    reference.ModPaths = mod.Files.Select(x => x.Path).ToList();   // 7 Dec 2026 (MaterialUpdate.cs)
                    var paths = new Dictionary<ModFile,string>();
                    var missing = new List<ModFile>();
                    foreach (ModFile f in candidates)
                    {
                        string stored = StoreFile(state, mod, f);
                        paths[f] = stored;
                        if (f.ArchiveEntry == null || File.Exists(stored)) continue;
                        string live = GamePath(f.Path);
                        if (Verified(live, f)) paths[f] = live;
                        else missing.Add(f);
                    }
                    // A mod whose archive is gone keeps its files as they are; the others still update (the missing
                    // files stay unreadable below, so they are skipped).
                    try { Hydrate(state, mod, missing); }
                    catch (IOException ex) { unreadable.Add(mod.Name); Program.Log(ex); }
                    catch (InvalidDataException ex) { unreadable.Add(mod.Name); Program.Log(ex); }
                    catch (UnauthorizedAccessException ex) { unreadable.Add(mod.Name); Program.Log(ex); }
                    foreach (ModFile f in candidates)
                    {
                        string stored = StoreFile(state, mod, f), readable = paths[f];
                        if (!File.Exists(readable) || new FileInfo(readable).Length > (IsPatchPakPath(f.Path) ? PakModFixes.PakReadLimit : 256L * 1024 * 1024)) continue;
                        List<FixResult> quick;
                        if (f.Path.IndexOf(".tex.", StringComparison.OrdinalIgnoreCase) >= 0 && ModFixes.TextureFileOk(readable, out quick)) continue;   // 1.0.1: nothing to repair (header only)
                        byte[] data = File.ReadAllBytes(readable);
                        List<FixResult> fixes = ModFixes.UpgradeModFile(ref data, reference, f.Path);
                        if (!fixes.Any(x => x.Changed)) continue;
                        string fresh = stored + ".refix-" + Guid.NewGuid().ToString("N").Substring(0, 6);
                        Directory.CreateDirectory(Path.GetDirectoryName(stored));
                        DurableFile.Write(fresh, data);
                        DurableFile.Publish(fresh, stored);
                        f.ArchiveEntry = null; f.Sha256 = Sha(data); f.Size = data.Length; changed++;
                    }
                }
                string skipped = unreadable.Count == 0 ? "" : " Not checked for the current game version: " + String.Join(", ", unreadable.Distinct()) +
                    " (the original archive is not in your Mod libraries).";
                if (changed == 0) return skipped.Trim();
                state.Generation++; DurableFile.WriteJson(StatePath, state);
                return ReplacePlanner.N(changed, "stored file") + " updated for the current game version." + skipped;
            }
        }

        // 1.0.1: a program at the top of a mod (e.g. Slotsloader's SF6_SlotsClean.exe) that the game folder doesn't
        // have is a helper to run by hand: the planner skips it with a note. One the game has (its own exe) still blocks.
        internal static bool SkippedProgram(string path, string gameRoot)
        {
            string p = PakHash.Normalize(path).TrimStart('/');
            if (p.IndexOf('/') >= 0 || !p.EndsWith(".exe", StringComparison.OrdinalIgnoreCase)) return false;
            try { return !File.Exists(Path.Combine(gameRoot, p)); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }

        // 1.0.21 (the user): files of the Slots Loader zip that are not installed into the game folder. The zip stays the
        // suite's own file (size and SHA-256 checked against dependencies.json), so it is still downloaded whole; only these
        // are left out when it is unpacked. A trailing slash marks a folder. Applies to any package that ships the Slots Loader's
        // plugin (the approved zip, one downloaded by hand from the suite's releases, the all-in-one), whatever its SHA-256.
        internal static readonly string[] SkippedLoaderFiles =
        {
            "SF6_SlotsClean.exe",                                            // clean-up tool run by hand (the loader never starts it);
                                                                             // skipped even when a copy is in the game folder, which
                                                                             // used to refuse the install; that copy is left alone
            "reframework/data/SF6_CostumeSlots_data/slots_loader_cover.jpg", // cover picture for mod managers; the game never reads it
            "reframework/plugins/report_mod.dll",                            // Report a bug: Manager mode keeps it off
            "reframework/data/SF6_ReportMod_data/",                          // Report a bug's texts and settings
            "reframework/costume_mods/SF6_CostumeAudit.ps1",                 // audit script run by hand
            "reframework/costume_mods/SF6_CostumeAudit.bat",
            "reframework/costume_mods/LISEZMOI.txt",                         // French readme beside the audit script
            "reframework/data/SF6_TitleSlots_Data/game_title.jpg",           // the user: preview of the game's own title in Title Screen
                                                                             // Selection; without it that row shows no picture (stage_loader.cpp)
        };
        // 26 Nov 2026 (the user: "the minimum things needed to function"): the same for a package that ships SF6 Native Core
        // (LoaderFlags.CorePlugin). The core reads neither: one is a tool run by hand after a crash, the other the text of
        // the News tabs, which the core leaves out when the Manager installed the Slots Loader.
        internal static readonly string[] SkippedCoreFiles =
        {
            "reframework/data/sf6core/SF6_CrashReport.bat",   // crash report tool run by hand (it can upload the report)
            "reframework/data/sf6core/changelog.json",        // the News screen's OverDrive Changelog tab
        };
        internal static bool SkippedCoreFile(string path)
        {
            string p = PakHash.Normalize(path ?? "").TrimStart('/');
            return SkippedCoreFiles.Any(s => p.Equals(s, StringComparison.OrdinalIgnoreCase));
        }
        internal static bool HasCorePlugin(IEnumerable<string> paths) { return (paths ?? new string[0]).Any(p => String.Equals(PakHash.Normalize(p ?? "").TrimStart('/'), LoaderFlags.CorePlugin, StringComparison.OrdinalIgnoreCase)); }
        internal static bool SkippedLoaderFile(string path)
        {
            string p = PakHash.Normalize(path ?? "").TrimStart('/');
            foreach (string s in SkippedLoaderFiles)
                if (s.EndsWith("/") ? p.StartsWith(s, StringComparison.OrdinalIgnoreCase) : p.Equals(s, StringComparison.OrdinalIgnoreCase)) return true;
            return false;
        }

        // 1.0.1 (user decision): while an external mod manager has any mod installed, the Manager doesn't change game
        // files beside it: only Extra outfits (costume_mods) and the Slotsloader Fork install. Replacements, PAK mods
        // and other tool mods wait until that manager is empty; uninstalling the Manager's own mods still works.
        internal static string ExternalLockReason(FluffyInstalls fluffy)
        {
            int n = fluffy == null ? 0 : fluffy.Mods.Count;
            // Whole sentences; each ends with ExternalLockTail (IsExternalLock and ExternalLockShort rely on that).
            return n == 0 ? null : String.Format(n == 1
                ? "The external mod manager has {0} mod installed, so only Extra outfit, Slotsloader, Native Core and REFramework install here. Uninstall them there to use Replace original."
                : "The external mod manager has {0} mods installed, so only Extra outfit, Slotsloader, Native Core and REFramework install here. Uninstall them there to use Replace original.", n);
        }
        private const string ExternalLockTail = " installed, so only Extra outfit, Slotsloader, Native Core and REFramework install here. Uninstall them there to use Replace original.";
        // 1.0.11: the lockout among a health check's errors, and its short form ("The external mod manager has N mods").
        internal static bool IsExternalLock(string reason) { return reason != null && reason.EndsWith(ExternalLockTail, StringComparison.Ordinal); }
        internal static string ExternalLockShort(string reason) { return IsExternalLock(reason) ? reason.Substring(0, reason.Length - ExternalLockTail.Length) : reason; }
        // 1.3: the lockout as the Replace panel's one line, a whole sentence per count (so each language words it whole).
        internal static string ExternalLockLine(string reason, bool first)
        {
            var m = System.Text.RegularExpressions.Regex.Match(ExternalLockShort(reason) ?? "", @" (\d+) mods?$");
            int n;
            if (!IsExternalLock(reason) || !m.Success || !Int32.TryParse(m.Groups[1].Value, System.Globalization.NumberStyles.None, System.Globalization.CultureInfo.InvariantCulture, out n)) return ExternalLockShort(reason);
            return String.Format(n == 1
                ? (first ? "The external mod manager has 1 mod installed · uninstall it there first" : "The external mod manager has 1 mod installed · uninstall it there or use Extra outfit")
                : (first ? "The external mod manager has {0} mods installed · uninstall them there first" : "The external mod manager has {0} mods installed · uninstall them there or use Extra outfit"), n);
        }
        internal string ExternalLockReason() { return ExternalLockReason(Fluffy()); }
        // 1.0.10 (the user): plain REFramework installs and updates past the lockout like Slotsloader (one dinput8.dll in
        // the game folder, no PAK or natives edits), unless the external manager installed dinput8.dll: then it is updated there.
        internal const string ReFrameworkFluffyReason = "The external mod manager installed REFramework (dinput8.dll), so update it there.";
        internal static bool ReFrameworkByFluffy(FluffyInstalls fluffy) { return fluffy != null && fluffy.OwnersOf("dinput8.dll").Count > 0; }
        internal const string NativeCoreFluffyReason = "The external mod manager installed SF6 Native Core, so update it there.";
        // The Native Core's own files only: its plugin, and its data folder (reframework/data/sf6core/).
        internal static bool IsPlainNativeCore(IEnumerable<string> paths)
        {
            List<string> list = (paths ?? new string[0]).Select(p => PakHash.Normalize(p ?? "").TrimStart('/')).ToList();
            return list.Any(p => p.Equals(LoaderFlags.CorePlugin, StringComparison.OrdinalIgnoreCase))
                && list.All(p => p.Equals(LoaderFlags.CorePlugin, StringComparison.OrdinalIgnoreCase) || p.StartsWith("reframework/data/sf6core/", StringComparison.OrdinalIgnoreCase));
        }
        // The lockout for one package's or record's files: null for Slotsloader and for plain REFramework the external manager doesn't own.
        internal static string ExternalLockReason(FluffyInstalls fluffy, IEnumerable<string> files)
        {
            List<string> list = (files ?? new string[0]).ToList();
            if (list.Any(p => String.Equals(PakHash.Normalize(p ?? "").TrimStart('/'), LoaderCostumePak.PluginPath, StringComparison.OrdinalIgnoreCase))) return null;
            string locked = ExternalLockReason(fluffy);
            // 26 Nov 2026: plain SF6 Native Core goes past it like Slotsloader (a plugin and its data folder, no PAK or
            // natives edits), unless the external manager installed it: then it is updated there.
            if (locked != null && IsPlainNativeCore(list)) return fluffy.OwnersOf(LoaderFlags.CorePlugin).Count > 0 ? NativeCoreFluffyReason : null;
            if (locked == null || !ReplacePlanner.IsPlainReFramework(list)) return locked;
            return ReFrameworkByFluffy(fluffy) ? ReFrameworkFluffyReason : null;
        }

        // A change that puts game files in place: a mod added, enabled, updated or moved, Reapply, or a method switch.
        // Removing or disabling never does (the files under it are the game's or the Manager's own lower copies).
        private static bool AddsGameFiles(ReplaceState current, ReplaceState next, ChangeOptions options, string methodOverride, string currentMethod, FluffyInstalls fluffy)
        {
            if (options.Choice == DriftChoice.Repair) return true;
            if (methodOverride != null && !String.Equals(methodOverride, currentMethod, StringComparison.OrdinalIgnoreCase)) return true;
            foreach (ReplaceMod m in next.Mods.Where(x => x.Enabled && ExternalLockReason(fluffy, x.Files.Select(f => f.Path)) != null))   // Slotsloader, plain REFramework (1.0.10)
            {
                ReplaceMod was = current.Find(m.Id);
                if (was == null || !was.Enabled || !was.Files.Select(f => f.Path + "|" + f.Sha256).OrderBy(x => x, StringComparer.OrdinalIgnoreCase).SequenceEqual(m.Files.Select(f => f.Path + "|" + f.Sha256).OrderBy(x => x, StringComparer.OrdinalIgnoreCase), StringComparer.OrdinalIgnoreCase)) return true;
            }
            var before = current.Mods.Where(m => next.Find(m.Id) != null).Select(m => m.Id);
            var after = next.Mods.Where(m => current.Find(m.Id) != null).Select(m => m.Id);
            return !before.SequenceEqual(after, StringComparer.OrdinalIgnoreCase);
        }

        // Paths a mod may never write.
        internal static void ValidateDestination(string path)
        {
            string p = PakHash.Normalize(path).TrimStart('/');
            Safety.ArchivePath(p);
            string low = p.ToLowerInvariant(), leaf = low.Split('/').Last();
            bool root = low.IndexOf('/') < 0;
            // 2.5.6: a PAK mod's .pak arrives here already named as the next patch PAK (ReplacePlanner); nothing else may write one.
            if (!(root && IsPatchPakPath(p)) && (System.Text.RegularExpressions.Regex.IsMatch(leaf, @"^re_chunk_\d+\.pak") || (low.EndsWith(".pak") && !low.StartsWith("natives/"))))
                throw new IOException(p + ": only a PAK mod's .pak can be added, as the next patch PAK; the game's own PAKs are never written.");
            if (root && leaf.EndsWith(".exe")) throw new IOException(p + ": programs (.exe) are never installed into the game folder.");
            if (root && leaf.StartsWith("steam_api")) throw new IOException(p + ": Steam files are never replaced.");
            if (low.StartsWith("dlc/")) throw new IOException(p + ": DLC files are never overwritten.");
            if (leaf == LooseLoader.ConfigName.ToLowerInvariant() && root) throw new IOException(p + ": mods can't replace REFramework's config.");
            if (low.StartsWith("reframework/costume_mods/") && low.Substring("reframework/costume_mods/".Length).Contains("/")) throw new IOException(p + ": use Extra outfit mode for extra outfit folders.");
            if (low.Contains("/.slotsloader-installer") || low.StartsWith(".slotsloader-installer")) throw new IOException(p + ": Manager storage is not a game file.");
            if (leaf == CrashReporter.RenamedName.ToLowerInvariant()) throw new IOException(p + ": the crash reporter backup is not replaced.");
        }

        // ---- Status
        internal List<HealthItem> CheckInstalledFiles(string id)
        {
            ReplaceState state = LoadState();
            ReplaceMod mod = state.Find(id);
            if (mod == null || !mod.Enabled) throw new IOException("This mod is no longer enabled. Refresh the Installed tab.");
            var deployments = state.Deployed.ToDictionary(d => d.Path, StringComparer.OrdinalIgnoreCase);
            var rows = new List<HealthItem>();
            int matches = 0, overridden = 0, done = 0;
            // Files a higher mod supplies, by that mod (the one that wins them in the game).
            var winners = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
            var ownData = new List<string>();   // 1.0.22: data files the mod rewrote itself (IsModData)
            var keptChanged = new List<string>();   // 1.0.22: changed files the user keeps (KeepsChanges)
            foreach (ModFile file in mod.Files)
            {
                OperationContext.ThrowIfCancellationRequested();
                OperationContext.Report("Checking " + Path.GetFileName(file.Path), done++, mod.Files.Count);
                DeployedFile deployed;
                if (!deployments.TryGetValue(file.Path, out deployed))
                {
                    ReleasedFile kept = state.Release(file.Path);
                    rows.Add(new HealthItem("warn", (kept != null && !String.IsNullOrEmpty(kept.Changer) ? "Left as " + kept.Changer + " changed it · " : "No active deployment · ") + file.Path));
                    continue;
                }
                if (!String.Equals(deployed.Owner, mod.Id, StringComparison.OrdinalIgnoreCase))
                {
                    overridden++;
                    ReplaceMod winner = state.Find(deployed.Owner);
                    string name = winner == null ? "another mod" : "'" + winner.Name + "'";
                    List<string> paths; if (!winners.TryGetValue(name, out paths)) winners[name] = paths = new List<string>();
                    paths.Add(file.Path);
                    continue;
                }
                try
                {
                    string full = GamePath(deployed.Path);
                    if (new FileInfo(full).Length != deployed.Size || !String.Equals(Sha(full), deployed.Sha256, StringComparison.OrdinalIgnoreCase))
                    {
                        if (WritesOwnData(state, deployed)) { matches++; ownData.Add(file.Path); }   // 1.0.22
                        else if (KeepsChanges(state, deployed)) { matches++; keptChanged.Add(file.Path); }
                        else rows.Add(new HealthItem("error", "Changed · " + file.Path));
                    }
                    else matches++;
                }
                catch (FileNotFoundException) { rows.Add(new HealthItem("error", "Missing · " + file.Path)); }
                catch (DirectoryNotFoundException) { rows.Add(new HealthItem("error", "Missing · " + file.Path)); }
                catch (IOException e) { rows.Add(new HealthItem("warn", "Could not check " + file.Path + " · " + e.Message)); }
                catch (UnauthorizedAccessException) { rows.Add(new HealthItem("warn", "Cannot read · " + file.Path)); }
            }
            string summary = "Verified " + matches + " of " + ReplacePlanner.N(mod.Files.Count, "installed file");
            if (overridden > 0) summary += " · " + overridden + " supplied by " + (winners.Count == 1 ? winners.Keys.First() : "other mods");
            rows.Insert(0, new HealthItem(rows.Count == 0 && matches > 0 ? "good" : "heading", summary));
            foreach (var winner in winners.OrderByDescending(w => w.Value.Count))
                rows.Add(new HealthItem("info", "Supplied by " + winner.Key + " (higher on the Installed page) · " + ReplacePlanner.N(winner.Value.Count, "file") +
                    " · " + String.Join(", ", winner.Value.Take(3).Select(Path.GetFileName)) + (winner.Value.Count > 3 ? ", …" : "")));
            if (ownData.Count > 0)
                rows.Add(new HealthItem("info", "Updated by the mod · " + ReplacePlanner.N(ownData.Count, "data file") + " · " + String.Join(", ", ownData.Take(3).Select(Path.GetFileName)) + (ownData.Count > 3 ? ", …" : "")));
            if (keptChanged.Count > 0)
                rows.Add(new HealthItem("info", "Changed, kept as it is · " + ReplacePlanner.N(keptChanged.Count, "file") + " · " + String.Join(", ", keptChanged.Take(3).Select(Path.GetFileName)) + (keptChanged.Count > 3 ? ", …" : "")));
            foreach (var fix in mod.Files.Where(f => !String.IsNullOrWhiteSpace(f.Fixes)).GroupBy(f => f.Fixes))
                rows.Add(new HealthItem("info", "Patched at install · " + ReplacePlanner.N(fix.Count(), "file") + " · " + fix.Key));
            foreach (string note in mod.Notes) rows.Add(new HealthItem("info", note));
            string links = TextureLinks.InstalledNote(GameRoot, mod.Files.Select(f => f.Path).Where(p => deployments.ContainsKey(p) && String.Equals(deployments[p].Owner, mod.Id, StringComparison.OrdinalIgnoreCase)), mod.Files.Select(f => f.Path));   // 28 Dec 2026
            if (links != null) { rows[0].Level = "heading"; rows.Add(new HealthItem("warn", links)); }
            return rows;
        }

        internal GameFilesStatus Status()
        {
            GameFilesStatus status = GameStatus(); KeepHashes();
            // 1.0.11: leftover patch PAKs (ReplaceLeftoverPaks.cs), last among the details (the summary quotes the first).
            try { status.LeftoverPaks = LeftoverPaks().Select(p => p.Name).ToList(); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            if (status.LeftoverPaks.Count > 0) status.Details.Add(LeftoverStatusText(status.LeftoverPaks));
            return status;
        }
        private GameFilesStatus GameStatus()
        {
            var status = new GameFilesStatus { JournalPending = JournalPending };
            try { status.OrphanCostumePaks = LoaderCostumePak.Orphaned(GameRoot).Select(p => p.Name).ToList(); }
            catch (Exception ex) { Program.Log(ex); }
            try { using (InstallMetrics.Measure("status orphaned rows")) status.OrphanedRows = OrphanedRows(out status.OrphanedRowsWhere); }   // 2.4.2 (PakRepair.cs)
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            ReplaceState state;
            try { RelocationReport relocation; state = LoadState(out relocation); status.Relocation = relocation; } catch (Exception ex) { status.Details.Add(ex.Message); return status; }
            status.ModsOff = state.ModsOff;   // 1.0.18 (ReplaceEngineModsOff.cs)
            if (state.Mods.Count == 0 && state.Deployed.Count == 0 && state.Released.Count == 0) return status;
            try
            {
                foreach (PakStamp stamp in state.Paks)
                {
                    string full = GamePath(stamp.Pak);
                    if (!File.Exists(full)) { status.PakChanged = true; status.Details.Add(stamp.Pak + " is missing"); continue; }
                    PakIndex p = GamePaks.Cached(full);
                    if (p.Length != stamp.Length || p.Fingerprint != stamp.Fingerprint || p.LayoutSha256() != stamp.LayoutSha) { status.PakChanged = true; status.Details.Add(stamp.Pak + " was updated"); continue; }
                    foreach (ZeroedRow z in state.Deployed.SelectMany(d => d.Zeroed).Where(z => String.Equals(z.Pak, stamp.Pak, StringComparison.OrdinalIgnoreCase)))
                        if (z.Index >= p.Count || !p.Entry(z.Index).Zeroed) status.RowsNotZero++;
                }
                if (status.RowsNotZero > 0) status.Details.Add(status.RowsNotZero + " invalidated PAK entries restored by another tool or a Steam file check");
                FluffyInstalls fluffy = null;
                foreach (DeployedFile d in state.Deployed)
                {
                    string full = GamePath(d.Path);
                    if (!File.Exists(full)) { status.FilesMissing++; continue; }
                    long length = new FileInfo(full).Length;
                    // Game-folder tool files (not natives) are small: compared by content, so a same-size build counts too.
                    bool changed = length != d.Size || (!d.Path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase) && length < 64L * 1024 * 1024 && StatusSha(full) != d.Sha256);
                    if (!changed) continue;
                    if (WritesOwnData(state, d)) { status.OwnDataChanged++; continue; }   // 1.0.22: the mod's own data, rewritten by the mod
                    if (KeepsChanges(state, d)) { status.KeptChanged.Add(d.Path); continue; }   // 1.0.22: the user's Keep changes
                    if (CanKeepChanges(state, d)) status.KeepableChanged.Add(d.Path);
                    status.FilesChanged++;
                    if (status.ChangedBy.Count < 6)
                    {
                        if (fluffy == null) fluffy = Fluffy();
                        string sha = length < 64L * 1024 * 1024 ? Sha(full) : null;
                        status.ChangedBy.Add(d.Path + " (by " + KnownBuilds.Changer(d.Path, sha, fluffy) + ")");
                    }
                }
                if (status.FilesMissing > 0) status.Details.Add(status.FilesMissing + " installed files are missing");
                CountBackups(state, status);
                if (status.FilesChanged > 0) status.Details.Add(status.FilesChanged + " installed files changed" + (status.ChangedBy.Count > 0 ? ": " + String.Join(", ", status.ChangedBy) : ""));
                status.Released = state.Released.Count; status.ForeignCopies = state.ForeignCopies.Count;
                if (status.Released > 0) status.Details.Add(String.Format(status.Released == 1 ? "{0} game file is kept from another tool ({1}); original kept in the Manager's Data folder" : "{0} game files are kept from another tool ({1}); originals kept in the Manager's Data folder", status.Released, String.Join(", ", state.Released.Take(3).Select(r => r.Path + " by " + r.Changer))));
                string basePath = Path.Combine(GameRoot, "re_chunk_000.pak");
                if (state.BaseAtInstall != null && File.Exists(basePath))
                {
                    PakIndex b = GamePaks.Cached(basePath);
                    status.BaseChanged = b.Length != state.BaseAtInstall.Length || b.Fingerprint != state.BaseAtInstall.Fingerprint || b.LayoutSha256() != state.BaseAtInstall.LayoutSha;
                }
                // 2.4.1: warn only when an installed, enabled mod actually depends on the loose file loader.
                List<ReplaceMod> needLoader = NeedLooseLoader(state, CurrentMethod(state));
                if (needLoader.Count > 0)
                {
                    string detail; status.LooseLoaderOff = LooseLoader.State(GameRoot, out detail) != LooseLoaderState.Enabled;
                    if (status.LooseLoaderOff) status.Details.Add("Needs the loose file loader: " + String.Join(", ", needLoader.Take(3).Select(m => "'" + m.Name + "'")) + (needLoader.Count > 3 ? " and " + (needLoader.Count - 3) + " more" : ""));
                }
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; status.Details.Add("Status check failed: " + ex.Message); }
            return status;
        }

        // 2.4.1: the installed, enabled mods whose files only reach the game through REFramework's loose file loader:
        // files under natives/ installed with the loose method (the PAK method invalidates the PAK entries instead).
        // SlotsLoader itself (amd_ags proxy, reframework plugin and data) never needs it, and a disabled mod is not
        // in the game folder, so neither triggers the warning on its own.
        internal static List<ReplaceMod> NeedLooseLoader(ReplaceState state, string method)
        {
            if (state == null || method != ReplaceMethods.Loose) return new List<ReplaceMod>();
            return state.Mods.Where(m => m.Enabled && !LoaderCostumePak.IsLoaderMod(m) && m.Files.Any(f => (f.Path ?? "").Replace('\\', '/').StartsWith("natives/", StringComparison.OrdinalIgnoreCase))).ToList();
        }

        // Backups this app keeps in Data (originals it overwrote, PAK TOC copies) and the stored
        // replacement copies, checked on disk. A missing original backup means that original cannot
        // be put back by an uninstall; a missing stored copy cannot be reapplied.
        internal static void CountBackups(ReplaceState state, GameFilesStatus status, Func<ReplaceMod, ModFile, string> storeFile)
        {
            status.BackupsRecorded = 0; status.BackupsMissing = 0; status.StoredMissing = 0; status.FirstMissingBackup = null; status.FirstMissingStored = null; status.StoredMissingMods.Clear();
            Action<string> backup = delegate(string path)
            {
                status.BackupsRecorded++;
                bool present; try { present = !String.IsNullOrEmpty(path) && File.Exists(path); } catch { present = false; }
                if (!present) { status.BackupsMissing++; if (status.FirstMissingBackup == null) status.FirstMissingBackup = String.IsNullOrEmpty(path) ? "(no path recorded)" : path; }
            };
            foreach (OriginalBackup o in state.Originals) backup(o.Backup);
            foreach (ReleasedFile r in state.Released) if (r.Original != null) backup(r.Original.Backup);
            foreach (PakStamp p in state.Paks.Where(p => !String.IsNullOrEmpty(p.Backup))) backup(p.Backup);
            for (int i = 0; i < state.Mods.Count; i++)
            {
                ReplaceMod m = state.Mods[i];
                MissingCopies missing = null;
                // 1.0.18: the archive serves its files only while it holds what was installed. A new stamp alone (an
                // Reorder bundle save, a restore, a sync tool) is checked by content once, as Reapply would read it (review
                // P2-1); an archive that can't be read now counts as usable, never as replaced.
                int archive = -1;   // -1 not read yet, 0 usable, 1 gone, 2 replaced by another file
                foreach (ModFile f in m.Files)
                {
                    string stored = null; bool present, sourceGone = false;
                    try
                    {
                        stored = storeFile(m, f);
                        present = File.Exists(stored);
                        if (!present && f.ArchiveEntry != null)
                        {
                            if (archive < 0)
                            {
                                try
                                {
                                    if (!File.Exists(m.SourcePath)) archive = 1;
                                    else if (m.ArchiveStamp == null || SourceReader.Stamp(m.SourcePath) == m.ArchiveStamp) archive = 0;
                                    else
                                    {
                                        long size;
                                        string sha;
                                        try { sha = BundleLayout.ArchiveHash(m.SourcePath, out size, m.ArchiveSize); }
                                        catch (InvalidDataException) { sha = ""; }
                                        archive = sha == m.ArchiveSha ? 0 : 2;
                                    }
                                }
                                catch (Exception ex) { if (ex is OutOfMemoryException) throw; archive = 0; }
                            }
                            present = archive == 0; sourceGone = !present;
                        }
                    }
                    catch { present = false; }
                    if (present) continue;
                    status.StoredMissing++; if (status.FirstMissingStored == null) status.FirstMissingStored = stored ?? (m.Id + "/" + f.Path);
                    // 1.0.18: per mod, so the banner and its details name the mod and the cause.
                    if (missing == null)
                    {
                        missing = new MissingCopies { ModId = m.Id, Name = m.Name, Kind = m.Kind == "Tool" ? "Tool mod" : m.Kind == "Mixed" ? "Tool mod + replacement" : "Replacement",
                            Source = m.SourcePath, Priority = i + 1, Total = m.Files.Count, Enabled = m.Enabled, SourceGone = true };
                        status.StoredMissingMods.Add(missing);
                    }
                    missing.Files++;
                    missing.SourceGone &= sourceGone;
                    if (sourceGone && archive == 2) missing.SourceReplaced = true;
                    if (!sourceGone && missing.FirstStored == null) missing.FirstStored = stored;
                }
            }
            if (status.BackupsMissing > 0) status.Details.Add(status.BackupsMissing + " of " + ReplacePlanner.N(status.BackupsRecorded, "backup") + " missing on disk (first: " + status.FirstMissingBackup + ")");
            status.MissingCopyLines.Clear();
            foreach (MissingCopies missing in status.StoredMissingMods)
                foreach (string line in missing.DetailLines()) { status.Details.Add(line); status.MissingCopyLines.Add(line); }
        }
        private void CountBackups(ReplaceState state, GameFilesStatus status) { CountBackups(state, status, delegate(ReplaceMod m, ModFile f) { return StoreFile(state, m, f); }); }

        // Last resort when the record is lost: rows that are zero now but hold a hash in the
        // TOC backup are restored, only when the PAK still has the backup's identity, every
        // other field matches, and the path is not one Fluffy says it installed.
        internal int RestoreFromTocBackup(string pakRelative)
        {
            using (Lock())
            {
                GameProcesses.RequireIdle("restore PAK entries");
                string full = GamePath(pakRelative);
                PakIndex p = PakIndex.Open(full);
                string layout = p.LayoutSha256();
                string meta = Directory.Exists(PakBackupDir) ? Directory.GetFiles(PakBackupDir, Path.GetFileName(full) + "-" + p.Length + "-" + p.Fingerprint.ToString("X8") + "-" + layout.Substring(0, 12) + ".json").FirstOrDefault() : null;
                if (meta == null) throw new IOException("No TOC backup matches the current " + pakRelative + " (size, fingerprint and layout).");
                PakStamp stamp = Json.Read<PakStamp>(meta);
                byte[] toc = File.ReadAllBytes(Path.ChangeExtension(meta, ".toc"));
                if (stamp.LayoutSha != layout || toc.Length != PakIndex.HeaderSize + p.Table.Length) throw new IOException("The TOC backup does not match the PAK layout.");
                var fluffyHashes = new HashSet<ulong>(Fluffy().OwnedPaths.Where(x => x.StartsWith("natives/", StringComparison.OrdinalIgnoreCase)).Select(PakHash.PathHash));
                var writes = new List<PakHashWrite>();
                for (int i = 0; i < p.Count; i++)
                {
                    int o = PakIndex.HeaderSize + i * PakIndex.EntrySize;
                    ulong backupHash = BitConverter.ToUInt64(toc, o);
                    if (backupHash == 0 || !p.Entry(i).Zeroed || fluffyHashes.Contains(backupHash)) continue;
                    writes.Add(new PakHashWrite { Index = i, Expected = new byte[8], Value = toc.Skip(o).Take(8).ToArray() });
                }
                PakWriter.WriteHashes(full, p.Length, p.Header, writes);
                GamePaks.Forget(full);
                return writes.Count;
            }
        }
    }
}
