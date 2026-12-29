using System;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8 (the user: "most people skip reading anyway, instead focus on making things easy to understand by discovering"):
    // in place of the welcome and the tours, an empty state offers its next step as a button, one at a time. The Mod library:
    // the game folder, then a mods folder. With no mod open, the parts that belong to a mod are not there. The Installed
    // page: where installs show up, or the filters that hide them.
    internal sealed partial class MainForm
    {
        private EmptyNote startNote, installedEmpty;
        private Panel detailFooter;

        private EmptyNote BuildStartNote() { return startNote = new EmptyNote("startNote", packageTitle.Font); }
        private EmptyNote BuildInstalledEmpty() { return installedEmpty = new EmptyNote("installedEmpty", packageTitle.Font); }

        private bool NothingOpen { get { return package == null && openRecipe == null; } }

        // After every scan and whenever a mod or recipe opens or closes.
        private void UpdateStart()
        {
            if (startNote == null || inspectorScroller == null) return;
            bool open = !NothingOpen, noGame = String.IsNullOrWhiteSpace(config.GameRoot) || library.Count == 0 && !Directory.Exists(config.GameRoot);
            bool show = libraryScanned && !open && (noGame || library.Count == 0);
            if (show)
            {
                if (noGame) startNote.Say("Choose your SF6 folder", "The folder with StreetFighter6.exe. It wasn't found by itself.", "Choose folder", ChooseGameFolder);
                else if (config.Libraries.Count == 0) startNote.Say("Add your mods folder", "The folder where you keep the mods you download.", "Add folder", delegate { AddLibraryFolders(); }, null, null, DropHint);
                else startNote.Say("No mods here yet", String.Join("\n", config.Libraries.Take(3)), "Add another folder", delegate { AddLibraryFolders(); }, "Open folder", delegate { string folder = config.Libraries.FirstOrDefault(Directory.Exists); if (folder != null) OpenPath(folder); }, DropHint);
            }
            if (OverlayScroller.OwnVisible(startNote) != show) { startNote.Visible = show; librarySplit.Visible = !show; }
            // Their windows are made before they are first hidden: made later, with some of the rows still hidden, the inspector's
            // docked rows changed places.
            if (!startHandles && IsHandleCreated) { startHandles = true; MakeHandles(inspectorScroller); }
            if (!startHandles) return;
            foreach (Control part in new Control[] { inspectorScroller, detailFooter, choiceTabs })
                if (part != null && OverlayScroller.OwnVisible(part) != open) part.Visible = open;
        }
        private bool startHandles;
        private static void MakeHandles(Control c) { if (!c.IsHandleCreated) { IntPtr made = c.Handle; } foreach (Control child in c.Controls) MakeHandles(child); }
        internal const string NoModHint = "Choose a mod from the list, or drop one (ZIP, RAR, 7Z or folder) anywhere in this window.";
        internal const string DropHint = "Or drop a mod (ZIP, RAR, 7Z or folder) anywhere in this window.";

        // With every fill of the Installed list.
        private void UpdateInstalledEmpty()
        {
            if (installedEmpty == null) return;
            bool none = installedList.Items.Count == 0, hidden = none && (installed.Count > 0 || gameRows.Count > 0);
            if (none)
            {
                if (hidden) installedEmpty.Say("Nothing matches", null, "Clear filters", delegate { installedSearch.Text = ""; ClearInstalledFilters(); });
                else installedEmpty.Say("Nothing installed yet", "Mods you install show up here.", "Open Mod library", delegate { ShowPage(libraryPage); });
            }
            none &= libraryScanned || hidden;   // not before the first read
            if (OverlayScroller.OwnVisible(installedEmpty) != none) { installedEmpty.Visible = none; installedList.Visible = !none; }
            refreshHint.Visible = installed.Count > 0 || gameRows.Count > 0;
        }
    }
}
