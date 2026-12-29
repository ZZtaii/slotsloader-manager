using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: adding mod libraries: Explorer's dialog (several folders at once), folders dropped on the Settings page's list, or
    // copied folders and paths pasted into it. In Settings they are rows until Save settings, as before.
    internal sealed partial class MainForm
    {
        private List<string> ChooseLibraryFolders()
        {
            string last = (settingsLibraries.Visible ? settingsLibraries.Items.Cast<string>() : config.Libraries).LastOrDefault(FolderPicker.Exists);
            return FolderPicker.PickSeveral(this, Lang.T("Choose a library folder, such as your mod manager's Mods folder"), last);
        }

        // Asks for folders and uses them at once (saved, the library read again), for pages without a Save button. True when
        // a library was added.
        internal bool AddLibraryFolders()
        {
            if (busy) return false;
            List<string> picked = ChooseLibraryFolders();
            if (picked.Count == 0) return false;
            List<string> before = config.Libraries, added = FolderPicker.NotListed(before, picked);
            if (added.Count > 0)
            {
                try { config.Libraries = before.Concat(added).ToList(); config.Save(); }
                catch (Exception ex) { config.Libraries = before; Error(ex); return false; }
                AddLibraryRows(added);
            }
            RefreshLibrary();   // also for a folder that was listed already: it may hold new mods
            return added.Count > 0;
        }

        // New rows in Settings, each folder once; the last one (or the row already there) is selected.
        private void AddLibraryRows(List<string> folders)
        {
            if (folders.Count == 0) return;
            List<string> added = FolderPicker.NotListed(settingsLibraries.Items.Cast<string>(), folders);
            foreach (string folder in added) { libraryFolderStatus.Remove(folder); settingsLibraries.Items.Add(folder); }
            string last = (added.Count > 0 ? added : folders).Last();
            for (int i = 0; i < settingsLibraries.Items.Count; i++) if (FolderPicker.Same(Convert.ToString(settingsLibraries.Items[i]), last)) settingsLibraries.SelectedIndex = i;
        }

        // ---- Paste and drop ------------------------------------------------------
        private void LibraryRowsKey(object sender, KeyEventArgs e)
        {
            if (e.KeyData != (Keys.Control | Keys.V)) return;
            e.Handled = e.SuppressKeyPress = true;
            IDataObject data = null;
            try { data = Clipboard.GetDataObject(); } catch (System.Runtime.InteropServices.ExternalException ex) { Program.Log(ex); }
            PasteLibraries(data);
        }
        internal void PasteLibraries(IDataObject data)
        {
            if (data == null) return;
            List<string> asked = data.GetDataPresent(DataFormats.FileDrop) ? (DropPaths.FromData(data) ?? new string[0]).ToList() : FolderPicker.FromText(data.GetData(DataFormats.UnicodeText, true) as string);
            List<string> folders = asked.Where(FolderPicker.Exists).ToList();
            if (folders.Count == 0 && asked.Count > 0) { settingsStatus.Text = "Folder not found"; settingsStatus.ForeColor = Palette.Red; return; }
            AddLibraryRows(folders);
        }
        private static List<string> DroppedFolders(IDataObject data)
        {
            string[] paths = DropPaths.FromData(data);
            return paths == null ? new List<string>() : paths.Where(p => !String.IsNullOrWhiteSpace(p) && FolderPicker.Exists(p)).ToList();
        }
        // Folders dragged over the window while the list shows: the drop highlight covers the list, so all of the page takes them.
        private bool DropsLibraries(IDataObject data)
        {
            return !busy && currentPage == settingsPage && settingsLibraries != null && settingsLibraries.Visible && !installedDragging && DroppedFolders(data).Count > 0;
        }
        private DragDropEffects PresentLibraryDrop(List<string> folders)
        {
            string key = "libraries|" + String.Join("|", folders);
            if (key != lastDropKey || !dropOverlay.Visible)
            {
                lastDropKey = key;
                dropOverlay.Present(true, "Drop to add to Mod libraries", folders.Count == 1 ? Path.GetFileName(folders[0].TrimEnd('\\')) : ReplacePlanner.N(folders.Count, "folder"));
                if (!dropOverlay.Visible) { dropOverlay.Visible = true; dropOverlay.BringToFront(); }
                dropOverlay.Update();
            }
            return DragDropEffects.Copy;
        }

        // Where "Browse" for 7-Zip opens: beside the chosen or found 7z.exe.
        private string SevenZipFolder()
        {
            try { return Path.GetDirectoryName(settingsSevenZip.Text.Trim().Length > 0 ? settingsSevenZip.Text.Trim() : SevenZipTool.Resolve("") ?? "") ?? ""; }
            catch (ArgumentException) { return ""; }
        }
    }
}
