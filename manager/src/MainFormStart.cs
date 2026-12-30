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

        // The user: under the first step, what the two ways to install are, "short concise lines", and where to move an existing setup.
        private GuideCard extraCard, replaceCard;
        private EmptyNote BuildStartNote()
        {
            startNote = new EmptyNote("startNote", packageTitle.Font, true);
            extraCard = startNote.AddCard("startExtra", "Extra outfit"); replaceCard = startNote.AddCard("startReplace", "Replace original");
            return startNote;
        }
        private EmptyNote BuildInstalledEmpty() { return installedEmpty = new EmptyNote("installedEmpty", packageTitle.Font, true); }

        // The cards follow the game folder: the button for what extra outfits need goes once it is there.
        private string guideShown;
        private void UpdateGuide()
        {
            if (extraCard == null || startNote == null || !OverlayScroller.OwnVisible(startNote)) return;
            string needs = MissingForExtra(), setup = String.IsNullOrEmpty(needs) ? null : SetupLabel(), shown = needs + "|" + setup;
            if (guideShown == shown) return;
            guideShown = shown;
            extraCard.Say("Adds the mod as a new costume. Works beside other mod managers.", needs == null ? null : needs.Length == 0 ? "Needs REFramework and Slotsloader. One click installs them." : String.Format("Needs {0}", needs), setup, RunGameSetup);
            // Linux: no Migrate (MigrationOffered), so the card says the way there is
            if (!MigrationOffered) replaceCard.Say("Swaps the game's own files, as mods usually do. Use only one mod manager for this.", "Already using another one? Keep it for these, or uninstall its mods there and install them here.", null, null);
            else replaceCard.Say("Swaps the game's own files, as mods usually do. Use only one mod manager for this.", "Already using another one? Keep it for these, or move its mods here.", "Migrate mods here", MigrateFromStart, "Settings → Game files & replacements → Migrate installed mods");
        }
        // With no mods folder yet there is nothing to look beside: the page it lives on says what comes first.
        private void MigrateFromStart()
        {
            if (busy) return;
            bool any = false;
            try { any = Directory.Exists(config.GameRoot) && Engine().Fluffy().Mods.Count > 0; } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            if (any) { ShowMigration(); return; }
            ShowPage(settingsPage); LoadSettingsFields(); ShowSettingsTab(true);
            SetPageStatus(settingsPage, "Add your other mod manager's mods folder in the Mod library first. Migrate installed mods then shows here.", Palette.Accent);
        }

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
                else if (config.Libraries.Count == 0) startNote.Say("Add your mods folder", "The folder where you keep the mods you download.", "Add folder", delegate { AddLibraryFolders(); });
                else startNote.Say("No mods here yet", String.Join("\n", config.Libraries.Take(3)), "Add another folder", delegate { AddLibraryFolders(); }, "Open folder", delegate { string folder = config.Libraries.FirstOrDefault(Directory.Exists); if (folder != null) OpenPath(folder); });
            }
            if (OverlayScroller.OwnVisible(startNote) != show) { startNote.Visible = show; librarySplit.Visible = !show; }
            UpdateGuide();
            // Their windows are made before they are first hidden: made later, with some of the rows still hidden, the inspector's
            // docked rows changed places.
            if (!startHandles && IsHandleCreated) { startHandles = true; MakeHandles(inspectorScroller); }
            if (!startHandles) return;
            foreach (Control part in new Control[] { inspectorScroller, detailFooter, choiceTabs })
                if (part != null && OverlayScroller.OwnVisible(part) != open) part.Visible = open;
        }
        private bool startHandles;
        private static void MakeHandles(Control c) { if (!c.IsHandleCreated) { IntPtr made = c.Handle; } foreach (Control child in c.Controls) MakeHandles(child); }
        internal const string NoModHint = "Choose a mod from the list.";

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
