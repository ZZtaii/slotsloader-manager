using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace SlotsInstaller
{
    // Data\leftover-files\<time>-<rand>\record.json + "SF6 leftover files"\natives\...: loose files removed on the user's click.
    public sealed class LeftoverFilesRecord
    {
        public string Format = "sf6-leftover-files-v1";
        public string GameRoot = "", RemovedUtc = "";
        public List<LeftoverFileEntry> Files = new List<LeftoverFileEntry>();
        public List<string> Folders = new List<string>();   // folders below natives the removal emptied (Undo makes them again)
    }
    public sealed class LeftoverFileEntry
    {
        public string Path = "";
        public long Length;
    }

    internal sealed class LeftoverFile
    {
        internal string Path;          // game-relative, forward slashes ("natives/stm/...")
        internal long Length;
        internal bool WaitsForRepair;  // may stand in for a game file another tool turned off (see FindLeftoverFiles)
    }
    internal sealed class LeftoverFileSet
    {
        internal List<LeftoverFile> Files = new List<LeftoverFile>();
        internal long Bytes { get { return Files.Sum(f => f.Length); } }
        internal List<LeftoverFile> Removable { get { return Files.Where(f => !f.WaitsForRepair).ToList(); } }
        internal int Waiting { get { return Files.Count(f => f.WaitsForRepair); } }
        // The folders they are in, most files first: "natives/stm/physlab" (a file's folder, at most six levels deep).
        internal List<KeyValuePair<string, int>> Groups()
        {
            return Files.GroupBy(f => GroupOf(f.Path), StringComparer.OrdinalIgnoreCase).Select(g => new KeyValuePair<string, int>(g.Key, g.Count()))
                .OrderByDescending(g => g.Value).ThenBy(g => g.Key, StringComparer.OrdinalIgnoreCase).ToList();
        }
        private static string GroupOf(string path)
        {
            string[] parts = path.Split('/');
            return String.Join("/", parts.Take(Math.Min(parts.Length - 1, 6)));
        }
    }

    // 19 Dec 2026 (the user: mods left in the game after "uninstall all" in the external mod manager should be found here
    // and easy to remove): loose files in the game's natives folder that neither this Manager's state (installed files,
    // files kept from another tool) nor any installed.ini of the external mod manager lists. The rule of the leftover
    // PAKs: only with the external mod manager found and read (its installs can't be told apart otherwise), nothing during
    // a half-done change, nothing automatic. SF6 reads a loose file where its PAK entry is turned off (or with the loose
    // file loader on), and Slotsloader outside Manager mode makes "natives (Fluffy Mod Manager)" outfits of them. They are
    // one row on the Installed page, pinned at the top with the leftover PAKs.
    // A leftover file can stand in for a game file another tool turned off (an entry "left invalidated by another tool";
    // its hash is zeroed, so the path can't be matched): while such entries exist, only files the PAKs still find are
    // removable, the others wait for Repair (removing them would leave SF6 without that file).
    internal sealed partial class ReplaceEngine
    {
        internal const string LeftoverFilesRemoveAction = "remove leftover files", LeftoverFilesRestoreAction = "put the leftover files back";
        internal const string LeftoverFilesTitle = "Leftover files";
        internal const string LeftoverFilesCopyName = "SF6 leftover files";   // the folder the Recycle Bin shows
        internal string LeftoverFilesCopyDir { get { return Path.Combine(DataDir, "leftover-files"); } }

        internal LeftoverFileSet FindLeftoverFiles() { return FindLeftoverFiles(LoadState(), Fluffy()); }
        internal LeftoverFileSet FindLeftoverFiles(ReplaceState state, FluffyInstalls fluffy)
        {
            if (JournalPending || !Directory.Exists(GameRoot)) return new LeftoverFileSet();   // a half-done change may own a file
            if (File.Exists(ModMigration.Pending(this))) return new LeftoverFileSet();   // 1.5 review: a migration waits for files the external manager put back
            LeftoverFileSet found = LeftoverFiles(GameRoot, state, fluffy);
            List<string> where;
            if (found.Files.Count > 0 && OrphanedRows(out where) > 0)
            {
                GamePaks paks = GamePaks.Load(GameRoot);
                var all = paks.Writable.Concat(paks.Patches).Where(p => p != null).ToList();
                foreach (LeftoverFile f in found.Files) { ulong hash = PakHash.PathHash(f.Path); f.WaitsForRepair = !all.Any(p => p.Contains(hash)); }
            }
            return found;
        }
        internal static LeftoverFileSet LeftoverFiles(string gameRoot, ReplaceState state, FluffyInstalls fluffy)
        {
            var result = new LeftoverFileSet();
            if (fluffy == null || fluffy.Roots.Count == 0 || fluffy.Warnings.Count > 0) return result;
            string root = Path.GetFullPath(gameRoot).TrimEnd('\\'), natives = Path.Combine(root, "natives");
            if (!Directory.Exists(natives)) return result;
            state = state ?? new ReplaceState();
            var owned = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (DeployedFile d in state.Deployed) owned.Add(FluffyInstalls.Key(d.Path));
            foreach (ReplaceMod m in state.Mods) foreach (ModFile f in m.Files) owned.Add(FluffyInstalls.Key(f.Path));
            foreach (ReleasedFile r in state.Released) owned.Add(FluffyInstalls.Key(r.Path));
            foreach (ForeignCopy c in state.ForeignCopies) owned.Add(FluffyInstalls.Key(c.Path));
            foreach (string file in FilesBelow(natives))
            {
                if (Path.GetFileName(file).IndexOf(".slotsinstaller-", StringComparison.OrdinalIgnoreCase) >= 0) continue;   // a change's temporary file
                string rel = file.Substring(root.Length + 1).Replace('\\', '/');
                if (owned.Contains(FluffyInstalls.Key(rel)) || fluffy.OwnersOf(rel).Count > 0) continue;
                string backed = FmmBackupOf(rel);   // 1.5 review: the external manager's backup of a file it replaced, put back on uninstall
                if (backed != null && (owned.Contains(FluffyInstalls.Key(backed)) || fluffy.OwnersOf(backed).Count > 0)) continue;
                long length;
                try { length = new FileInfo(file).Length; } catch (IOException) { continue; }
                result.Files.Add(new LeftoverFile { Path = rel, Length = length });
            }
            return result;
        }
        // <stem>_FMMBACKUP<ext> → <stem><ext> (game-relative), or null.
        internal static string FmmBackupOf(string rel)
        {
            string name = Path.GetFileName(rel), stem = Path.GetFileNameWithoutExtension(rel);
            const string Mark = "_FMMBACKUP";
            if (!stem.EndsWith(Mark, StringComparison.OrdinalIgnoreCase) || stem.Length == Mark.Length) return null;
            return rel.Substring(0, rel.Length - name.Length) + stem.Substring(0, stem.Length - Mark.Length) + Path.GetExtension(rel);
        }
        internal const string MigrationPendingReason = "A migration from another mod manager is in progress. Finish or forget it first (Settings → Migrate installed mods).";
        // Every file below `folder`, never through a junction or link.
        private static IEnumerable<string> FilesBelow(string folder)
        {
            var todo = new Stack<string>(); todo.Push(folder);
            while (todo.Count > 0)
            {
                string dir = todo.Pop();
                string[] files, dirs;
                try { files = Directory.GetFiles(dir); dirs = Directory.GetDirectories(dir); }
                catch (Exception ex) { if (ex is IOException || ex is UnauthorizedAccessException) continue; throw; }
                foreach (string f in files) yield return f;
                foreach (string d in dirs)
                {
                    FileAttributes a;
                    try { a = File.GetAttributes(d); } catch (Exception ex) { if (ex is IOException || ex is UnauthorizedAccessException) continue; throw; }
                    if ((a & FileAttributes.ReparsePoint) == 0) todo.Push(d);
                }
            }
        }
        internal static string LeftoverFilesStatusText(LeftoverFileSet set)
        {
            string groups = String.Join(", ", set.Groups().Take(3).Select(g => g.Key));
            return String.Format(set.Files.Count == 1 ? "1 loose file in natives no mod manager lists ({1}): {2}" : "{0} loose files in natives no mod manager lists ({1}): {2}", set.Files.Count, Utilities.FriendlyBytes(set.Bytes), groups);
        }
        private static void RequireIdleForFiles(string action)
        {
            if (GameProcesses.Probe.IsGameRunning()) throw new IOException("Close SF6 to " + action + ".");
            if (GameProcesses.Probe.IsFluffyRunning()) throw new IOException("Close the external mod manager to " + action + ": it may be installing or uninstalling them.");
        }

        // Moves the removable leftover files into Data\leftover-files (`copyFolder`, for Undo) and deletes the folders below
        // natives that leaves empty. All or nothing: a file that can't move puts the others back. Refused while SF6 or the
        // external mod manager runs.
        internal string RemoveLeftoverFiles(out string copyFolder)
        {
            copyFolder = null;
            RequireIdleForFiles(LeftoverFilesRemoveAction);
            if (File.Exists(ModMigration.Pending(this))) throw new IOException(MigrationPendingReason);
            using (Lock())
            {
                LeftoverFileSet set = FindLeftoverFiles();
                List<LeftoverFile> files = set.Removable;
                if (files.Count == 0)
                    throw new IOException(set.Waiting > 0 ? "The leftover files may stand in for game files another tool turned off: Repair those game entries first. Nothing was changed."
                        : "There are no leftover files any more (a mod manager lists them now, or they are gone). Nothing was changed.");
                string folder = Path.Combine(LeftoverFilesCopyDir, DateTime.UtcNow.ToString("yyyyMMddHHmmss") + "-" + Guid.NewGuid().ToString("N").Substring(0, 6));
                string store = Path.Combine(folder, LeftoverFilesCopyName);
                var record = new LeftoverFilesRecord { GameRoot = GameRoot, RemovedUtc = DateTime.UtcNow.ToString("o"), Files = files.Select(f => new LeftoverFileEntry { Path = f.Path, Length = f.Length }).ToList() };
                Directory.CreateDirectory(store);
                DurableFile.WriteJson(Path.Combine(folder, "record.json"), record);   // first: a crash mid-way leaves copies the next start recycles
                var moved = new List<KeyValuePair<string, string>>();   // the game's path, its copy
                try
                {
                    foreach (LeftoverFile f in files)
                    {
                        string game = GamePath(f.Path), copy = Path.Combine(store, f.Path.Replace('/', '\\'));
                        Safety.NoReparseChain(game);
                        Directory.CreateDirectory(Path.GetDirectoryName(copy));
                        FileAttributes attributes = File.GetAttributes(game);
                        if ((attributes & FileAttributes.ReadOnly) != 0) File.SetAttributes(game, attributes & ~FileAttributes.ReadOnly);
                        File.Move(game, copy);   // to another drive: copied, then deleted
                        // 1.5 review: across drives Windows may copy and then fail to delete without an error (a file in use).
                        if (File.Exists(game))
                        {
                            File.Delete(copy);
                            throw new IOException(f.Path + " can't leave the game folder (in use?). Nothing was removed.");
                        }
                        moved.Add(new KeyValuePair<string, string>(game, copy));
                    }
                }
                catch (Exception failure)
                {
                    bool allBack = true;
                    foreach (KeyValuePair<string, string> m in Enumerable.Reverse(moved))
                    {
                        try { Directory.CreateDirectory(Path.GetDirectoryName(m.Key)); File.Move(m.Value, m.Key); }
                        catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); allBack = false; }
                    }
                    // A copy that couldn't go back is the only one: kept (the next start sends it to the Recycle Bin).
                    if (allBack) { try { Directory.Delete(folder, true); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); } }
                    else throw new IOException(failure.Message + " Some files couldn't go back; their copies are in " + folder + ".", failure);
                    throw;
                }
                record.Folders = RemoveEmptyFolders(moved.Select(m => Path.GetDirectoryName(m.Key)));
                DurableFile.WriteJson(Path.Combine(folder, "record.json"), record);
                copyFolder = folder;
                Program.LogLine("Leftover files removed: " + files.Count + " (" + Utilities.FriendlyBytes(files.Sum(f => f.Length)) + "), copies kept for Undo in " + folder);
                return set.Waiting > 0 ? String.Format(set.Waiting == 1 ? "1 file stays: it may stand in for a game file another tool turned off. Repair that game entry, then remove it." : "{0} files stay: they may stand in for game files another tool turned off. Repair those game entries, then remove them.", set.Waiting) : "";
            }
        }
        // Deepest first; never natives itself or anything above it. The emptied folders, game-relative.
        private List<string> RemoveEmptyFolders(IEnumerable<string> folders)
        {
            string natives = Path.Combine(GameRoot, "natives").TrimEnd('\\');
            var emptied = new List<string>();
            var candidates = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (string f in folders)
                for (string d = f; d != null && d.Length > natives.Length && d.StartsWith(natives + "\\", StringComparison.OrdinalIgnoreCase); d = Path.GetDirectoryName(d)) candidates.Add(d);
            foreach (string d in candidates.OrderByDescending(x => x.Length))
            {
                try
                {
                    if (!Directory.Exists(d) || Directory.EnumerateFileSystemEntries(d).Any()) continue;
                    Directory.Delete(d);
                    emptied.Add(d.Substring(GameRoot.TrimEnd('\\').Length + 1).Replace('\\', '/'));
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            }
            return emptied;
        }

        // Undo: each file goes back where nothing else is now; one that something took the place of stays out, and what
        // stays out goes to the Recycle Bin with the copy.
        internal string RestoreLeftoverFiles(string folder)
        {
            RequireIdleForFiles(LeftoverFilesRestoreAction);
            using (Lock())
            {
                string full = Path.GetFullPath(folder ?? "");
                LeftoverFilesRecord r = ReadLeftoverFilesCopy(full);
                if (r == null) throw new IOException("The removed leftover files are missing. Nothing was changed.");
                if (!String.Equals(Path.GetFullPath(r.GameRoot ?? "").TrimEnd(Path.DirectorySeparatorChar), GameRoot.TrimEnd(Path.DirectorySeparatorChar), StringComparison.OrdinalIgnoreCase))
                    throw new IOException("The leftover files were removed from another game folder (" + r.GameRoot + "). Nothing was changed.");
                string store = Path.Combine(full, LeftoverFilesCopyName);
                int back = 0, taken = 0;
                foreach (LeftoverFileEntry e in r.Files)
                {
                    string copy = Path.Combine(store, (e.Path ?? "").Replace('/', '\\')), target = GamePath(e.Path);
                    if (!File.Exists(copy)) continue;
                    if (File.Exists(target)) { taken++; continue; }
                    Safety.NoReparseChain(target);
                    Directory.CreateDirectory(Path.GetDirectoryName(target));
                    File.Move(copy, target);
                    back++;
                }
                DiscardLeftoverFilesCopy(full, null);
                Program.LogLine("Leftover files put back: " + back + (taken > 0 ? ", " + taken + " left out (another file is at their place)" : ""));
                string done = String.Format(back == 1 ? "1 leftover file is back in the game folder." : "{0} leftover files are back in the game folder.", back);
                return taken == 0 ? done : done + " " + String.Format(taken == 1 ? "1 stayed out: another file is at its place now, so its copy went to the Recycle Bin." : "{0} stayed out: other files are at their places now, so their copies went to the Recycle Bin.", taken);
            }
        }

        private LeftoverFilesRecord ReadLeftoverFilesCopy(string folder)
        {
            if (!IsUnder(folder, LeftoverFilesCopyDir)) throw new IOException("Not removed leftover files: " + folder);
            Safety.NoReparseChain(folder);
            string file = Path.Combine(folder, "record.json");
            LeftoverFilesRecord r = File.Exists(file) ? Json.Read<LeftoverFilesRecord>(file) : null;
            if (r == null || r.Format != "sf6-leftover-files-v1" || r.Files == null) return null;
            // every path stays below natives (a hand-edited record never moves a file elsewhere)
            return r.Files.All(e => !String.IsNullOrEmpty(e.Path) && e.Path.Replace('\\', '/').StartsWith("natives/", StringComparison.OrdinalIgnoreCase) && !e.Path.Contains("..")) ? r : null;
        }
        internal bool IsLeftoverFilesCopy(string folder) { try { return IsUnder(Path.GetFullPath(folder), LeftoverFilesCopyDir); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; } }

        // The Undo ended unused (or a crash left the copy): the files go to the Recycle Bin as one folder, deleted when it
        // can't take them.
        internal void DiscardLeftoverFilesCopy(string folder, IRecycleBin bin)
        {
            string full = Path.GetFullPath(folder);
            if (!IsUnder(full, LeftoverFilesCopyDir) || !Directory.Exists(full)) return;
            Safety.NoReparseChain(full);
            bin = bin ?? RecycleBin.Current;
            string store = Path.Combine(full, LeftoverFilesCopyName);
            if (Directory.Exists(store) && FilesBelow(store).Any())
            {
                long bytes = FilesBelow(store).Sum(f => new FileInfo(f).Length);
                string why = bin.Unavailable(store, true, bytes);
                if (why == null) bin.Recycle(store, true);
                // Linux 1.5: never a permanent deletion on Linux (as DiscardLeftoverCopy): the copy stays for the user.
                if (LinuxPlatform.IsLinux && Directory.Exists(store)) throw new IOException("Trash could not take the removed leftover files. They are kept at " + store + ". You can move them to Trash using your file manager.");
                if (Directory.Exists(store)) { Directory.Delete(store, true); Program.LogLine("Removed leftover files deleted: the Recycle Bin can't take them (" + (why ?? "Windows left them in place") + ")."); }
                else Program.LogLine("Removed leftover files moved to the Recycle Bin (their Undo ended).");
            }
            Directory.Delete(full, true);
        }
    }
}
