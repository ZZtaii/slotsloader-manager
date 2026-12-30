using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8 (the user: "wonder why navigating to installed tab takes a while even when theres no installs in between"): everything
    // was read again at each opening, 1.2 s with 141 outfits and 82 replacements. Now names, sizes and dates of what the list is
    // made of are compared first; the same as at the last read: nothing is read. A change by hand or by another tool shows here too.
    internal static class InstalledStamp
    {
        private static void Entry(StringBuilder s, FileSystemInfo i) { var file = i as FileInfo; s.Append(i.Name).Append('|').Append(file == null ? -1 : file.Length).Append('|').Append(i.LastWriteTimeUtc.Ticks).Append('|').Append((int)(i.Attributes & (FileAttributes.Hidden | FileAttributes.ReparsePoint))).Append('\n'); }
        // A folder's entries, and those of the folders in it down to `depth`; a link is named, never followed
        private static void Folder(StringBuilder s, string path, int depth, Func<FileInfo, bool> only = null)
        {
            s.Append('>').Append(path).Append('\n');
            try
            {
                var folder = new DirectoryInfo(path); if (!folder.Exists) { s.Append("-\n"); return; }
                foreach (FileSystemInfo i in folder.EnumerateFileSystemInfos().OrderBy(x => x.Name, StringComparer.OrdinalIgnoreCase))
                {
                    var file = i as FileInfo; if (file != null && only != null && !only(file)) continue;
                    if (file == null && only != null) continue;
                    Entry(s, i); if (file == null && depth > 0 && (i.Attributes & FileAttributes.ReparsePoint) == 0) Folder(s, i.FullName, depth - 1);
                }
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; s.Append("? ").Append(ex.GetType().Name).Append('\n'); }
        }
        // The outfit folders, the game's loose files, paks and tools, the loader's results, the Manager's records
        internal static string Folders(string costumeRoot, string gameRoot, string dataDir, IEnumerable<string> fluffyRoots)
        {
            var s = new StringBuilder();
            if (!String.IsNullOrWhiteSpace(costumeRoot)) { Folder(s, costumeRoot, 2); Folder(s, Path.Combine(Path.GetDirectoryName(costumeRoot.TrimEnd('\\', '/')) ?? costumeRoot, ".slotsloader-installer-disabled"), 1); }
            if (!String.IsNullOrWhiteSpace(gameRoot))
            {
                string[] kinds = { ".pak", ".dll", ".exe", ".ini" };
                Folder(s, gameRoot, 0, f => kinds.Contains(f.Extension.ToLowerInvariant()) || f.Name.StartsWith("re_chunk_", StringComparison.OrdinalIgnoreCase) || f.Name.Equals("re2_fw_config.txt", StringComparison.OrdinalIgnoreCase));
                Folder(s, Path.Combine(gameRoot, "natives"), 40);
                foreach (string sub in new[] { @"reframework\stage_mods" }) Folder(s, Path.Combine(gameRoot, sub), 1);
                foreach (string sub in new[] { @"reframework\plugins", @"reframework\data\SF6_Costumes_Data", @"reframework\data\SF6_CostumeSlots_data" }) Folder(s, Path.Combine(gameRoot, sub), 0);
            }
            foreach (string name in new[] { "replace-state.json", "archive-installs.json", "replace-settings.json", "linked-outfits.json", "loader-flags.json" }) Files(s, new[] { Path.Combine(dataDir, name) });
            foreach (string sub in new[] { "replace-backups", "pak-backups" }) Folder(s, Path.Combine(dataDir, sub), 0);   // (a stored copy of a mod deleted by hand shows after a refresh)
            // An interrupted change or a removal to retry is work for the read itself; so is what waits for SF6 or the other manager to close
            if (File.Exists(Path.Combine(dataDir, "replace-journal.json")) || File.Exists(Path.Combine(dataDir, "replace-trash-pending.json"))) s.Append(Guid.NewGuid());
            try { s.Append(GameProcesses.Probe.IsGameRunning()).Append(GameProcesses.Probe.IsFluffyRunning()); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; s.Append(Guid.NewGuid()); }
            s.Append(FluffyInstalls.StampOf(fluffyRoots)); return Sum(s);
        }
        // Single files: the installed mods' sources and what their tools put outside natives
        internal static string Files(IEnumerable<string> paths) { var s = new StringBuilder(); Files(s, paths.Distinct(StringComparer.OrdinalIgnoreCase).OrderBy(p => p, StringComparer.OrdinalIgnoreCase)); return Sum(s); }
        private static void Files(StringBuilder s, IEnumerable<string> paths)
        {
            foreach (string path in paths)
            {
                s.Append(path).Append('=');
                // A folder mod: a file deep in it counts too ("Source changed")
                try { var file = new FileInfo(path); if (file.Exists) s.Append(file.Length).Append('@').Append(file.LastWriteTimeUtc.Ticks); else s.Append(Directory.Exists(path) ? MainForm.SourceStamp(path) ?? "?" : "-"); }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; s.Append('?'); }
                s.Append('\n');
            }
        }
        private static string Sum(StringBuilder s) { using (var sha = SHA256.Create()) return Convert.ToBase64String(sha.ComputeHash(Encoding.UTF8.GetBytes(s.ToString()))); }
    }

    internal sealed partial class MainForm
    {
        private string installedStamp;   // of the last read; null: read again
        // Taken around a read: the folders before it (a change meanwhile is seen the next time), the files its result names after it
        private string FoldersStamp() { return InstalledStamp.Folders(config.CostumeRoot, config.GameRoot, AppConfig.DataDir, fluffyRoots.ToArray()); }
        private static string StampedFiles(string gameRoot, IEnumerable<InstalledOutfit> outfits, IEnumerable<GameModRow> rows)
        {
            List<GameModRow> all = rows.ToList();
            return InstalledStamp.Files(outfits.Select(o => o.SourcePath).Concat(all.Where(r => r.Mod != null).Select(r => r.Mod.SourcePath)).Concat(all.Where(r => r.Stage != null).Select(r => r.Stage.Record.SourcePath)).Where(p => !String.IsNullOrEmpty(p))
                .Concat(all.Where(r => r.Mod != null).SelectMany(r => r.Mod.Files).Select(f => f.Path).Where(p => !String.IsNullOrEmpty(p) && !p.StartsWith("natives/", StringComparison.OrdinalIgnoreCase)).Select(p => Path.Combine(gameRoot ?? "", p.Replace('/', '\\')))));
        }
        private ScanResult Stamped(string folders, string gameRoot, ScanResult s) { s.Stamp = folders + StampedFiles(gameRoot, s.Installed, s.Game == null ? new List<GameModRow>() : s.Game.Rows); return s; }

        private void OpenInstalledPage()
        {
            ShowPage(installedPage);
            string last = installedStamp; if (last == null) { ReadInstalledQuietly(); return; }
            string root = config.CostumeRoot, game = config.GameRoot; string[] fluffy = fluffyRoots.ToArray(); List<InstalledOutfit> outfits = installed.ToList(); List<GameModRow> rows = gameRows.ToList();
            Func<string> now = () => InstalledStamp.Folders(root, game, AppConfig.DataDir, fluffy) + StampedFiles(game, outfits, rows);
            if (!BackgroundTabLoads) { if (now() != last) ReadInstalledQuietly(); return; }
            System.Threading.ThreadPool.QueueUserWorkItem(delegate
            {
                string stamp; try { stamp = now(); } catch (Exception ex) { Program.Log(ex); stamp = null; }   // never out of the worker thread
                if (stamp == last) return;
                try
                {
                    BeginInvoke((MethodInvoker)delegate
                    {
                        if (IsDisposed || installedStamp != last) return;
                        if (busy || currentPage != installedPage) installedStamp = null;   // something else runs or shows now: read at the next opening
                        else ReadInstalledQuietly();
                    });
                }
                catch (InvalidOperationException) { }   // the window closed meanwhile
            });
        }
        private void ReadInstalledQuietly() { quietWork = true; try { RefreshInstalled(); } finally { quietWork = false; } }
    }
}
