using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // An Installed-page row that is not an extra outfit: a replacement/tool mod
    // installed by this app, or a mod Fluffy Mod Manager installed (2.2.0: uninstallable here, never written by this app).
    internal sealed class GameModRow
    {
        internal string Kind = "";          // Replacement, Tool, Mixed, Fluffy, Leftover, LeftoverFiles
        internal ReplaceMod Mod;
        internal FluffyMod Fluffy;
        internal PatchPak Leftover;         // 1.0.11: a patch PAK no mod manager lists (MainFormLeftoverPaks.cs)
        internal bool LeftoverBelowAnother; // a higher patch PAK exists: removing it leaves the empty placeholder
        internal StageInstall Stage;        // 25 Nov 2026: an extra stage the Manager put in stage_mods (MainFormStages.cs)
        internal LeftoverFileSet Files;     // 19 Dec 2026: loose natives files no mod manager lists, one row (MainFormLeftoverFiles.cs)
        internal bool IsLeftover { get { return Leftover != null || Files != null; } }   // pinned at the top (MainFormInstalledSort.cs)
        internal int Priority, Conflicts, Owned;
        internal List<RowShare> Shares = new List<RowShare>();      // other mods with the same files
        internal List<string> Stacks = new List<string>();          // "Cammy Outfit 2 · 2 mods · 'A' wins"
        internal bool HasConflicts { get { return Shares.Count > 0 || Stacks.Count > 0; } }
        internal string Name { get { return Mod != null ? Mod.Name : Fluffy != null ? Fluffy.Name : Leftover != null ? ReplaceEngine.LeftoverTitle : Files != null ? ReplaceEngine.LeftoverFilesTitle : Stage != null ? Stage.Name : ""; } }
        internal string Key { get { return Mod != null ? Mod.Id : Fluffy != null ? Fluffy.Section : Leftover != null ? "leftover:" + Leftover.Name : Files != null ? "leftover-files" : Stage != null ? "stage:" + Stage.Folder : ""; } }
        internal string KindLabel { get { return Kind == "Fluffy" ? "External mod manager" : Kind == "Leftover" ? ReplaceEngine.LeftoverTitle : Kind == "LeftoverFiles" ? ReplaceEngine.LeftoverFilesTitle : Kind == "Stage" ? "Extra stage" : Kind == "Pak" ? "PAK mod" : Kind == "Tool" ? "Tool mod" : Kind == "Mixed" ? "Tool mod + replacement" : "Replacement"; } }
    }

    internal sealed class RowShare
    {
        internal string Other = "", OtherId = "";   // 1.0.18 OtherId: Move up/down updates who wins at once
        internal int OtherPriority, Count;
        internal bool OtherEnabled, ThisWins;
        internal List<string> Paths = new List<string>();
    }

    internal sealed partial class MainForm
    {
        // The order of replacements and tool mods, said in full (the user: the numbering and which mod loads
        // first/last was unclear). "#2 of 7" on rows and chips; the details add what the number means.
        private string OrderPlace(GameModRow row) { return "#" + row.Priority + " of " + gameRows.Count(r => r.Mod != null); }
        internal string OrderNote(GameModRow row)
        {
            ModFile pak = row.Mod.Files.FirstOrDefault(f => ReplaceEngine.PatchNumber(f.Path) > 0);
            if (pak != null) return "PAK mod: added to the game as " + ReplaceEngine.PatchPakName(ReplaceEngine.PatchNumber(pak.Path)) + ". Between PAK mods the game uses the one with the higher patch number, so the one installed last wins. The arrows by its place do not change that.";
            string place = "Order: " + OrderPlace(row) + ". #1 is the top of the list and wins every file it shares with another mod, like the mod loaded last in other mod managers. A new install goes to #1; the arrows by its place in the details move it.";
            return place + (row.Shares.Count == 0 ? " This mod shares no files with another mod now, so its place changes nothing." : "");
        }
        private string installMode = InstallModes.Slot;
        private ReplaceSettings replaceSettings = ReplaceSettings.Load();
        private ReplacePlan replacePlan;
        private ReplaceMod editingReplacement;
        private FlatButton launchButton;
        // 2.3.0: INSTALL AS is one joined toggle; a tool package or an edited replacement forces Replace without
        // changing the remembered choice (forcedReplaceReason says why).
        private SegmentedToggle modeToggle;
        private Label modeLockHint;   // "· locked for this mod" while a mod forces Replace (2.3.1: no "· remembered")
        private string forcedReplaceReason;
        private bool noOutfitOpened;   // 19 Dec 2026: the open mod has no outfit, so it opened in Replace original (Composer.NoOutfit)
        private Label gameStateLabel, replacesLabel, replacesDetail, modeNotice;
        private Panel modePanel, replacesPanel, targetPanel;
        private System.Windows.Forms.Timer gameTimer;
        private bool gameRunning, fluffyRunning;
        private bool leftoverTestPending;
        private ToolStatus toolStatus = new ToolStatus();
        private SegmentedChoice installedKind;   // 1.0.1: All · Extra · Installed (extra outfits / everything in the game folder)
        internal static readonly string[] InstalledKinds = { "All", "Extra", "Installed" };
        private string InstalledKindFilter { get { return installedKind == null ? "All" : InstalledKinds[installedKind.SelectedIndex]; } }
        private Panel gameBanner;
        private FlatButton bannerRemovePak;   // 2.4.0
        private FlatButton bannerShowMod;     // 1.0.18: selects the mod a missing-copy notice names
        private Label gameBannerText;
        private FlatButton bannerKeep;   // 1.0.22: Keep changes (ReplaceEngine.KeepsChanges)
        private FlatButton bannerReapply, bannerRestore, bannerLoader, bannerPak, moveUpButton, moveDownButton;
        private List<GameModRow> gameRows = new List<GameModRow>();
        private GameFilesStatus gameStatus = new GameFilesStatus();
        private readonly HashSet<string> replacedSources = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        private FlatButton settingsGeneralTab, settingsReplaceTab;
        private Panel settingsReplacePanel;
        private Control[] settingsGeneralParts = new Control[0];
        private Label settingsSubtitle;   // 2.4.0: shown on the General tab only
        private ComboBox settingsMethod;
        private FlatButton migrateModsButton;
        internal static bool MigrationOffered { get { return !LinuxPlatform.IsLinux; } }
        private Label settingsMethodStatus, settingsToolStatus, settingsGameFiles, settingsStoreStatus, settingsFluffyStatus;
        private PaddedTextField settingsStore;
        private FlatButton reclaimSpaceButton;
        private Control reclaimSpaceRow;
        private bool reclaimShown;   // the row's requested state (Visible reads false while Settings is hidden)
        private FlatButton loaderOnButton, loaderOffButton, installSlotsLoaderButton, installReFrameworkButton, installAllToolsButton, uninstallToolsButton;
        private bool loadingReplaceSettings;
        private string gameMethod = "";
        // Loose-method replacements of natives files may change while SF6 runs (the engine re-checks).
        private bool RowChangesAllowed { get { return !busy && !FluffyBlocksPak && (!gameRunning || gameMethod == ReplaceMethods.Loose); } }
        // 2.1.0: an open Fluffy Mod Manager only blocks PAK edits (it edits the same PAK). Loose-method and
        // tool-mod changes and REFramework config edits go ahead; Fluffy's installed.ini is read again at each change.
        internal const string FluffyPakReason = "Close the external mod manager first: with the PAK method, both apps edit the same PAK.";
        private bool FluffyBlocksPak { get { return fluffyRunning && gameMethod == ReplaceMethods.Pak; } }
        private bool FluffyBlocks(IEnumerable<ReplaceMod> mods) { return FluffyBlocksPak && mods.Any(m => m != null && m.Files.Any(f => f.Path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase))); }
        private bool FluffyBlocksPlan { get { return fluffyRunning && replacePlan != null && replacePlan.Method == ReplaceMethods.Pak && replacePlan.Files.Any(f => f.Native); } }

        internal bool IsReplaceMode { get { return installMode == InstallModes.Replace; } }
        private ReplaceEngine Engine() { replaceSettings = ReplaceSettings.Load(); var engine = new ReplaceEngine(config.GameRoot, AppConfig.DataDir, replaceSettings) { SourceConfig = config }; AppConfig cfg = config; ReplaceSettings rs = replaceSettings; engine.FluffyProvider = delegate { return FluffyInstalls.Load(FluffyInstalls.DetectRoots(cfg.Libraries, rs.FluffyRoots)); }; return engine; }

        // ---- Header: Launch SF6 with a running indicator
        private Control BuildGameTools()
        {
            var tools = new FlowLayoutPanel { Dock = DockStyle.Right, Width = 270, FlowDirection = FlowDirection.RightToLeft, WrapContents = false, Padding = new Padding(0, 2, 0, 0), Margin = Padding.Empty };
            launchButton = Button("Launch SF6", false, 118, delegate { LaunchGame(); });
            launchButton.Height = 32; launchButton.Font = Palette.Small; launchButton.Margin = new Padding(8, 0, 0, 0);
            gameStateLabel = new Label { UseMnemonic = false, Width = 140, Height = 32, TextAlign = ContentAlignment.MiddleRight, Font = Palette.Small, ForeColor = Palette.Muted, Text = "Game closed", Margin = Padding.Empty };
            tools.Controls.Add(launchButton); tools.Controls.Add(gameStateLabel);
            gameTimer = new System.Windows.Forms.Timer { Interval = 1500 };
            gameTimer.Tick += delegate { PollGame(); };
            Shown += delegate { if (!Program.Headless) { PollGame(); gameTimer.Start(); FinishLeftoverTest(); if (screenshotFile == null) StartUpdates(); } string shot = (screenshotPage ?? "").Replace("min-", ""); SetInstallMode(shot == "replace" || shot == "health" || shot == "checking" ? InstallModes.Replace : replaceSettings.StartMode(), false); };
            FormClosing += delegate { gameTimer.Stop(); };
            Disposed += delegate { gameTimer.Dispose(); if (fluffyWatcher != null) fluffyWatcher.Dispose(); };
            Activated += delegate { CheckFluffyStamp(); CheckOpenPackageOnActivate(); CheckToolStamp(); };
            return tools;
        }

        private void PollGame()
        {
            if (IsDisposed) return;
            bool game = false, fluffy = false; string probeError = null;
            try
            {
                if (LinuxPlatform.IsLinux && GameProcesses.Probe is SystemProcessProbe)
                { LinuxPlatform.ProcessStatus status = LinuxPlatform.Status(); game = status.GameRunning; fluffy = status.FluffyRunning; }
                else GameProcesses.Poll(out game, out fluffy);   // one process snapshot per poll
            }
            catch (Exception ex) { if (LinuxPlatform.IsLinux) { probeError = ex.Message; game = fluffy = true; } else Program.Log(ex); }
            bool changed = game != gameRunning || fluffy != fluffyRunning;
            gameRunning = game; fluffyRunning = fluffy;
            if (probeError == null) HistoryPoll(game);   // unknown process state is not a game session
            gameStateLabel.Text = probeError != null ? "Linux link unavailable" : game ? "● Game running" : fluffy ? "● Mod manager running" : "Game closed";
            gameStateLabel.AccessibleDescription = probeError ?? gameStateLabel.Text;
            gameStateLabel.ForeColor = probeError != null ? Palette.Red : game ? Palette.Green : fluffy ? Palette.Accent : Palette.Muted;
            launchButton.Enabled = !game && !busy;
            if (changed) { UpdateFooter(); ShowInstalledSelection(); UpdateBanner(); UpdateLibraryUninstall(); UpdateManagerBanners(); }
            if (leftoverTestPending && !gameRunning && !busy) FinishLeftoverTest();
            // Minimized: nothing to repaint, so the game and mod manager drives are left alone (about ten file
            // stats per poll). Restoring the window runs both checks at once (Activated) and on the next poll.
            if (WindowState == FormWindowState.Minimized) return;
            CheckFluffyStamp();
            CheckToolStamp();
        }

        // 1.0.10 (tester report): the REFramework/Slotsloader notice was read only on a mode change, an opened mod or a full
        // refresh, so a dinput8.dll replaced outside the Manager kept "out of date" until something else refreshed (closing
        // the external mod manager rewrites installed.ini, which did). Checked on every poll and on activation. The external
        // manager's installed.ini is part of the stamp: it decides who updates REFramework, and it can start or stop listing
        // dinput8.dll without the file changing (PR #9 review).
        // 1.0.16 (user report): Settings ? Game files kept "REFramework out of date" and "Slotsloader not installed" after
        // both were installed. Its own stamp (settingsToolStamp, set when the tab is read): UpdateModeUi takes toolStamp in
        // Extra outfit mode, so a change seen there first, or while Settings was hidden, never reached the tab. ShowPage
        // also reads the tab again when Settings opens on it.
        private string toolStamp, settingsToolStamp;
        private string ToolStampNow()
        {
            string fluffy = "";
            try { fluffy = FluffyInstalls.StampOf(fluffyRoots); } catch (Exception ex) { Program.Log(ex); }
            return ToolStatus.Stamp(config.GameRoot) + "#" + fluffy;
        }
        private bool SettingsReplaceShown { get { return currentPage == settingsPage && settingsReplacePanel != null && settingsReplacePanel.Visible; } }
        internal void CheckToolStamp()
        {
            if (IsDisposed || busy) return;
            string now = ToolStampNow();
            if (now != toolStamp) { toolStamp = now; UpdateModeUi(); }
            CheckSevenZip();   // 7-Zip installed by its own installer meanwhile (MainFormSevenZip.cs)
            if (SettingsReplaceShown && now != settingsToolStamp) LoadReplaceSettingsFieldsSoon();
        }

        private void LaunchGame()
        {
            if (!LaunchConfirmed()) return;   // 1.0.10: a pending Reapply is said first (MainFormGameNotice.cs)
            try { GameProcesses.Launcher.Launch(config.GameRoot); SetPageStatus(currentPage, "Starting SF6 through Steam…"); }
            catch (Exception ex) { Error(ex); }
        }

        // ---- Library: install mode toggle and the replacement target
        private Panel BuildModePanel()
        {
            modePanel = new Panel { Dock = DockStyle.Bottom, Height = 96, Padding = new Padding(0, 6, 0, 0) };
            Panel captionRow = new Panel { Dock = DockStyle.Top, Height = 22 };
            Label caption = Caption("INSTALL AS"); caption.Dock = DockStyle.Left; caption.Width = 78; caption.Height = 22;
            modeLockHint = new Label { UseMnemonic = false, Text = "", Dock = DockStyle.Fill, Font = Palette.Tiny, ForeColor = Palette.Muted, TextAlign = ContentAlignment.MiddleLeft, AutoEllipsis = true };
            captionRow.Controls.Add(modeLockHint); captionRow.Controls.Add(caption);
            var toggle = new Panel { Dock = DockStyle.Top, Height = 34, Padding = new Padding(0, 0, 0, 2) };
            modeToggle = new SegmentedToggle("Extra outfit", "Replace original") { Dock = DockStyle.Fill, AccessibleName = "Install as" };
            modeToggle.Descriptions[0] = "Extra outfit (Slotsloader): adds the outfit as a new slot; the original stays.";
            modeToggle.Descriptions[1] = "Replace original: overwrites the game's files. Also installs tool mods (REFramework scripts, plugins, Slotsloader).";
            modeToggle.SelectionChanged += delegate { SetInstallMode(modeToggle.SelectedIndex == 1 ? InstallModes.Replace : InstallModes.Slot, true); };
            toggle.Controls.Add(modeToggle);
            modeNotice = new Label { UseMnemonic = false, Dock = DockStyle.Fill, Font = Palette.Tiny, ForeColor = Palette.Muted, AutoEllipsis = true, Padding = new Padding(0, 4, 0, 0) };
            // 1.0.8: REFramework first; 1.0.10: a REFramework notice without an offer (the external manager's) does nothing.
            // 26 Nov 2026 (the user: "install in one click for newer people"): a clickable notice (hand cursor, set in
            // UpdateModeUi: REFramework missing or old, Slotsloader missing, Native Core missing for Extra stage) installs
            // everything that is missing in one go (MainFormSetup.cs), not one tool at a time.
            modeNotice.Click += delegate { if (IsReplaceMode || toolStatus == null || modeNotice.Cursor != Cursors.Hand) return; RunGameSetup(); };
            modePanel.Controls.Add(modeNotice); modePanel.Controls.Add(toggle); modePanel.Controls.Add(captionRow);
            return modePanel;
        }

        private Panel BuildReplacesPanel()
        {
            replacesPanel = new Panel { Dock = DockStyle.Bottom, Height = 70, Padding = new Padding(0, 6, 0, 0), Visible = false };
            Label caption = Caption("REPLACES"); caption.Dock = DockStyle.Fill;
            // 1.0.8 (the user): "Scroll to expand" at the right of the heading while notes are cut short; a click expands too.
            expandHint = new Label { UseMnemonic = false, Text = "Scroll to expand", Dock = DockStyle.Right, AutoSize = false, Font = Palette.Tiny, ForeColor = Palette.Muted, TextAlign = ContentAlignment.MiddleRight, Cursor = Cursors.Hand, Visible = false, AccessibleName = "Show all details", AccessibleRole = AccessibleRole.PushButton };
            expandHint.Click += delegate { ExpandInspectorDetails(); };
            expandHint.MouseEnter += delegate { expandHint.ForeColor = Palette.Text; }; expandHint.MouseLeave += delegate { expandHint.ForeColor = Palette.Muted; };
            var captionRow = new Panel { Dock = DockStyle.Top, Height = 20 };
            captionRow.Controls.Add(caption); captionRow.Controls.Add(expandHint);
            replacesLabel = new Label { UseMnemonic = false, Dock = DockStyle.Top, Height = 24, Font = Palette.Strong, ForeColor = Palette.Text, AutoEllipsis = true, Text = "" };
            replacesDetail = new Label { UseMnemonic = false, Dock = DockStyle.Top, Height = 20, Font = Palette.Tiny, ForeColor = Palette.Muted, AutoEllipsis = true };
            conflictView = new ConflictView { Dock = DockStyle.Fill }; conflictView.ShowReason = delegate(string why) { SetPageStatus(libraryPage, why, Palette.Accent); };
            replacesPanel.Controls.Add(conflictView); replacesPanel.Controls.Add(replacesDetail); replacesPanel.Controls.Add(replacesLabel); replacesPanel.Controls.Add(captionRow);
            replacesPanel.Resize += delegate { if (conflictView.Entries.Count > 0) conflictView.Invalidate(); };
            return replacesPanel;
        }

        internal void SetInstallMode(string mode, bool remember)
        {
            string next = mode == InstallModes.Replace ? InstallModes.Replace : InstallModes.Slot;
            bool changed = next != installMode;
            installMode = next;
            if (remember)
            {
                try { replaceSettings = ReplaceSettings.Load(); replaceSettings.LastMode = next; replaceSettings.Save(); } catch (Exception ex) { Program.Log(ex); }
            }
            if (changed && package != null)
            {
                var keep = selectedOrder.Where(id => { var c = package.Find(id); return c != null && c.HasFiles(WithRootFiles); }).ToList();
                FillComponents(keep.Count > 0 ? keep : StageMode ? StageDefaults(package) : Composer.DefaultSelection(package, IsReplaceMode));
                if (!IsReplaceMode) editingReplacement = null;
            }
            ResetPlan();
            UpdateModeUi();
        }

        internal void UpdateModeUi()
        {
            if (modePanel == null) return;
            modeToggle.SelectedIndex = IsReplaceMode ? 1 : 0;
            // 25 Nov 2026: a stage mod's first side is Extra stage (MainFormStages.cs).
            if (stageInfo != null && package != null) modeToggle.SetOption(0, StageModeLabel, StageModeDescription);
            else modeToggle.SetOption(0, "Extra outfit", "Extra outfit (Slotsloader): adds the outfit as a new slot; the original stays.");
            bool forced = IsReplaceMode && forcedReplaceReason != null;
            modeToggle.Locked = forced;
            // 1.0.1: the external-manager lockout (ReplaceEngine.ExternalLockReason); the health check gives the full reason.
            // 1.0.10: Slotsloader and plain REFramework install past it (ReplaceEngine.ExternalLockReason(fluffy, files)).
            FluffyInstalls external = null; string locked = null;
            // No game folder: nothing to lock and no engine (it threw and logged on every refresh; PR #12 review).
            if (Directory.Exists(config.GameRoot))
                try { external = Engine().Fluffy(); locked = ReplaceEngine.ExternalLockReason(external, PackagePaths(package)); } catch (Exception ex) { Program.Log(ex); }
            // 1.0.11 (the user): Extra outfit mode says up front that Replace original is off and why, so it isn't a surprise after switching.
            bool replaceOff = ReplaceEngine.IsExternalLock(locked);
            modeExternalLock = locked; modeMethodNow = ""; modeExternalMods = external == null ? 0 : external.Mods.Count;   // 26 Nov 2026: the banner (MainFormManagerNotice.cs)
            modeLockHint.Text = forced ? "· locked for this mod" : IsReplaceMode && noOutfitOpened && package != null ? (Composer.EffectsOnly(package) ? "· VFX only: Extra outfit has Add to outfit" : "· no outfit in this mod") : !IsReplaceMode && replaceOff ? "· Replace off: the external mod manager has " + ReplacePlanner.N(external.Mods.Count, "mod") : "";
            modeLockHint.ForeColor = forced || (IsReplaceMode && noOutfitOpened) ? Palette.Muted : Palette.Accent;
            if (targetPanel != null) targetPanel.Visible = !IsReplaceMode && !StageMode;
            replacesPanel.Visible = IsReplaceMode;
            if (IsReplaceMode)
            {
                string method = ReplaceMethods.Pak, detail = "";
                LooseLoaderState loader = LooseLoader.State(config.GameRoot, out detail);
                try { method = ModeMethod(Engine(), loader); } catch (Exception ex) { detail = ex.Message; }
                modeMethodNow = method;
                // The health check and the banner say how to turn it on; the strip only gives the state.
                modeNotice.Text = (forced ? forcedReplaceReason + " · " : "Overwrites game files · ") + ReplaceMethods.Label(method) + (method == ReplaceMethods.Loose ? (loader == LooseLoaderState.Enabled ? " (on)" : " (off)") : "");
                if (forcedReplaceReason == PakModReason) modeNotice.Text = PakModReason;   // 2.5.6: the replace method plays no part
                modeNotice.ForeColor = Palette.Muted; modeNotice.Cursor = Cursors.Default;
                // A mod that only installs as a replacement (tool mod, edit of an installed one) can't use Extra outfit instead.
                if (locked != null) { modeNotice.Text = locked == ReplaceEngine.ReFrameworkFluffyReason ? "REFramework came from the external mod manager · update it there" : locked == ReplaceEngine.NativeCoreFluffyReason ? "Native Core came from the external mod manager · update it there" : "Off while the external mod manager has mods installed · " + (forced ? "uninstall them there first" : "use Extra outfit"); modeNotice.ForeColor = Palette.Accent; }
                // 2.4.1: INSTALL AS already names the mode; "Report" ("Health" until 4 Dec 2026) opens the health-check report.
                installButton.Text = editingReplacement != null ? "Update" : "Install";
                previewButton.Text = "Report"; previewButton.AccessibleName = "Report";
                // The footer Uninstall shows when this source is installed as a replacement/tool mod (UpdateLibraryUninstall).
            }
            else
            {
                toolStamp = ToolStampNow();   // 1.0.10 (CheckToolStamp)
                toolStatus = ToolStatus.Detect(config.GameRoot, external);
                // 1.0.8 (the user): REFramework comes first; Slotsloader is its plugin.
                string notice = ReFrameworkNotice(toolStatus); bool clickable = toolStatus.ReFrameworkOffer;
                if (notice == null) { notice = toolStatus.SlotsLoader ? "Adds the outfit as a new slot · Slotsloader is installed" : "Slotsloader isn't installed, so extra outfits won't load · click to install it"; clickable = !toolStatus.SlotsLoader; }
                // 1.0.18: outfit mods are off and Slotsloader with them: say that, not "isn't installed · click to install it".
                if (ModsAreOff && gameStatus.ModsOff.LoaderId.Length > 0 && !toolStatus.SlotsLoader && !toolStatus.ReFrameworkOffer) { notice = "Outfit mods are off, so extra outfits won't load · turn them back on in Settings"; clickable = false; }
                bool fine = notice.StartsWith("Adds the outfit", StringComparison.Ordinal);
                if (StageMode) { notice = StageNotice(toolStatus, out clickable); fine = StageLoaderReady && toolStatus.NativeCore; }   // 25 Nov 2026 (MainFormStages.cs)
                modeNotice.Text = notice;
                modeNotice.ForeColor = fine ? Palette.Muted : Palette.Accent;
                modeNotice.Cursor = clickable ? Cursors.Hand : Cursors.Default;
                installButton.Text = "Install"; previewButton.Text = "Report"; previewButton.AccessibleName = "Report";
                // Extra outfit mode always shows Uninstall outfit (UpdateLibraryUninstall).
            }
            if (package != null) previewButton.Enabled = !busy && !StageMode;   // 25 Nov 2026: Extra stage has nothing to check
            UpdateLibraryUninstall();
            UpdateFooter();
            UpdateDestination();
            UpdateManagerBanners();
        }

        // 1.0.12: the method the mode notice names, read again only when the state file, the method setting, the game
        // folder, its tool files or the loose file loader changed. Reading replace-state.json (or detecting the tools) for
        // every opened mod took about 50 ms of each open.
        private string modeMethodKey, modeMethod;
        private string ModeMethod(ReplaceEngine engine, LooseLoaderState loader)
        {
            var state = new FileInfo(engine.StatePath);
            string key = config.GameRoot + "|" + (state.Exists ? state.Length + "@" + state.LastWriteTimeUtc.Ticks : "-") + "|" + engine.Settings.Method + "|" + ToolStatus.Stamp(config.GameRoot) + "|" + loader;
            if (key != modeMethodKey) { modeMethodKey = null; modeMethod = engine.CurrentMethod(engine.LoadState()); modeMethodKey = key; }
            return modeMethod;
        }

        // 1.0.8: the Extra outfit notice for REFramework, or null when it is fine (then Slotsloader's notice shows).
        internal static string ReFrameworkNotice(ToolStatus tools)
        {
            if (!tools.GameFound) return null;
            // 1.0.10: REFramework the external mod manager installed is updated there, so no click.
            if (!tools.ReFrameworkFile) return "REFramework isn't installed, so extra outfits won't load" + (tools.ReFrameworkFluffy ? " · install it in the external mod manager" : " · click to install it");
            if (!tools.ReFramework) return "Start SF6 once so REFramework can finish setting up; extra outfits load after that";
            if (tools.ReFrameworkOutdated) return "REFramework from " + tools.ReFrameworkBuild.DateText + " is out of date · " + (tools.ReFrameworkFluffy ? "update it in the external mod manager" : "click to update it");
            return null;
        }

        private static IEnumerable<string> PackagePaths(ModPackage p) { return p == null ? new string[0] : p.Components.SelectMany(c => c.Assets.Concat(c.RootAssets)).Select(a => a.DestinationPath); }
        private static bool IsToolPackage(ModPackage p) { return p != null && p.Components.All(c => c.Assets.Count == 0) && p.Components.Any(c => c.RootAssets.Count > 0) && !IsPakPackage(p); }
        // 2.5.6: only .pak files outside natives (a stage, UI or other PAK mod): added as the next patch PAK (ReplacePakMods.cs).
        // Extra outfit mode copies natives files only, so it can't install one; the notice says what Replace does, nothing more.
        internal const string PakModReason = "Adds the mod's .pak as the next patch PAK";
        private static bool IsPakPackage(ModPackage p) { return p != null && p.Components.All(c => c.Assets.Count == 0) && p.Components.Any(c => c.RootAssets.Count > 0) && p.Components.SelectMany(c => c.RootAssets).All(a => ReplaceEngine.IsModPak(a.DestinationPath)); }

        private void UpdateReplaceFooter()
        {
            string tip = ""; Color detailColor = Palette.Muted;
            if (missingRestoredOptions.Count > 0 && replacePlan == null && (plan == null || plan.Errors.Count == 0))
            {
                planSummary.Text = "Saved options are missing"; planSummary.ForeColor = Palette.Red;
                planDetails.Text = "Click Report to review the changed selection.";
            }
            else if (choicesBlock)   // 1.0.19: only while nothing is ticked (MainFormNeeds.cs)
            {
                planSummary.Text = RequiredChoiceSummary(); planSummary.ForeColor = Palette.Accent;
                planDetails.Text = unresolvedChoices.All(g => g.InferredChoice) ? "Select an option to install · click to choose" : "Required before Install · click to jump to the first choice";
            }
            else if (ReviewPending)
            {
                // 1.0.12 (the user): only the result is shown; a check still running after ReviewSlowHint says "Checking…".
                planSummary.Text = reviewSlow ? "Checking…" : ""; planSummary.ForeColor = Palette.Muted;
                planDetails.Text = "";
            }
            else if (plan != null && plan.Errors.Count > 0)
            {
                planSummary.Text = plan.Errors.Count == 1 ? "1 required change" : plan.Errors.Count + " required changes"; planSummary.ForeColor = Palette.Red;
                planDetails.Text = plan.Errors[0] + " · View details"; tip = String.Join(Environment.NewLine, plan.Errors);
            }
            else if (replacePlan == null)
            {
                planSummary.Text = "Nothing to install yet"; planSummary.ForeColor = Palette.Text;
                planDetails.Text = "Select the main files and any options.";
            }
            else if (!replacePlan.CanInstall)
            {
                // 1.0.11 (the user): the external-manager lockout gets its own heading and a line short enough to read whole.
                string external = replacePlan.Errors.FirstOrDefault(ReplaceEngine.IsExternalLock);
                planSummary.Text = external != null ? "Replace original is off" : "Cannot install"; planSummary.ForeColor = Palette.Red;
                planDetails.Text = (external != null ? ReplaceEngine.ExternalLockLine(external, forcedReplaceReason != null) : replacePlan.Errors.First()) + " · View report";
                tip = String.Join(Environment.NewLine, replacePlan.Errors);
            }
            else
            {
                int warnings = replacePlan.Items.Count(i => i.Level == "warn");
                planSummary.Text = "Ready to install · " + ReplacePlanner.N(replacePlan.Files.Count, "file"); planSummary.ForeColor = Palette.Green;
                string blocked = gameRunning && !(replacePlan.Method == ReplaceMethods.Loose && replacePlan.RootFiles == 0) ? "Close SF6 to install · " : FluffyBlocksPlan ? "Close the external mod manager to install (it edits the same PAK) · " : "";
                string conflict = FooterConflictText(replacePlan);
                ReplaceMod same = SameInstalledReplacement();
                if (conflict != null) { planDetails.Text = blocked + conflict + " · View report"; detailColor = Palette.Accent; }
                else if (replacePlan.Items.Any(i => TextureLinks.IsNote(i.Text))) { planDetails.Text = blocked + "Another mod replaced textures it uses · View report"; detailColor = Palette.Accent; }   // 28 Dec 2026
                else if (same != null) { planDetails.Text = blocked + "Already installed as '" + same.Name + "' · Install updates it · View report"; detailColor = Palette.Accent; }
                else planDetails.Text = blocked + String.Join(" · ", new[] { replacePlan.VanillaReplaced == 1 ? "1 replaces a game file" : String.Format("{0} replace game files", replacePlan.VanillaReplaced), String.Format("{0} auto-fixed", replacePlan.Fixed), warnings > 0 ? ReplacePlanner.N(warnings, "warning") : null, "View report" }.Where(x => x != null));   // each part an entry of its own: joined with +, French kept two in English
                tip = ReplacePlanner.Report(replacePlan);
            }
            planDetails.ForeColor = detailColor;
            if (replacePlan != null && !ReviewPending)
            {
                replacesLabel.Text = replacePlan.AffectsText;
                replacesDetail.Text = replacePlan.Kind == "Pak" ? String.Join(", ", replacePlan.Files.Select(x => x.Path)) + " (after the patch PAKs already there)" : replacePlan.Kind == "Tool" ? (replacePlan.RootFiles == 1 ? "1 file goes" : replacePlan.RootFiles + " files go") + " to the game folder" : (replacePlan.Method == ReplaceMethods.Pak ? (replacePlan.RowsToInvalidate == 1 ? "1 PAK entry" : replacePlan.RowsToInvalidate + " PAK entries") + " invalidated" : "No PAK change (loose file loader)") + (replacePlan.Conflicts > 0 ? " · " + replacePlan.Conflicts + " shared with other replacements" : "");
            }
            else { replacesLabel.Text = ReviewPending ? "" : "—"; replacesDetail.Text = editingReplacement != null ? "Updating '" + editingReplacement.Name + "' in place" : ""; }
            
            UpdateConflictView();
            UpdateReplaceButtons();
        }

        // An installed replacement from the same source with the same options (Install offers to update it).
        private ReplaceMod SameInstalledReplacement()
        {
            if (package == null || editingReplacement != null) return null;
            // 1.0.16: the main mod's own ids; PR #22 review (F3): and the addons' records (Install changes or removes one)
            AddonSplit split = CurrentSplit(); var selection = new HashSet<string>(split.MainIds, StringComparer.OrdinalIgnoreCase);
            ModPackage own = SourcePackage;
            if (!AddonRecordsMatch(split)) return null;
            return gameRows.Where(r => r.Mod != null).Select(r => r.Mod).FirstOrDefault(m =>
            {
                if (!String.Equals(m.SourcePath, package.SourcePath, StringComparison.OrdinalIgnoreCase)) return false;
                return Composer.MatchesSavedSelection(own, selection, m.SelectedIds);
            });
        }

        private void UpdateReplaceButtons()
        {
            if (openRecipe != null && package == null) { UpdateRecipeButtons(); return; }   // 1.0.18: a recipe is open (RecipesForm.cs)
            bool ready = !busy && !ReviewPending && replacePlan != null && replacePlan.CanInstall && missingRestoredOptions.Count == 0 && !choicesBlock;
            bool whileRunning = replacePlan != null && replacePlan.Method == ReplaceMethods.Loose && replacePlan.RootFiles == 0;
            installButton.Enabled = ready && (!gameRunning || whileRunning) && !FluffyBlocksPlan;
            previewButton.Emphasis = false;
        }
