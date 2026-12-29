using System;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.0.12 (23 Oct) (the user): a first start has no mod libraries, so the library list was just blank. Once a scan finds no
    // mods, the list gives way to a short note. 1.8: with a button that adds the folder at once; while no mod is open the
    // whole page is that note (MainFormStart.cs).
    internal sealed partial class MainForm
    {
        private EmptyNote libraryEmpty;
        private bool libraryScanned;

        private Panel BuildLibraryEmpty() { return libraryEmpty = new EmptyNote("libraryEmpty", AboutCard.TitleFont); }

        // Called after every scan (RefreshLibrary): no mods at all shows the note in place of the list.
        private void UpdateLibraryEmpty()
        {
            if (libraryEmpty == null) return;
            bool show = libraryScanned && library.Count == 0;
            if (show) libraryEmpty.Say(config.Libraries.Count == 0 ? "No mods folder yet" : "No mods here yet", null, config.Libraries.Count == 0 ? "Add folder" : "Add another folder", delegate { AddLibraryFolders(); });
            if (OverlayScroller.OwnVisible(libraryEmpty) != show) { libraryEmpty.Visible = show; modList.Visible = !show; }
            UpdateStart(); UpdateInstalledEmpty();
        }
    }
}
