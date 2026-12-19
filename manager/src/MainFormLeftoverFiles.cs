using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 19 Dec 2026: loose natives files no mod manager lists (ReplaceLeftoverFiles.cs) are one row on the Installed page,
    // pinned at the top with the leftover PAKs (MainFormInstalledSort.cs) and shown under every filter. Remove files takes
    // them out on the click (no popup, the click is the consent), refused inline while SF6 or the external mod manager
    // runs; Undo puts them back. Their copy goes to the Recycle Bin when the Undo ends. Files added by hand look the same,
    // so nothing happens without the click.
    internal sealed partial class MainForm
    {
        internal const string LeftoverFilesRemoveText = "Remove files";
        private string LeftoverFilesBlocker
        {
            get
            {
                return gameRunning ? "Close SF6 to " + ReplaceEngine.LeftoverFilesRemoveAction + "."
                    : fluffyRunning ? "Close the external mod manager to " + ReplaceEngine.LeftoverFilesRemoveAction + ": it may be installing or uninstalling them." : null;
            }
        }
        private static string LeftoverFilesRowText(GameModRow row)
        {
            LeftoverFileSet set = row.Files;
            string count = String.Format(set.Files.Count == 1 ? "1 loose file no mod manager lists" : "{0} loose files no mod manager lists", set.Files.Count);
            return count + "   ·   " + Utilities.FriendlyBytes(set.Bytes) + "   ·   " + String.Join(", ", set.Groups().Take(2).Select(g => g.Key));
        }

        private void ShowLeftoverFilesRow(GameModRow row)
        {
            LeftoverFileSet set = row.Files;
            installedTitle.Text = row.Name;
            var chips = new List<ChipStrip.Chip> { ChipStrip.Quiet(ReplaceEngine.LeftoverFilesTitle), ChipStrip.Warn("No mod manager lists them"), ChipStrip.Neutral(Utilities.FriendlyBytes(set.Bytes)) };
            if (set.Waiting > 0) chips.Add(ChipStrip.Warn("Repair first"));
            installedChips.SetChips(chips);
            installedChips.Cursor = Cursors.Default;
            installedDetail.Text = Path.Combine(config.GameRoot, "natives"); installedPathRow.Visible = true;
            installedSectionCaption.Text = "LEFTOVER FILES IN NATIVES";
            var lines = new List<string>
            {
                String.Format(set.Files.Count == 1 ? "1 file in the game's natives folder is listed by neither this Manager nor the external mod manager: left behind by an uninstall there, or added by hand."
                    : "{0} files in the game's natives folder are listed by neither this Manager nor the external mod manager: left behind by an uninstall there, or added by hand.", set.Files.Count),
                "SF6 reads such a file where another tool turned off the game's own copy, and Slotsloader outside Manager mode shows them as outfits of a mod named natives.",
                "",
                LeftoverFilesRemoveText + " takes them out of the game folder; Undo puts them back. Files you added by hand look the same: remove them only if you don't want them. Close SF6 and the external mod manager first.",
            };
            if (set.Waiting > 0)
                lines.Add(String.Format(set.Waiting == 1 ? "1 of them may stand in for a game file another tool turned off, so it stays until Repair (on the banner) restores that game entry."
                    : "{0} of them may stand in for game files another tool turned off, so they stay until Repair (on the banner) restores those game entries.", set.Waiting));
            lines.Add("");
            lines.Add("Folders:");
            foreach (KeyValuePair<string, int> g in set.Groups().Take(12)) lines.Add("   " + g.Key + "   ·   " + String.Format(g.Value == 1 ? "1 file" : "{0} files", g.Value));
            int more = set.Groups().Count - 12;
            if (more > 0) lines.Add("   " + String.Format(more == 1 ? "and 1 more folder" : "and {0} more folders", more));
            installedHelp.Text = String.Join(Environment.NewLine, lines); installedHelp.Select(0, 0);
        }

        private void RemoveLeftoverFilesRow(GameModRow row)
        {
            if (row == null || row.Files == null || busy) return;
            string blocker = LeftoverFilesBlocker;
            if (blocker != null) { SetPageStatus(currentPage, blocker, Palette.Accent); return; }
            int count = row.Files.Removable.Count;
            string done = String.Format(count == 1 ? "Removed 1 leftover file." : "Removed {0} leftover files.", count);
            ReplaceEngine engine = Engine(); string kept = null;
            Work("Removing leftover files…", delegate { string folder; string m = engine.RemoveLeftoverFiles(out folder); kept = folder; undoFolders = new[] { folder }; return m; }, delegate(string message)
            {
                string folder = kept;
                Finished(done, message, delegate(ReplaceEngine e) { try { return e.RestoreLeftoverFiles(folder); } finally { undoInFlight = new string[0]; } }, LeftoverFilesUndoBlocker);
            });
        }
        private string LeftoverFilesUndoBlocker()
        {
            if (gameRunning) return "Can't undo yet: close SF6 to " + ReplaceEngine.LeftoverFilesRestoreAction + ".";
            if (fluffyRunning) return "Can't undo yet: close the external mod manager to " + ReplaceEngine.LeftoverFilesRestoreAction + ".";
            return null;
        }
    }
}
