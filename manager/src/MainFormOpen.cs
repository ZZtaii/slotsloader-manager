using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.0.12 (the user: "instant snappy options" while browsing mods). Opening a mod is quiet: the read runs in the
    // background with busy set (nothing else starts on a half-read mod), but without the busy look. No progress bar or
    // "Reading…" text, the library list keeps taking keys and clicks, the option list stays enabled. A pick made while
    // one is read waits as the next mod (only the newest) and stops the read in flight. Archives read this session are
    // kept while their stamp is the same (packageCache), and the next RAR/7Z row in the direction of travel is read
    // ahead, so moving through the list shows the options and the preview at once.
    internal sealed partial class MainForm
    {
        private bool packageLoading;
        private string loadingPath;
        private CancellationTokenSource openCancel;
        private LibraryEntry nextOpen;
        private bool selectionAfterOpen;
        private int libraryDirection = 1;   // the last keyboard move in the list: +1 down, -1 up (what is read ahead)
        internal int PackageReads, PackageCacheHits, PrefetchReads;   // checks
        internal static bool PrefetchInChecks;   // read-ahead is off in checks unless one turns it on

        internal bool PackageLoading { get { return packageLoading; } }

        // What the library list filters, sorts and labels a row by: opening a mod relists only when this changed.
        private static string ListedIdentity(LibraryEntry e)
        {
            return e.Character + "|" + e.Detection + "|" + e.DetectionError + "|" + e.OptionCount + "|" + String.Join(",", e.CharacterCodes) + "|" + String.Join(",", e.OptionIds);
        }

        // A pick while a mod is read: the newest waits, the read in flight stops (its 7-Zip is killed). Back on the mod
        // still shown: the read stops and nothing reopens, so its ticked options stay. Back on the mod being read: it
        // goes on, or, already stopped for an earlier pick, it is read again once it ends (PR #16 review).
        private void QueueOpen(LibraryEntry entry)
        {
            if (entry == null) return;
            if (String.Equals(entry.SourcePath, loadingPath, StringComparison.OrdinalIgnoreCase))
            {
                bool stopped = openCancel != null && openCancel.IsCancellationRequested;
                nextOpen = stopped ? entry : null; keepShown = false;
                return;
            }
            bool shown = package != null && String.Equals(entry.SourcePath, package.SourcePath, StringComparison.OrdinalIgnoreCase);
            nextOpen = shown ? null : entry; keepShown = shown;
            if (openCancel != null) try { openCancel.Cancel(); } catch (ObjectDisposedException) { }
        }
        private bool keepShown;
        internal static int ReadingDelay = 250;   // ms before a read in flight shows "Reading …" (checks may shorten it)
        internal static int SlowHintDelay = 1750;   // then, for a RAR/7Z still read (two seconds in all), the hint below
        internal const string SlowArchiveHint = "   ·   RAR and 7Z mods open slower than ZIP mods: Settings → General → Convert RAR to ZIP.";
        private string ReadingName(string path)
        {
            LibraryEntry listed = library.FirstOrDefault(x => x != null && String.Equals(x.SourcePath, path, StringComparison.OrdinalIgnoreCase));
            return listed != null ? LibraryRowName(listed) : Path.GetFileName(path ?? "");
        }

        private void OpenWork(string path, Func<PackageResult> read, Action<PackageResult> show)
        {
            UndoOnWorkStart();   // as every Work: a new action ends the previous Undo
            var cancel = new CancellationTokenSource(); openCancel = cancel; loadingPath = path; packageLoading = true;
            StopMusic(); busy = true;
            if (hoverTimer != null) { hoverTimer.Stop(); hoverNode = null; }
            UpdateInstallButton();
            // 17 Nov 2026 (the user: "if I do click another mod, it shows up late", with the old mod still on screen): a read
            // still going after a quarter second says so in the status strip, and the shown mod's options are locked, so a
            // tick can't land on the mod being left. Kept packages still open at once, quietly (the 1.0.12 rule above).
            // The user: "maybe add a hint that RAR mods load slow, consider converting them to zip? when loading is taking
            // long": a RAR or 7Z still read after two seconds adds that to the line.
            var reading = new System.Windows.Forms.Timer { Interval = ReadingDelay };
            string readingName = ReadingName(path);
            bool slowKind = Regex.IsMatch(path ?? "", @"\.(rar|7z)$", RegexOptions.IgnoreCase); int stage = 0;
            reading.Tick += delegate
            {
                reading.Stop();
                if (openCancel != cancel || cancel.IsCancellationRequested || IsDisposed) return;
                stage++;
                statusText.Text = "Reading " + readingName + "…" + (stage > 1 ? SlowArchiveHint : ""); statusText.ForeColor = Palette.Muted;
                statusProgress.Style = ProgressBarStyle.Marquee; statusProgress.Visible = true;
                componentTree.Enabled = false;
                if (stage == 1 && slowKind) { reading.Interval = SlowHintDelay; reading.Start(); }
            };
            reading.Start();
            var worker = new BackgroundWorker();
            worker.DoWork += delegate(object s, DoWorkEventArgs e)
            {
                try { using (InstallMetrics.Measure("open: read")) using (OperationContext.Begin(cancel.Token, null)) e.Result = read(); }
                catch (OperationCanceledException) { e.Cancel = true; }
            };
            RunWorkerCompletedEventHandler finished = null;
            finished = delegate(object s, RunWorkerCompletedEventArgs e)
            {
                if (OffUiThread(delegate { finished(s, e); })) return;
                PackageResult result = e.Error == null && !e.Cancelled ? (PackageResult)e.Result : null;
                reading.Stop(); reading.Dispose();   // SetBusy(false) below hides the strip's bar and unlocks the options
                if (openCancel == cancel) openCancel = null;
                cancel.Dispose(); worker.Dispose();
                packageLoading = false; loadingPath = null;
                if (IsDisposed) { if (result != null) result.Dispose(); return; }
                SetBusy(false, "Ready");
                LibraryEntry next = nextOpen; nextOpen = null; bool back = keepShown; keepShown = false;
                if (selectionAfterOpen)
                {
                    // Ctrl/Shift changed the selection during the read: the list decides (one row opens, several open the
                    // queue). This read shows only when its row is the one left selected (PR #16 review: a deselected
                    // mod came back and opened the queue).
                    selectionAfterOpen = false;
                    List<LibraryEntry> picked = modList.SelectedItems.Cast<ListViewItem>().Select(i => i.Tag as LibraryEntry).Where(x => x != null).ToList();
                    if (result == null || picked.Count != 1 || !String.Equals(picked[0].SourcePath, path, StringComparison.OrdinalIgnoreCase))
                    {
                        if (result != null) result.Dispose();
                        BeginInvoke((Action)LibrarySelectionSettled);
                        return;
                    }
                    next = null; back = false;
                }
                if (next != null && result != null && String.Equals(next.SourcePath, path, StringComparison.OrdinalIgnoreCase)) next = null;   // stopped too late: it is read
                if (next != null) { if (result != null) result.Dispose(); LoadPackage(next); return; }   // passed over: never shown
                if (back) { if (result != null) result.Dispose(); if (package != null) RequestReview(BrowseReviewDelay); }   // the shown mod again
                else if (e.Error != null) { if (e.Error is SevenZipMissingException) sevenZipWaits = path; Error(e.Error); }
                else if (result != null)
                {
                    try { using (InstallMetrics.Measure("open: show")) show(result); } catch (Exception ex) { Error(ex); }
                    ReadAhead();
                }
            };
            worker.RunWorkerCompleted += finished;
            worker.RunWorkerAsync();
        }

        // ---- Archives read this session
        // 1.0.16: Layouts is BundleStore.Version before the read. A RAR/7Z layout save leaves the archive's stamp as it
        // was, so its kept package must not survive the save (Reorder bundle reopens the mod at once).
        private sealed class CachedPackage { internal string Stamp; internal ModPackage Package; internal long Bytes, Used, Layouts; }
        private const int PackageCacheCount = 12;
        private const long PackageCacheBytes = 96L * 1024 * 1024;   // preloaded previews of the kept packages
        private readonly Dictionary<string, CachedPackage> packageCache = new Dictionary<string, CachedPackage>(StringComparer.OrdinalIgnoreCase);
        private readonly object packageCacheGate = new object();
        private long packageCacheClock;

        // Worker thread: the kept package, the one being read ahead (waited for), else a new read.
        // 25 Dec 2026: the Mod Suite's zip with the options this game is offered (ModSuite.cs), read again at every open.
        private ModPackage ReadOpenPackage(string path, string stamp, string sevenZip) { return Offered(ReadKeptPackage(path, stamp, sevenZip)); }
        private ModPackage Offered(ModPackage p) { return ModSuite.Offer(p, config); }
        private ModPackage ReadKeptPackage(string path, string stamp, string sevenZip)
        {
            Task ahead = null;
            long layouts = BundleStore.Version;
            lock (packageCacheGate)
            {
                ModPackage kept = KeptPackage(path, stamp, layouts);
                if (kept != null) { PackageCacheHits++; return kept; }
                if (readAhead != null && String.Equals(readAhead.Path, path, StringComparison.OrdinalIgnoreCase)) ahead = readAhead.Task;
            }
            if (ahead != null)
            {
                try { ahead.Wait(OperationContext.Token); } catch (AggregateException) { }
                lock (packageCacheGate) { ModPackage kept = KeptPackage(path, stamp, layouts); if (kept != null) { PackageCacheHits++; return kept; } }
            }
            Interlocked.Increment(ref PackageReads);
            ModPackage loaded = PackageReader.Load(path, sevenZip, true);
            KeepPackage(path, stamp, layouts, loaded);
            return loaded;
        }
        private ModPackage KeptPackage(string path, string stamp, long layouts)
        {
            CachedPackage kept;
            if (stamp == null || !packageCache.TryGetValue(path, out kept)) return null;
            if (kept.Stamp != stamp || kept.Layouts != layouts) { packageCache.Remove(path); return null; }
            kept.Used = ++packageCacheClock;
            return kept.Package;
        }
        // Archives only: a folder mod's stamp walks every file and its read is as quick as the walk.
        private void KeepPackage(string path, string stamp, long layouts, ModPackage package)
        {
            if (stamp == null || !stamp.StartsWith("file:", StringComparison.Ordinal) || package == null) return;
            lock (packageCacheGate)
            {
                packageCache[path] = new CachedPackage { Stamp = stamp, Layouts = layouts, Package = package, Bytes = package.PreloadedPreviews.Values.Sum(b => (long)b.Length), Used = ++packageCacheClock };
                while (packageCache.Count > PackageCacheCount || (packageCache.Count > 1 && packageCache.Values.Sum(c => c.Package.PreloadedBytes()) > PackageCacheBytes))
                    packageCache.Remove(packageCache.OrderBy(kv => kv.Value.Used).First().Key);
            }
        }

        // ---- Reading the next RAR/7Z row ahead (7-Zip takes 0.1-2 s; a ZIP or folder reads in milliseconds anyway)
        private sealed class ReadAheadJob { internal string Path; internal Task Task; internal CancellationTokenSource Cancel; }
        private ReadAheadJob readAhead;

        private void ReadAhead()
        {
            if ((Program.Headless && !PrefetchInChecks) || package == null || busy || modList.SelectedIndices.Count != 1) return;
            int index = modList.SelectedIndices[0] + libraryDirection;
            if (index < 0 || index >= modList.Items.Count) return;
            LibraryEntry next = modList.Items[index].Tag as LibraryEntry;
            if (next == null || String.IsNullOrEmpty(next.SourcePath) || !ReadsWithSevenZip(next.SourcePath)) return;
            string path = next.SourcePath, sevenZip = config.SevenZipPath;
            lock (packageCacheGate) if (readAhead != null && String.Equals(readAhead.Path, path, StringComparison.OrdinalIgnoreCase)) return;
            StopReadAhead(false);
            var job = new ReadAheadJob { Path = path, Cancel = new CancellationTokenSource() };
            job.Task = new Task(delegate
            {
                try
                {
                    using (OperationContext.Begin(job.Cancel.Token, null))
                    {
                        string stamp = SourceStamp(path); long layouts = BundleStore.Version;
                        lock (packageCacheGate) if (stamp == null || KeptPackage(path, stamp, layouts) != null) return;
                        ModPackage read = PackageReader.Load(path, sevenZip, true);
                        Interlocked.Increment(ref PrefetchReads);
                        KeepPackage(path, stamp, layouts, read);
                    }
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; }   // only a head start: opening it reads again and reports
                finally { lock (packageCacheGate) if (readAhead == job) readAhead = null; }
            });
            lock (packageCacheGate) readAhead = job;
            job.Task.Start();
        }
        private static bool ReadsWithSevenZip(string path)
        {
            string ext = Path.GetExtension(path);
            return String.Equals(ext, ".rar", StringComparison.OrdinalIgnoreCase) || String.Equals(ext, ".7z", StringComparison.OrdinalIgnoreCase);
        }
        // wait: Work (rename, delete, install, refresh) needs the archive free, so it waits for 7-Zip to stop.
        private void StopReadAhead(bool wait) { StopReadAhead(wait, null); }
        private void StopReadAhead(bool wait, string keep)
        {
            ReadAheadJob job;
            lock (packageCacheGate)
            {
                job = readAhead;
                if (job == null || (keep != null && String.Equals(job.Path, keep, StringComparison.OrdinalIgnoreCase))) return;
                readAhead = null;
            }
            try { job.Cancel.Cancel(); } catch (ObjectDisposedException) { }
            if (wait) try { job.Task.Wait(5000); } catch (AggregateException) { }
        }
    }
}