#if CHECKS   // screenshot mode only (MainForm.ConfigureScreenshot)
        private void CaptureHealthReport()
        {
            if (replacePlan == null) { Close(); return; }
            using (Form report = CreateHealthReport(replacePlan))
            {
                // PrintWindow keeps the dark DWM title bar in the capture (DrawToBitmap paints a light classic frame).
                report.Opacity = 0; report.StartPosition = FormStartPosition.CenterScreen; report.Show(); report.PerformLayout(); Application.DoEvents();
                string folder = Path.GetDirectoryName(screenshotFile); if (!String.IsNullOrEmpty(folder)) Directory.CreateDirectory(folder);
                using (Bitmap bitmap = CaptureWindowImage(report)) bitmap.Save(screenshotFile, System.Drawing.Imaging.ImageFormat.Png);
                report.Close();
            }
            Close();
        }
#endif

        private string ReplacementName()
        {
            if (editingReplacement != null) return editingReplacement.Name;
            var layers = plan == null ? new List<ModComponent>() : plan.Layers.Where(c => !Composer.IsBase(c) && !String.Equals(c.Name, package.Name, StringComparison.OrdinalIgnoreCase)).ToList();
            List<string> names = layers.Select(c => c.Name).ToList();
            // 1.0.16 (PR #22 review, L3): a fill-in only keeps the main record valid alone; the name shows the addon's
            // options that stand in its place ("… · Short + Barefoot (addon)"), not the fill-in (Full).
            AddonSplit split = package.MergedFrom == null ? null : CurrentSplit();
            if (split != null && split.FillIns.Count > 0)
            {
                names = layers.Where(c => !split.FillIns.Contains(c.Id, StringComparer.OrdinalIgnoreCase)).Select(c => c.Name).ToList();
                foreach (var part in split.Ticked) names.Add(LibraryAddons.OptionNames(part.Key.Package, part.Value) + " (addon)");
            }
            return package.Name + (names.Count > 0 && names.Count <= 3 ? " · " + String.Join(" + ", names) : "");
        }

        // 2.1.0: the loose file loader is optional. Asked only when an install puts natives files in place with
        // the loose method while the loader is off: Turn on (recommended, default), Not now (installs with the
        // loader off; the banner and health check keep saying so) and "Don't ask again" (for Not now; undone in
        // Settings). Escape or the close box cancels the install. Tool-only installs never ask.
        internal const string LooseLoaderCaption = "Loose file loader";
        // 2.4.1: with the Automatic method, Not now installs with the Fluffy PAK method (it needs no loader).
        internal const string LooseLoaderPromptText = "Turn on REFramework's loose file loader?\n\nTurn on installs loose files (only LooseFileLoader_Enabled changes; the config is backed up first). Not now uses the PAK method instead, which needs no loader.";
        // With the method set to the loose file loader in Settings, Not now installs loose anyway; the banner says SF6 ignores them.
        internal const string LooseLoaderExplicitText = "Turn on REFramework's loose file loader?\n\nYour Settings use the loose file loader, so SF6 ignores replaced files while it's off. Only LooseFileLoader_Enabled changes (the config is backed up first). Not now installs anyway.";
        internal static readonly string[] LooseLoaderButtons = { "&Turn on (recommended)", "&Not now" };
        internal const string LooseLoaderDontAsk = "&Don't ask again";

        // 2.4.1: the Presets window restores replacements too (scope Extra outfits · Replacements · Both). It reports
        // inline; afterwards the Installed page (outfits and replacements) is refreshed with what was restored.
        private void ShowPresetsWindow()
        {
            bool outfits, replacements;
            using (var form = new OutfitSetsForm(config.CostumeRoot, Engine, EnsureLooseLoader, delegate { return library; }))   // 1.0.10: manual drops find their library twin
            {
                form.ShowDialog(this);
                outfits = form.Changed && !form.ReplacementsChanged || form.Changed && form.OutfitsChanged;
                replacements = form.ReplacementsChanged;
            }
            if (!outfits && !replacements) return;
            RefreshInstalled(replacements && !outfits ? "Restored replacements. Restart SF6 to load them." : replacements ? "Restored outfits and replacements. Restart SF6 to load them." : "Restored outfits. Restart SF6 to load them.");
        }

        // Returns false when the install must not go ahead (cancelled, or the loader could not be turned on).
        // usePak: install with the Fluffy PAK method (Automatic method, loader left off), converting older loose installs.
        private bool EnsureLooseLoader(ReplaceEngine engine, bool installsNatives) { bool usePak; return EnsureLooseLoader(engine, installsNatives, out usePak); }
        private bool EnsureLooseLoader(ReplaceEngine engine, bool installsNatives, out bool usePak)
        {
            usePak = false;
            if (!installsNatives) return true;
            ReplaceState current = engine.LoadState();
            string detail; LooseLoaderState state = LooseLoader.State(config.GameRoot, out detail);
            if (state == LooseLoaderState.Enabled) return true;
            // Without REFramework there is nothing to ask (PAK); existing PAK installs stay PAK.
            if (state == LooseLoaderState.ReFrameworkMissing) { usePak = engine.CurrentMethod(current) == ReplaceMethods.Loose; return true; }
            if (current.Mods.Count > 0 && engine.CurrentMethod(current) != ReplaceMethods.Loose) return true;
            // 2.4.1: no question any more. 2.4.4: never install loose files while the loader is off, even with an explicit
            // loose setting (SF6 ignored a whole Sakura install that way): the install uses the Fluffy PAK method, which
            // works without the loader, and the status line says so.
            usePak = true;
            LastLooseLoaderChoice = 1;
            return true;
        }
        internal int LastLooseLoaderChoice = -2;   // tests: -2 not asked, -1 cancelled, 0 Turn on, 1 Not now
        private void InstallReplacement()
        {
            if (busy || ReviewPending || replacePlan == null || !replacePlan.CanInstall || plan == null) return;
            ReplaceEngine engine = Engine();
            LastLooseLoaderChoice = -2;
            bool usePak;
            if (!EnsureLooseLoader(engine, replacePlan.Files.Any(f => f.Native), out usePak)) return;
            // Older loose installs move to the PAK method with this one (the engine keeps one method for all).
            bool convert = usePak && engine.LoadState().Mods.Count > 0 && engine.CurrentMethod(engine.LoadState()) == ReplaceMethods.Loose;
            // 2.4.4: an explicit loose setting would still pick loose for a first install; this install uses PAK (the saved
            // setting stays as chosen).
            bool overridden = usePak && engine.Settings.Method == ReplaceMethods.Loose;
            if (overridden)
            {
                ReplaceSettings pakSettings = ReplaceSettings.Load(); pakSettings.Method = ReplaceMethods.Pak;
                engine = new ReplaceEngine(config.GameRoot, AppConfig.DataDir, pakSettings) { FluffyProvider = engine.FluffyProvider, SourceConfig = config };
            }
            string replaceId = editingReplacement == null ? null : editingReplacement.Id;
            if (replaceId == null) replaceId = PendingLoaderReplaceId();   // 2.4.0: a SlotsLoader update replaces the recorded one in place
            // 2.4.1: another variant of an installed mod (same source) is a switch: PrepareAndInstall replaces it in place
            // and folds any duplicates into one record, without asking (the user ended up with two "Aki Bare Legs Bundle"
            // records of 34 and 32 files: 2.4.0 matched only identical options and otherwise added a second one silently).
            // A SlotsLoader zip with another file name still updates the installed SlotsLoader in place.
            if (replaceId == null && IsSlotsLoaderPackage(package) && !engine.LoadState().Mods.Any(m => ReplacePlanner.SameSource(m.SourcePath, package.SourcePath)))
            {
                ReplaceMod loader = engine.LoadState().Mods.FirstOrDefault(m => LoaderCostumePak.IsLoaderMod(m) || System.Text.RegularExpressions.Regex.IsMatch(Path.GetFileName(m.SourcePath ?? ""), @"slots.?loader", System.Text.RegularExpressions.RegexOptions.IgnoreCase));
                if (loader != null) replaceId = loader.Id;
            }
            CompositionPlan composition = plan; string sevenZip = config.SevenZipPath; string name = ReplacementName(); string game = config.GameRoot;
            // 1.0.16: the main mod's record (plan holds its split ids), then each addon's own record directly above it, or
            // the addon's record uninstalled when none of its options is ticked (MainFormAddons.cs).
            AddonSplit split = package.MergedFrom == null || editingReplacement != null ? null : LibraryAddons.Split(package, selectedOrder, true);
            var shown = new HashSet<string>(shownAddonRecords, StringComparer.OrdinalIgnoreCase);
            FlashNeedsAtInstall();   // 13 Nov 2026: what the ticks leave out lights up now, and only now (MainFormNeeds.cs)
            Work("Installing replacement…", delegate
            {
                if (convert) engine.SwitchMethod(ReplaceMethods.Pak);
                AddonInstall result = InstallWithAddons(engine, composition, sevenZip, name, replaceId, split, shown);   // 1.0.16 (PR #22 review, F2)
                if (LoaderCostumePak.IsLoaderMod(result.Main)) UnownedSlotsFlag.Ensure(game);
                return result;
            }, delegate(AddonInstall installed)
            {
                editingReplacement = null; UpdateModeUi(); LoaderUpdateInstalled();
                if (installed != null && LoaderCostumePak.IsLoaderMod(installed.Main)) ShowUpdateToasts();   // 1.0.19: a takeover's offer goes
                FinishAddonInstall(installed, delegate(AddonInstall r)
                {
                    ReplaceMod mod = r.Main;
                    string method = usePak && mod.Files.Any(f => f.Path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase)) ? (overridden ? " · PAK method used: loose file loader off" : " · PAK method (loose file loader off)") : "";
                    RefreshInstalled((r.Failed.Count == 0 ? "✓ " : "") + "Installed " + mod.Name + " · " + ReplacePlanner.N(mod.Files.Count, "file") + AddonInstallText(r, false) + method + AddonInstallText(r, true) + ". " + (gameRunning ? "Restart SF6 to see it." : "Start SF6 to see it."));
                });
            });
        }

        private static bool IsSlotsLoaderPackage(ModPackage p) { return p != null && p.Suite == null && p.Components.Any(c => c.RootAssets.Any(a => a.DestinationPath.EndsWith("SF6_CostumeSlotsNative.dll", StringComparison.OrdinalIgnoreCase) || a.DestinationPath.Equals("amd_ags_x64.dll", StringComparison.OrdinalIgnoreCase))); }

        // 25 Dec 2026: the open Mod Suite after an install or uninstall: its Slotsloader or Native Core box goes once that one is
        // installed (or comes back). The other ticks stay as they are.
        private void OfferSuiteAgain()
        {
            if (package == null || package.Suite == null || busy || String.IsNullOrWhiteSpace(config.GameRoot)) return;
            ModPackage now = Offered(package);
            Func<ModPackage, string> tools = p => String.Join("|", p.Components.Where(c => ModSuite.IsTool(c.Id)).Select(c => c.Id + c.Name));
            if (tools(now) == tools(package)) return;
            List<string> ticks = selectedOrder.Where(id => now.Find(id) != null).ToList();
            package = now; KeepModWords(package);
            FillComponents(ticks); ResetPlan(); UpdateSelectedCount();
        }

        // ---- SlotsLoader offer (Extra outfit mode needs the loader installed)
        // 2.3.1: always the pinned build (LoaderRelease.Pin): a library file with its SHA-256, else the verified copy in
        // Data\downloads, else (after asking) a verified download from the GitHub release. Nothing is installed here:
        // the package opens in Replace original mode and the user installs it after the health check.
        internal const string LoaderToolText = "It adds amd_ags_x64.dll (a proxy), amd_ags_x64_real.dll and the Slotsloader plugin and data to the game folder; the game's own amd_ags_x64.dll is backed up and restored on uninstall. It opens in Replace original mode: review the health check, then click Install.";
        internal LoaderFile LastLoaderFile;   // tests
        private void OfferSlotsLoaderInstall()
        {
            // 1.0.1: a click while another task runs used to do nothing at all; it says why now.
            if (busy) { SetPageStatus(currentPage, "Another task is running. Click Install Slotsloader again when it finishes.", Palette.Accent); return; }
            LoaderPin pin = CurrentInstallPin();
            List<string> libraries = config.Libraries.ToList(); string downloads = LoaderRelease.DownloadDir;
            string shown = UpdateCheck.ShortVersion(pin.Version);
            Work("Looking for Slotsloader " + shown + " in your libraries…", delegate { return LoaderRelease.FindLocal(pin, libraries, downloads); }, delegate(LoaderFile local)
            {
                // 2.4.1: the click is the consent: no questions. The verified zip opens in Replace original; the health
                // check and Install follow as for any tool mod.
                if (local != null) { OpenLoader(local); return; }
                Work("Downloading Slotsloader " + shown + "…", delegate { return LoaderRelease.Download(pin, downloads); }, OpenLoader);
            });
        }
        // ---- 1.0.8 REFramework offer: the pinned nightly (ReFramework.cs) from Data\downloads or a verified download, opened
        // in Replace original like Slotsloader; Install puts dinput8.dll in the game folder (an existing one is backed up and
        // put back on uninstall) and replaces the REFramework this app installed before.
        internal LoaderFile LastReFrameworkFile;   // tests
        private void OfferReFrameworkInstall()
        {
            if (busy) { SetPageStatus(currentPage, "Another task is running. Click again when it finishes.", Palette.Accent); return; }
            ReFrameworkPin pin = ReFrameworkRelease.Pin; string downloads = LoaderRelease.DownloadDir;
            Work("Getting " + pin.Label + "…", delegate { return ReFrameworkRelease.Fetch(pin, downloads); }, delegate(LoaderFile file)
            {
                LastReFrameworkFile = file;
                Program.LogLine(pin.Label + " from the " + file.SourceLabel + ": " + file.Path + " · SHA-256 " + file.Sha256);
                SetInstallMode(InstallModes.Replace, false);
                ShowPage(libraryPage);
                LoadPackage(new LibraryEntry { SourcePath = file.Path, Name = pin.Label });
                SetPageStatus(libraryPage, pin.Label + " is open below: click Install to add it to the game.", Palette.Accent);
            });
        }

        private void OpenLoader(LoaderFile file)
        {
            LastLoaderFile = file;
            Program.LogLine("Slotsloader from the " + file.SourceLabel + ": " + file.Path + " · SHA-256 " + file.Sha256);
            LibraryEntry entry = library.FirstOrDefault(e => String.Equals(e.SourcePath, file.Path, StringComparison.OrdinalIgnoreCase)) ?? new LibraryEntry { SourcePath = file.Path, Name = Path.GetFileNameWithoutExtension(file.Path) };
            SetInstallMode(InstallModes.Replace, false);
            ShowPage(libraryPage);
            LoadPackage(entry);
            // 1.0.1: no popup (popup rule), so the next step is said where the user looks.
            SetPageStatus(libraryPage, "Slotsloader " + UpdateCheck.ShortVersion(CurrentInstallPin().Version) + " is open below: click Install to add it to the game.", Palette.Accent);
        }

        // ---- Leftover "Test in game" (the feature was removed in 2.3.0)
        // A test install left by an older version (Data\test-session.json) is kept as a normal install, without a
        // prompt: the replacement loses its test mark, REFramework's logging keys go back, the record is deleted and
        // the outcome logged. Waits while SF6 runs (REFramework rewrites its config on exit) or work is going on.
        private void FinishLeftoverTest()
        {
            TestSessionRecord record = TestSession.Load(AppConfig.DataDir);
            if (record == null) { leftoverTestPending = false; return; }
            if (busy || gameRunning || !Directory.Exists(config.GameRoot)) { leftoverTestPending = true; return; }
            leftoverTestPending = false;
            ReplaceEngine engine = Engine();
            Work("Keeping a test install from an earlier version…", delegate { return TestSession.FinishLeftover(engine, record); }, delegate(string message)
            {
                Program.LogLine("Test in game (removed in 2.3.0): " + message);
                RefreshInstalled("✓ " + message);
            });
        }
        // ---- Installed page: replacements, tool mods and Fluffy rows
        private sealed class GameRowsResult { internal List<GameModRow> Rows = new List<GameModRow>(); internal GameFilesStatus Status = new GameFilesStatus(); internal string Recovery, Method = "", FluffyStamp = ""; internal HashSet<string> Sources = new HashSet<string>(StringComparer.OrdinalIgnoreCase); internal List<string> FluffyRoots = new List<string>(); }

        // 19 Dec 2026: checks that open the window on the user's real game (filter-real, tab-timing) set this: the refresh
        // then writes nothing there (no installs list, loader flags, names, gap fill, recovery). The release gate's window,
        // with its empty Data, once wrote an empty installs list into the game (ManagerInstalls.Sync).
        internal static bool GameReadOnly;

        private GameRowsResult LoadGameRows(bool allowRecovery)
        {
            if (GameReadOnly) allowRecovery = false;
            var result = new GameRowsResult();
            if (!Directory.Exists(config.GameRoot)) return result;
            ReplaceEngine engine = Engine();
            try
            {
                if (allowRecovery && engine.JournalPending && !GameProcesses.Probe.IsGameRunning() && !GameProcesses.Probe.IsFluffyRunning()) result.Recovery = engine.Recover(true);
            }
            catch (Exception ex) { Program.Log(ex); result.Recovery = ex.Message; }
            // 2.1.0: after the app folder was moved, the corrected Data paths are saved once (Data records only).
            try
            {
                string moved = allowRecovery ? engine.PersistRelocation() : null;
                if (moved != null && String.IsNullOrEmpty(result.Recovery)) result.Recovery = moved;
            }
            catch (Exception ex) { Program.Log(ex); }
            // 2.4.2: a recoverable copy whose move into .removed failed is tried again (start-up and every refresh),
            // and .removed copies past the keep rules are deleted (never one an Undo here still needs).
            // 1.0.1: the keep rule is "only what a live Undo needs": nothing else can use a copy any more.
            if (allowRecovery)
            {
                try { engine.RelinkArchives(); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }   // 1.0.18: it also keeps installed files of a gone source
                try { string trash = engine.RetryTrash(); if (trash != null && String.IsNullOrEmpty(result.Recovery)) result.Recovery = trash; }
                catch (Exception ex) { Program.Log(ex); }
                try { engine.DeleteRemovedExcept(ProtectedRemovedFolders()); }
                catch (Exception ex) { Program.Log(ex); }
                try { engine.DiscardLeftoverCopiesExcept(ProtectedRemovedFolders(), RecycleBin.Current); }   // 1.0.11: a removed leftover PAK no Undo needs
                catch (Exception ex) { Program.Log(ex); }
                SwapRepairFlag.Ensure(engine.GameRoot);
                ManagerInstalls.Sync(engine);   // 1.0.9: the installs list other costume loaders read follows the state
                LoaderFlags.Sync(engine);       // 1.0.19: no update check and no added menus in the game unless the user chose them
                // 1.0.1: a gap in the patch PAK row (any tool's) is filled at start-up and every refresh, with SF6 and
                // the external mod manager closed.
                try
                {
                    if (!GameProcesses.Probe.IsGameRunning() && !GameProcesses.Probe.IsFluffyRunning())
                        using (engine.Lock()) { string gaps = ReplaceEngine.GapText(engine.FillPatchGaps()); if (gaps.Length > 0) result.Recovery = String.IsNullOrEmpty(result.Recovery) ? gaps : result.Recovery + " " + gaps; }
                }
                catch (Exception ex) { Program.Log(ex); }
            }
            try
            {
                ReplaceState state = engine.LoadState();
                result.Method = engine.CurrentMethod(state);
                var owners = state.Deployed.GroupBy(d => d.Owner).ToDictionary(g => g.Key, g => g.Count());
                GameReference reference = GameReference.Tables(config.GameRoot);
                var pathSets = state.Mods.ToDictionary(m => m.Id, m => new HashSet<string>(m.Files.Select(f => f.Path), StringComparer.OrdinalIgnoreCase));
                var slotSets = state.Mods.ToDictionary(m => m.Id, m => ReplacePlanner.SlotAreas(m.Files.Select(f => f.Path)));
                for (int i = 0; i < state.Mods.Count; i++)
                {
                    ReplaceMod m = state.Mods[i];
                    int owned; owners.TryGetValue(m.Id, out owned);
                    var row = new GameModRow { Kind = String.IsNullOrEmpty(m.Kind) ? "Replacement" : m.Kind, Mod = m, Priority = i + 1, Owned = owned };
                    for (int j = 0; j < state.Mods.Count; j++)
                    {
                        if (j == i) continue;
                        ReplaceMod o = state.Mods[j];
                        var shared = o.Files.Select(f => f.Path).Where(pathSets[m.Id].Contains).OrderBy(p => p, StringComparer.OrdinalIgnoreCase).ToList();
                        if (shared.Count > 0) row.Shares.Add(new RowShare { Other = o.Name, OtherId = o.Id, OtherPriority = j + 1, OtherEnabled = o.Enabled, Count = shared.Count, ThisWins = i < j, Paths = shared });
                    }
                    row.Conflicts = row.Shares.Where(s => s.OtherEnabled).Sum(s => s.Count);
                    // Outfits (and other areas) changed by several enabled mods: the stacking is visible on the row.
                    if (m.Enabled)
                        foreach (string area in slotSets[m.Id].OrderBy(a => a, StringComparer.OrdinalIgnoreCase))
                        {
                            var mods = state.Mods.Where(x => x.Enabled && slotSets[x.Id].Contains(area)).ToList();
                            if (mods.Count < 2) continue;
                            bool overlap = mods.Any(a => mods.Any(b => a != b && b.Files.Any(f => pathSets[a.Id].Contains(f.Path))));
                            if (!overlap && area.StartsWith("reframework/", StringComparison.OrdinalIgnoreCase)) continue;   // tools side by side in one folder: no outfit, nothing to say
                            row.Stacks.Add(ReplacePlanner.ShortArea(ReplacePlanner.AreaLabel(area, reference)) + " · " + mods.Count + " mods · " + (overlap ? "'" + mods[0].Name + "' wins" : "no shared files"));
                        }
                    result.Rows.Add(row);
                    if (m.Enabled && !String.IsNullOrEmpty(m.SourcePath)) result.Sources.Add(m.SourcePath);
                }
                FluffyInstalls fluffyInstalls = engine.Fluffy();
                foreach (FluffyMod f in fluffyInstalls.Mods) result.Rows.Add(new GameModRow { Kind = "Fluffy", Fluffy = f });
                // 1.0.11: patch PAKs no mod manager lists, one row each (removed only on a click; ReplaceLeftoverPaks.cs).
                if (!engine.JournalPending)
                {
                    List<PatchPak> paks = LoaderCostumePak.Scan(engine.GameRoot); int top = paks.Select(p => p.Number).DefaultIfEmpty(0).Max();
                    foreach (PatchPak p in ReplaceEngine.LeftoverPaks(paks, state, fluffyInstalls)) result.Rows.Add(new GameModRow { Kind = "Leftover", Leftover = p, LeftoverBelowAnother = p.Number < top });
                    // 19 Dec 2026: loose natives files no mod manager lists, one row (ReplaceLeftoverFiles.cs).
                    LeftoverFileSet files = engine.FindLeftoverFiles(state, fluffyInstalls);
                    if (files.Files.Count > 0) result.Rows.Add(new GameModRow { Kind = "LeftoverFiles", Files = files });
                }
                // 25 Nov 2026: the extra stages the Manager put in stage_mods (StageMods.cs), one row each.
                foreach (StageInstall s in StageMods.List(engine.GameRoot))
                {
                    result.Rows.Add(new GameModRow { Kind = "Stage", Stage = s });
                    if (!String.IsNullOrEmpty(s.Record.SourcePath)) result.Sources.Add(s.Record.SourcePath);
                }
                result.FluffyRoots = fluffyInstalls.Roots.ToList(); result.FluffyStamp = fluffyInstalls.Stamp ?? FluffyInstalls.StampOf(fluffyInstalls.Roots);
                result.Status = engine.Status();
            }
            catch (Exception ex) { Program.Log(ex); result.Status.Details.Add(ex.Message); }
            // 2.4.2: every Fluffy root is listed and watched even when the Manager's own record can't be read.
            if (result.FluffyRoots.Count == 0)
            {
                try
                {
                    FluffyInstalls fi = engine.Fluffy();
                    result.FluffyRoots = fi.Roots.ToList(); result.FluffyStamp = fi.Stamp ?? FluffyInstalls.StampOf(fi.Roots);
                    if (!result.Rows.Any(r => r.Fluffy != null)) foreach (FluffyMod fm in fi.Mods) result.Rows.Add(new GameModRow { Kind = "Fluffy", Fluffy = fm });
                }
                catch (Exception ex) { Program.Log(ex); }
            }
            return result;
        }

        private void ApplyGameRows(GameRowsResult result)
        {
            InvalidateInstalledSearch();
            gameRows = result.Rows; gameStatus = result.Status; gameMethod = result.Method;
            WatchFluffy(result.FluffyRoots, result.FluffyStamp);
            replacedSources.Clear(); foreach (string s in result.Sources) replacedSources.Add(s);
            installStates.Clear();
            UpdateBanner();
            // The installed set changed: the automatic check and duplicate notes are re-evaluated.
            if (package != null && IsReplaceMode) RequestReview(ReviewDelay);
            OfferSuiteAgain();
            UpdateFooter();
            if (!String.IsNullOrEmpty(result.Recovery)) SetSharedStatus(result.Recovery, Palette.Accent);
        }

        private Panel BuildGameBanner()
        {
            // 2.4.1: the compact NoticeBanner (one slim row, accent stripe, regular text, compact buttons).
            var banner = new NoticeBanner { Visible = false };
            gameBanner = banner;
            bannerRestore = banner.Add(Button("Restore original game files", false, 196, delegate { RestoreOriginalGameFiles(); })); bannerRestore.Danger = true;
            bannerReapply = banner.Add(Button("Reapply", false, 84, delegate { ReapplyAll(); }));
            bannerKeep = banner.Add(Button("Keep changes", false, 116, delegate { KeepChangedFiles(); })); bannerKeep.AccessibleName = KeepChangesName;   // 1.0.22
            bannerPak = banner.Add(Button("Use PAK method", false, 130, delegate { UsePakMethod(); })); bannerPak.AccessibleName = "Use the PAK method for the installed replacements";
            bannerLoader = banner.Add(Button("Turn loose file loader on", false, 190, delegate { SetLooseLoader(true); }));
            bannerRemovePak = banner.Add(Button("Remove it", false, 90, delegate { RemoveOrphanedCostumePak(); })); bannerRemovePak.AccessibleName = "Remove the leftover Slotsloader costume pak";
            bannerRepair = banner.Add(Button("Repair", false, 76, delegate { RepairGameEntries(); })); bannerRepair.AccessibleName = "Repair the game entries another tool left invalidated";   // 2.4.2 (MainFormPakRepair.cs)
            bannerShowMod = banner.Add(Button("Show mod", false, 96, delegate { ShowMissingCopyMod(); })); bannerShowMod.AccessibleName = "Select the mod this notice is about";
            bannerModsOn = banner.Add(Button("Turn mods back on", false, 150, delegate { ToggleModsOff(); })); bannerModsOn.Name = "bannerModsOn"; bannerModsOn.AccessibleName = "Turn outfit mods back on";   // 1.0.18 (MainFormModsOff.cs)
            gameBannerText = banner.Message;
            // 2.4.0 (no tooltips): clicking the banner text lists every detail. 1.0.18: indented lines continue the
            // entry above them (no bullet).
            gameBannerText.Cursor = Cursors.Hand;
            gameBannerText.Click += delegate { if (gameStatus != null && gameStatus.Details.Count > 0) ThemedMessageBox.Show(this, gameStatus.Summary + "\n\n" + String.Join("\n", gameStatus.Details.Select(d => d.StartsWith("    ") ? d : "• " + d)), "Game files", MessageBoxButtons.OK, MessageBoxIcon.Information); };
            return gameBanner;
        }

        private void UpdateBanner()
        {
            if (gameBanner == null) return;
            string text = gameStatus == null ? "" : gameStatus.Summary;
            gameBanner.Visible = text.Length > 0;
            gameBannerText.Text = text; gameBannerText.AccessibleDescription = gameStatus == null ? "" : String.Join("; ", gameStatus.Details.Select(d => d.Trim()));
            bool idle = !busy && !gameRunning;
            bannerReapply.Visible = gameStatus != null && (gameStatus.NeedsReapply || gameStatus.BaseChanged);
            bannerLoader.Visible = gameStatus != null && gameStatus.LooseLoaderOff;
            bannerPak.Visible = bannerLoader.Visible; bannerPak.Enabled = idle && !fluffyRunning;   // 2.4.1: or convert the loose installs
            bannerRemovePak.Visible = gameStatus != null && gameStatus.OrphanCostumePaks.Count > 0;
            bannerRemovePak.Enabled = idle;
            bannerShowMod.Visible = gameStatus != null && gameStatus.ShowsMissingCopies;
            bannerShowMod.Text = gameStatus != null && gameStatus.StoredMissingMods.Count > 1 ? "Show next" : "Show mod";
            bannerShowMod.AccessibleName = gameStatus != null && gameStatus.StoredMissingMods.Count > 1
                ? "Select the next of the " + gameStatus.StoredMissingMods.Count + " mods this notice names" : "Select the mod this notice is about";
            UpdateRepairButton();   // 2.4.2
            UpdateModsOffControls();   // 1.0.18
            // 2.4.1: Restore original game files only where it fits: game files changed or SF6 was updated, with
            // replacements or tool mods to restore. It is not the answer to the loose file loader or a leftover pak
            // notice, and it stays available in Settings → Game files & replacements.
            bannerRestore.Visible = gameStatus != null && (gameStatus.NeedsReapply || gameStatus.BaseChanged) && (gameRows ?? new List<GameModRow>()).Any(r => r.Mod != null);
            bannerLoader.Enabled = idle;
            bannerReapply.Enabled = bannerRestore.Enabled = idle && !FluffyBlocksPak;
            bannerKeep.Visible = CanKeepChangedFiles; bannerKeep.Enabled = !busy;
            UpdateGameFilesToast();   // 1.0.10: the same notice on the other pages (MainFormGameNotice.cs)
            UpdateManagerBanners();   // 26 Nov 2026 (MainFormManagerNotice.cs)
        }

        // 1.0.18: the banner's Show mod. Selects the first mod the missing-copy notice names (the next one on the next
        // click), so its Reinstall/Uninstall buttons are one click away. A row the filters hide is named in the status.
        private void ShowMissingCopyMod()
        {
            if (gameStatus == null || gameStatus.StoredMissingMods.Count == 0) return;
            var ids = gameStatus.StoredMissingMods.Select(m => m.ModId).ToList();
            GameModRow current = GetGameRowSelection();
            int at = current != null && current.Mod != null ? ids.IndexOf(current.Mod.Id) : -1;
            string id = ids[(at + 1) % ids.Count];
            ListViewItem item = installedList.Items.Cast<ListViewItem>().FirstOrDefault(r => r.Tag is GameModRow && ((GameModRow)r.Tag).Mod != null && ((GameModRow)r.Tag).Mod.Id == id);
            if (item == null)
            {
                SetSharedStatus("'" + gameStatus.StoredMissingMods[ids.IndexOf(id)].Name + "' isn't in the list right now. Clear the search and filters to see it.", Palette.Accent);
                return;
            }
            foreach (ListViewItem other in installedList.SelectedItems.Cast<ListViewItem>().ToList()) if (other != item) other.Selected = false;
            item.Selected = true; item.Focused = true; item.EnsureVisible(); installedList.Focus();
        }

        private GameModRow GetGameRowSelection() { return installedList.SelectedItems.Count == 1 ? installedList.SelectedItems[0].Tag as GameModRow : null; }

        private IEnumerable<GameModRow> FilterGameRows(InstalledQuery searchQuery)
        {
            IEnumerable<GameModRow> rows = gameRows;
            // 19 Dec 2026: leftover PAKs and leftover files show under every filter (a search still narrows them).
            IEnumerable<GameModRow> leftovers = gameRows.Where(r => r.IsLeftover);
            if (!searchQuery.Empty) leftovers = leftovers.Where(r => GameRowMatchesSearch(searchQuery, r));
            rows = rows.Where(r => !r.IsLeftover);
            // 25 Nov 2026: extra stages are extras: Extra shows them (and no replacement), Installed the replacements only.
            rows = InstalledKindFilter == "Extra" ? rows.Where(r => r.Stage != null) : InstalledKindFilter == "Installed" ? rows.Where(r => r.Stage == null) : rows;
            if (!searchQuery.Empty) rows = rows.Where(r => GameRowMatchesSearch(searchQuery, r));
            if (installedCharacters.Count > 0) rows = rows.Where(r => r.Mod != null && installedCharacters.Any(who => (r.Mod.Affects ?? "").IndexOf(who, StringComparison.OrdinalIgnoreCase) >= 0));
            string state = installedState == null ? "" : Convert.ToString(installedState.SelectedItem);
            rows = rows.Where(r => state == "Enabled" ? (r.Mod == null || r.Mod.Enabled) : state == "Disabled" ? (r.Mod != null && !r.Mod.Enabled) : state == "Managed" ? r.Mod != null : state == "Manual" ? r.Mod == null : true);
            return leftovers.Concat(rows);
        }
        private bool ShowOutfitRows { get { return InstalledKindFilter != "Installed"; } }

        private void DrawGameRow(DrawListViewSubItemEventArgs e, GameModRow row)
        {
            bool selected = e.Item.Selected; Rectangle r = e.Bounds;
            using (Brush bg = new SolidBrush(selected ? Palette.Selected : Palette.Surface)) e.Graphics.FillRectangle(bg, r);
            Color rail = row.Mod == null ? (row.Stage != null ? Palette.Accent : row.IsLeftover ? Palette.Red : Palette.Border) : row.Mod.Enabled ? Palette.Accent : Palette.Border;
            using (Brush b = new SolidBrush(rail)) e.Graphics.FillRectangle(b, r.Left + Px(1), r.Top + Px(12), Px(3), r.Height - Px(24));
            TextRenderer.DrawText(e.Graphics, row.Name, Palette.Strong, new Rectangle(r.Left + Px(14), r.Top + Px(10), r.Width - Px(25), Px(24)), Palette.Text, TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            string sub = row.Leftover != null ? LeftoverRowText(row)   // 1.0.11
                : row.Files != null ? LeftoverFilesRowText(row)   // 19 Dec 2026 (MainFormLeftoverFiles.cs)
                : row.Stage != null ? StageRowText(row)   // 25 Nov 2026 (MainFormStages.cs)
                : row.Fluffy != null ? "External mod manager   ·   " + ReplacePlanner.N(row.Fluffy.Files.Count, "file") + (row.Fluffy.CopiedFiles ? "" : "   ·   PAK install") + "   ·   uninstall it there"
                : (SourceChanged(row.Mod.SourcePath) && !LoaderCostumePak.IsLoaderMod(row.Mod) ? "Source changed   ·   " : "") + row.KindLabel + "   ·   " + OrderPlace(row) + "   ·   " + (row.Mod.Enabled ? "Enabled" : "Disabled") + (row.Conflicts > 0 ? "   ·   " + ReplacePlanner.N(row.Conflicts, "shared file") : "") + (row.Mod.Test ? "   ·   Test" : "") + (row.Stacks.Count > 0 ? "   ·   " + row.Stacks[0] : String.IsNullOrEmpty(row.Mod.Affects) || row.Kind == "Tool" ? "" : "   ·   " + row.Mod.Affects);
            Rectangle meta = DrawSourceGoneNote(e.Graphics, row.Mod != null && !LoaderCostumePak.IsLoaderMod(row.Mod) ? row.Mod.SourcePath : null, new Rectangle(r.Left + Px(14), r.Top + Px(36), r.Width - Px(25), Px(20)));   // 2.4.1 Delete: muted "Source deleted"
            TextRenderer.DrawText(e.Graphics, sub, Palette.Small, meta, row.Mod == null ? Palette.Muted : row.Mod.Enabled ? Palette.Accent : Palette.Muted, TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);   // 1.0.1: no "played …" (the user)
            DrawUsageAfter(e.Graphics, sub, InstalledAgo(row), Palette.Small, meta);   // 1.0.1: when it was installed, when it fits
        }

        private void ShowGameRow(GameModRow row)
        {
            if (row.Leftover != null) { ShowLeftoverRow(row); return; }   // 1.0.11 (MainFormLeftoverPaks.cs)
            if (row.Files != null) { ShowLeftoverFilesRow(row); return; }   // 19 Dec 2026 (MainFormLeftoverFiles.cs)
            if (row.Stage != null) { ShowStageRow(row); return; }   // 25 Nov 2026 (MainFormStages.cs)
            installedTitle.Text = row.Name;
            // 4 Dec 2026 (the user: "replacement doesnt need to be mentioned in bubble when its already highlighted"): the
            // kind is on the row; the place is a stepper chip whose arrows move the mod (Move up/down were buttons), and
            // what it replaces is a chip of its own (it was a line in the card).
            var chips = new List<ChipStrip.Chip>();
            if (row.Fluffy != null) chips.Add(ChipStrip.Quiet("External mod manager"));
            if (row.Mod != null && !LoaderCostumePak.IsLoaderMod(row.Mod)) AddAuthorChip(chips, row.Mod.SourcePath);   // 2.5.9
            if (row.Mod != null && SourceChanged(row.Mod.SourcePath)) chips.Add(ChipStrip.Warn("Source changed"));   // 2.4.1: Reinstall applies the edit
            string sourceGone = row.Mod != null && !LoaderCostumePak.IsLoaderMod(row.Mod) ? SourceGoneNote(row.Mod.SourcePath) : null;
            if (sourceGone != null) chips.Add(ChipStrip.Quiet(sourceGone));   // 2.4.1 Delete: still installed, its source is gone
            if (row.Mod != null)
            {
                chips.Add(ChipStrip.Stepper(OrderPlace(row)));
                chips.Add(row.Mod.Enabled ? ChipStrip.Good("Enabled") : ChipStrip.Quiet("Disabled"));
                if (row.Conflicts > 0) chips.Add(ChipStrip.Warn(ReplacePlanner.N(row.Conflicts, "shared file")));
                else if (row.Stacks.Count > 0) chips.Add(ChipStrip.Quiet("Same outfit as another mod"));
                if (!String.IsNullOrEmpty(row.Mod.Affects) && row.Kind != "Tool") chips.Add(ChipStrip.Neutral("Replaces " + AffectsShort(row.Mod.Affects)));
                if (row.Mod.Test) chips.Add(ChipStrip.Warn("Test"));
            }
            installedChips.SetChips(chips);
            installedChips.Cursor = row.HasConflicts ? Cursors.Hand : Cursors.Default;
            installedDetail.Text = row.Mod != null ? row.Mod.SourcePath : row.Fluffy.Root; installedPathRow.Visible = true;
            installedSectionCaption.Text = row.Fluffy != null ? "INSTALLED BY AN EXTERNAL MOD MANAGER" : "FILES AND FIXES";
            var lines = new List<string>();
            if (row.Fluffy != null)
            {
                lines.Add("Installed by an external mod manager (" + row.Fluffy.IniPath + "). The Manager never overwrites its files, and while that manager has mods installed only Extra outfit, Slotsloader, Native Core and REFramework install here.");   // 1.0.1
                string blocker = row.Fluffy.UninstallBlocker;
                // 2.4.2: PAK installs too (FluffyPakUninstall.cs).
                if (blocker == null && row.Fluffy.PakInstall) lines.Add("PAK install (" + row.Fluffy.InstallType + "): Uninstall also restores the game entries it invalidated (only ones the Manager can prove; otherwise nothing changes) and removes its patch PAK, leaving an empty placeholder where another PAK sits above.");
                lines.Add(blocker ?? "Uninstall works like the manager's own: it deletes the mod's files (except those another of its mods lists), puts back its backups and _FMMBACKUP renames, and removes the empty folders it created and its installed.ini entry (installed.ini is backed up first). Close the external mod manager first. A copy is kept in gear → Recover removed outfits.");
                lines.Add(""); lines.AddRange(row.Fluffy.Files.Take(60));
                if (row.Fluffy.Files.Count > 60) lines.Add("… " + (row.Fluffy.Files.Count - 60) + " more");
            }
            else
            {
                // 4 Dec 2026: Shared files, Files and Source are tabs (MainFormDetailTabs.cs) that fill the panel.
                ReplaceMod m = row.Mod;
                var shared = new List<string>();
                if (row.HasConflicts)
                {
                    shared.Add("SHARED FILES AND SAME OUTFIT · higher in the list wins; the arrows by its place (" + OrderPlace(row) + ") move it");
                    foreach (RowShare s in row.Shares)
                    {
                        shared.Add("• '" + s.Other + "' (#" + s.OtherPriority + ", " + (s.OtherEnabled ? "enabled" : "disabled") + ") · " + ReplacePlanner.N(s.Count, "shared file") + " · " + (!s.OtherEnabled ? "it is disabled, so this mod's copy is used" : !m.Enabled ? "this mod is disabled, so '" + s.Other + "' is used" : s.ThisWins ? "this mod wins" : "'" + s.Other + "' wins"));
                        foreach (string p in s.Paths.Take(12)) shared.Add("     " + p);
                        if (s.Paths.Count > 12) shared.Add("     … " + (s.Paths.Count - 12) + " more");
                    }
                    foreach (string stack in row.Stacks) shared.Add("• " + stack);
                }
                lines.Add((m.Enabled ? "Installed in the game folder" : "Disabled: stored by the Manager, not in the game folder") + " · " + ReplacePlanner.N(m.Files.Count, "file") + " · " + row.Owned + " deployed.");
                lines.Add(OrderNote(row));
                if (!String.IsNullOrEmpty(m.Affects) && row.Kind != "Tool") lines.Add("Replaces: " + m.Affects);
                foreach (string note in m.Notes.Take(12)) lines.Add("• " + note);
                lines.Add("");
                foreach (ModFile f in m.Files.Take(80)) lines.Add(f.Path + (String.IsNullOrEmpty(f.Fixes) ? "" : " (" + f.Fixes + ")"));
                if (m.Files.Count > 80) lines.Add("… " + (m.Files.Count - 80) + " more");
                installedSectionCaption.Text = "FILES AND FIXES";
                ShowDetailTabs(shared.Count == 0 ? null : new DetailPage(DetailTab.Shared, row.Conflicts > 0 ? "Shared files " + row.Conflicts : "Same outfit", String.Join(Environment.NewLine, shared)),
                    new DetailPage(DetailTab.Files, "Files " + m.Files.Count, String.Join(Environment.NewLine, lines)),
                    new DetailPage(DetailTab.Source, null, ReplacementSourceText(row, sourceGone)));
                ShowReplacementPicture(row);   // MainFormDetailPictures.cs
                return;
            }
            installedHelp.Text = String.Join(Environment.NewLine, lines); installedHelp.Select(0, 0);
            ShowFluffyPicture(row);
        }

        // 4 Dec 2026: the Source tab of a replacement: where it came from, its description, the options it was
        // installed with, when.
        private string ReplacementSourceText(GameModRow row, string sourceGone)
        {
            ReplaceMod m = row.Mod; var lines = new List<string>();
            lines.Add("From " + (String.IsNullOrEmpty(m.SourcePath) ? "an unknown source" : m.SourcePath) + (sourceGone != null ? " (" + sourceGone.ToLowerInvariant() + ")" : "") + ".");
            if (SourceChanged(m.SourcePath)) lines.Add("The source changed after the install: Reinstall applies the change.");
            if (!String.IsNullOrWhiteSpace(m.Description)) { lines.Add(""); lines.Add(m.Description.Trim()); }
            List<string> options = (m.SelectedIds ?? new List<string>()).Select(id => (id ?? "").Replace('\\', '/').TrimEnd('/')).Select(id => id.Substring(id.LastIndexOf('/') + 1)).Where(n => n.Length > 0).Distinct().ToList();
            if (options.Count > 0) { lines.Add(""); lines.Add("Installed with: " + String.Join(", ", options) + "."); }
            string ago = InstalledAgo(row); if (!String.IsNullOrEmpty(ago)) lines.Add(String.Format(InstalledAsKind(row.Kind), Char.ToUpperInvariant(ago[0]) + ago.Substring(1)));
            return String.Join(Environment.NewLine, lines);
        }
        // The Source tab's last line per kind, one whole sentence each ({0}: "Installed 3 days ago"); the words are
        // GameModRow.KindLabel in lower case, as the line said before.
        private static string InstalledAsKind(string kind)
        {
            return kind == "Fluffy" ? "{0} as a external mod manager." : kind == "Leftover" ? "{0} as a leftover pak." : kind == "LeftoverFiles" ? "{0} as leftover files." : kind == "Stage" ? "{0} as a extra stage." : kind == "Pak" ? "{0} as a pak mod."
                : kind == "Tool" ? "{0} as a tool mod." : kind == "Mixed" ? "{0} as a tool mod + replacement." : "{0} as a replacement.";
        }

        // 2.4.0: the details card never shows a selection on its own: no select-all on keyboard focus (the edit
        // control does that when tabbed into), nothing selected when a row is picked or the chip is clicked.
        // Text the user selects with the mouse stays selected and can be copied.
        internal int HelpFirstVisibleLine() { return installedHelp.IsHandleCreated ? (int)SendMessage(installedHelp.Handle, 0x00CE, IntPtr.Zero, IntPtr.Zero) : 0; }   // EM_GETFIRSTVISIBLELINE
        private void ScrollHelpToLine(int line)
        {
            if (!installedHelp.IsHandleCreated) return;
            SendMessage(installedHelp.Handle, 0x00B6, IntPtr.Zero, (IntPtr)(line - HelpFirstVisibleLine()));   // EM_LINESCROLL
        }
        // The physical mouse state; checks replace it so a button held on the real desktop can't change a hidden test.
        internal static Func<MouseButtons> PressedMouseButtons = delegate { return Control.MouseButtons; };
        private void WireHelpSelection()
        {
            installedHelp.HideSelection = true;
            // TextBox.OnGotFocus selects everything on keyboard focus; undo that right after (a click or drag sets its own selection).
            EventHandler keyboardFocus = delegate
            {
                if (PressedMouseButtons() != MouseButtons.None) return;
                installedHelp.Select(0, 0);
                if (IsHandleCreated) BeginInvoke((MethodInvoker)delegate { if (!installedHelp.IsDisposed && PressedMouseButtons() == MouseButtons.None) installedHelp.Select(0, 0); });
            };
            installedHelp.Enter += keyboardFocus; installedHelp.GotFocus += keyboardFocus;
        }

        // The "N shared files" chip: scroll the details card to the shared-files section.
        internal void ShowSharedFilesDetails()
        {
            GameModRow row = GetGameRowSelection();
            if (row == null || !row.HasConflicts) return;
            if (HasDetailTab(DetailTab.Shared)) PickDetailTab(DetailTab.Shared);   // 4 Dec 2026: the Shared files tab
            int at = installedHelp.Text.IndexOf(Lang.T("SHARED FILES"), StringComparison.Ordinal);
            if (at < 0) return;
            // 2.4.0: scroll the section heading to the top without selecting anything (no blue block, no focus).
            installedHelp.Select(0, 0);
            ScrollHelpToLine(installedHelp.GetLineFromCharIndex(at));
            SetPageStatus(installedPage, "Shared files and same-outfit mods for '" + row.Name + "' are in the Shared files tab · the higher mod wins · the arrows by its place move it", Palette.Accent);
        }

        private bool GameIdle(string action, bool pakEdit = true)
        {
            if (FluffyBlocksPak && pakEdit) { Error(new IOException(FluffyPakReason)); return false; }
            return true;
        }

        // 2.4.1: undo (optional) runs as its own change and is offered in the status strip until the next change.
        private void ChangeGameRow(string label, Func<ReplaceEngine, string> action, string done) { ChangeGameRow(label, action, done, null); }
        private void ChangeGameRow(string label, Func<ReplaceEngine, string> action, string done, Func<ReplaceEngine, string> undo)
        {
            if (busy || !GameIdle(label.ToLowerInvariant())) return;
            ReplaceEngine engine = Engine();
            Work(label + "…", delegate { return action(engine); }, delegate(string message) { Finished(done, message, undo); });
        }
        private void Finished(string done, string message, Func<ReplaceEngine, string> undo, Func<string> undoBlocker = null)
        {
            if (undo != null) OfferUndo(done.TrimEnd('.'), delegate { ChangeGameRow("Undoing", undo, "Undone: " + done.TrimEnd('.') + "."); }, undoBlocker);
            RefreshInstalled("✓ " + done + (String.IsNullOrEmpty(message) ? "" : " " + message));
        }

        private void ToggleGameRow(GameModRow row) { if (row.Mod == null) return; string id = row.Mod.Id; bool enable = !row.Mod.Enabled; ChangeGameRow(enable ? "Enabling replacement" : "Disabling replacement", delegate(ReplaceEngine e) { return e.SetEnabled(id, enable); }, (enable ? "Enabled " : "Disabled ") + row.Name + ".", delegate(ReplaceEngine e) { return e.SetEnabled(id, !enable); }); }
        // 2.4.1: no confirmation. 1.0.1: no copy kept and no Undo (uninstall means uninstall; the source reinstalls it).
        private void UninstallGameRow(GameModRow row)
        {
            if (row.Fluffy != null) { UninstallFluffyRow(row); return; }
            if (row.Leftover != null) { RemoveLeftoverRow(row); return; }   // 1.0.11
            if (row.Files != null) { RemoveLeftoverFilesRow(row); return; }   // 19 Dec 2026
            if (row.Stage != null) { UninstallStageRow(row); return; }   // 25 Nov 2026
            if (row.Mod == null) return;
            UninstallReplacementIds(new List<string> { row.Mod.Id }, "Uninstalled " + row.Name, "Uninstalling replacement");
        }
        internal static string UninstallQuestion(ReplaceMod mod, string name)
        {
            return "Uninstall '" + name + "'?\n\nIts files leave the game folder and the files it replaced come back (the next mod in the list takes over shared files). The source mod stays in your library."
                + (LoaderCostumePak.IsLoaderMod(mod) ? " Slotsloader's costume pak is removed too, so its extra outfits stop loading." : "");
        }
        private void ReapplyAll() { string game = config.GameRoot; ChangeGameRow("Reapplying replacements", delegate(ReplaceEngine e) { string r = e.Reapply(); UnownedSlotsFlag.Ensure(game); return r; }, "Reapplied all replacements."); }
        // 1.0.22 (the user: "ignore the message ... move the new detected files to unmanaged"): the notice's Keep changes.
        // Shown when a changed file may be kept (a script, a plugin, a game-folder file of a mod; never a natives file
        // or one of Slotsloader's). Every such file changed right now is left as it is and no longer reported; it stays
        // the mod's file. No popup: Undo checks them again. Nothing in the game folder changes, so SF6 may be running.
        internal const string KeepChangesName = "Keep the changed files as they are and stop reporting them";
        private bool CanKeepChangedFiles { get { return gameStatus != null && gameStatus.KeepableChanged.Count > 0; } }
        private void KeepChangedFiles()
        {
            if (busy || !CanKeepChangedFiles) return;
            ReplaceEngine engine = Engine();
            var kept = new List<string>();
            Work("Keeping the changed files…", delegate
            {
                kept.AddRange(engine.KeepAllChanged());
                return kept.Count == 0 ? "" : String.Format(kept.Count == 1 ? "Reapply leaves it alone: {0}." : "Reapply leaves them alone: {0}.", String.Join(", ", kept.Take(3).Select(Path.GetFileName)) + (kept.Count > 3 ? ", …" : ""));
            }, delegate(string message)
            {
                string done = kept.Count == 0 ? "No changed file to keep." : "Kept " + ReplacePlanner.N(kept.Count, "changed file") + ".";
                Finished(done, message, kept.Count == 0 ? (Func<ReplaceEngine, string>)null : delegate(ReplaceEngine e) { e.CheckAgain(kept); return ""; });
            });
        }
        // 2.4.0: SlotsLoader is gone but its costume pak is not (Installed page banner, "Remove it").
        private void RemoveOrphanedCostumePak()
        {
            // 2.4.1: no popup (the click is the consent). The pak is generated: a reinstalled SlotsLoader rebuilds it.
            if (busy) return;
            ChangeGameRow("Removing Slotsloader's costume pak",delegate(ReplaceEngine e) { return e.RemoveOrphanedCostumePak(); }, "Done.");
        }
        // 2.4.1: recoverable (every record is kept), so no popup; Undo puts them all back in order.
        private void RestoreOriginalGameFiles() { RestoreAllWithUndo(); }

        // ---- 2.2.0: files another tool changed never block an uninstall: ask, then run again with the answer.
        private sealed class DriftAttempt { internal string Message; internal DriftException Drift; }
        internal const string DriftCaption = "Game files changed by another tool";
        internal static readonly string[] DriftButtons = { "Restore &original", "&Keep current file", "Cancel" };
        internal DriftChoice LastDriftChoice = DriftChoice.Refuse;   // tests: Refuse = not asked, Ask = cancelled

        internal static string DriftQuestion(DriftException drift)
        {
            var lines = drift.Items.Take(8).Select(i => "• " + i.Text + (i.Kept ? " (kept earlier)" : "")).ToList();
            if (drift.Items.Count > 8) lines.Add("• … " + (drift.Items.Count - 8) + " more");
            return "Another tool changed files the Manager installed:\n\n" + String.Join("\n", lines) +
                "\n\nRestore original: the game's file (or the next mod's copy) comes back; the other tool's file is removed." +
                "\nKeep current file: the other tool's file stays and the Manager stops managing it. The game's original is kept, so Restore original game files can put it back.";
        }
        private DriftChoice AskDrift(DriftException drift)
        {
            if (Program.Headless && ThemedMessageBox.TestResponder == null) return DriftChoice.Ask;
            bool ignored;
            int answer = ThemedMessageBox.Ask(this, DriftQuestion(drift), DriftCaption, MessageBoxIcon.Warning, DriftButtons, 0, null, out ignored);
            return answer == 0 ? DriftChoice.RestoreOriginal : answer == 1 ? DriftChoice.KeepCurrent : DriftChoice.Ask;
        }
        private void ChangeWithDriftChoice(string label, Func<ReplaceEngine, DriftChoice, string> action, string done) { ChangeWithDriftChoice(label, action, done, null); }
        private void ChangeWithDriftChoice(string label, Func<ReplaceEngine, DriftChoice, string> action, string done, Func<ReplaceEngine, string> undo, Func<string> undoBlocker = null, Action after = null)
        {
            if (busy || !GameIdle(label.ToLowerInvariant())) return;
            ReplaceEngine engine = Engine();
            LastDriftChoice = DriftChoice.Refuse;
            Work(label + "…", delegate
            {
                try { return new DriftAttempt { Message = action(engine, DriftChoice.Ask) }; }
                catch (DriftException ex) { return new DriftAttempt { Drift = ex }; }
            }, delegate(DriftAttempt attempt)
            {
                if (attempt.Drift == null) { if (after != null) after(); Finished(done, attempt.Message, undo, undoBlocker); return; }
                DriftChoice choice = AskDrift(attempt.Drift);
                LastDriftChoice = choice;
                if (choice == DriftChoice.Ask) { SetPageStatus(currentPage, "Cancelled: nothing changed. " + attempt.Drift.Items[0].Text + ".", Palette.Accent); return; }
                ReplaceEngine again = Engine();
                Work(label + "…", delegate { return action(again, choice); }, delegate(string message) { if (after != null) after(); Finished(done, message, undo, undoBlocker); });
            });
        }

        // ---- 2.2.0: Fluffy's installs, uninstalled from here (one-way: this app never writes its own installs into Fluffy).
        internal string FluffyUninstallBlocker(FluffyMod mod)
        {
            if (mod == null) return "Not installed by an external mod manager.";
            if (busy) return "Wait for the current task to finish.";
            if (mod.UninstallBlocker != null) return mod.UninstallBlocker;
            if (fluffyRunning) return ReplaceEngine.FluffyRunningReason;
            if (gameRunning) return "Close SF6 first: game files can't change while it runs.";
            return null;
        }
        private void UninstallFluffyRow(GameModRow row)
        {
            if (row == null || row.Fluffy == null || busy) return;
            string blocker = FluffyUninstallBlocker(row.Fluffy);
            // 2.4.1: the reason inline only; no confirmation (a copy is kept and Undo restores it).
            if (blocker != null) { SetPageStatus(currentPage, blocker, Palette.Accent); return; }
            string root = row.Fluffy.Root, section = row.Fluffy.Section, name = row.Name;
            ReplaceEngine engine = Engine(); string kept = null;
            Work("Uninstalling " + name + "…", delegate { string folder; string m = engine.UninstallFluffy(root, section, out folder); kept = folder; return m; }, delegate(string message)
            {
                if (kept != null) OfferUndo("Uninstalled " + name, delegate { ReplaceEngine again = Engine(); Work("Restoring " + name + "…", delegate { return again.RestoreFluffyRemoved(kept); }, delegate(string m) { RefreshInstalled("✓ Undone: " + name + " is back in the external mod manager."); }); });
                RefreshInstalled("✓ " + message);
            });
        }

        // Library entries that are the source of a Fluffy install: <Fluffy>\Games\SF6\Mods\<section or name>[.zip/.7z/.rar].
        internal static bool FluffySourceMatches(FluffyMod mod, string sourcePath)
        {
            if (mod == null || String.IsNullOrWhiteSpace(sourcePath)) return false;
            try
            {
                string full = Path.GetFullPath(sourcePath).TrimEnd('\\');
                if (!String.Equals(Path.GetDirectoryName(full), Path.Combine(Path.GetFullPath(mod.Root).TrimEnd('\\'), "Mods"), StringComparison.OrdinalIgnoreCase)) return false;
                string name = Path.GetFileName(full), ext = Path.GetExtension(full).ToLowerInvariant();
                if (ext == ".zip" || ext == ".7z" || ext == ".rar") name = Path.GetFileNameWithoutExtension(full);
                return String.Equals(name, mod.Section, StringComparison.OrdinalIgnoreCase) || String.Equals(name, mod.Name, StringComparison.OrdinalIgnoreCase);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }
        private List<GameModRow> LinkedFluffy(string sourcePath) { return gameRows.Where(r => r.Fluffy != null && FluffySourceMatches(r.Fluffy, sourcePath)).ToList(); }
        private void PopulateFluffyUninstall(ToolStripMenuItem action, string sourcePath)
        {
            List<GameModRow> rows = LinkedFluffy(sourcePath);
            action.Visible = rows.Count > 0; action.Tag = rows.Count > 0 ? rows[0] : null;
            string blocker = rows.Count > 0 ? FluffyUninstallBlocker(rows[0].Fluffy) : null;
            action.Enabled = rows.Count > 0 && blocker == null; action.AccessibleDescription = blocker ?? "";
            action.Text = "Uninstall mod (external manager)" + (blocker == null || rows.Count == 0 ? "" : rows[0].Fluffy.UninstallBlocker != null ? " (uninstall it there)" : fluffyRunning ? " (close the external mod manager first)" : gameRunning ? " (close SF6 first)" : "");
        }

        // installed.ini is watched (FileSystemWatcher, debounced) and its stamp re-checked on activation and every
        // poll, so Fluffy's installs and uninstalls show up on the Installed page right away.
        private FluffyWatcher fluffyWatcher;
        private List<string> fluffyRoots = new List<string>();
        private string fluffyStamp = "";
        private bool fluffyChangePending;
        internal int FluffyRefreshCount;   // tests
        internal static bool FluffyAutoRefresh = true;   // UI checks that edit installed.ini themselves turn the automatic refresh off
        private void WatchFluffy(List<string> roots, string stamp)
        {
            fluffyRoots = roots ?? new List<string>(); fluffyStamp = stamp ?? "";
            string key = FluffyWatcher.Key(fluffyRoots);
            if (fluffyWatcher != null && fluffyWatcher.RootsKey == key && !fluffyWatcher.NeedsRestart) return;   // 2.4.2: a root that appeared or a failed watcher starts over
            if (fluffyWatcher != null) fluffyWatcher.Dispose();
            fluffyWatcher = null;
            if (fluffyRoots.Count == 0) return;
            fluffyWatcher = new FluffyWatcher(fluffyRoots, 250);
            fluffyWatcher.Changed += delegate { try { if (!IsDisposed && IsHandleCreated) BeginInvoke((MethodInvoker)FluffyChanged); } catch (InvalidOperationException) { } };
        }
        private void CheckFluffyStamp()
        {
            if (!FluffyAutoRefresh) return;
            if (fluffyChangePending && !busy) { FluffyChanged(); return; }
            if (fluffyWatcher != null && fluffyWatcher.NeedsRestart) WatchFluffy(fluffyRoots, fluffyStamp);   // 2.4.2
            if (fluffyRoots.Count == 0) return;
            string now; try { now = FluffyInstalls.StampOf(fluffyRoots); } catch (Exception ex) { Program.Log(ex); return; }
            if (now != fluffyStamp) FluffyChanged();
        }
        private void FluffyChanged()
        {
            if (IsDisposed || !FluffyAutoRefresh) return;
            if (busy) { fluffyChangePending = true; return; }
            fluffyChangePending = false;
            try { fluffyStamp = FluffyInstalls.StampOf(fluffyRoots); } catch (Exception ex) { Program.Log(ex); }
            FluffyRefreshCount++;
            CheckToolStamp();   // 1.0.10: REFramework's owner may have changed (the notice offers its update or points there)
            RefreshInstalled("External mod manager's mods changed · list updated");
        }
        private void EditGameRow(GameModRow row)
        {
            if (row.Mod == null || (!File.Exists(row.Mod.SourcePath) && !Directory.Exists(row.Mod.SourcePath))) { Error(new FileNotFoundException("The mod's source file or folder is gone: " +(row.Mod == null ? "" : row.Mod.SourcePath))); return; }
            // 4 Dec 2026 (the user: "we can manage options of extra mods from the install tab. But we can't do that for the
            // replacement mods. It just takes you to the library instead. Ideally, we can just reuse the menu"): the extra
            // outfits' Options window, here. Shift+click, Slotsloader itself, a record an ordered preset placed and a record
            // of only some parts of its options (a recipe layer) open the Mod library as before.
            ReplaceMod m = row.Mod;
            bool library = (ModifierKeys & Keys.Shift) == Keys.Shift || Program.Headless || LoaderCostumePak.IsLoaderMod(m) || m.PresetLayer || (m.OnlyParts != null && m.OnlyParts.Count > 0);
            if (!library) { QuickEditReplacementOptions(row); return; }
            ShowPage(libraryPage);
            LoadPackage(new LibraryEntry { SourcePath = row.Mod.SourcePath, Name = row.Name }, null, row.Mod);
        }
        private static string ReplacementOptionRules(ModPackage package, List<string> ids)
        {
            CompositionPlan plan = Composer.Plan(package, ids, true);
            return plan.CanInstall ? null : String.Join(" ", plan.Errors.DefaultIfEmpty("Tick an option that has files."));
        }
        // 4 Dec 2026: a record reinstalled from the Installed page (new id) is selected again once its row is listed.
        internal string SelectGameRowAfterRefresh;
        // Save reinstalls the record with the ticked options. An options switch goes to the top of the list as every
        // switch does (1.0.18, the user: "mods that are enabled last overwrite others"); Undo puts the earlier options
        // back in the earlier place.
        internal void QuickEditReplacementOptions(GameModRow row)
        {
            ReplaceMod mod = row.Mod;
            string source = mod.SourcePath, sevenZip = config.SevenZipPath, name = mod.Name, id = mod.Id;
            ModPackage opened;
            Cursor previous = Cursor; Cursor = Cursors.WaitCursor;
            try { opened = Offered(PackageReader.Load(source, sevenZip, false)); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); SetPageStatus(installedPage, "Couldn't read " + ModNameOf(source) + ": " + ex.Message, Palette.Red); return; }
            finally { Cursor = previous; }
            List<string> saved = (mod.SelectedIds ?? new List<string>()).ToList(), dropped;
            if (opened.Suite != null) saved = ModSuite.Restored(opened, saved);
            List<string> before = saved.Count == 0 ? Composer.DefaultSelection(opened, true) : MapSelection(opened, saved.Select(s => new KeyValuePair<string, string>(s, "")).ToList(), out dropped);
            // Every option with files, also those that go to the game folder (a PAK mod's .pak, a tool's files). When the
            // window can't show all the record has (none listed, or a saved option it can't list), the Mod library opens
            // instead, so a Save never drops an option unseen.
            var optionIds = new HashSet<string>(OptionPickForm.ListedOptions(opened, true).Select(c => c.Id), StringComparer.OrdinalIgnoreCase);
            bool unlisted = before.Any(x => { ModComponent c = opened.Find(x); return c != null && !c.IsDummy && !optionIds.Contains(x); });
            if (optionIds.Count == 0 || unlisted || !before.Any(optionIds.Contains))
            {
                ShowPage(libraryPage);
                LoadPackage(new LibraryEntry { SourcePath = source, Name = row.Name }, null, mod);
                return;
            }
            List<string> picked = OptionPickForm.Choose(this, "Options of " + name, WholeModHint(source, "this mod") + " Save reinstalls it with the ticked ones at the top of the list (the last install wins shared files).", opened, before, sevenZip,
                delegate(List<string> ids) { return ReplacementOptionRules(opened, ids); }, null, before, true);
            if (picked == null) return;
            if (new HashSet<string>(before.Where(optionIds.Contains), StringComparer.OrdinalIgnoreCase).SetEquals(picked)) { SetPageStatus(installedPage, "The options of " + name + " are as they were.", Palette.Muted); return; }
            GameModRow current = gameRows.FirstOrDefault(r => r.Mod != null && String.Equals(r.Mod.Id, id, StringComparison.OrdinalIgnoreCase));
            if (current == null) { SetPageStatus(installedPage, name + " is no longer installed. Refresh the Installed tab.", Palette.Accent); return; }
            string blocker = ReplacementUninstallBlocker(new[] { current });
            if (blocker != null) { SetPageStatus(installedPage, blocker, Palette.Accent); return; }
            if (!GameIdle("change the options of " + name)) return;
            SaveReplacementOptions(id, name, source, before, picked);
        }
        // The Options window's Save (also run by the checks): the record again with `picked`, at the top; Undo puts
        // `before` back in the earlier place.
        internal void SaveReplacementOptions(string id, string name, string source, List<string> before, List<string> picked)
        {
            string sevenZip = config.SevenZipPath;
            ReplaceEngine engine = Engine();
            List<string> order = engine.LoadState().Mods.Select(m => m.Id).ToList();
            Func<string, List<string>, ReplaceMod> put = delegate(string replaceId, List<string> ids)
            {
                ModPackage fresh = Offered(PackageReader.Load(source, sevenZip, false));
                CompositionPlan composition = Composer.Plan(fresh, ids, true);
                if (!composition.CanInstall) throw new IOException("Couldn't change the options of " + name + ": " + String.Join(" ", composition.Errors.DefaultIfEmpty("the selection has no files.")));
                ReplacePlan prepared;
                return ReplacePlanner.PrepareAndInstall(composition, sevenZip, engine, name, false, replaceId, false, out prepared);
            };
            // A reinstall gives the record a new id: the row is selected again by it (SelectGameRowAfterRefresh). An Undo
            // that can't run yet (SF6 running with the PAK method, the external manager's PAK) says why and stays.
            Work("Saving the options of " + name + "…", delegate { return put(id, picked); }, delegate(ReplaceMod changed)
            {
                string newId = changed.Id;
                OfferUndo("Changed the options of " + name, delegate
                {
                    if (busy || !GameIdle("put the options of " + name + " back")) return;
                    Work("Putting the options of " + name + " back…", delegate
                    {
                        ReplaceMod back = put(newId, before);
                        engine.SetOrder(order.Select(x => String.Equals(x, id, StringComparison.OrdinalIgnoreCase) ? back.Id : x).ToList(), new[] { back.Id });   // its earlier place
                        return back;
                    }, delegate(ReplaceMod back) { SelectGameRowAfterRefresh = back.Id; RefreshInstalled("✓ Undone: " + name + " has its earlier options and place."); });
                }, delegate { return ReplacementUninstallBlocker(); });
                SelectGameRowAfterRefresh = newId;
                RefreshInstalled("✓ Changed the options of " + name + " · " + ReplacePlanner.N(changed.Files.Count, "file") + " · now at the top of the list. Restart SF6 to see it.");
            });
        }

        // 2.4.1: the banner's other answer to loose installs with the loader off: convert them to the Fluffy PAK method
        // (the Settings conversion: SF6 closed, Fluffy closed; no popup, Undo switches back). An explicit loose setting
        // returns to Automatic.
        private void UsePakMethod()
        {
            if (busy || !GameIdle("switching to the PAK method")) return;
            string previous;
            try { previous = ReplaceSettings.Load().Method ?? ""; }
            catch (Exception ex) { Error(ex); return; }
            // The explicit loose setting goes back to Automatic only once the conversion has worked.
            ChangeGameRow("Switching to the PAK method", delegate(ReplaceEngine e)
            {
                string message = e.SwitchMethod(ReplaceMethods.Pak);
                if (previous == ReplaceMethods.Loose) { ReplaceSettings s = ReplaceSettings.Load(); s.Method = ""; s.Save(); }
                return message;
            }, "Replacements now use the PAK method.",
                delegate(ReplaceEngine e) { ReplaceSettings s = ReplaceSettings.Load(); s.Method = previous; s.Save(); return e.SwitchMethod(ReplaceMethods.Loose); });
        }

        // 2.4.1: no popup (the config is backed up first); Undo sets it back.
        private void SetLooseLoader(bool enabled)
        {
            if (busy || !GameIdle("change REFramework's config", false)) return;
            try
            {
                ReplaceEngine engine = Engine();
                LooseLoader.Write(config.GameRoot, LooseLoader.EnabledKey, enabled ? "true" : "false", engine.ConfigBackupDir);
                if (enabled) { replaceSettings = ReplaceSettings.Load(); replaceSettings.LooseLoaderConsent = true; replaceSettings.Save(); }
                LoadReplaceSettingsFields();
                OfferUndo(enabled ? "Loose file loader on" : "Loose file loader off", delegate { SetLooseLoader(!enabled); });
                RefreshInstalled(enabled ? "✓ Loose file loader on" : "✓ Loose file loader off");
            }
            catch (Exception ex) { Error(ex); }
        }

        // ---- Settings: "Game files & replacements" tab
        private Control BuildSettingsTabs(Label subtitle, Control[] generalParts, Panel content)
        {
            settingsGeneralParts = generalParts;
            var row = new Panel { Dock = DockStyle.Top, Height = 34, Padding = new Padding(0, 0, 0, 4) };
            settingsGeneralTab = Button("General", false, 96, delegate { ShowSettingsTab(false); });
            settingsReplaceTab = Button("Game files & replacements", false, 210, delegate { ShowSettingsTab(true); });
            settingsAboutTab = Button("About", false, 84, delegate { ShowAboutTab(); });   // 2.5.9 (MainFormSupport.cs)
            settingsLoaderTab = Button("Slotsloader", false, 110, delegate { ShowLoaderTab(); });   // 13 Nov 2026 (MainFormLoaderTab.cs): the loader's options, and the update settings (no Updates tab any more)
            foreach (FlatButton b in new[] { settingsAboutTab, settingsLoaderTab, settingsReplaceTab, settingsGeneralTab }) { b.Dock = DockStyle.Left; b.Height = 30; b.Font = Palette.Small; b.Navigation = true; row.Controls.Add(b); }
            row.Controls.Add(new Panel { Dock = DockStyle.Left, Width = 10 });
            subtitle.Dock = DockStyle.Fill; subtitle.Padding = new Padding(12, 6, 0, 0);
            row.Controls.Add(subtitle); subtitle.BringToFront(); settingsSubtitle = subtitle;
            settingsReplacePanel = BuildReplaceSettings();
            content.Controls.Add(settingsReplacePanel);
            settingsLoaderPanel = BuildLoaderSettings();
            content.Controls.Add(settingsLoaderPanel);
            settingsAboutPanel = BuildAboutSettings();
            content.Controls.Add(settingsAboutPanel);
            settingsGeneralTab.SetActive(true);
            return row;
        }

        private void ShowSettingsTab(bool replace)
        {
            foreach (Control c in settingsGeneralParts) c.Visible = !replace;
            if (settingsSubtitle != null) settingsSubtitle.Visible = !replace;
            settingsReplacePanel.Visible = replace;
            HideAboutTab();   // 2.5.9
            HideLoaderTab();
            if (replace) { settingsReplacePanel.BringToFront(); LoadReplaceSettingsFieldsSoon(); installSlotsLoaderButton.Text = "Install Slotsloader " + CurrentInstallPin().Version; }
            settingsGeneralTab.SetActive(!replace); settingsReplaceTab.SetActive(replace);
        }

        private Panel BuildReplaceSettings()
        {
            var panel = new Panel { Dock = DockStyle.Fill, Visible = false, Padding = new Padding(0, 4, 0, 0) };
            var columns = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 3, RowCount = 1, Margin = Padding.Empty, Padding = Padding.Empty };
            columns.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 52)); columns.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 24)); columns.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 48));
            var left = new Panel { Dock = DockStyle.Fill, Margin = Padding.Empty }; var right = new Panel { Dock = DockStyle.Fill, Margin = Padding.Empty };
            Action<Panel, Control> add = delegate(Panel host, Control c) { c.Dock = DockStyle.Top; host.Controls.Add(c); c.BringToFront(); };
            // 2.4.0 rhythm: caption, control, its note (Related), buttons, then a Group gap before the next caption.
            Func<string, int, Label> note = delegate(string text, int height) { return new NoteLabel { Text = text, Height = height, ForeColor = Palette.Muted, Font = Palette.Small, Padding = new Padding(0, Rhythm.Related, 0, 0) }; };
            Func<int, FlowLayoutPanel> buttonRow = delegate(int top) { return new FlowLayoutPanel { Height = 32 + top, WrapContents = false, Padding = new Padding(0, top, 0, 0), Margin = Padding.Empty }; };
            add(left, Caption("Replacement method"));
            settingsMethod = Combo(); settingsMethod.Height = 30; settingsMethod.AccessibleName = "Replacement method";
            settingsMethod.Items.AddRange(new object[] { "Automatic (loose file loader if it is on, else PAK method)", "REFramework loose file loader (no PAK edits)", "PAK method (works without REFramework)" });
            add(left, settingsMethod);
            settingsMethodStatus = note("", 52); add(left, settingsMethodStatus);
            var loaderRow = buttonRow(8);
            loaderOnButton = Button("Turn loose file loader on", false, 200, delegate { SetLooseLoader(true); });
            loaderOffButton = Button("Turn it off", false, 110, delegate { SetLooseLoader(false); });
            loaderOffButton.AccessibleName = "Turn the loose file loader off";
            foreach (FlatButton b in new[] { loaderOnButton, loaderOffButton }) { b.Height = 32; b.Font = Palette.Small; b.Margin = new Padding(0, 0, 8, 0); loaderRow.Controls.Add(b); }
            add(left, loaderRow);
            // 2.4.1: no "Ask before installing while the loose file loader is off": the question is gone (Automatic uses the PAK method then).
            // 2.3.0: no "Default install mode" here any more: the library's INSTALL AS remembers the last choice
            // (ReplaceSettings.DefaultMode stays in the file and is used only before a first choice).
            // 1.0.16 (the user): no "Rename the crash reporter while replacements are installed": always done (ReplaceEngine).
            add(left, Rhythm.Gap(Rhythm.Group));
            add(left, Caption("REFramework and Slotsloader"));
            settingsToolStatus = note("", 52); add(left, settingsToolStatus);
            installSlotsLoaderButton = Button("Install Slotsloader " + LoaderRelease.Pin.Version, false, 230, delegate { OfferSlotsLoaderInstall(); }); installSlotsLoaderButton.Height = 32; installSlotsLoaderButton.Font = Palette.Small; installSlotsLoaderButton.Margin = Padding.Empty;
            // 1.0.8: REFramework first (Slotsloader is its plugin); shown while it is missing or out of date.
            installReFrameworkButton = Button("Install " + ReFrameworkRelease.Pin.Label, false, 260, delegate { OfferReFrameworkInstall(); }); installReFrameworkButton.Height = 32; installReFrameworkButton.Font = Palette.Small; installReFrameworkButton.Margin = new Padding(0, 0, 8, 0);
            // 26 Nov 2026: one button for whatever of REFramework, Slotsloader and Native Core is missing (MainFormSetup.cs);
            // while it shows, the single buttons it covers are hidden.
            installAllToolsButton = Button("Install dependencies", true, 200, delegate { RunGameSetup(); }); installAllToolsButton.Name = "installAllToolsButton";
            installAllToolsButton.Height = 32; installAllToolsButton.Font = Palette.Small; installAllToolsButton.Margin = new Padding(0, 0, 8, 0); installAllToolsButton.Visible = false;
            var toolRow = buttonRow(8); toolRow.Controls.Add(installAllToolsButton); toolRow.Controls.Add(installReFrameworkButton); toolRow.Controls.Add(installSlotsLoaderButton); add(left, toolRow);
            // 22 Dec 2026: takes the Manager's Slotsloader and Native Core out again, REFramework stays (MainFormSetup.cs).
            uninstallToolsButton = Button("Uninstall dependencies", false, 200, delegate { UninstallDependencies(); }); uninstallToolsButton.Name = "uninstallToolsButton"; uninstallToolsButton.Danger = true;
            uninstallToolsButton.AccessibleDescription = "Uninstalls Slotsloader and Native Core. REFramework, your mods and your extra outfit files stay.";
            uninstallToolsButton.Height = 32; uninstallToolsButton.Font = Palette.Small; uninstallToolsButton.Margin = Padding.Empty; uninstallToolsButton.Visible = false;
            installSlotsLoaderButton.Margin = new Padding(0, 0, 8, 0); toolRow.Controls.Add(uninstallToolsButton);

            add(right, Caption("Game files"));
            settingsGameFiles = note("", 76); add(right, settingsGameFiles);
            var gameRow = buttonRow(8);
            FlatButton reapply = Button("Reapply all", false, 100, delegate { ReapplyAll(); });   // 1.0.18: 120 to 100, room for a third button at 1110 wide
            FlatButton restore = Button("Restore original game files", false, 220, delegate { RestoreOriginalGameFiles(); }); restore.Danger = true;
            // 1.0.18: Turn outfit mods off (MainFormModsOff.cs) shares the row: the column has no height to spare at 640.
            foreach (FlatButton b in new[] { reapply, restore, BuildModsOffButton() }) { b.Height = 32; b.Font = Palette.Small; b.Margin = new Padding(0, 0, 8, 0); gameRow.Controls.Add(b); }
            add(right, gameRow);
            add(right, Rhythm.Gap(Rhythm.Group));
            add(right, Caption("Replacement store"));
            // 1.0.11 (the user): what the store is, under its caption like Mod libraries; gives way on short windows.
            var storeHint = new Label { UseMnemonic = false, Name = "settingsStoreNote", Text = "Archives supply active files. Disabled, overridden and repaired files stay here.", ForeColor = Palette.Muted, Font = Palette.Small, Height = 20 + Rhythm.Related, Margin = Padding.Empty, AutoEllipsis = true };
            add(right, storeHint);
            right.Resize += delegate { storeHint.Visible = right.Height >= right.Controls.Cast<Control>().Where(c => c != storeHint && (c != reclaimSpaceRow || reclaimShown)).Sum(c => c.Height) + storeHint.Height; };
            var storeRow = new TableLayoutPanel { Height = 32, ColumnCount = 3, RowCount = 1, Margin = Padding.Empty };
            storeRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100)); storeRow.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 108)); storeRow.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 92)); storeRow.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            settingsStore = TextField(); settingsStore.Dock = DockStyle.Fill; settingsStore.Margin = new Padding(0, 0, 8, 0); settingsStore.AccessibleName = "Replacement store folder"; settingsStore.PlaceholderText = "Default: Data\\replace-store";
            FlatButton browse = Button("Browse", false, 100, delegate { using (var d = new FolderBrowserDialog { Description = Lang.T("Choose a folder for the replacement store") }) if (d.ShowDialog(this) == DialogResult.OK) settingsStore.Text = d.SelectedPath; });
            browse.Dock = DockStyle.Fill; browse.Margin = new Padding(0, 0, 8, 0); browse.Font = Palette.Small;
            FlatButton save = Button("Save", true, 84, delegate { SaveReplacePreferences(); }); save.Dock = DockStyle.Fill; save.Margin = Padding.Empty; save.Font = Palette.Small;
            save.AccessibleName = "Save the replacement store folder";
            storeRow.Controls.Add(settingsStore, 0, 0); storeRow.Controls.Add(browse, 1, 0); storeRow.Controls.Add(save, 2, 0);
            add(right, storeRow);
            settingsStoreStatus = note("", 52); add(right, settingsStoreStatus);
            // 1.0.15: its own row under the store's status (only while older installs hold full copies), so the folder
            // field keeps its width.
            var reclaimRow = buttonRow(0); reclaimRow.Name = "reclaimSpaceRow"; reclaimRow.Visible = false;
            reclaimSpaceButton = Button("Reclaim space", false, 150, delegate { ConfirmReclaimSpace(); });
            reclaimSpaceButton.Margin = Padding.Empty; reclaimSpaceButton.Height = 32; reclaimSpaceButton.Font = Palette.Small;
            reclaimRow.Controls.Add(reclaimSpaceButton); reclaimSpaceRow = reclaimRow;
            add(right, reclaimRow);
            add(right, Rhythm.Gap(Rhythm.Group));
            add(right, Caption("External mod manager"));
            settingsFluffyStatus = note("", 52); add(right, settingsFluffyStatus);
            var fluffyRow = buttonRow(8);
            FlatButton import = Button("Import external preset (.prt)", false, 190, delegate { ImportFluffyPreset(); });
            // 1.0.15: moves that manager's active mods here (MigrationForm); "Resume migration" while a plan is saved.
            // Linux: not offered, since the external manager itself runs there only through workarounds.
            migrateModsButton = Button("Migrate installed mods", false, 180, ShowMigration);
            migrateModsButton.Visible = MigrationOffered;
            foreach (FlatButton b in MigrationOffered ? new[] { import, migrateModsButton } : new[] { import }) { b.Height = 32; b.Font = Palette.Small; b.Margin = new Padding(0, 0, 8, 6); fluffyRow.Controls.Add(b); }
            // The two buttons wrap onto a second line in a narrow column.
            fluffyRow.WrapContents = true; fluffyRow.AutoSize = true; fluffyRow.AutoSizeMode = AutoSizeMode.GrowAndShrink;
            add(right, fluffyRow);
            columns.Controls.Add(left, 0, 0); columns.Controls.Add(right, 2, 0);
            panel.Controls.Add(columns);
            settingsMethod.SelectedIndexChanged += delegate { if (!loadingReplaceSettings) SaveReplacePreferences(); };
            return panel;
        }

        // 3 Dec 2026 (the user: "on first start, as i tab between menus its not smooth and theres delay ... we should fix it
        // for all tabs"): what the tab shows is read in two steps. ReadReplaceView only reads the disk (the install record
        // and the removed copies took about 60 ms each on the user's game, more on a cold start), ApplyReplaceView fills the
        // controls. A page or tab switch reads on a worker thread and fills the tab when done (LoadReplaceSettingsFieldsSoon);
        // every other caller, and the checks, still do both at once here.
        private void LoadReplaceSettingsFields()
        {
            if (settingsMethod == null) return;
            ++replaceViewTurn;   // a background read still running is out of date now
            ApplyReplaceView(ReadReplaceView());
        }
        private int replaceViewTurn;
        private void LoadReplaceSettingsFieldsSoon()
        {
            if (settingsMethod == null) return;
            if (!BackgroundTabLoads) { LoadReplaceSettingsFields(); return; }
            int turn = ++replaceViewTurn;
            System.Threading.ThreadPool.QueueUserWorkItem(delegate
            {
                ReplaceView view;
                try { view = ReadReplaceView(); }
                catch (Exception ex) { view = new ReplaceView { Error = ex }; }   // never out of the worker thread
                try { BeginInvoke((MethodInvoker)delegate { if (turn == replaceViewTurn && !IsDisposed && SettingsReplaceShown) ApplyReplaceView(view); }); }
                catch (InvalidOperationException) { }   // the window closed meanwhile
            });
        }
        // Off the UI thread on a switch: reads only (the disk, config and fields that are not controls)
        internal static bool BackgroundTabLoads = !Program.Headless;

        private sealed class ReplaceView
        {
            internal Exception Error;
            internal string ToolStamp, StateError, LoaderDetail, Current = "", GameFiles, StoreStatus;
            internal ReplaceSettings Settings;
            internal ReplaceState State;
            internal bool Reclaim, Converts, Parked, TakeOver, PendingMigration;
            internal LooseLoaderState Loader;
            internal FluffyInstalls Fluffy;
            internal ToolStatus Tools;
            internal SetupNeeds Needs;
            internal int Presets;
        }
        private ReplaceView ReadReplaceView()
        {
            var v = new ReplaceView();
            v.ToolStamp = ToolStampNow();   // 1.0.16 (CheckToolStamp)
            try
            {
                v.Settings = ReplaceSettings.Load();
                AppConfig cfg = config; ReplaceSettings rs = v.Settings;
                var engine = new ReplaceEngine(cfg.GameRoot, AppConfig.DataDir, rs) { SourceConfig = cfg };
                engine.FluffyProvider = delegate { return FluffyInstalls.Load(FluffyInstalls.DetectRoots(cfg.Libraries, rs.FluffyRoots)); };
                ReplaceState state = null;
                try { state = engine.LoadState(); } catch (Exception ex) { v.StateError = ex.Message; }
                v.State = state;
                v.Reclaim = engine.CanReclaimArchiveStore(state);
                string detail; v.Loader = LooseLoader.State(cfg.GameRoot, out detail); v.LoaderDetail = detail;
                v.Current = state == null ? "" : ReplaceMethods.Label(engine.CurrentMethod(state));
                v.Converts = state != null && state.Mods.Count > 0 && engine.DesiredMethod() != engine.CurrentMethod(state);
                v.Fluffy = engine.Fluffy();
                v.Tools = ToolStatus.Detect(cfg.GameRoot, v.Fluffy);
                // 1.0.18: while outfit mods are off, the Manager's own Slotsloader is only switched off: no second install.
                v.Parked = state != null && state.ModsOff != null && state.ModsOff.LoaderId.Length > 0;
                // 1.0.19: a Slotsloader installed outside the Manager can be taken over (installed again through it).
                v.TakeOver = (!v.Tools.SlotsLoader || (state != null && InstalledLoader.Record(state) == null)) && !v.Parked;
                v.Needs = GameSetup.WithSevenZip(GameSetup.Needs(v.Tools, state, v.Fluffy, UpdateCheck.CoreInstallPin(UpdateSettings.Load())), cfg.SevenZipPath);
                if (state != null)
                {
                    string pak = "Base PAK: not found";
                    string basePath = Path.Combine(cfg.GameRoot, "re_chunk_000.pak");
                    if (File.Exists(basePath)) { PakIndex p = GamePaks.Cached(basePath); pak = "Base PAK: " + ReplacePlanner.N(p.Count, "entry") + ", " + p.CountZeroed() + " invalidated"; }
                    int backups = Directory.Exists(engine.PakBackupDir) ? Directory.GetFiles(engine.PakBackupDir, "*.toc").Length : 0;
                    v.GameFiles = ReplacePlanner.ReplacementsAndToolMods(state.Mods.Count) + " (" + state.Mods.Count(m => m.Enabled) + " enabled) · " + ReplacePlanner.N(state.Deployed.Count, "file") + " deployed · " + ReplacePlanner.N(state.Deployed.Sum(d => d.Zeroed.Count), "PAK entry") + " held" + Environment.NewLine + pak + " · " + ReplacePlanner.N(backups, "TOC backup") + " kept" + Environment.NewLine + v.Tools.CrashReporterState;
                    // 2.4.2: installed copies and the removed copies (Undo, Recovery) with their keep rule; "(freed on
                    // uninstall)" was wrong since 2.0.1 (an uninstall keeps a copy in .removed).
                    string store = engine.StoreRoot(state);
                    v.StoreStatus = StoreStatusText(InstalledStoreBytes(store), state.Mods.Count, engine.ListRemoved(), store);
                }
                v.PendingMigration = File.Exists(ModMigration.Pending(engine));
                v.Presets = FluffyPresets.PresetFiles(v.Fluffy.Roots).Count;
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; v.Error = ex; }
            return v;
        }
        private void ApplyReplaceView(ReplaceView v)
        {
            settingsToolStamp = v.ToolStamp;
            loadingReplaceSettings = true;
            try
            {
                if (v.Error != null) throw v.Error;
                // read again here, not the worker's copy: a Method or Store change made while it read is kept (review)
                replaceSettings = ReplaceSettings.Load();
                settingsMethod.SelectedIndex = replaceSettings.Method == ReplaceMethods.Loose ? 1 : replaceSettings.Method == ReplaceMethods.Pak ? 2 : 0;
                settingsStore.Text = replaceSettings.StoreLocation ?? "";
                if (v.StateError != null) settingsGameFiles.Text = v.StateError;
                reclaimShown = v.Reclaim; reclaimSpaceRow.Visible = reclaimShown;
                settingsMethodStatus.Text = "In use: " + v.Current + (v.Converts ? " · changing it converts installed replacements" : "") + Environment.NewLine + v.LoaderDetail;
                settingsMethodStatus.ForeColor = v.Loader == LooseLoaderState.Unreadable ? Palette.Red : Palette.Muted;
                loaderOnButton.Enabled = v.Loader == LooseLoaderState.Disabled; loaderOffButton.Enabled = v.Loader == LooseLoaderState.Enabled;
                ToolStatus tools = v.Tools;
                settingsToolStatus.Text = tools.ReFrameworkDetail + Environment.NewLine + tools.SlotsLoaderDetail + " · " + tools.NativeCoreDetail;
                settingsToolStatus.ForeColor = tools.SlotsLoader && !tools.ReFrameworkOffer && tools.ReFramework && tools.NativeCore && !v.Needs.SevenZip ? Palette.Muted : Palette.Accent;
                installSlotsLoaderButton.Enabled = v.TakeOver;
                if (v.Parked) settingsToolStatus.Text = tools.ReFrameworkDetail + Environment.NewLine + "Slotsloader is switched off with the outfit mods.";
                if (v.Needs.SevenZip) settingsToolStatus.Text += " · no 7-Zip for RAR and 7Z mods";
                installReFrameworkButton.Visible = tools.ReFrameworkOffer;
                installReFrameworkButton.Text = (tools.ReFrameworkFile ? "Update to " : "Install ") + ReFrameworkRelease.Pin.Label;
                // 26 Nov 2026: anything missing: the one button for it all, in place of the single ones it covers (those
                // stay for what it doesn't do: taking over a Slotsloader installed by hand).
                SetupNeeds needs = v.Needs;
                bool all = needs.Any;
                installAllToolsButton.Visible = all;
                if (all)
                {
                    installAllToolsButton.Text = SetupButtonText(needs);
                    installAllToolsButton.Width = TextRenderer.MeasureText(installAllToolsButton.Text, installAllToolsButton.Font, Size.Empty, TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine).Width + Px(48);
                    if (needs.ReFramework) installReFrameworkButton.Visible = false;
                }
                // An installed Slotsloader's greyed Install button makes room for the uninstall button; three don't fit.
                bool canUninstall = DependencyRecords.Of(tools, v.State).Any, installLoader = !(all && needs.Loader) && (v.TakeOver || !canUninstall);
                installSlotsLoaderButton.Visible = installLoader;
                uninstallToolsButton.Visible = canUninstall && !((all || tools.ReFrameworkOffer) && installLoader);
                if (v.State != null) { settingsGameFiles.Text = v.GameFiles; settingsStoreStatus.Text = v.StoreStatus; }
                migrateModsButton.Text = v.PendingMigration ? "Resume migration" : "Migrate installed mods";
                migrateModsButton.Enabled = v.PendingMigration || v.Fluffy.Mods.Count > 0;
                settingsFluffyStatus.Text = ReplacePlanner.N(v.Fluffy.Mods.Count, "mod") + " installed by an external mod manager (protected) · " + (fluffyRunning ? "it is running" : "it is closed") + " · " + ReplacePlanner.N(v.Presets, "preset") + (v.Fluffy.Roots.Count == 0 ? Environment.NewLine + "No external mod manager found next to your libraries." : String.Concat(v.Fluffy.Roots.Select(r => Environment.NewLine + r)));
            }
            catch (Exception ex) { Program.Log(ex); settingsGameFiles.Text = ex.Message; }
            finally { loadingReplaceSettings = false; }
        }
        // Reclaim space deletes stored copies the mod archives still hold: after it, repairing those files needs the
        // archives, so the user decides (no Undo).
        private void ConfirmReclaimSpace()
        {
            if (busy) return;
            ReplaceEngine target = Engine();
            long bytes = 0;
            try { bytes = target.ReclaimableBytes(target.LoadState()); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            bool ignored;
            int choice = ThemedMessageBox.Ask(this, "This deletes the stored copies of installed replacement files that their mod archives still hold" +
                (bytes > 0 ? " (up to " + Utilities.FriendlyBytes(bytes) + ")" : "") + ". Each file is checked against its archive first, and copies of disabled, overridden or repaired files stay.\r\n\r\n" +
                "Afterwards, if a game file of one of these mods is changed or deleted, repairing it needs the mod's archive in your Mod libraries.",
                "Reclaim space", MessageBoxIcon.Question, new[] { "Reclaim space", "Cancel" }, 1, null, out ignored);
            if (choice != 0) return;
            Work("Verifying installed files against the mod archives…", target.CompactArchiveStore,
                delegate(string message) { LoadReplaceSettingsFields(); SetPageStatus(settingsPage, message, Palette.Green); });
        }

        private void SaveReplacePreferences()
        {
            try
            {
                // 2.1.0 fix: Engine() reloads replaceSettings, so it runs before the edits (it used to run after
                // them and the reloaded, unchanged copy was saved: method, default mode and crash-reporter
                // changes made in Settings were lost).
                ReplaceEngine engine = Engine();
                ReplaceState state = engine.LoadState();
                replaceSettings = ReplaceSettings.Load();
                string method = settingsMethod.SelectedIndex == 1 ? ReplaceMethods.Loose : settingsMethod.SelectedIndex == 2 ? ReplaceMethods.Pak : "";
                bool methodChanged = method != replaceSettings.Method;
                string previousMethod = replaceSettings.Method ?? "";
                replaceSettings.Method = method;
                string store = settingsStore.Text.Trim();
                if (!String.Equals(store, replaceSettings.StoreLocation ?? "", StringComparison.OrdinalIgnoreCase))
                {
                    if (state.Mods.Count > 0) throw new IOException("Uninstall the installed replacements before moving the replacement store.");
                    if (store.Length > 0 && !Directory.Exists(store)) throw new IOException("Replacement store folder not found: " + store);
                    replaceSettings.StoreLocation = store;
                }
                replaceSettings.Save();
                if (methodChanged && (state.Mods.Count > 0 || state.Deployed.Count > 0))
                {
                    engine = Engine(); string target = engine.DesiredMethod();
                    // 2.4.1: the choice in Settings is the consent: convert at once; Undo converts back.
                    string from = engine.CurrentMethod(state), previousSetting = previousMethod;
                    if (target != from)
                    {
                        if (target == ReplaceMethods.Loose && !EnsureLooseLoader(new ReplaceEngine(config.GameRoot, AppConfig.DataDir, new ReplaceSettings { Method = ReplaceMethods.Loose }), state.Mods.Any(m => m.Enabled && m.Files.Any(f => f.Path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase))))) { LoadReplaceSettingsFields(); return; }
                        ChangeGameRow("Switching the replacement method", delegate(ReplaceEngine e) { return e.SwitchMethod(target); }, "Replacements now use the " + ReplaceMethods.Label(target) + ".",
                            delegate(ReplaceEngine e) { ReplaceSettings s = ReplaceSettings.Load(); s.Method = previousSetting; s.Save(); return e.SwitchMethod(from); });
                    }
                }
                LoadReplaceSettingsFields(); UpdateModeUi();
                if (IsReplaceMode && package != null) RequestReview(ReviewDelay);
            }
            catch (Exception ex) { Error(ex); LoadReplaceSettingsFields(); }
        }

        private void ShowMigration()
        {
            if (busy) return;
            using (var dialog = new MigrationForm(Engine(), library.ToList(), config.SevenZipPath))
            {
                // The user uninstalls in the other manager while this waits: its installed.ini changes must not start a
                // refresh here, whose journal recovery could run during the migration's own import. They wait for the close.
                bool view;
                busy = true;
                try { view = dialog.ShowDialog(this) == DialogResult.OK; }
                finally { busy = false; }
                RunWaitingReload();
                string folder = dialog.LibraryFolder;
                if (dialog.Completed && Directory.Exists(folder) && !config.Libraries.Contains(folder,StringComparer.OrdinalIgnoreCase))
                {
                    config.Libraries.Add(folder); config.Save(); LoadSettingsFields(); RefreshLibrary();
                }
                if (view) ShowPage(installedPage);
            }
            LoadReplaceSettingsFields();
            RefreshInstalled();
        }

        private void ImportFluffyPreset()
        {
            if (busy) return;
            ReplaceEngine engine = Engine();
            string file;
            using (var d = new OpenFileDialog { Title = Lang.T("Import external preset (.prt)"), Filter = Lang.Filter("Presets (.prt)|*.prt|All files|*.*") })
            {
                string dir = FluffyPresets.PresetFiles(engine.Fluffy().Roots).Select(Path.GetDirectoryName).FirstOrDefault();
                if (dir != null) d.InitialDirectory = dir;
                if (d.ShowDialog(this) != DialogResult.OK) return;
                file = d.FileName;
            }
            List<LibraryEntry> entries = library; string sevenZip = config.SevenZipPath;
            // One row per preset entry, so each entry can be left out (PresetInstaller groups an archive's rows itself).
            Work("Matching the preset to your libraries…", delegate { return FluffyPresets.Map(FluffyPresets.Parse(File.ReadAllText(file)), entries, sevenZip); }, delegate(List<PresetMapping> mappings)
            {
                if (FluffyPresetForm.Review(this, Path.GetFileNameWithoutExtension(file), mappings))
                {
                    AppConfig cfg = config;
                    if (mappings.Any(m => m.Include && m.Entry != null && m.Mode == InstallModes.Replace && (m.Kind != "Tool")) && !EnsureLooseLoader(engine, true)) return;
                    Work("Installing the preset…", delegate { return PresetInstaller.Install(cfg, engine, mappings.Where(m => m.Include && m.Entry != null).ToList()); }, delegate(string summary) { RefreshInstalled(summary); });
                }
            });
        }
    }
}
