using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace SlotsInstaller
{
    // 1.0.1 (the user: "uninstall should mean uninstall"): a replacement or tool mod leaves the game folder and the
    // store with no copy kept, because its source in the library is the way back. Only a mod whose source is gone
    // keeps its files: its removed copy goes to the Recycle Bin, or is deleted when the Recycle Bin can't take it
    // (no copy outlives its Undo; the result says so).
    internal sealed partial class ReplaceEngine
    {
        internal const string LinuxTrashPendingMarker = ".linux-trash-pending";
        // 1.0.1: every .removed copy except `keep` (the live Undo's) is deleted: since uninstall keeps nothing and
        // Recover removed outfits is gone, only Restore original game files' Undo can use one. Skipped while a change
        // holds the game lock (next refresh).
        internal int DeleteRemovedExcept(IEnumerable<string> keep)
        {
            var kept = new HashSet<string>((keep ?? new string[0]).Select(k => Path.GetFullPath(k).TrimEnd('\\')), StringComparer.OrdinalIgnoreCase);
            IDisposable held;
            try { held = Lock(); } catch (IOException) { return 0; }
            int deleted = 0; long bytes = 0;
            using (held)
                foreach (RemovedReplacement c in ListRemoved())
                {
                    if (kept.Contains(Path.GetFullPath(c.Folder).TrimEnd('\\'))) continue;
                    if (LinuxPlatform.IsLinux && File.Exists(Path.Combine(c.Folder, LinuxTrashPendingMarker))) continue;
                    try { DeleteRemoved(c.Folder); deleted++; bytes += c.Bytes; } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
                }
            if (deleted > 0) DataRelocation.WriteLog(DataDir, "Deleted " + ReplacePlanner.N(deleted, "removed replacement copy") + " (" + Utilities.FriendlyBytes(bytes) + "): no Undo needs them.");
            return deleted;
        }
        // 1.0.1 (the user: keep the game's own small originals, nothing else): another tool's file that "Restore
        // original" (or Reapply) replaced is copied only so the change can roll back; once it committed the copy goes.
        // The game originals behind "Keep current file" (Released) stay: Restore original game files puts them back.
        internal int PurgeForeignCopies()
        {
            ReplaceState s = LoadState();
            if (s.ForeignCopies == null || s.ForeignCopies.Count == 0) return 0;
            int n = 0;
            foreach (ForeignCopy c in s.ForeignCopies)
            {
                try
                {
                    string copy = Path.GetFullPath(c.Copy);
                    if (copy.StartsWith(Path.GetFullPath(BackupDir).TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase) && File.Exists(copy)) { File.Delete(copy); n++; }
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            }
            s.ForeignCopies.Clear(); s.Generation++; DurableFile.WriteJson(StatePath, s);
            return n;
        }
        internal static bool SourceExists(string source)
        {
            if (String.IsNullOrWhiteSpace(source)) return false;
            try { return File.Exists(source) || Directory.Exists(source); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }
        internal string UninstallSelection(List<string> ids, DriftChoice choice, IRecycleBin bin)
        {
            if (ids.Count == 0) return "";
            var trash = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            var kept = new List<ReplaceMod>();
            bool loader = false;
            string message = Change("Uninstall selection", true, delegate(ReplaceState state)
            {
                foreach (string id in ids.Distinct(StringComparer.OrdinalIgnoreCase))
                {
                    ReplaceMod mod = Need(state, id);
                    if (mod.ArchiveSha == null ? !SourceExists(mod.SourcePath) : !ArchiveAvailable(mod) && ResolveArchive(mod) == null)
                    {
                        trash.Add(id, id + "-" + Guid.NewGuid().ToString("N"));
                        kept.Add(mod);
                    }
                    loader |= LoaderCostumePak.IsLoaderMod(mod);
                    state.Mods.Remove(mod); ForgetParkedLoader(state, mod.Id);
                }
                return state;
            }, new ChangeOptions { Choice = choice, RecycleSurvivingFiles = true }, null, trash) ?? "";
            if (loader) message += " " + AfterLoaderRemoved();
            foreach (ReplaceMod mod in kept) message = RecycleUninstalled(mod, trash[mod.Id], message, bin);
            return message.Trim();
        }
        internal string UninstallForGood(string id, DriftChoice choice, IRecycleBin bin)
        {
            return UninstallSelection(new List<string> { id }, choice, bin);
        }
        private static string RecycleUninstalled(ReplaceMod mod, string folder, string message, IRecycleBin bin)
        {
            if (folder == null || !Directory.Exists(folder)) return message;
            string name = mod.Name;
            if (LinuxPlatform.IsLinux)
            {
                // The marker is written with the removed record before its files move.
                // A failed native Trash operation must not become permanent deletion on refresh.
                try
                {
                    long bytes = new DirectoryInfo(folder).EnumerateFiles("*", SearchOption.AllDirectories).Sum(f => f.Length);
                    string why = (bin ?? RecycleBin.Current).Unavailable(folder, true, bytes);
                    if (why == null) (bin ?? RecycleBin.Current).Recycle(folder, true);
                    if (!Directory.Exists(folder)) return (message + " Its source is gone, so its files went to Trash.").Trim();
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
                return (message + " Its source is gone. Trash could not take its files, so they are kept at " + folder + ". You can move that folder to Trash using your file manager.").Trim();
            }
            try
            {
                long bytes = new DirectoryInfo(folder).EnumerateFiles("*", SearchOption.AllDirectories).Sum(f => f.Length);
                string why = (bin ?? RecycleBin.Current).Unavailable(folder, true, bytes);
                if (why == null) { (bin ?? RecycleBin.Current).Recycle(folder, true); if (!Directory.Exists(folder)) return (message + " Its source is gone, so its remaining files went to the Recycle Bin.").Trim(); }
                return (message + " Its source is gone and the Recycle Bin can't take its files (" + (why ?? "Windows left them in place") + "), so they were deleted.").Trim();
            }
            catch (Exception ex)
            {
                if (ex is OutOfMemoryException) throw;
                Program.Log(ex);
                return (message + " Its source is gone and its files couldn't go to the Recycle Bin, so they were deleted.").Trim();
            }
        }
    }
}
