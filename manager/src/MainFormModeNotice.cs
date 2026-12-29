using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8 (the user, with a fellow modder: "if slotsloader not installed then grayout 'Install'", "no reason for the text,
    // kill"): the row under INSTALL AS says nothing while everything is there. Something missing is a real button that
    // installs it in one click (RunGameSetup), and Install stays off for an extra outfit until then; what a click can't mend
    // is one line in the accent colour. The two sides of INSTALL AS explain themselves on hover, not in a sentence.
    internal sealed partial class MainForm
    {
        private FlatButton modeSetup;
        private Panel modeSetupRow;
        private Action modeSetupClick;
        private bool modeNoticeShown, modeSetupShown;
        private string extraMissing;   // what an extra outfit needs and the game folder lacks ("REFramework and Slotsloader"); null: nothing
        internal bool ExtraBlocked { get { return ExtraWaitsForTools && extraMissing != null && !IsReplaceMode && !StageMode; } }
        internal static bool ExtraWaitsForTools = !Program.Headless;   // the checks' made-up game folders have no REFramework or Slotsloader; the ones about this set it

        private void AddModeNotice()
        {
            modeNotice = new NoteLabel { Dock = DockStyle.Top, Height = 0, Font = Palette.Small, ForeColor = Palette.Accent, Padding = new Padding(2, 4, 0, 0), Visible = false };
            modeSetupRow = new Panel { Dock = DockStyle.Top, Height = 40, Padding = new Padding(0, 6, 0, 2), Visible = false };
            modeSetup = Button("", false, 100, delegate { if (modeSetupClick != null) modeSetupClick(); }); modeSetup.Name = "modeSetup"; modeSetup.Dock = DockStyle.Fill; modeSetup.Margin = Padding.Empty; modeSetup.Font = Palette.Small;
            modeSetupRow.Controls.Add(modeSetup);
            modePanel.Controls.Add(modeNotice); modePanel.Controls.Add(modeSetupRow);
            modeNotice.SizeChanged += delegate { SizeModePanel(); };
            modeToggle.HoverChanged += delegate { int side = modeToggle.HoverIndex; if (side >= 0) IconHint(modeToggle, modeToggle.Descriptions[side]); };
        }

        // text: a line to read; button: what the click does (one of the two, or neither: the row closes). primary: Install
        // waits for it.
        private void ShowModeNotice(string text, string button, Action click, bool primary)
        {
            modeSetupClick = button == null ? null : click;
            if (button != null) { if (modeSetup.Text != button) modeSetup.Text = button; modeSetup.Emphasis = primary; }
            modeNotice.Text = button == null ? text ?? "" : "";
            modeSetupShown = button != null; modeNoticeShown = modeNotice.Text.Length > 0;
            if (OverlayScroller.OwnVisible(modeSetupRow) != modeSetupShown) modeSetupRow.Visible = modeSetupShown;
            if (OverlayScroller.OwnVisible(modeNotice) != modeNoticeShown) modeNotice.Visible = modeNoticeShown;
            SizeModePanel();
        }
        private void SizeModePanel()
        {
            if (modePanel == null || modeSetupRow == null) return;
            int height = modePanel.Padding.Vertical;
            foreach (Control row in modePanel.Controls)
                if (row == modeSetupRow ? modeSetupShown : row != modeNotice || modeNoticeShown) height += row.Height;
            if (modePanel.Height != height) modePanel.Height = height;
        }

        // The row for an extra outfit or an extra stage: what is missing, with the click that mends it.
        private void UpdateSetupNotice()
        {
            extraMissing = null;
            if (!toolStatus.GameFound)
            {
                extraMissing = "";
                ShowModeNotice(null, "Choose the SF6 folder", ChooseGameFolder, true); return;
            }
            if (StageMode)
            {
                bool clickable; string stage = StageNotice(toolStatus, out clickable);
                if (stage != null && clickable) ShowModeNotice(null, StageLoaderReady ? "Install Native Core for stage pictures" : SetupLabel(), RunGameSetup, !StageLoaderReady);
                else ShowModeNotice(stage, null, null, false);
                return;
            }
            // 1.0.18: outfit mods are off and Slotsloader with them: turned back on, not installed again.
            if (ModsAreOff && gameStatus.ModsOff.LoaderId.Length > 0 && !toolStatus.SlotsLoader && !toolStatus.ReFrameworkOffer) { ShowModeNotice(null, ModsOnLabel, ToggleModsOff, false); return; }
            extraMissing = MissingForExtra(); bool missing = extraMissing != null;
            string notice = ReFrameworkNotice(toolStatus);
            if (toolStatus.ReFrameworkOffer && toolStatus.ReFrameworkFile && !missing) ShowModeNotice(null, String.Format("Update REFramework (yours is from {0})", toolStatus.ReFrameworkBuild.DateText), RunGameSetup, false);
            else if (missing && (toolStatus.ReFrameworkFile || !toolStatus.ReFrameworkFluffy)) ShowModeNotice(null, SetupLabel(), RunGameSetup, true);
            else ShowModeNotice(notice, null, null, false);
        }
        // What an extra outfit needs and the game folder lacks: names, "" without a game folder, null when nothing is missing.
        private string MissingForExtra()
        {
            if (toolStatus == null) return null;
            if (!toolStatus.GameFound) return "";
            if (ModsAreOff && gameStatus.ModsOff.LoaderId.Length > 0 && !toolStatus.SlotsLoader && !toolStatus.ReFrameworkOffer) return null;
            var missing = new List<string>();
            if (!toolStatus.ReFrameworkFile) missing.Add("REFramework");   // 1.0.8 (the user): first; Slotsloader is its plugin
            if (!toolStatus.SlotsLoader) missing.Add("Slotsloader");
            return missing.Count == 0 ? null : GameSetup.Join(missing);
        }
        // The same button in the queue of several mods (MainFormBatch.cs). True while its Install waits for it.
        private FlatButton batchSetup;
        private Panel batchSetupRow;
        private Control BuildBatchSetup()
        {
            batchSetup = Button("", false, 100, delegate { if (toolStatus != null && !toolStatus.GameFound) ChooseGameFolder(); else RunGameSetup(); });
            batchSetup.Name = "batchSetup"; batchSetup.Dock = DockStyle.Fill; batchSetup.Margin = Padding.Empty; batchSetup.Font = Palette.Small; batchSetup.Emphasis = true;
            batchSetupRow = new Panel { Dock = DockStyle.Top, Height = 42, Padding = new Padding(0, 0, 0, 10), Visible = false }; batchSetupRow.Controls.Add(batchSetup); return batchSetupRow;
        }
        private bool UpdateBatchSetup(bool finished)
        {
            bool waits = ExtraWaitsForTools && !finished && BatchMode != InstallModes.Replace && MissingForExtra() != null;
            if (waits) batchSetup.Text = toolStatus.GameFound ? SetupLabel() : "Choose the SF6 folder";
            if (OverlayScroller.OwnVisible(batchSetupRow) != waits) batchSetupRow.Visible = waits;
            return waits;
        }
        // Everything RunGameSetup puts in the game folder now.
        private string SetupLabel()
        {
            var names = new List<string>();
            if (toolStatus.ReFrameworkOffer) names.Add("REFramework");
            if (!toolStatus.SlotsLoader) names.Add("Slotsloader");
            if (!toolStatus.NativeCore && LoaderRelease.CorePin != null) names.Add("Native Core");
            return String.Format("Install {0}", GameSetup.Join(names));
        }
        // The footer while an extra outfit can't be used yet: why Install is off. The button for it is right above.
        private bool ShowBlockedFooter()
        {
            if (!ExtraBlocked) return false;
            planSummary.ForeColor = Palette.Accent;
            planSummary.Text = extraMissing.Length > 0 ? String.Format("Needs {0}", extraMissing) : "SF6 folder not found";
            planDetails.Text = extraMissing.Length == 0 ? "" : toolStatus.ReFrameworkFile || toolStatus.SlotsLoader ? "Extra outfits don't load without it." : "Extra outfits don't load without them.";
            return true;
        }

        // The game folder, from the first start and from the row above: chosen, checked and saved at once.
        private void ChooseGameFolder()
        {
            if (busy) return;
            if (settingsGame.Text != config.GameRoot) settingsGame.Text = config.GameRoot;
            ChooseSettingFolder(settingsGame);
            string picked = settingsGame.Text.Trim();
            if (picked.Length == 0 || String.Equals(picked, config.GameRoot, StringComparison.OrdinalIgnoreCase)) return;
            UseGameFolder(picked);
        }
        internal void UseGameFolder(string picked)
        {
            string game = InstallDetection.GameFolderAt(picked);
            if (game == null) { settingsGame.Text = config.GameRoot; SetPageStatus(currentPage, "StreetFighter6.exe isn't in that folder. Choose the folder Steam installed SF6 in.", Palette.Red); return; }
            try { config.GameRoot = game; config.Save(); OutfitLinks.Settle(config.GameRoot); }
            catch (Exception ex) { Error(ex); return; }
            settingsGame.Text = game; UpdateLocation(); UpdateDestination(); ClearPageStatus(currentPage);
            RefreshLibrary();
        }
    }
}
