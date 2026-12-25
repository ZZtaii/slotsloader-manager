using System;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 25 Dec 2026 (the user): 7-Zip is fetched by a click, never by itself. Until then the first read of a RAR or 7Z did it,
    // which was the library's background read at the first start. Now a banner across the Mod library says how many mods
    // wait for it, with an Install 7-Zip button; their rows say "Needs 7-Zip". Settings' Install dependencies takes it along
    // (GameSetup.WithSevenZip) and the note under Settings' 7-Zip field installs it too. ZIP-only libraries never see any
    // of the library's part.
    internal sealed partial class MainForm
    {
        private NoticeBanner sevenZipBanner;
        private bool sevenZipAsked;        // a RAR/7Z from outside the library was opened without 7-Zip
        private string sevenZipWaits;      // that mod: opened once 7-Zip is there
        private string statusAfterScan;    // RefreshLibrary: the message to end on instead of "Found n mods"

        private Panel BuildSevenZipBanner()
        {
            sevenZipBanner = new NoticeBanner { Visible = false, Name = "sevenZipBanner" };
            FlatButton install = sevenZipBanner.Add(Button("Install 7-Zip", false, 150, InstallSevenZip)); install.Name = "sevenZipInstall";
            install.AccessibleDescription = "Downloads 7-Zip into the Manager's own folder. Nothing goes into the game folder.";
            return sevenZipBanner;
        }

        // What the Mod library banner says now (null: hidden).
        internal string SevenZipNotice()
        {
            if (!SevenZipTool.NeedsFetch(config.SevenZipPath)) return null;
            bool none = SevenZipTool.Resolve(config.SevenZipPath).Length == 0;
            int waiting = library.Count(e => e != null && e.Recipe == null && (none ? e.Kind != "Folder" && ReadsWithSevenZip(e.SourcePath) : e.NeedsSevenZip));
            if (waiting == 0 && !sevenZipAsked) return null;
            string text = none ? "RAR and 7Z mods need 7-Zip to open." : "Some mods need a newer 7-Zip than the one you have installed.";
            if (waiting == 0) return text;
            string count = ReplacePlanner.N(waiting, "mod") + " in your library.";
            return text + " " + count;
        }
        internal void UpdateSevenZipBanner()
        {
            if (sevenZipBanner == null || IsDisposed) return;
            string text = null;
            try { text = SevenZipNotice(); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            if (text != null && sevenZipBanner.Message.Text != text) sevenZipBanner.Message.Text = text;
            if (sevenZipBanner.Visible != (text != null)) sevenZipBanner.Visible = text != null;
        }
        private void AskForSevenZip() { sevenZipAsked = true; UpdateSevenZipBanner(); }

        internal void InstallSevenZip()
        {
            if (busy) { SetPageStatus(currentPage, "Another task is running. Click again when it finishes.", Palette.Accent); return; }
            string configured = config.SevenZipPath;
            Work("Installing 7-Zip…", delegate { return SevenZipTool.Install(configured); }, delegate(string exe)
            {
                Program.LogLine("7-Zip " + SevenZipTool.Pin.Version + ": " + exe);
                ReadAfterSevenZip("✓ 7-Zip " + SevenZipTool.Pin.Version + " is installed.");
            });
        }
        // 7-Zip is there: the library reads its RAR and 7Z mods again, then the mod that was opened without it.
        private void ReadAfterSevenZip(string message)
        {
            sevenZipAsked = false;
            if (sevenZipWaits != null && File.Exists(sevenZipWaits)) openingSource = sevenZipWaits;
            sevenZipWaits = null;
            if (showSevenZipNote != null) showSevenZipNote();
            if (SettingsReplaceShown) LoadReplaceSettingsFields();
            SetPageStatus(currentPage, message, Palette.Green); statusAfterScan = message;
            RefreshLibrary();
        }
        // The window got the focus back: 7-Zip may have been installed with its own installer meanwhile.
        private void CheckSevenZip()
        {
            if (sevenZipBanner == null || !sevenZipBanner.Visible || SevenZipTool.NeedsFetch(config.SevenZipPath)) return;
            ReadAfterSevenZip("✓ Using your installed 7-Zip.");
        }
    }
}
