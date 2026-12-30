using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 2.4.0: update checks (UpdateCheck), the in-app update toasts, the Settings "Updates" tab, the SlotsLoader
    // update in place and the Manager self-update (AppUpdater).
    internal sealed partial class MainForm
    {
        private CheckBox settingsAutoUpdate, settingsPrereleases;
        private CheckBox[] settingsGameMenus;   // 1.0.19: one per LoaderMenu.Shown (LoaderFlags.cs)
        private RadioButton[] settingsOthersSee;   // 13 Nov 2026: LoaderFlags.OthersSeeChoices, in that order (LoaderFlags.OthersSee)
        private CountPill[] settingsOthersSeeChances;   // 30 Dec 2026: how often each of the first five comes up with Random (LoaderFlags.OthersSeeChances)
        private Label settingsOthersSeeNote;
        private NoteLabel settingsGameNote;
        private FlatButton settingsCheckUpdates;
        private Label settingsUpdateResult, settingsUpdateSkipped;
        private FlowLayoutPanel toastHost;
        private Panel statusPanel;
        private System.Windows.Forms.Timer updateTimer;
        internal static int UpdateStartDelayMs = 4000;
        internal static string AppDirOverride;          // tests: a temporary copy of the app folder
        internal static bool NoRelaunch;                 // tests
        internal string LastUpdateMessage = "";          // tests: the Settings result text
        internal UpdateCheckResult LastUpdateResult;     // tests
        internal int UpdateChecksRun;                    // tests
        // 25 Dec 2026 (the user): Check now also shows a version the user skipped, or a "Go back" offer they closed. The offers the last such
        // check found, until the notice is closed or the version skipped again; the choice stays, so the daily check and the next start keep
        // quiet about it.
        private readonly HashSet<string> askedFor = new HashSet<string>();
        private static string AskedKey(string product, ReleaseOffer offer) { return product + "|" + offer.Version; }
        private bool HidesOffer(string product, ReleaseOffer offer, bool keptQuiet, string dismissed) { return offer.Version == dismissed || (keptQuiet && !askedFor.Contains(AskedKey(product, offer))); }
        private sealed class PendingLoaderUpdate { internal string ModId, From, To, Path; }
        private PendingLoaderUpdate pendingLoaderUpdate;

        internal static string AppDir { get { return AppDirOverride ?? AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\'); } }
        private LoaderPin CurrentInstallPin() { return LoaderRelease.Pin != LoaderPin.Release ? LoaderRelease.Pin : UpdateCheck.InstallPin(UpdateSettings.Load().ApprovedLoader()); }

        // ---- Start-up: clean up after a self-update, then the background check (never blocks the window).
        private void StartUpdates()
        {
            try { string line = AppUpdater.CleanupAfterUpdate(AppDir, AppConfig.DataDir); if (line != null) SetSharedStatus("✓ " + line + ".", Palette.Green); }
            catch (Exception ex) { Program.Log(ex); }
            updateTimer = new System.Windows.Forms.Timer { Interval = Math.Max(1, UpdateStartDelayMs) };
            updateTimer.Tick += delegate
            {
                updateTimer.Stop();
                UpdateSettings s = UpdateSettings.Load();
                if (s.AutoCheck && s.Due(DateTime.UtcNow)) RunUpdateCheck(false);
                else { ShowUpdateToasts(); if (s.AutoCheck) RunListRead(); }   // 1.0.19: the approved list at every start
            };
            updateTimer.Start();
        }

        // 1.0.19: the approved Slots Loader list alone (at start, between the daily checks), in the background. Quiet:
        // a failure is one log line (UpdateCheck.ReadList); the last approval read stays in use.
        internal int ListReadsRun;                       // tests
        internal void RunListRead()
        {
            var thread = new Thread(delegate()
            {
                string why; ReleaseOffer approved, core = null;
                try { approved = UpdateCheck.ReadList(out why, out core); }
                catch (Exception ex) { Program.Log(ex); approved = null; }
                try
                {
                    if (!IsDisposed) BeginInvoke((Action)delegate
                    {
                        if (approved != null)
                            try { UpdateSettings s = UpdateSettings.Load(); s.RememberApproved(approved, DateTime.UtcNow.ToString("o")); s.RememberApprovedCore(core); s.Save(); }
                            catch (Exception ex) { Program.Log(ex); }
                        ListReadsRun++;
                        if (approved != null) ShowUpdateToasts();
                    });
                }
                catch (InvalidOperationException) { }
            }) { IsBackground = true, Name = "approved list" };
            thread.Start();
        }

        // Background (manual = false: a failure is one log line, no toast or dialog) or from Settings.
        internal void RunUpdateCheck(bool manual)
        {
            bool pre = UpdateSettings.Load().IncludePrereleases;
            if (manual && settingsCheckUpdates != null) { settingsCheckUpdates.Enabled = false; settingsUpdateResult.Text = "Checking…"; settingsUpdateSkipped.Text = ""; }
            var thread = new Thread(delegate()
            {
                UpdateCheckResult r;
                try { r = UpdateCheck.Check(pre); }
                catch (Exception ex) { Program.Log(ex); r = new UpdateCheckResult { Reason = ex.Message, CheckedUtc = DateTime.UtcNow.ToString("o") }; }
                try { if (!IsDisposed) BeginInvoke((Action)delegate { ApplyUpdateResult(r, manual); }); } catch (InvalidOperationException) { }
            }) { IsBackground = true, Name = "update check" };
            thread.Start();
        }

        private void ApplyUpdateResult(UpdateCheckResult r, bool manual)
        {
            UpdateChecksRun++; LastUpdateResult = r;
            UpdateSettings s = UpdateSettings.Load();
            s.LastCheckUtc = r.CheckedUtc;
            s.RememberApproved(r.Loader, r.CheckedUtc);   // 1.0.19: also when the releases API failed
            s.RememberApprovedCore(r.Core);               // 26 Nov 2026
            if (r.Ok) { s.Last = r; s.DismissedLoader = ""; s.DismissedManager = ""; s.DismissedCore = ""; }
            else Program.LogLine("Update check: " + r.Reason + (r.Status == 404 ? " (expected while the repository is private)" : "") + ".");
            try { s.Save(); } catch (Exception ex) { Program.Log(ex); }
            if (manual) { askedFor.Clear(); foreach (ReleaseOffer o in new[] { r.Loader, r.Ok ? r.Manager : null, r.Core }) if (o != null) askedFor.Add(AskedKey(o.Product, o)); }
            string summary = UpdateSummary(r), skipped = SkippedSummary(r);
            LastUpdateMessage = summary + (skipped.Length > 0 ? "\n" + skipped : "");
            if (settingsUpdateResult != null) { ShowUpdateResult(summary, skipped, r.Ok); settingsCheckUpdates.Enabled = true; }
            if (manual) SetPageStatus(currentPage, summary, r.Ok ? Palette.Muted : Palette.Red);
            ShowUpdateToasts();
        }

        // One line: "Up to date · Slotsloader 1.9.8 · Manager 2.4.0", "Update available · Slotsloader 1.9.9 (you have 1.9.8) · Manager 2.4.0".
        internal string UpdateSummary(UpdateCheckResult r)
        {
            if (!r.Ok) return "Couldn't check for updates: " + r.Reason + ".";
            LoaderNow now = InstalledLoaderNow();
            string installed = now.Version;
            // 1.0.19: the approval this check read, else the last one read (a list that couldn't be read keeps it).
            ReleaseOffer approved = r.Loader != null && r.Loader.IsApproval ? r.Loader : UpdateSettings.Load().ApprovedLoader();
            ReleaseOffer loader = UpdateCheck.LoaderUpdate(approved, installed, now.FromApproval), manager = UpdateCheck.ManagerUpdate(r, UpdateCheck.Running);
            string running = UpdateCheck.ShortVersion(SafeHttp.AppVersion());
            bool newer = loader == null && approved != null && installed != null && UpdateCheck.GoesBack(approved, installed);
            string loaderPart = loader != null ? (UpdateCheck.GoesBack(loader, installed) ? "back to Slotsloader " : "Slotsloader ") + loader.Version + " (you have " + UpdateCheck.ShortVersion(installed) + ")"
                : newer ? "Slotsloader " + UpdateCheck.ShortVersion(installed) + " (newer than the approved " + approved.Version + ")"
                : installed != null ? "Slotsloader " + UpdateCheck.ShortVersion(installed)
                : (now.Outside ? "Slotsloader installed outside the Manager" : "Slotsloader not installed by the Manager") + (approved != null ? " (approved " + approved.Version + ")" : "");
            if (LinuxPlatform.IsLinux) return "Linux package " + running + " · " + loaderPart + ". App updates are checked at launch.";
            string managerPart = "Manager " + (manager != null ? manager.Version + " (you have " + running + ")" : running);
            int updates = (loader != null ? 1 : 0) + (manager != null ? 1 : 0);
            string lead = updates == 2 ? "Updates available" : updates == 1 ? "Update available" : installed != null ? "Up to date" : "Manager up to date";
            if (installed == null && manager == null) return lead + " (" + running + ") · " + loaderPart;
            return lead + " · " + (installed != null || loader != null ? loaderPart + " · " + managerPart : managerPart + " · " + loaderPart);
        }
        // Releases without a checksum: one short muted line; the full reason is in Data\log.txt (UpdateCheck logs it).
        internal static string SkippedSummary(UpdateCheckResult r)
        {
            if (r == null || !r.Ok) return "";
            // 1.0.19: the approved Slotsloader list that couldn't be used (the last one read stays in use).
            string list = String.IsNullOrEmpty(r.ListReason) ? "" : "Couldn't read the approved Slotsloader list: " + r.ListReason;
            if (r.Refused.Count == 0) return list;
            return "Skipped " + String.Join(", ", r.Refused.Select(x => x.Split(':')[0])) + ": no checksum" + (list.Length > 0 ? " · " + list : "");
        }
        private void ShowUpdateResult(string summary, string skipped, bool ok)
        {
            settingsUpdateResult.Text = summary; settingsUpdateResult.ForeColor = ok ? Palette.Text : Palette.Red;
            settingsUpdateSkipped.Text = skipped;
        }

        // 1.0.19: the Slotsloader the Manager installed (its record's version, and whether it came from an approved zip),
        // or none with Outside true when a Slotsloader is in the game folder all the same (by hand or another tool).
        internal sealed class LoaderNow { internal string Version, Source = ""; internal bool FromApproval, Outside; }
        internal LoaderNow InstalledLoaderNow()
        {
            var now = new LoaderNow();
            try
            {
                ReplaceMod record = InstalledLoader.Record(Engine().LoadState());
                now.Version = InstalledLoader.Version(record, out now.Source);
                now.FromApproval = UpdateCheck.FromApproval(record, UpdateSettings.Load());
                now.Outside = record == null && !String.IsNullOrWhiteSpace(config.GameRoot) && Directory.Exists(config.GameRoot) && LoaderCostumePak.LoaderPresent(config.GameRoot);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            return now;
        }
        private string InstalledLoaderVersion(out string source) { LoaderNow now = InstalledLoaderNow(); source = now.Source; return now.Version; }

        // ---- Toasts: bottom-right above the status strip, one per product, until acted on.
        internal void ShowUpdateToasts()
        {
            if (toastHost == null) BuildToastHost();
            UpdateSettings s = UpdateSettings.Load();
            UpdateCheckResult r = s.Last;
            LoaderNow now = InstalledLoaderNow();
            ReleaseOffer approved = s.ApprovedLoader();
            ReleaseOffer loader = UpdateCheck.LoaderUpdate(approved, now.Version, now.FromApproval), manager = UpdateCheck.ManagerUpdate(r, UpdateCheck.Running);
            // 1.0.19: a Slotsloader installed outside the Manager runs without the Manager's settings: the approved one is
            // offered to take its place (Install opens it like Install Slotsloader; its files are not kept as originals).
            bool takeover = loader == null && now.Outside && approved != null;
            if (takeover) loader = approved;
            SetToast(UpdateProducts.Loader, loader != null && !HidesOffer(UpdateProducts.Loader, loader, s.KeepsLoaderQuiet(loader, now.Version), s.DismissedLoader) ? loader : null, now.Version, takeover);
            SetToast(UpdateProducts.Manager, manager != null && !HidesOffer(UpdateProducts.Manager, manager, manager.Version == s.SkipManager, s.DismissedManager) ? manager : null, SafeHttp.AppVersion());
            // 26 Nov 2026: the Native Core the Manager installed, older than the approved one
            string coreNow = null; ReleaseOffer core = null;
            try { ReplaceMod record = InstalledCore.Record(Engine().LoadState()); coreNow = InstalledCore.Version(record); core = record == null ? null : UpdateCheck.CoreUpdate(s.ApprovedCore(), coreNow); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            SetToast(UpdateProducts.Core, core != null && !HidesOffer(UpdateProducts.Core, core, core.Version == s.SkipCore, s.DismissedCore) ? core : null, coreNow);
            OfferSaveSpace();   // MainFormSpaceOffer.cs
        }
        // The core toast's Update: only the Native Core, in place (the one-click setup with nothing else to do).
        internal void StartCoreUpdate(ReleaseOffer offer)
        {
            if (busy) { SetPageStatus(currentPage, "Wait for the current task to finish.", Palette.Red); return; }
            if (gameRunning) { SetToastText(UpdateProducts.Core, "Close SF6 to update Native Core to " + offer.Version + "."); return; }
            SetupNeeds all = SetupNeedsNow();
            if (!all.CoreUpdate) { SetToast(UpdateProducts.Core, null, null); return; }
            var only = new SetupNeeds { CoreUpdate = true, CoreRecordId = all.CoreRecordId, CoreFrom = all.CoreFrom, CorePin = offer.AsPin() };
            ReplaceEngine engine = Engine();
            List<string> libraries = config.Libraries.ToList(); string sevenZip = config.SevenZipPath, downloads = LoaderRelease.DownloadDir;
            Work("Updating Native Core to " + offer.Version + "…", delegate { return GameSetup.Run(engine, only, CurrentInstallPin(), libraries, sevenZip, downloads); }, delegate(SetupResult r)
            {
                LastSetupResult = r;
                Program.LogLine("Native Core update: " + r.Message);
                if (r.Failed == null) SetToast(UpdateProducts.Core, null, null);
                LoadAfterSetup();
                RefreshInstalled((r.Failed == null ? "✓ " : "") + r.Message);
            });
        }
        private void BuildToastHost()
        {
            toastHost = new FlowLayoutPanel { FlowDirection = FlowDirection.BottomUp, WrapContents = false, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, BackColor = Palette.Surface, Padding = Padding.Empty, Margin = Padding.Empty, Visible = false, AccessibleName = "Updates available", AccessibleRole = AccessibleRole.Grouping };
            Controls.Add(toastHost); toastHost.BringToFront();
            Resize += delegate { PlaceToasts(); };
            toastHost.SizeChanged += delegate { PlaceToasts(); };
        }
        private bool placingToasts;
        private void PlaceToasts()
        {
            if (toastHost == null || placingToasts) return;
            int bottom = statusPanel != null && statusPanel.Parent == this ? statusPanel.Top : ClientSize.Height;
            // The written text takes the room the window has; with two updates open they share it (UpdateNews.cs).
            List<Panel> cards = toastHost.Controls.OfType<Panel>().ToList(), written = cards.Where(c => c.Controls.OfType<UpdateNewsView>().Any()).ToList();
            if (written.Count > 0)
            {
                placingToasts = true;
                try
                {
                    int room = bottom - Px(24) - cards.Except(written).Sum(c => c.Height + c.Margin.Vertical) - written.Sum(c => CardFrame + c.Margin.Vertical), left = written.Count;
                    foreach (Panel c in written) room -= FitCard(c, room / left--);
                    toastHost.PerformLayout();
                }
                finally { placingToasts = false; }
            }
            toastHost.Location = new Point(Math.Max(0, ClientSize.Width - toastHost.Width - Px(16)), Math.Max(0, bottom - toastHost.Height - Px(12)));
            toastHost.BringToFront();
        }
        internal Panel UpdateToast(string product) { return toastHost == null ? null : toastHost.Controls.OfType<Panel>().FirstOrDefault(p => (string)p.Tag == product); }

        private void SetToast(string product, ReleaseOffer offer, string installed) { SetToast(product, offer, installed, false); }
        private void SetToast(string product, ReleaseOffer offer, string installed, bool takeover)
        {
            Panel old = UpdateToast(product);
            if (offer == null) { if (old != null) { toastHost.Controls.Remove(old); old.Dispose(); } toastHost.Visible = toastHost.Controls.Count > 0; PlaceToasts(); return; }
            string name = product == UpdateProducts.Loader ? "Slotsloader" : product == UpdateProducts.Core ? "Native Core" : "Slotsloader Manager";
            // 1.0.19: an approval taken back offers the approved, older version: worded as going back to it.
            bool back = product == UpdateProducts.Loader && !takeover && UpdateCheck.GoesBack(offer, installed);
            // A Slotsloader installed outside the Manager: the approved one through the Manager, to use its settings.
            string text = takeover ? String.Format("Install Slotsloader {0} through the Manager to use its settings", offer.Version)
                : back ? String.Format("Go back to Slotsloader {0}, the approved version (you have {1})", offer.Version, UpdateCheck.ShortVersion(installed))
                : (String.IsNullOrEmpty(installed) ? String.Format("{0} {1} is available", name, offer.Version) : String.Format("{0} {1} is available (you have {2})", name, offer.Version, UpdateCheck.ShortVersion(installed))) + (offer.Prerelease ? " · test build" : "");
            string news = back ? "" : offer.News ?? "", key = offer.Version + (takeover ? "|install" : back ? "|back" : "") + "|" + news;
            if (old != null && old.Name == key) return;
            if (old != null) { toastHost.Controls.Remove(old); old.Dispose(); }
            string now = takeover ? "Install it through the Manager to use its settings"
                : back ? String.Format("Go back to the approved version (you have {0})", UpdateCheck.ShortVersion(installed))
                : (String.IsNullOrEmpty(installed) ? "Update available" : String.Format("Update available (you have {0})", UpdateCheck.ShortVersion(installed))) + (offer.Prerelease ? " · test build" : "");
            FlatButton update = Button(takeover ? "Install" : back ? "Go back" : "Update", true, 92, delegate { if (takeover) OfferSlotsLoaderInstall(); else if (product == UpdateProducts.Loader) StartLoaderUpdate(offer, installed); else if (product == UpdateProducts.Core) StartCoreUpdate(offer); else StartManagerUpdate(offer); });
            FlatButton notes = Button("What's new", false, 110, delegate { OpenReleasePage(offer.HtmlUrl); });
            FlatButton skip = Button("Skip this version", false, 140, delegate { askedFor.Remove(AskedKey(product, offer)); UpdateSettings s = UpdateSettings.Load(); if (back) s.DismissedBack = offer.Version; else if (product == UpdateProducts.Loader) s.SkipLoader = offer.Version; else if (product == UpdateProducts.Core) s.SkipCore = offer.Version; else s.SkipManager = offer.Version; s.Save(); SetToast(product, null, null); });
            FlatButton close = Button("✕", false, 40, delegate { askedFor.Remove(AskedKey(product, offer)); UpdateSettings s = UpdateSettings.Load(); if (back) s.DismissedBack = offer.Version; else if (product == UpdateProducts.Loader) s.DismissedLoader = offer.Version; else if (product == UpdateProducts.Core) s.DismissedCore = offer.Version; else s.DismissedManager = offer.Version; s.Save(); SetToast(product, null, null); });
            update.AccessibleName = (takeover ? "Install " + name + " " : back ? "Go back to " + name + " " : "Update " + name + " to ") + offer.Version; notes.AccessibleName = "What's new in " + name + " " + offer.Version + " (opens the release page)";
            skip.AccessibleName = "Skip " + name + " " + offer.Version; close.AccessibleName = back ? "Close this offer until another " + name + " version is approved" : "Dismiss the " + name + " update until the next check";
            AddCard(product, key, text, name + " " + offer.Version, now, news, Lang.T("More under What's new."), close, update, notes, skip);
        }
        // 28 Dec 2026: a card at the bottom right: a title, a line, a text (UpdateNews.cs; more: what stands under it when the window
        // has no room for all of it), the buttons, the first one the main one, and ✕ in the corner.
        private Panel AddCard(string tag, string key, string alert, string title, string line, string text, string more, FlatButton close, params FlatButton[] buttons)
        {
            if (toastHost == null) BuildToastHost();
            var card = new Panel { Tag = tag, Name = key, Width = Px(470), Height = CardFrame, BackColor = Palette.Raised, Margin = new Padding(0, Px(8), 0, 0), AccessibleName = alert, AccessibleDescription = text.Replace("\n- ", "\n").Replace('\n', ' '), AccessibleRole = AccessibleRole.Alert };
            card.Paint += delegate(object sender, PaintEventArgs e)
            {
                using (var pen = new Pen(HoverText.Outline)) e.Graphics.DrawRectangle(pen, 0, 0, card.Width - 1, card.Height - 1);
                using (var brush = new SolidBrush(Palette.Accent)) e.Graphics.FillRectangle(brush, 0, 0, Px(4), card.Height);
            };
            int left = Px(18), inner = card.Width - left - Px(16);
            var heading = new Label { UseMnemonic = false, Text = title, Bounds = new Rectangle(left - Px(3), Px(12), inner - Px(40), Px(26)), ForeColor = Palette.Text, Font = AboutCard.TitleFont, AutoEllipsis = true, TextAlign = ContentAlignment.MiddleLeft, Padding = Padding.Empty, Name = "toastTitle" };
            var label = new Label { UseMnemonic = false, Text = line, Bounds = new Rectangle(left - Px(3), Px(38), inner, Px(22)), ForeColor = Palette.Muted, Font = Palette.Small, AutoEllipsis = true, TextAlign = ContentAlignment.MiddleLeft, Name = "toastText" };
            var row = new FlowLayoutPanel { Bounds = new Rectangle(left, Px(70), inner, Px(32)), FlowDirection = FlowDirection.LeftToRight, WrapContents = false, Padding = Padding.Empty, Name = "toastButtons" };
            foreach (FlatButton b in buttons) { b.Width = Px(b.Width); b.Height = Px(32); b.Font = Palette.Small; if (LinuxPlatform.IsLinux) b.Width = Math.Max(b.Width, TextRenderer.MeasureText(b.Text, b.Font, Size.Empty, TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix).Width + b.Padding.Horizontal);   /* Inter is wider */ b.Margin = new Padding(0, 0, Px(6), 0); b.OnCard = !b.Primary; row.Controls.Add(b); }
            close.Font = Palette.Small; close.Padding = Padding.Empty; close.Bounds = new Rectangle(card.Width - Px(10) - Px(30), Px(10), Px(30), Px(28));
            card.Controls.Add(heading); card.Controls.Add(label);
            if (text.Length > 0) card.Controls.Add(new UpdateNewsView(text, more) { Location = new Point(left, Px(68)) });
            card.Controls.Add(row); card.Controls.Add(close);
            for (int i = 0; i < card.Controls.Count; i++) card.Controls[i].TabIndex = i;
            toastHost.Controls.Add(card);
            toastHost.Visible = true; PlaceToasts();
            return card;
        }
        // The card without its text; with it, `room` more pixels at most. Gives what the text took.
        private int CardFrame { get { return Px(116); } }
        private int FitCard(Panel card, int room)
        {
            UpdateNewsView view = card.Controls.OfType<UpdateNewsView>().Single(); Control row = card.Controls["toastButtons"];
            int gap = Px(12), took = view.Fit(row.Width, room - gap); if (took > 0) took += gap;
            row.Top = Px(70) + took; card.Height = CardFrame + took; card.Invalidate();
            return took;
        }
        internal void SetToastText(string product, string text) { Panel t = UpdateToast(product); if (t == null) return; Label l = t.Controls.Find("toastText", true).OfType<Label>().FirstOrDefault(); if (l != null) l.Text = text; }

        internal static Func<string, bool> OpenUrlHook;   // tests
        private void OpenReleasePage(string url)
        {
            if (String.IsNullOrEmpty(url) || !url.StartsWith("https://", StringComparison.OrdinalIgnoreCase)) return;
            if (OpenUrlHook != null) { OpenUrlHook(url); return; }
            try { if (LinuxPlatform.IsLinux) LinuxPlatform.OpenUrl(url); else Process.Start(new ProcessStartInfo(url) { UseShellExecute = true }); } catch (Exception ex) { Error(ex); }
        }

        // ---- SlotsLoader update: download + verify, then the tool-mod install in Replace mode, in place.
        private void StartLoaderUpdate(ReleaseOffer offer, string installed)
        {
            if (busy) { SetPageStatus(currentPage, "Wait for the current task to finish.", Palette.Red); return; }
            if (gameRunning) { SetToastText(UpdateProducts.Loader, "Close SF6 to update Slotsloader to " + offer.Version + "."); return; }
            ReplaceMod record;
            try { record = InstalledLoader.Record(Engine().LoadState()); } catch (Exception ex) { Error(ex); return; }
            if (record == null) { SetToast(UpdateProducts.Loader, null, null); return; }
            string downloads = LoaderRelease.DownloadDir;
            Work("Downloading Slotsloader " + offer.Version + "…", delegate
            {
                LoaderPin pin = offer.AsPin();
                LoaderFile local = LoaderRelease.FindLocal(pin, new string[0], downloads);
                return local ?? LoaderRelease.Download(pin, downloads);
            }, delegate(LoaderFile file)
            {
                pendingLoaderUpdate = new PendingLoaderUpdate { ModId = record.Id, From = UpdateCheck.ShortVersion(installed), To = offer.Version, Path = file.Path };
                Program.LogLine("Slotsloader update " + installed + " -> " + offer.Version + ": " + file.Path + " · SHA-256 " + file.Sha256);
                OpenLoader(file);
            });
        }

        // After the health check of the downloaded loader: no warnings -> one confirmation and install in place;
        // warnings -> the report stays and Install updates in place.
        private void ContinueLoaderUpdate()
        {
            PendingLoaderUpdate p = pendingLoaderUpdate;
            if (p == null || package == null || !String.Equals(package.SourcePath, p.Path, StringComparison.OrdinalIgnoreCase) || !IsReplaceMode || ReviewPending || busy || replacePlan == null) return;
            bool warnings = !replacePlan.CanInstall || replacePlan.Items.Any(i => i.Level == "warn" || i.Level == "error");
            if (warnings) { SetPageStatus(libraryPage, "Review the health check. Install then updates Slotsloader " + p.From + " → " + p.To + " in place.", Palette.Accent); return; }
            if (gameRunning) { SetPageStatus(libraryPage, "Close SF6 to update Slotsloader.", Palette.Red); return; }
            // 2.4.1: the toast's Update was the consent: install in place without asking (warnings stay inline above).
            SetPageStatus(libraryPage, "Updating Slotsloader " + p.From + " → " + p.To + "…", Palette.Muted);
            InstallReplacement();
        }
        // InstallReplacement: the pending update installs over the recorded SlotsLoader without asking again.
        private string PendingLoaderReplaceId() { PendingLoaderUpdate p = pendingLoaderUpdate; return p != null && package != null && String.Equals(package.SourcePath, p.Path, StringComparison.OrdinalIgnoreCase) ? p.ModId : null; }
        private void LoaderUpdateInstalled() { if (pendingLoaderUpdate == null) return; Program.LogLine("Slotsloader updated " + pendingLoaderUpdate.From + " -> " + pendingLoaderUpdate.To + "."); pendingLoaderUpdate = null; SetToast(UpdateProducts.Loader, null, null); }

        // ---- Manager self-update.
        private void StartManagerUpdate(ReleaseOffer offer)
        {
            if (LinuxPlatform.IsLinux) { SetPageStatus(currentPage, LinuxPlatform.UpdateMessage, Palette.Accent); return; }
            if (busy) { SetPageStatus(currentPage, "Wait for the current task to finish.", Palette.Red); return; }
            string data = AppConfig.DataDir, downloads = LoaderRelease.DownloadDir;
            Work("Downloading Slotsloader Manager " + offer.Version + "…", delegate
            {
                string zip;
                try { zip = SafeHttp.Download(offer.Url, downloads, offer.Asset, offer.Size, offer.Sha256, "Downloading Slotsloader Manager " + offer.Version, "published"); }
                catch (DownloadFailure f) { throw new IOException("Couldn't download Slotsloader Manager " + offer.Version + ": " + f.Reason + ".\n\nGet it from " + offer.HtmlUrl + "."); }
                return AppUpdater.Stage(zip, offer.Version, data);
            }, delegate(string staged)
            {
                // 2.4.1: no confirmation (Update was the consent); the restart follows without asking. To go back: CLI update-rollback.
                string app = AppDir;
                Work("Updating Slotsloader Manager…", delegate { AppUpdater.Apply(app, staged, AppUpdater.PreviousDir(data), SafeHttp.AppVersion(), offer.Version, data); return app; }, delegate(string folder)
                {
                    SetToast(UpdateProducts.Manager, null, null);
                    if (NoRelaunch) { SetPageStatus(currentPage, "✓ Updated to " + offer.Version + "; restart to use it.", Palette.Green); return; }
                    try { Process.Start(new ProcessStartInfo(Path.Combine(folder, "Slotsloader Manager.exe")) { UseShellExecute = false, WorkingDirectory = folder }); Close(); }
                    catch (Exception ex) { Error(new IOException("Updated to " + offer.Version + " but couldn't restart: " + ex.Message + " Start Slotsloader Manager again.")); }
                });
            });
        }

        // ---- Settings → Slotsloader, upper section. 13 Nov 2026 (the user): the update settings have no tab of their own
        // any more; they stand on the Slotsloader tab above its options ("so the ... options have some breathing space
        // and don't immediately start on the tab"). One row: the two boxes and Check now; under it the one-line result,
        // the skipped releases and the note. `add` puts a control under the ones before it.
        private void AddUpdateSettings(Action<Control> add)
        {
            Label caption = Caption("UPDATES"); caption.Name = "settingsUpdatesCaption"; add(caption);
            settingsAutoUpdate = new CheckBox { Text = "Check automatically (daily)", Dock = DockStyle.Left, Width = 200, ForeColor = Palette.Text, Font = Palette.Small, Padding = new Padding(2, 0, 0, 0), TabIndex = 0, AccessibleName = "Check for updates automatically (daily)" };
            settingsPrereleases = new CheckBox { Text = "Include test builds", Dock = DockStyle.Left, Width = 200, ForeColor = Palette.Text, Font = Palette.Small, Padding = new Padding(2, 0, 0, 0), TabIndex = 1, AccessibleName = "Include test builds (pre-releases)" };
            settingsAutoUpdate.CheckedChanged += delegate { if (loadingUpdateFields) return; UpdateSettings s = UpdateSettings.Load(); s.AutoCheck = settingsAutoUpdate.Checked; s.Save(); };
            settingsPrereleases.CheckedChanged += delegate { if (loadingUpdateFields) return; UpdateSettings s = UpdateSettings.Load(); s.IncludePrereleases = settingsPrereleases.Checked; s.Save(); };
            settingsCheckUpdates = Button("Check now", false, 110, delegate { RunUpdateCheck(true); });
            settingsCheckUpdates.Height = 32; settingsCheckUpdates.Font = Palette.Small; settingsCheckUpdates.Margin = Padding.Empty; settingsCheckUpdates.AccessibleName = "Check for updates now";
            settingsCheckUpdates.Dock = DockStyle.Left; settingsCheckUpdates.TabIndex = 2;
            // Docked left, the control added last stands first.
            var row = new Panel { Height = 32, Name = "settingsUpdatesRow" };
            row.Controls.Add(settingsCheckUpdates); row.Controls.Add(settingsPrereleases); row.Controls.Add(settingsAutoUpdate); add(row);
            // Linux: Check now checks the loader only; the Linux app has its own check (native launcher), docked right.
            if (LinuxPlatform.IsLinux)
            {
                settingsCheckUpdates.Text = "Check loader";
                var linuxUpdate = Button("Check Linux app updates", false, 235, delegate
                {
                    if (busy) { SetPageStatus(currentPage, "Wait for the current task to finish.", Palette.Red); return; }
                    try { LinuxPlatform.RequestUpdate(); Close(); } catch (Exception error) { Error(error); }
                });
                linuxUpdate.Height = 32; linuxUpdate.Font = Palette.Small; linuxUpdate.Dock = DockStyle.Right; linuxUpdate.Margin = Padding.Empty; linuxUpdate.TabIndex = 3;
                linuxUpdate.Name = "linuxAppUpdate";
                linuxUpdate.AccessibleDescription = "Closes Manager, checks the Linux release and reopens Manager. Installs only with your OK.";
                row.Controls.Add(linuxUpdate);
            }
            Panel resultGap = Rhythm.Gap(Rhythm.AfterAction); resultGap.Visible = false; add(resultGap);
            settingsUpdateResult = new NoteLabel { Height = 0, ForeColor = Palette.Text, Font = Palette.Small, Name = "settingsUpdateResult" };
            settingsUpdateResult.TextChanged += delegate { resultGap.Visible = settingsUpdateResult.Text.Length > 0; };
            add(settingsUpdateResult);
            settingsUpdateSkipped = new NoteLabel { Height = 0, ForeColor = Palette.Muted, Font = Palette.Small, Name = "settingsUpdateSkipped" };
            add(settingsUpdateSkipped);
            // Linux: the loader check reads the approved list on this repository's main branch. The Linux app updates from its own releases, at launch (native launcher).
            IconHint(settingsAutoUpdate, LinuxPlatform.IsLinux ? "Asks GitHub at start and once a day, for Slotsloader and for this app. Nothing installs without your OK." : "Asks GitHub at start and once a day. Nothing installs without your OK.");   // 1.8: was a line under the result
        }
        // 1.0.19: the choice is saved at once and written to the game folder when nothing else is changing it (else at
        // the next refresh, as after a change made while SF6 runs).
        private void SaveLoaderFlags(LoaderMenu changed)
        {
            if (loadingUpdateFields) return;
            try
            {
                LoaderFlagChoices choices = LoaderFlags.Load(AppConfig.DataDir);
                for (int i = 0; i < settingsGameMenus.Length; i++)
                {
                    LoaderMenu menu = LoaderMenu.Shown[i];
                    // 13 Nov 2026: a switch never chosen here (the costume options) shows what the game folder holds. It
                    // becomes a choice only when its own box changes, not when another box is ticked.
                    if (menu.Unchosen != null && menu.Unchosen(choices) && menu != changed) continue;
                    menu.Set(choices, settingsGameMenus[i].Checked);
                }
                LoaderFlags.Save(AppConfig.DataDir, choices);
                // The added-parts list may read mods and copy files: made in the background, not on this thread.
                if (!busy && !GameReadOnly && !String.IsNullOrWhiteSpace(config.GameRoot) && Directory.Exists(config.GameRoot)) LoaderFlags.Sync(ReplaceEngine.ForConfig(config), true);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            LoadLoaderFlagFields();
        }
        // 13 Nov 2026: the outfit other players see. Saved as a change that waits (LoaderFlagChoices.OthersSeePending) and
        // written to the game folder at once when nothing else is changing it and SF6 is closed, else at the next refresh.
        private void SaveOthersSee(string value)
        {
            if (loadingUpdateFields) return;
            try
            {
                LoaderFlagChoices choices = LoaderFlags.Load(AppConfig.DataDir);
                choices.OthersSeePending = value;
                LoaderFlags.Save(AppConfig.DataDir, choices);
                if (!busy && !GameReadOnly && !String.IsNullOrWhiteSpace(config.GameRoot) && Directory.Exists(config.GameRoot)) LoaderFlags.Sync(ReplaceEngine.ForConfig(config), true);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            LoadLoaderFlagFields();
        }
        // 30 Dec 2026: how often each outfit comes up with Random. Kept at once, written to the game folder when the clicks have stopped.
        private System.Windows.Forms.Timer othersSeeChancesTimer;
        private void SaveOthersSeeChances()
        {
            if (loadingUpdateFields) return;
            try
            {
                LoaderFlagChoices choices = LoaderFlags.Load(AppConfig.DataDir);
                choices.OthersSeeChancesPending = settingsOthersSeeChances.Select(p => p.Count).ToArray();
                LoaderFlags.Save(AppConfig.DataDir, choices);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return; }
            if (othersSeeChancesTimer == null) { othersSeeChancesTimer = new System.Windows.Forms.Timer { Interval = 600 }; othersSeeChancesTimer.Tick += delegate { WriteOthersSeeChances(); }; Disposed += delegate { othersSeeChancesTimer.Dispose(); }; }
            othersSeeChancesTimer.Stop(); othersSeeChancesTimer.Start();
        }
        private void WriteOthersSeeChances()
        {
            othersSeeChancesTimer.Stop();
            try { if (!busy && !GameReadOnly && !String.IsNullOrWhiteSpace(config.GameRoot) && Directory.Exists(config.GameRoot)) LoaderFlags.Sync(ReplaceEngine.ForConfig(config), true); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
        }
        // The boxes are offered only when the installed loader reads them: a suite-line Slotsloader.
        // 3 Dec 2026 (smooth tab switches): read (the install record, about 60 ms) and fill in two steps; the Slotsloader
        // tab reads on a worker thread (LoadLoaderFlagFieldsSoon), the other callers and the checks at once.
        private void LoadLoaderFlagFields() { ++loaderFlagTurn; ApplyLoaderFlagFields(ReadLoaderFlagFields()); }
        private int loaderFlagTurn;
        private void LoadLoaderFlagFieldsSoon()
        {
            if (!BackgroundTabLoads) { LoadLoaderFlagFields(); return; }
            int turn = ++loaderFlagTurn;
            System.Threading.ThreadPool.QueueUserWorkItem(delegate
            {
                object[] read;
                try { read = ReadLoaderFlagFields(); }
                catch (Exception ex) { Program.Log(ex); return; }   // never out of the worker thread: the tab keeps what it showed
                try { BeginInvoke((MethodInvoker)delegate { if (turn == loaderFlagTurn && !IsDisposed && settingsLoaderPanel != null && settingsLoaderPanel.Visible) OneRepaint.Do(settingsLoaderPanel, delegate { ApplyLoaderFlagFields(read); }); }); }
                catch (InvalidOperationException) { }   // the window closed meanwhile
            });
        }
        // { choices, a loader that reads the menus is installed, what others see, Save space, the loader reads emptied textures,
        //   the loader knows Outfit 2 to 4 and Random, Random's chances }
        private object[] ReadLoaderFlagFields()
        {
            LoaderFlagChoices choices = LoaderFlags.Load(AppConfig.DataDir);
            bool loader = false; string seen = null;
            try
            {
                if (!String.IsNullOrWhiteSpace(config.GameRoot) && Directory.Exists(config.GameRoot))
                    loader = ReplaceEngine.ForConfig(config).LoadState().Mods.Any(LoaderFlags.IsSuiteLoader);
                // No loader that reads it: neither choice is marked (nothing is set anywhere).
                if (loader) seen = LoaderFlags.OthersSee(config.GameRoot, AppConfig.DataDir);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            bool? reads = null;   // 25 Dec 2026: the installed Slotsloader reads emptied textures (OutfitLinks.cs)
            try { if (!String.IsNullOrWhiteSpace(config.GameRoot) && Directory.Exists(config.GameRoot)) { reads = OutfitLinks.LoaderEmpties(config.GameRoot); if (reads == null && (loader || LoaderCostumePak.LoaderPresent(config.GameRoot) || InstalledLoaderNow().Version != null)) reads = false; } }   // one from before the DLL is an old one, not none
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            return new object[] { choices, loader, seen, OutfitLinks.On(), reads, loader && LoaderFlags.KnowsOutfits(config.GameRoot), LoaderFlags.OthersSeeChances(config.GameRoot, AppConfig.DataDir) };
        }
        private void ApplyLoaderFlagFields(object[] read)
        {
            var choices = (LoaderFlagChoices)read[0]; bool loader = (bool)read[1]; string seen = (string)read[2];
            loadingUpdateFields = true;
            for (int i = 0; i < settingsGameMenus.Length; i++) settingsGameMenus[i].Checked = LoaderFlags.IsOn(LoaderMenu.Shown[i], choices, config.GameRoot);
            foreach (RadioButton radio in settingsOthersSee) radio.Checked = radio.Text == Lang.T(seen);
            for (int i = 0; i < settingsOthersSeeChances.Length; i++) settingsOthersSeeChances[i].Count = ((int[])read[6])[i];
            settingsKeepOnce.Checked = (bool)read[3];
            loadingUpdateFields = false;
            bool? reads = (bool?)read[4];
            Offer(settingsKeepOnce, (bool)read[3] || reads == true);   // an older Slotsloader empties nothing; on stays switchable off
            // 26 Dec 2026: why it does nothing yet, ticked or not (a new Manager starts with it ticked)
            string why = reads == true ? null : reads == false ? "Save space needs a newer Slotsloader than yours." : "Save space needs Slotsloader, which isn't installed.";
            // Not offered = muted text and no response to a click. Never Enabled = false: Windows then draws the text in its
            // own dark grey, which cannot be read on this background (the user, 12 Nov 2026).
            for (int i = 0; i < settingsGameMenus.Length; i++)
            {
                Offer(settingsGameMenus[i], loader);
                // 3 Dec 2026: an always-on switch (the costume options) is ticked and does not respond to a click
                if (LoaderMenu.Shown[i].Always) { settingsGameMenus[i].AutoCheck = false; settingsGameMenus[i].Cursor = Cursors.Default; }
            }
            UpdateMoreMenus();
            bool outfits = (bool)read[5];   // an older Slotsloader takes Outfit 2, 3, 4 and Random as Outfit 1: not offered
            bool random = loader && outfits && seen == LoaderFlags.OthersSeeRandom;
            foreach (CountPill pill in settingsOthersSeeChances) pill.Visible = random;
            for (int i = 0; i < settingsOthersSee.Length; i++)
            {
                RadioButton radio = settingsOthersSee[i]; bool offered = loader && (outfits || !LoaderFlags.OthersSeeNew(LoaderFlags.OthersSeeChoices[i]));
                radio.AutoCheck = offered; radio.TabStop = offered && radio.Checked; radio.ForeColor = offered ? Palette.Text : Palette.Muted;
                radio.AccessibleDescription = offered || !loader ? LoaderMenu.OthersSeeAbout : "Needs a newer Slotsloader than yours.";
            }
            // Outfit 2, 3, 4 or Random saved and an older Slotsloader now: none of the offered ones is marked, and Tab must still reach them
            if (loader && !settingsOthersSee.Any(r => r.TabStop)) settingsOthersSee[0].TabStop = true;
            settingsOthersSeeNote.Text = loader && !outfits ? "Only outfits you own. Outfit 2, 3, 4 and Random need a newer Slotsloader." : random ? "A random outfit you own. 0× = never." : "Only outfits you own. Otherwise they see Outfit 1.";
            settingsGameNote.Text = why ?? (loader ? "A change applies the next time SF6 starts." : "The installed Slotsloader adds no menus.");
            settingsGameNote.ForeColor = why != null && (bool)read[3] ? Palette.Accent : Palette.Muted;   // ticked, and it does nothing yet
        }
        private static void Offer(CheckBox box, bool offered) { box.AutoCheck = offered; box.TabStop = offered; box.ForeColor = offered ? Palette.Text : Palette.Muted; }
        private bool loadingUpdateFields;
        // The update boxes as saved, and the last check's result when none is shown yet (ShowLoaderTab).
        private void LoadUpdateFields()
        {
            UpdateSettings s = UpdateSettings.Load();
            loadingUpdateFields = true; settingsAutoUpdate.Checked = s.AutoCheck; settingsPrereleases.Checked = s.IncludePrereleases; loadingUpdateFields = false;
            if (settingsUpdateResult.Text.Length > 0) return;
            if (s.Last == null) ShowUpdateResult(s.LastCheckUtc.Length == 0 ? "" : "The last check didn't reach GitHub.", "", true);
            else ShowUpdateResult(UpdateSummary(s.Last), SkippedSummary(s.Last), true);
        }
    }
}
