using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // The window's Assistant tab and its Settings card (only in a build.ps1 -Assistant build; MainFormAssistantHooks.cs).
    internal sealed partial class MainForm
    {
        private AssistantPage assistantPage;
        private FlatButton navAssistant;
        private PaddedTextField settingsApiKey;
        private Label settingsKeyStatus, settingsClaudeStatus;
        private FlatButton saveKeyButton, removeKeyButton, testKeyButton;
        private ComboBox settingsModel, settingsEffort;
        private CheckBox settingsAutoApply;
        private bool loadingClaudeSettings;
        // 2.4.1: Settings → General → "Show Assistant tab". The page is built the first time it is shown while the
        // tab is on; until then no conversation, tools or knowledge pack exist. The settings and key store are
        // the window's, so the Settings card works without the page.
        private AssistantSettings assistantSettings;
        private AssistantKeyStore assistantKeys;
        private bool assistantTabShown;
        private CheckBox settingsShowAssistant;
        private readonly List<Control> claudeDetails = new List<Control>(), claudeRows = new List<Control>();
        private ToolStripItem assistantShortcutItem;

        partial void StartAssistant()
        {
            assistantSettings = AssistantSettings.Load(AppConfig.DataDir); assistantKeys = new AssistantKeyStore(AppConfig.DataDir);
            assistantTabShown = AssistantSettings.ResolveShowTab(AppConfig.DataDir, assistantSettings);
            BundleEditorForm.Refiner = delegate(BundleEditorForm editor) { editor.AssistantShown = assistantTabShown; editor.AssistantKeys = assistantKeys; editor.AssistantOptions = assistantSettings; };
        }
        // 2.4.1: a saved Assistant view opens Mod library while the tab is hidden.
        partial void RestoreAssistant(string savedPage) { if (savedPage == "Assistant" && assistantTabShown) ShowPage(EnsureAssistantPage()); }
        partial void AddAssistantTab(FlowLayoutPanel tabs, ContextMenuStrip menu, ToolStripMenuItem shortcuts)
        {
            navAssistant = Button("Assistant", false, 108, delegate { ShowAssistant(); });
            navAssistant.Height = 36; navAssistant.Margin = new Padding(0, 0, 6, 0); navAssistant.Navigation = true;
            tabs.Controls.Add(navAssistant); tabs.Controls.SetChildIndex(navAssistant, 2);
            foreach (ToolStripItem entry in shortcuts.DropDownItems) { var item = entry.Tag as ShortcutInfo; if (item != null && item.Action == ShortcutAction.AssistantPage) assistantShortcutItem = entry; }
            menu.Opening += delegate { if (assistantShortcutItem != null) assistantShortcutItem.Visible = assistantTabShown; };
        }
        partial void AddAssistantSettings(List<Control> general) { general.Add(new Panel { Dock = DockStyle.Right, Width = 24 }); general.Add(BuildClaudeSettings()); }
        partial void AssistantShown(Panel page)
        {
            if (assistantPage != null) assistantPage.Visible = page == assistantPage;
            if (navAssistant != null) navAssistant.SetActive(assistantPage != null && page == assistantPage);
            if (assistantPage != null && page == assistantPage) { lastMainPage = "Assistant"; QueueViewSave(); }
        }
        partial void AssistantLaidOut(Panel page, ref bool complete) { if (assistantPage != null && page == assistantPage) complete = assistantPage.Split.Width >= Px(732); }
        partial void AssistantStatus(Panel page, ref string text)
        {
            if (assistantPage != null && page == assistantPage) text = assistantPage.Running ? "The Assistant is working…" : "Describe what you want · the Assistant's changes wait in the Plan for approval";
        }
        partial void AssistantButtons() { if (assistantPage != null) assistantPage.UpdateButtons(); }
        partial void AssistantLibraryChanged() { if (assistantPage != null) assistantPage.LibraryChanged(); }
        partial void AssistantDpi() { settingsApiKey.LayoutEditor(); if (assistantPage != null) assistantPage.ApplyDpi(); }
        partial void AssistantShutdown() { if (assistantPage != null) assistantPage.Shutdown(); }

        private AssistantPage BuildAssistantPage()
        {
            var host = new AssistantPageHost
            {
                Config = config,
                Library = delegate { return library.Count > 0 ? library : null; },
                OutfitsChanged = delegate { if (!busy && !IsDisposed) RefreshInstalled(); },
                Status = delegate(string text, Color color) { SetPageStatus(assistantPage, text, color); },
                HostBusy = delegate { return busy; },
                BeginWork = BeginExternalWork,
                ReportProgress = ReportExternalProgress,
                EndWork = EndExternalWork,
                OpenSettings = delegate { RunShortcut(ShortcutAction.SettingsPage); },
                Saved = assistantSettings,
                KeyStore = assistantKeys
            };
            return new AssistantPage(host);
        }

        // 2.4.1: the page is built on its first show. It was not there when the form scaled its pages in the
        // constructor, so it gets the window's DPI scale and the dark theme here.
        private AssistantPage EnsureAssistantPage()
        {
            if (assistantPage != null) return assistantPage;
            AssistantPage page = BuildAssistantPage();
            page.Visible = false;
            if (dpiLayoutReady && DeviceDpi != 96) page.Scale(new SizeF(DeviceDpi / 96F, DeviceDpi / 96F));
            DarkTheme.Apply(page);
            pagesPanel.Controls.Add(page);
            assistantPage = page;
            return page;
        }

        private void ShowAssistant()
        {
            if (!assistantTabShown) return;   // 2.4.1: the tab is off in Settings: no page, no requests
            AssistantPage page = EnsureAssistantPage();
            ShowPage(page);
            page.UpdateEmptyState();
            if (!Program.Headless && !page.Running) page.Prompt.Editor.Focus();
        }

        // 2.4.1: Settings → General → "Show Assistant tab" takes effect at once. While it is off the saved key and
        // the Assistant's settings stay stored; turning it on brings the tab and the whole card back.
        private void SetAssistantTabShown(bool show, bool save)
        {
            if (show == assistantTabShown) return;
            assistantTabShown = show; assistantSettings.ShowTab = show;
            if (save)
            {
                try { AssistantSettings.SaveShowTab(AppConfig.DataDir, show); }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); SetPageStatus(settingsPage, "Couldn't save the Assistant tab option: " + ex.Message, Palette.Red); }
            }
            ApplyAssistantTab();
            if (show) ShowKeyStatus();
        }

        // The header tab, the Settings card rows below the option, and leaving the Assistant when it is turned off.
        partial void ApplyAssistantTab()
        {
            navAssistant.Visible = assistantTabShown;
            foreach (Control row in claudeDetails) row.Visible = assistantTabShown;
            // A row whose window is created only now is re-indexed to its native z-order, which reverses the
            // docking: put the rows back in their order (each added row goes to the front, as when built).
            if (claudeRows.Count > 0)
            {
                Control card = claudeRows[0].Parent; card.SuspendLayout();
                try { foreach (Control row in claudeRows) row.BringToFront(); } finally { card.ResumeLayout(true); }
            }
            if (settingsShowAssistant != null && settingsShowAssistant.Checked != assistantTabShown)
            {
                bool loading = loadingClaudeSettings; loadingClaudeSettings = true;
                try { settingsShowAssistant.Checked = assistantTabShown; } finally { loadingClaudeSettings = loading; }
            }
            if (assistantTabShown) return;
            if (assistantPage != null && assistantPage.Running) assistantPage.Stop();
            if (assistantPage != null && currentPage == assistantPage) ShowPage(libraryPage);
            if (lastMainPage == "Assistant") { lastMainPage = "Library"; QueueViewSave(); }
        }

        // Screenshots of the Assistant and of its key show the tab for that run only (nothing is saved).
        private void ShowAssistantTabForScreenshot() { if (!assistantTabShown) { assistantTabShown = true; ApplyAssistantTab(); } }

        // Work started outside Work<T> (approved Assistant actions) still locks the
        // window and uses the status strip's progress and Cancel.
        internal bool BeginExternalWork(string message, CancellationTokenSource cancellation)
        {
            if (busy) return false;
            activeOperation = cancellation; SetBusy(true, message);
            return true;
        }
        internal void ReportExternalProgress(OperationProgress progress)
        {
            if (IsDisposed || activeOperation == null) return;
            cancelWork.Enabled = progress.CanCancel && !activeOperation.IsCancellationRequested;
            statusProgress.Style = progress.Total > 0 ? ProgressBarStyle.Continuous : ProgressBarStyle.Marquee;
            int percent = progress.Total > 0 ? (int)Math.Max(0, Math.Min(100, progress.Completed * 100.0 / progress.Total)) : 0;
            if (progress.Total > 0) statusProgress.Value = percent;
            statusText.Text = activeOperation.IsCancellationRequested && progress.CanCancel ? "Cancelling… finishing the current safe step." : progress.Stage + (progress.Total > 0 ? " · " + percent + "%" : "…");
        }
        internal void EndExternalWork(CancellationTokenSource cancellation)
        {
            if (IsDisposed) return;
            if (activeOperation == cancellation) activeOperation = null;
            if (busy) SetBusy(false, "Ready");
        }

        private Panel BuildClaudeSettings()
        {
            var card = new Panel { Dock = DockStyle.Right, Width = 430, Padding = new Padding(0) };
            // 2.4.1: "Show Assistant tab" and its note head the card; every row after them is a detail that
            // collapses (takes no space) while the tab is off.
            bool detail = false;
            Action<Control> add = delegate(Control row) { row.Dock = DockStyle.Top; card.Controls.Add(row); row.BringToFront(); claudeRows.Add(row); if (detail) claudeDetails.Add(row); };
            add(Caption("Assistant"));
            settingsShowAssistant = new CheckBox { Text = "Show Assistant tab", Height = 28, ForeColor = Palette.Text, Font = Palette.Small, Padding = new Padding(2, 0, 0, 0), Checked = assistantTabShown, AccessibleName = "Show the Assistant tab in the header" };
            settingsShowAssistant.CheckedChanged += delegate { if (!loadingClaudeSettings) SetAssistantTabShown(settingsShowAssistant.Checked, true); };
            add(settingsShowAssistant);
            add(new NoteLabel { Text = "The Assistant finds, checks and installs mods from your libraries. It runs on Claude by Anthropic with your own API key (api.anthropic.com).", ForeColor = Palette.Muted, Font = Palette.Small, Height = 40, Padding = new Padding(0, Rhythm.Related, 0, 0) });
            detail = true;
            add(Rhythm.Gap(Rhythm.Group - 8));
            Label keyCaption = Caption("API key"); add(keyCaption);
            settingsApiKey = TextField(); settingsApiKey.AccessibleName = "Anthropic API key"; settingsApiKey.Height = 32; settingsApiKey.Editor.UseSystemPasswordChar = true; settingsApiKey.PlaceholderText = "Paste a key";
            settingsApiKey.Editor.ShortcutsEnabled = true;
            add(settingsApiKey);
            var keyActions = new FlowLayoutPanel { Height = 32 + 8, WrapContents = false, Padding = new Padding(0, 8, 0, 0) };
            saveKeyButton = Button(LinuxPlatform.IsLinux ? "Use this session" : "Save key", false, LinuxPlatform.IsLinux ? 145 : 110, delegate { SaveApiKey(); });
            removeKeyButton = Button("Remove", false, 96, delegate { RemoveApiKey(); });
            testKeyButton = Button("Test key", false, 110, delegate { TestApiKey(); });
            removeKeyButton.AccessibleName = LinuxPlatform.IsLinux ? "Forget this session's key" : "Remove the saved key"; testKeyButton.AccessibleName = "Test the key (one small request)";
            foreach (FlatButton b in new[] { saveKeyButton, removeKeyButton, testKeyButton }) { b.Height = 32; b.Font = Palette.Small; b.Margin = new Padding(0, 0, 8, 0); keyActions.Controls.Add(b); }
            add(keyActions);
            add(Rhythm.Gap(Rhythm.AfterAction - 4));
            settingsKeyStatus = new Label { UseMnemonic = false, Height = 22, Font = Palette.Small, ForeColor = Palette.Muted, AutoEllipsis = true, TextAlign = ContentAlignment.MiddleLeft };
            add(settingsKeyStatus);
            add(Rhythm.Gap(Rhythm.Group - 8));
            var choices = new TableLayoutPanel { Height = 56, ColumnCount = 2, RowCount = 2, Margin = Padding.Empty, Padding = Padding.Empty };
            choices.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 60)); choices.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 40));
            choices.RowStyles.Add(new RowStyle(SizeType.Absolute, 24)); choices.RowStyles.Add(new RowStyle(SizeType.Absolute, 30));
            Label modelCaption = Caption("Default model"); modelCaption.Dock = DockStyle.Fill; choices.Controls.Add(modelCaption, 0, 0);
            Label effortCaption = Caption("Default effort"); effortCaption.Dock = DockStyle.Fill; choices.Controls.Add(effortCaption, 1, 0);
            settingsModel = Combo(); settingsModel.Dock = DockStyle.Fill; settingsModel.Margin = new Padding(0, 0, 10, 0); settingsModel.AccessibleName = "Default Assistant model";
            foreach (AssistantModel m in AssistantModels.All) settingsModel.Items.Add(m.DisplayName + (m.Id == AssistantModels.DefaultModel ? " (default)" : ""));
            settingsEffort = Combo(); settingsEffort.Dock = DockStyle.Fill; settingsEffort.Margin = Padding.Empty; settingsEffort.AccessibleName = "Default effort";
            foreach (string label in AssistantModels.EffortLabels) settingsEffort.Items.Add(label);
            choices.Controls.Add(settingsModel, 0, 1); choices.Controls.Add(settingsEffort, 1, 1);
            add(choices);
            add(Rhythm.Gap(Rhythm.Related));
            settingsAutoApply = new CheckBox { Text = "Apply changes without asking (not recommended)", Height = 28, ForeColor = Palette.Text, Font = Palette.Small, Padding = new Padding(2, 0, 0, 0), AccessibleName = "Apply the Assistant's changes without asking (not recommended)" };
            add(settingsAutoApply);
            add(Rhythm.Gap(Rhythm.Group - 8));
            settingsClaudeStatus = new NoteLabel { Height = 60, ForeColor = Palette.Muted, Font = Palette.Tiny, Text = "Sent to Anthropic: your messages, mod and option names and descriptions, installed outfit names. Not sent: images, folder paths. Model and effort save as you change them." };
            add(settingsClaudeStatus);
            settingsModel.SelectedIndexChanged += delegate { SaveClaudePreferences(); };
            settingsEffort.SelectedIndexChanged += delegate { SaveClaudePreferences(); };
            settingsAutoApply.CheckedChanged += delegate { SaveClaudePreferences(); };
            return card;
        }

        partial void LoadAssistantSettings()
        {
            loadingClaudeSettings = true;
            try
            {
                if (assistantPage != null) assistantPage.ReloadSavedSettings();
                else { AssistantSettings fresh = AssistantSettings.Load(AppConfig.DataDir); assistantSettings.Model = fresh.Model; assistantSettings.Effort = fresh.Effort; assistantSettings.AutoApply = fresh.AutoApply; }
                AssistantSettings saved = assistantSettings;
                settingsShowAssistant.Checked = assistantTabShown;
                settingsModel.SelectedIndex = Math.Max(0, AssistantModels.All.FindIndex(m => m.Id == saved.Model));
                settingsEffort.SelectedIndex = Math.Max(0, Array.IndexOf(AssistantModels.Efforts, saved.Effort));
                settingsAutoApply.Checked = saved.AutoApply;
                settingsApiKey.Clear();
                if (assistantTabShown) ShowKeyStatus();   // 2.4.1: the key is not read while the card is collapsed
            }
            finally { loadingClaudeSettings = false; }
        }

        private void ShowKeyStatus()
        {
            string status; try { status = assistantKeys.Status(); } catch (Exception ex) { status = "Key status unavailable: " + ex.Message; }
            settingsKeyStatus.Text = status;
            settingsKeyStatus.ForeColor = status.StartsWith("Saved") || status.StartsWith("Using") ? Palette.Green : status == "No key" ? Palette.Muted : Palette.Red;
            removeKeyButton.Enabled = assistantKeys.HasSavedKey;
        }

        private void SaveClaudePreferences()
        {
            if (loadingClaudeSettings || settingsModel.SelectedIndex < 0 || settingsEffort.SelectedIndex < 0) return;
            AssistantSettings saved = assistantSettings;
            saved.Model = AssistantModels.All[settingsModel.SelectedIndex].Id; saved.Effort = AssistantModels.Efforts[settingsEffort.SelectedIndex];
            saved.AutoApply = settingsAutoApply.Checked;
            try
            {
                saved.Save(AppConfig.DataDir);
                if (assistantPage != null) assistantPage.ReloadSavedSettings();
                settingsKeyStatus.Text = "Assistant settings saved."; settingsKeyStatus.ForeColor = Palette.Green;
            }
            catch (Exception ex) { Error(ex); }
        }

        private void SaveApiKey()
        {
            try
            {
                string key = settingsApiKey.Text.Trim();
                if (key.Length == 0) { settingsKeyStatus.Text = "Paste a key first."; settingsKeyStatus.ForeColor = Palette.Accent; return; }
                assistantKeys.Save(key);
                settingsApiKey.Clear(); key = null;
                ShowKeyStatus(); if (assistantPage != null) assistantPage.UpdateEmptyState();
            }
            catch (ArgumentException ex) { settingsKeyStatus.Text = ex.Message; settingsKeyStatus.ForeColor = Palette.Red; }
            catch (Exception ex) { Error(new IOException("Couldn't save the key: " + ex.Message)); }
        }

        private void RemoveApiKey()
        {
            if (!Program.Headless && ThemedMessageBox.Show(this, LinuxPlatform.IsLinux ? "Forget the API key used for this session?" : "Remove the saved API key from this PC?", "Remove API key", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
            try { assistantKeys.Remove(); ShowKeyStatus(); if (assistantPage != null) assistantPage.UpdateEmptyState(); }
            catch (Exception ex) { Error(ex); }
        }

        private void TestApiKey()
        {
            if (!assistantTabShown) return;   // 2.4.1: no request while the Assistant is off
            string typed = settingsApiKey.Text.Trim(), source;
            string key = typed.Length > 0 ? typed : assistantKeys.Load(out source);
            if (String.IsNullOrEmpty(key)) { settingsKeyStatus.Text = "Paste or save a key first."; settingsKeyStatus.ForeColor = Palette.Accent; return; }
            string model = settingsModel.SelectedIndex >= 0 ? AssistantModels.All[settingsModel.SelectedIndex].Id : AssistantModels.DefaultModel;
            testKeyButton.Enabled = false; settingsKeyStatus.Text = "Testing " + AssistantModels.Find(model).DisplayName + "…"; settingsKeyStatus.ForeColor = Palette.Muted;
            Func<string, ClaudeClient> factory = EnsureAssistantPage().ClientFactory;   // the page's factory (diagnostics; tests point it at a mock)
            var worker = new BackgroundWorker();
            worker.DoWork += delegate(object s, DoWorkEventArgs e) { e.Result = AssistantConnection.Test(factory(key), model); };
            worker.RunWorkerCompleted += delegate(object s, RunWorkerCompletedEventArgs e)
            {
                key = null; worker.Dispose();
                if (IsDisposed) return;
                testKeyButton.Enabled = true;
                if (e.Error != null) { settingsKeyStatus.Text = e.Error.Message; settingsKeyStatus.ForeColor = Palette.Red; SetPageStatus(currentPage, e.Error.Message, Palette.Red); }
                else { settingsKeyStatus.Text = (string)e.Result; settingsKeyStatus.ForeColor = Palette.Green;  }
            };
            worker.RunWorkerAsync();
        }
#if CHECKS
        private void RunAssistantDemo()
        {
            string root = Path.Combine(Path.GetDirectoryName(screenshotFile), "assistant-demo-" + Guid.NewGuid().ToString("N").Substring(0, 8));
            ShowAssistantTabForScreenshot();
            using (AssistantDemo demo = AssistantDemo.Attach(EnsureAssistantPage(), root))
            {
                ShowAssistant();
                assistantPage.Send(AssistantDemo.Prompt);
                var clock = System.Diagnostics.Stopwatch.StartNew();
                while (assistantPage.Running && clock.ElapsedMilliseconds < 30000) { Application.DoEvents(); Thread.Sleep(15); }
                Application.DoEvents();
                if (assistantPage.ActionList.Items.Count > 0) assistantPage.ActionList.SelectedIndex = 0;
            }
        }
#endif
    }
}
