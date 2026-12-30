using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // Lines of text with optional inline action links ("Uninstall 'X'", "Undo"), painted in one
    // buffered control so long names wrap and links stay small. Used by the Replace-mode inspector.
    internal sealed class ConflictView : Control
    {
        // 1.8 (the user, a mod against nine others: "it should support scrolling"): opened, the list names every mod, each with its
        // Uninstall; compact, the first two and how many more there are.
        internal enum Part { Both, Compact, Full }
        internal sealed class Entry
        {
            internal string Text = "", Link = "", LinkTip = "";
            internal string Detail = "";   // 1.0.8: a second paragraph in the muted colour under Text (ReplacePlanner.ConflictParagraphs)
            internal Color Color = Palette.Muted;
            internal Action OnLink;
            internal bool LinkEnabled = true;
            internal int MaxLines = 50;   // 1.0.8: in full (the inspector scrolls); was 3
            internal Part In;   // 1.8: which of the two views shows it
        }
        private readonly List<Entry> entries = new List<Entry>();
        private readonly List<KeyValuePair<Rectangle, Entry>> links = new List<KeyValuePair<Rectangle, Entry>>();
        internal Action<string> ShowReason;   // a disabled link's reason, shown in the status strip when clicked
        // 1.0.8 (the user): compact until the details are asked for (MainFormInspectorScroll.cs): headlines only, each at most
        // CompactLines; "Scroll to expand" in the REPLACES heading row says when something is left out.
        internal bool Compact;
        internal const int CompactLines = 2;
        private Entry hovered;
        internal IList<Entry> Entries { get { return entries.AsReadOnly(); } }
        internal IEnumerable<Entry> ShownEntries { get { return entries.Where(e => e.In == Part.Both || (e.In == Part.Compact) == Compact); } }

        internal ConflictView()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            BackColor = Palette.Surface; Font = Palette.Small; TabStop = false;
            AccessibleRole = AccessibleRole.Grouping; AccessibleName = "Conflicts with installed mods";
        }

        // 1.0.8: a limit of the compact view (0 = CompactLines), not a change of the entries, so opening the details shows them all.
        private int compactLimit;
        internal void LimitLines(int lines) { compactLimit = lines; Invalidate(); }

        internal void SetEntries(IEnumerable<Entry> values)
        {
            List<Entry> snapshot = values == null ? new List<Entry>() : values.ToList();   // 2.4.2: a copy, never a live view of entries
            entries.Clear(); entries.AddRange(snapshot);
            hovered = null; Cursor = Cursors.Default;
            AccessibleDescription = String.Join(" ", snapshot.Where(e => e.In != Part.Compact).Select(e => e.Text + (String.IsNullOrEmpty(e.Detail) ? "" : " " + e.Detail) + (e.Link.Length > 0 ? " [" + e.Link + "]" : "")));
            Invalidate();
        }

        private int Px(int logical) { return DpiMetrics.Px(this, logical); }
        private const TextFormatFlags Wrap = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.EndEllipsis | TextFormatFlags.TextBoxControl;

        private int LineHeight(Graphics g) { return TextRenderer.MeasureText(g, "Ag", Font, new Size(int.MaxValue, int.MaxValue), TextFormatFlags.NoPrefix).Height; }
        private int TextHeight(Graphics g, Entry e, int width)
        {
            int line = LineHeight(g);
            int h = FullTextHeight(g, e, width);
            return Math.Min(h, line * (Compact ? Math.Min(e.MaxLines, compactLimit > 0 ? compactLimit : CompactLines) : e.MaxLines));
        }
        private int FullTextHeight(Graphics g, Entry e, int width) { return TextRenderer.MeasureText(g, e.Text, Font, new Size(Math.Max(1, width), int.MaxValue), Wrap).Height; }
        // Compact and something is left out (a details paragraph, or lines of a headline).
        internal bool HidesDetails(int width)
        {
            if (!Compact || entries.Count == 0) return false;
            using (Graphics g = CreateGraphics()) return HidesDetails(g, width);
        }
        private bool HidesDetails(Graphics g, int width)
        {
            if (!Compact) return false;
            foreach (Entry e in entries) if (e.In == Part.Full || !String.IsNullOrEmpty(e.Detail) || FullTextHeight(g, e, width) > TextHeight(g, e, width)) return true;
            return false;
        }

        private int DetailHeight(Graphics g, Entry e, int width)
        {
            return Compact || String.IsNullOrEmpty(e.Detail) ? 0 : Px(2) + TextRenderer.MeasureText(g, e.Detail, Font, new Size(Math.Max(1, width), int.MaxValue), Wrap).Height;
        }
        // Height needed to show every entry at `width`.
        internal int PreferredHeightFor(int width)
        {
            if (entries.Count == 0) return 0;
            using (Graphics g = CreateGraphics())
            {
                int line = LineHeight(g), total = 0;
                foreach (Entry e in ShownEntries) total += TextHeight(g, e, width) + DetailHeight(g, e, width) + (e.Link.Length > 0 ? line : 0) + Px(6);
                return total - Px(6);   // 1.0.8: no gap after the last entry
            }
        }

        protected override void OnPaint(PaintEventArgs pe)
        {
            pe.Graphics.Clear(BackColor);
            links.Clear();
            int y = 0, line = LineHeight(pe.Graphics), width = ClientSize.Width;
            foreach (Entry e in ShownEntries)
            {
                int h = TextHeight(pe.Graphics, e, width);
                int reserve = e.Link.Length > 0 ? line : 0;   // the link keeps its line even when the text is cut
                if (y + Math.Min(h, line) + reserve > ClientSize.Height) break;
                h = Math.Min(h, Math.Max(line, (ClientSize.Height - y - reserve) / line * line));
                TextRenderer.DrawText(pe.Graphics, e.Text, Font, new Rectangle(0, y, width, h), e.Color, Wrap);
                y += h;
                int detail = DetailHeight(pe.Graphics, e, width);
                if (detail > 0 && y + detail + reserve <= ClientSize.Height)
                {
                    TextRenderer.DrawText(pe.Graphics, e.Detail, Font, new Rectangle(0, y + Px(2), width, detail - Px(2)), Palette.Muted, Wrap);
                    y += detail;
                }
                if (e.Link.Length > 0 && y + line <= ClientSize.Height)
                {
                    Size size = TextRenderer.MeasureText(pe.Graphics, e.Link, Font, new Size(int.MaxValue, int.MaxValue), TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine);
                    var rect = new Rectangle(0, y, Math.Min(width, size.Width), line);
                    Color color = !e.LinkEnabled ? Palette.Muted : e == hovered ? Palette.Text : Palette.Accent;
                    using (Font underline = new Font(Font, FontStyle.Underline))
                        TextRenderer.DrawText(pe.Graphics, e.Link, e.LinkEnabled ? underline : Font, rect, color, TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis);
                    links.Add(new KeyValuePair<Rectangle, Entry>(rect, e));
                    y += line;
                }
                y += Px(6);
            }
        }

        private Entry LinkAt(Point p) { foreach (var kv in links) if (kv.Key.Contains(p)) return kv.Value; return null; }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            base.OnMouseMove(e);
            Entry at = LinkAt(e.Location);
            if (at == hovered) return;
            hovered = at; Cursor = at != null && at.LinkEnabled ? Cursors.Hand : Cursors.Default;
            Invalidate();
        }
        protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); if (hovered != null) { hovered = null; Invalidate(); } }
        protected override void OnMouseClick(MouseEventArgs e)
        {
            base.OnMouseClick(e);
            Entry at = LinkAt(e.Location);
            if (at != null && at.LinkEnabled && at.OnLink != null) at.OnLink();
            else if (at != null && !at.LinkEnabled && ShowReason != null && !String.IsNullOrEmpty(at.LinkTip)) ShowReason(at.LinkTip);   // 2.4.0: no tooltip
        }
        // Tests and accessibility: activate the link of entry `index`.
        internal bool Activate(int index)
        {
            if (index < 0 || index >= entries.Count) return false;
            Entry e = entries[index];
            if (!e.LinkEnabled || e.OnLink == null) return false;
            e.OnLink(); return true;
        }
    }

    internal sealed partial class MainForm
    {
        // ---- Automatic review (2.0.1)
        // Any change that can alter the result (package, selection, mode, method, installed set) bumps
        // reviewGeneration and schedules a background run after a short pause. One run at a time; a
        // finished run applies only when its generation is still current, otherwise the latest request
        // starts. The app-wide busy state is never set, so the window stays usable.
        // 1.0.21: the two delays are fields so the replace-ui checks can shorten them (and put these values back around
        // the checks that test the delay itself); the app never changes them.
        internal const int DefaultReviewDelay = 300, DefaultBrowseReviewDelay = 900;
        internal static int ReviewDelay = DefaultReviewDelay;
        // 1.0.12 (the user: browse first, check later): the health check of a mod just opened waits until browsing
        // settles. Option previews read meanwhile push it back (PostponeReview); pointing at Install or pressing Space
        // starts it at once (StartReviewNow). While it runs the footer says nothing new; only a check still running after
        // ReviewSlowHint shows "Checking…", without stage or percentage.
        internal static int BrowseReviewDelay = DefaultBrowseReviewDelay;
        internal const int ReviewSlowHint = 1200;
        internal static int ReviewTestDelay;
        private System.Windows.Forms.Timer reviewTimer, reviewSlowTimer;
        private int reviewGeneration, appliedGeneration = -1, reviewDue;
        private bool reviewRunning, reviewSlow, openReportWhenReady, reviewScreenshotTaken;
        private CancellationTokenSource reviewCancel;
        private PrepareCache checkCache;
        private ModPackage checkCachePackage;
        internal int ReviewRuns, ReviewApplied, ReviewDiscarded;
        internal long LastReviewMilliseconds;
        internal string LastReviewSelection = "";
        private ConflictView conflictView;
        private RemovedReplacement lastRemoved;
        private string lastRemovedSource;

        // Library costume search (2.0.1): rank of each listed entry for the current costume query.
        private readonly Dictionary<LibraryEntry, int> libraryRanks = new Dictionary<LibraryEntry, int>();

        internal bool ReviewPending { get { return package != null && appliedGeneration != reviewGeneration; } }
        internal bool ReviewRunning { get { return reviewRunning; } }
        internal bool Working { get { return busy || ReviewPending || Indexing; } }   // 1.0.6: checks wait for the background library read too

        private sealed class ReviewResult
        {
            internal int Generation; internal ModPackage Package; internal string Mode; internal string[] Selection;
            internal CompositionPlan Composition; internal ReplacePlan Health; internal long Milliseconds;
            internal bool SourceChanged, SourceGone;
        }

        private void EnsureReviewTimer()
        {
            if (reviewTimer != null) return;
            reviewTimer = new System.Windows.Forms.Timer { Interval = ReviewDelay };
            reviewTimer.Tick += delegate { reviewTimer.Stop(); ReviewTick(); };
            reviewSlowTimer = new System.Windows.Forms.Timer { Interval = ReviewSlowHint };
            reviewSlowTimer.Tick += delegate { reviewSlowTimer.Stop(); if (reviewRunning && !reviewSlow) { reviewSlow = true; UpdateFooter(); } };
            Disposed += delegate
            {
                reviewTimer.Dispose(); reviewSlowTimer.Dispose();
                if (reviewCancel != null) try { reviewCancel.Cancel(); } catch (ObjectDisposedException) { }
                if (checkCache != null) checkCache.Dispose();
            };
        }

        internal void RequestReview(int delay)
        {
            reviewGeneration++;
            if (package == null) { appliedGeneration = reviewGeneration; return; }
            if (reviewCancel != null) try { reviewCancel.Cancel(); } catch (ObjectDisposedException) { }
            if (StageMode)
            {
                if (reviewTimer != null) reviewTimer.Stop(); appliedGeneration = reviewGeneration;
                if (screenshotFile != null && !reviewScreenshotTaken) { reviewScreenshotTaken = true; BeginInvoke((Action)CaptureScreenshot); }   // checks builds only: no review, no picture before
                return;
            }   // 25 Nov 2026: Extra stage copies the ticked options as they are; nothing to compose
            EnsureReviewTimer();
            reviewTimer.Stop(); reviewTimer.Interval = Math.Max(1, delay); reviewTimer.Start();
            reviewDue = Environment.TickCount + Math.Max(1, delay);
        }

        // An option preview read from the archive: a check not started yet waits until the reading stops.
        private void PostponeReview(int delay)
        {
            if (!ReviewPending || reviewRunning || reviewTimer == null || !reviewTimer.Enabled || reviewDue - Environment.TickCount >= delay) return;
            reviewTimer.Stop(); reviewTimer.Interval = delay; reviewTimer.Start();
            reviewDue = Environment.TickCount + delay;
        }

        // Install is the next step (pointer on Install, Space): no reason to wait for browsing to settle.
        internal void StartReviewNow()
        {
            if (IsDisposed || package == null || !ReviewPending || reviewRunning || busy || reviewTimer == null) return;
            reviewTimer.Stop(); ReviewTick();
        }

        private void ReviewTick()
        {
            if (IsDisposed || package == null || !ReviewPending || reviewRunning) return;
            if (busy) { reviewTimer.Interval = 150; reviewTimer.Start(); return; }
            StartReview();
        }

        private void StartReview()
        {
            int generation = reviewGeneration; ModPackage current = package; string[] selection = selectedOrder.ToArray(); string mode = installMode; bool replace = IsReplaceMode;
            string expectedStamp = packageStamp;
            string[] missing = missingRestoredOptions.ToArray(); string sevenZip = config.SevenZipPath, gameRoot = config.GameRoot;
            bool choicesOpen = choicesBlock;   // 1.0.19: an empty required group stops the check only while nothing is ticked
            ReplaceEngine engine = replace ? Engine() : null;
            string updateId = editingReplacement == null ? PendingLoaderReplaceId() : editingReplacement.Id;   // 2.4.0: a SlotsLoader update replaces the recorded one
            if (replace && (checkCache == null || !Object.ReferenceEquals(checkCachePackage, current)))
            {
                if (checkCache != null) checkCache.Dispose();
                checkCache = new PrepareCache(); checkCachePackage = current;
            }
            PrepareCache cache = replace ? checkCache : null;
            var shownAddons = new HashSet<string>(shownAddonRecords, StringComparer.OrdinalIgnoreCase);   // 1.0.16 (PR #22 review, F1)
            var cancel = new CancellationTokenSource(); reviewCancel = cancel; reviewRunning = true; ReviewRuns++; reviewSlow = false;
            reviewSlowTimer.Stop(); reviewSlowTimer.Start();
            UpdateFooter();
            if (screenshotFile != null && screenshotPage == "checking" && !reviewScreenshotTaken) { reviewScreenshotTaken = true; CaptureScreenshot(); }
            var worker = new BackgroundWorker();
            worker.DoWork += delegate(object s, DoWorkEventArgs e)
            {
                var clock = Stopwatch.StartNew();
                using (InstallMetrics.Measure("automatic review to ready"))
                using (OperationContext.Begin(cancel.Token, null))   // 1.0.12: no stage text; a mod of 293 files used to repaint the footer per file
                {
                    if (ReviewTestDelay > 0) Thread.Sleep(ReviewTestDelay);   // checks: keep a run in flight
                    OperationContext.ThrowIfCancellationRequested();
                    string sourceStamp = SourceStamp(current.SourcePath);
                    if (sourceStamp != expectedStamp)
                    {
                        e.Result = new ReviewResult { Generation = generation, Package = current, Mode = mode, Selection = selection, SourceChanged = true, SourceGone = sourceStamp == null, Milliseconds = clock.ElapsedMilliseconds };
                        return;
                    }
                    // 1.0.16: addons shown inside the mod: the main mod is planned and checked with its own ids (the fill-in
                    // included); the merged ticks and each addon add their errors and notes (MainFormAddons.cs).
                    AddonSplit split = current.MergedFrom == null ? null : LibraryAddons.Split(current, selection, replace);
                    CompositionPlan composition = Composer.Plan(current.MergedFrom ?? current, split == null ? selection : split.MainIds.ToArray(), replace);
                    if (split != null) AddAddonReview(composition, current, selection, split, replace);
                    if (missing.Length > 0) composition.Errors.Add("Saved options are missing: " + String.Join(", ", missing) + ". Click " + "Report" + " to review the changed selection.");
                    if (!replace && composition.CanInstall && (split == null || split.Parts.All(p => p.Value.Count == 0))) composition.Unfit = FitCheck.Notes(composition, sevenZip, gameRoot);   // an addon's files are not in this plan
                    ReplacePlan health = null;
                    if (replace && composition.CanInstall && !choicesOpen)
                    {
                        try { health = ReplacePlanner.Check(composition, sevenZip, engine, cache, updateId); if (split != null) AdjustAddonHealth(health, current, split, engine, shownAddons); }
                        catch (OperationCanceledException) { throw; }
                        catch (SourceChangedException) { throw; }   // 2.4.1: reloaded, never shown as a problem
                        catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); health = ReplacePlan.Failed(current.Name, current.SourcePath, ex.Message); }
                    }
                    e.Result = new ReviewResult { Generation = generation, Package = current, Mode = mode, Selection = selection, Composition = composition, Health = health, Milliseconds = clock.ElapsedMilliseconds };
                }
            };
            RunWorkerCompletedEventHandler finished = null;
            finished = delegate(object s, RunWorkerCompletedEventArgs e)
            {
                if (OffUiThread(delegate { finished(s, e); })) return;
                bool hinted = reviewSlow;
                reviewRunning = false; reviewSlow = false; if (reviewSlowTimer != null) reviewSlowTimer.Stop();
                if (reviewCancel == cancel) reviewCancel = null;
                cancel.Dispose();
                worker.Dispose();
                if (IsDisposed) return;
                ReviewResult result = e.Error == null && !e.Cancelled ? (ReviewResult)e.Result : null;
                bool current2 = generation == reviewGeneration && Object.ReferenceEquals(current, package) && mode == installMode;
                if (e.Error is SourceChangedException && current2) { ReloadOpenPackage(true); return; }
                if (result != null && current2 && result.SourceChanged)
                {
                    if (result.SourceGone) SourceGone(); else ReloadOpenPackage(false);
                    return;
                }
                if (result != null && current2) ApplyReview(result);
                else if (result == null && current2 && e.Error != null && !(e.Error is OperationCanceledException))
                {
                    Program.Log(e.Error);
                    var failed = new CompositionPlan { Package = current }; failed.Errors.Add("Health check failed: " + e.Error.Message);
                    ApplyReview(new ReviewResult { Generation = generation, Package = current, Mode = mode, Selection = selection, Composition = failed });
                }
                else { ReviewDiscarded++; if (hinted) UpdateFooter(); }   // the next check starts quiet again
                if (ReviewPending && reviewTimer != null && !reviewTimer.Enabled) { if (busy) { reviewTimer.Interval = 150; reviewTimer.Start(); } else StartReview(); }
            };
            worker.RunWorkerCompleted += finished;
            worker.RunWorkerAsync();
        }

        private void ApplyReview(ReviewResult r)
        {
            appliedGeneration = r.Generation; ReviewApplied++; LastReviewMilliseconds = r.Milliseconds;
            LastReviewSelection = String.Join("|", r.Selection);
            plan = r.Composition; replacePlan = r.Health; UpdateTargetFighters(); FillFiles(); UpdateFooter();
            // 1.8: the result is the footer's; the status strip only loses its "Checking ..." and keeps what an action said.
            KeyValuePair<string, Color> shown;
            if (pageStatus.TryGetValue(libraryPage, out shown) && shown.Key.StartsWith("Checking")) ClearPageStatus(libraryPage);
            if (screenshotFile != null && !reviewScreenshotTaken)
            {
                reviewScreenshotTaken = true;
                if (screenshotPage == "health") { CaptureHealthReport(); return; }
                if (screenshotPage == "checking") return;
                CaptureScreenshot(); return;
            }
            if (openReportWhenReady) { openReportWhenReady = false; ShowCurrentReport(); }

            if (pendingLoaderUpdate != null) BeginInvoke((Action)ContinueLoaderUpdate);   // 2.4.0
            if (pendingOneOutfit != null) BeginInvoke((Action)ContinueOneOutfit);   // 3 Dec 2026: Install as one outfit (MainFormAddonMode.cs)
        }

        // Report / Review files: a view of the computed result. While a check runs it opens when ready.
        private void ShowReviewOrWait(bool open)
        {
            if (package == null || busy) return;
            if (!open) { RequestReview(1); return; }   // explicit re-check
            if (!ReviewPending)
            {
                ShowCurrentReport();
                return;
            }
            openReportWhenReady = true;
            if (!reviewRunning) { EnsureReviewTimer(); reviewTimer.Stop(); ReviewTick(); }
            if (open) SetPageStatus(libraryPage, "Checking " + package.Name + "… " + "the report opens" + " when done.");
        }

        private void ShowCurrentReport()
        {
            if (Program.Headless) return;
            if (IsReplaceMode && replacePlan != null) { using (Form report = CreateHealthReport(replacePlan)) report.ShowDialog(this); }
            else if (plan != null) ShowCompositionReport();
        }

        // ---- Conflicts in the inspector and footer
        private string ConflictLinkBlocker()
        {
            if (busy) return "Wait for the current task to finish.";
            if (ReviewPending) return "Wait for the health check to finish.";
            if (FluffyBlocksPak) return FluffyPakReason;
            if (gameRunning && gameMethod != ReplaceMethods.Loose) return "Close SF6 first: game files can't change while it runs.";
            return null;
        }

        internal void UpdateConflictView()
        {
            if (conflictView == null) return;
            var entries = new List<ConflictView.Entry>();
            string blocker = ConflictLinkBlocker();
            // 1.0.1: no "Uninstalled … Undo" line: uninstall keeps no copy (lastRemoved is never set).
            if (IsReplaceMode && replacePlan != null && !ReviewPending)
            {
                var slots = replacePlan.ConflictList.Where(c => c.Kind == "slot").ToList();
                const int First = 2;   // in the compact view
                for (int i = 0; i < slots.Count; i++)
                {
                    ReplaceConflict c = slots[i];
                    ReplaceConflict target = c;
                    string[] text = ReplacePlanner.ConflictParagraphs(c);   // 1.0.8: headline + muted details
                    entries.Add(new ConflictView.Entry { Text = text[0], Detail = text[1], Color = Palette.Accent, Link = "Uninstall '" + c.ModName + "'", LinkEnabled = blocker == null, LinkTip = blocker ?? "Uninstall '" + c.ModName + "'", In = i < First ? ConflictView.Part.Both : ConflictView.Part.Full, OnLink = delegate { UninstallConflict(target); } });
                }
                int more = slots.Count - First;
                if (more > 0)
                    entries.Add(new ConflictView.Entry { Text = more == 1 ? "1 more mod changes this too." : more + " more mods change this too.", Color = Palette.Accent, Link = "Show all", OnLink = ShowAllConflicts, MaxLines = 1, In = ConflictView.Part.Compact });
                ReplaceConflict files = replacePlan.ConflictList.FirstOrDefault(c => c.Kind == "files");
                if (files != null && slots.Count == 0) { string[] text = ReplacePlanner.ConflictParagraphs(files); entries.Add(new ConflictView.Entry { Text = text[0], Detail = text[1], Color = Palette.Accent }); }
                // 1.8 (the user: "if its no shared files then why mention"): mods beside this one without a shared file are not listed
                if (replacePlan.UnknownLoose.Count > 0) entries.Add(new ConflictView.Entry { Text = ReplacePlanner.N(replacePlan.UnknownLoose.Count, "file") + " already in the game folder, not installed by the Manager (backed up, put back on uninstall).", Color = Palette.Muted });
            }
            conflictView.SetEntries(entries);
            SizeReplacesPanel();
            // Uninstalled from the opened list: the list is empty while the next check runs; the rest comes back where the user was.
            if (conflictPlaceId != null && inspectorDetailsOpen && !ReviewPending && replacePlan != null && replacePlan.ConflictList.All(c => c.ModId != conflictPlaceId))
            {
                conflictPlaceId = null; inspectorScroller.Relayout(); inspectorScroller.ScrollTo(conflictPlace, false);
            }
        }

        // The REPLACES block grows with its conflict lines. 1.0.8 (the user): compact (headlines, cut to fit the visible
        // column above INSTALL AS, keeping at least the preview minimum) until the user scrolls the inspector; then every
        // line in full and the inspector scrolls (MainFormInspectorScroll.cs).
        private void SizeReplacesPanel()
        {
            if (replacesPanel == null || conflictView == null) return;
            int baseHeight = OverlayScroller.OwnVisible(replacesDetail) ? Px(70) : Px(50), width = Math.Max(Px(100), replacesPanel.ClientSize.Width);
            conflictView.Compact = !inspectorDetailsOpen; conflictView.LimitLines(0);
            int want = conflictView.Entries.Count == 0 ? 0 : conflictView.PreferredHeightFor(width), room = Int32.MaxValue;
            if (!inspectorDetailsOpen)
            {
                Control inspector = replacesPanel.Parent;
                int view = inspectorScroller != null ? inspectorScroller.ClientSize.Height : inspector == null ? Int32.MaxValue : inspector.ClientSize.Height;
                // Every other row at the bottom (INSTALL AS, Install all variants, the outfit name) and the preview with its text.
                int others = 0;
                if (inspector != null) foreach (Control row in inspector.Controls) if (row != replacesPanel && row.Dock == DockStyle.Bottom && OverlayScroller.OwnVisible(row)) others += row.Height;
                room = inspector == null ? Int32.MaxValue : view - inspector.Padding.Vertical - others - Math.Max(Px(154), Px(InspectorPreviewMin) + InspectorTextHeight()) - baseHeight;
                // Short inspectors (1110x610): fewer lines first, so the inline links stay visible.
                for (int lines = 1; lines >= 1 && want > room; lines--) { conflictView.LimitLines(lines); want = conflictView.PreferredHeightFor(width); }
            }
            int height = baseHeight + Math.Max(0, Math.Min(want, room));
            if (replacesPanel.Height != height) replacesPanel.Height = height;
            conflictView.Invalidate();
            bool hint = !inspectorDetailsOpen && conflictView.Entries.Count > 0 && conflictView.HidesDetails(width);
            if (expandHint != null && expandHint.Visible != hint) expandHint.Visible = hint;
            if (expandHint != null && hint) { int w = TextRenderer.MeasureText(expandHint.Text, expandHint.Font, Size.Empty, TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine).Width + Px(6); if (expandHint.Width != w) expandHint.Width = w; }   // GDI's width at this DPI (AutoSize measured too narrow)
        }

        private string FooterConflictText(ReplacePlan health)
        {
            ReplaceConflict c = health.Headline;
            if (c == null) return null;
            int more = health.ConflictList.Count(x => x.Kind != "stack") - 1;
            string area = c.Areas.Count == 0 ? "" : ReplacePlanner.ShortArea(c.Areas[0]);
            int rest = c.TheirFiles - c.Shared;
            string text;
            if (c.Kind == "files") text = c.Enabled ? (c.NewWins ? "Overrides " + ReplacePlanner.N(c.Shared, "file") + " from '" + c.ModName + "' (this install wins)" : "'" + c.ModName + "' keeps " + ReplacePlanner.N(c.Shared, "shared file") + " (higher in the list)") : "Shares " + ReplacePlanner.N(c.Shared, "file") + " with '" + c.ModName + "' (disabled)";
            else if (!c.Enabled) text = area + " also has '" + c.ModName + "' (disabled) · " + ReplacePlanner.N(c.Shared, "shared file");
            else if (!c.NewWins) text = area + " already has '" + c.ModName + "' · it keeps " + ReplacePlanner.N(c.Shared, "shared file") + " (higher in the list)";
            else text = area + " already has '" + c.ModName + "' · overrides " + (rest == 0 ? ReplacePlanner.AllOfIts(c.TheirFiles) : String.Format(rest == 1 ? "{0} of its {1} files; {2} stays active" : "{0} of its {1} files; {2} stay active", c.Shared, c.TheirFiles, rest));
            return text + (more > 0 ? " · +" + more + " more" : "");
        }

        private string conflictPlaceId; private int conflictPlace;   // UpdateConflictView
        private void ShowAllConflicts() { if (ExpandInspectorDetails()) inspectorScroller.ScrollIntoView(replacesPanel); }
        private void UninstallConflict(ReplaceConflict c)
        {
            string blocker = ConflictLinkBlocker();
            if (blocker != null) { SetPageStatus(libraryPage, blocker, Palette.Red); return; }
            ReplaceEngine engine = Engine(); string id = c.ModId, name = c.ModName; string source = package == null ? null : package.SourcePath;
            conflictPlaceId = id; conflictPlace = inspectorScroller.Offset;
            IRecycleBin bin = RecycleBin.Current;
            // 1.0.1: uninstall means uninstall (ReplaceEngine.UninstallForGood): no kept copy and no Undo line.
            Work("Uninstalling '" + name + "'…", delegate { return engine.UninstallForGood(id, DriftChoice.Ask, bin) ?? ""; }, delegate(string message)
            {
                lastRemoved = null; lastRemovedSource = source;
                RefreshInstalled("✓ Uninstalled '" + name + "'." + (message.Contains("source is gone") ? " " + message.Substring(message.IndexOf("Its source is gone", StringComparison.Ordinal)) : ""));
            });
        }

        private void UndoRemoval()
        {
            RemovedReplacement removed = lastRemoved;
            if (removed == null || busy) return;
            if (FluffyBlocksPak || (gameRunning && gameMethod != ReplaceMethods.Loose)) { SetPageStatus(libraryPage, ConflictLinkBlocker() ?? "Close SF6 first.", Palette.Red); return; }
            ReplaceEngine engine = Engine(); string folder = removed.Folder; string name = removed.Name;
            RecordUndo("Uninstalled '" + name + "'");   // 2.4.1 history (MainFormHistory.cs)
            Work("Restoring '" + name + "'…", delegate { ReplaceMod mod; engine.RestoreRemoved(folder, out mod); return mod.Name; }, delegate(string restored)
            {
                lastRemoved = null;
                RefreshInstalled("✓ Restored '" + restored + "' (files, enabled state and priority)");
            });
        }

        // Extra outfit mode: the same source and options already installed as an extra outfit.
        internal InstalledOutfit DuplicateExtraOutfit()
        {
            if (package == null || IsReplaceMode || installed == null) return null;
            // 1.0.16: the main mod's own ids; PR #22 review (F3): and the addons' ticks against the outfit's added parts
            AddonSplit split = CurrentSplit(); var selection = new HashSet<string>(TargetTicks(split.MainIds), StringComparer.OrdinalIgnoreCase);
            return installed.FirstOrDefault(o => o.Managed && String.Equals(o.SourcePath, package.SourcePath, StringComparison.OrdinalIgnoreCase) && o.SelectedIds != null && Composer.MatchesSavedSelection(SourcePackage, selection, o.SelectedIds, true) && AddonPartsMatch(split, o));
        }
        internal static string DuplicateText(InstalledOutfit o)
        {
            return "Already installed as '" + o.Name + "' for " + o.Character + (String.IsNullOrEmpty(o.LoaderOutfitName) ? "" : " (" + o.LoaderOutfitName + ")") + (o.Enabled ? "" : ", disabled");
        }

        // ---- Health report dialog: sized to its content (scrolls when long), dark title bar, Re-check (MainFormHealth.cs).
        private Form CreateHealthReport(ReplacePlan health)
        {
            return CreateHealthWindow(health.ModName, w => DrawReplacementPreview(health, w),
                delegate { openReportWhenReady = true; RequestReview(1); });
        }
    }
}
