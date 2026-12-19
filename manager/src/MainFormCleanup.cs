using System;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 19 Dec 2026 (the user): gear → Restore → "Clean up game files" (ReplaceCleanup.cs). The plan is read first (off the
    // window's thread: the external mod manager's list and the game PAK's entries), then one question that lists what
    // goes, then the change; a file another tool changed asks Restore original / Keep current first, as Restore does.
    internal sealed partial class MainForm
    {
        internal const string CleanupLabel = "Clean up game files";
        internal const string CleanupButton = "Clean up";

        private void CleanUpGameFiles()
        {
            if (busy || String.IsNullOrWhiteSpace(config.GameRoot) || !GameIdle(ReplaceEngine.CleanupAction)) return;
            ReplaceEngine engine = Engine();
            Work("Checking the game files…", delegate { return engine.PlanCleanup(); }, delegate(CleanupPlan plan)
            {
                if (plan.Blocker != null) { SetPageStatus(currentPage, plan.Blocker, Palette.Accent); return; }
                if (plan.Nothing) { SetPageStatus(currentPage, "The game files are already clean: no patch PAK, no natives folder and no mod to turn off."); return; }
                if (!ConfirmCleanup(plan)) return;
                bool permanent = plan.BinUnavailable != null;
                ChangeWithDriftChoice("Cleaning up the game files", delegate(ReplaceEngine e, DriftChoice c) { return e.CleanupGameFiles(c, permanent); }, "Game files cleaned up.", null);
            });
        }

        private bool ConfirmCleanup(CleanupPlan plan)
        {
            if (Program.Headless && ThemedMessageBox.TestResponder == null) return false;
            bool ignored;
            string text = "Clean up the game files?\n\n" + ReplaceEngine.CleanupPlanText(plan);
            return ThemedMessageBox.Ask(this, text, CleanupLabel, MessageBoxIcon.Warning, new[] { CleanupButton, "Cancel" }, 1, null, out ignored) == 0;
        }
    }
}
