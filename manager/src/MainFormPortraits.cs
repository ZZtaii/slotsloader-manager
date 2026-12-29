using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: where the fighter tiles' portraits come from: the game (its PAKs and installed portrait mods), or a library mod
    // the user picked (right-click > Use its portraits here; PortraitMods.cs). Right-click on the tiles goes back.
    internal sealed partial class MainForm
    {
        private string portraitsShown;   // the last report's Shown: an unchanged game is not read again
        private bool portraitAgain;      // a recheck asked for during a read
        private PortraitMod portraitMod; private string portraitModFrom;
        private CancellationTokenSource portraitModRead;
        internal bool PortraitModReading { get { return portraitModRead != null; } }
        private string PortraitModHome { get { return portraitCacheDirectory ?? Path.GetDirectoryName(FighterPortraits.DefaultCacheDirectory); } }

        // The mod chosen last, in use or not (null = none).
        internal PortraitMod ChosenPortraitMod()
        {
            string home = PortraitModHome;
            if (portraitModFrom != home) { portraitModFrom = home; portraitMod = PortraitMod.Load(home); }
            return portraitMod;
        }
        private PortraitMod PortraitModInUse() { PortraitMod mod = ChosenPortraitMod(); return mod != null && mod.Used ? mod : null; }

        // ---- The library's menu
        private ToolStripMenuItem LibraryPortraitItem(ContextMenuStrip menu)
        {
            var item = new ToolStripMenuItem("Use its portraits here") { Visible = false };
            item.Click += delegate
            {
                LibraryEntry entry = menu.Tag as LibraryEntry; if (entry == null) return;
                PortraitMod used = PortraitModInUse();
                if (used != null && used.From(entry.SourcePath)) UsePortraitMod(false); else UsePortraitsOf(entry);
            };
            return item;
        }
        private void PopulateLibraryPortraits(ToolStripMenuItem item, LibraryEntry entry)
        {
            bool holds = entry != null && entry.HasPortraits == true; item.Visible = holds;   // Visible reads false while the menu is closed
            PortraitMod used = holds ? PortraitModInUse() : null;
            item.Text = used != null && used.From(entry.SourcePath) ? "Portraits from the game" : "Use its portraits here";
        }

        // Reads the mod's pictures on a pool thread; the tiles keep theirs until then. A later pick replaces a running one.
        internal void UsePortraitsOf(LibraryEntry entry)
        {
            string source = entry.SourcePath, name = entry.ShownName(libraryFileNames), sevenZip = config.SevenZipPath, home = PortraitModHome;
            if (portraitModRead != null) portraitModRead.Cancel();
            var cancellation = new CancellationTokenSource(); portraitModRead = cancellation;
            ShowFilters(true, false);   // where "here" is
            ThreadPool.QueueUserWorkItem(delegate
            {
                PortraitMod made = null; Exception failure = null;
                try { using (OperationContext.Begin(cancellation.Token, null)) made = PortraitMod.Make(source, name, sevenZip, home); }
                catch (OperationCanceledException) { }
                catch (Exception ex) { failure = ex; }
                PostToUi(delegate
                {
                    bool last = portraitModRead == cancellation; if (last) portraitModRead = null;
                    cancellation.Dispose();
                    if (!last || IsDisposed) return;
                    if (failure != null) { Program.Log(failure); SetPageStatus(libraryPage, String.Format("The portraits of {0} were not used: {1}", name, failure.Message), Palette.Accent); return; }
                    if (made == null) return;
                    portraitMod = made; portraitModFrom = home; ShowPortraitsAgain();
                });
            });
        }
        private void UsePortraitMod(bool use)
        {
            if (portraitModRead != null) { portraitModRead.Cancel(); portraitModRead = null; }   // the later choice counts
            PortraitMod mod = ChosenPortraitMod(); if (mod == null || mod.Used == use) return;
            mod.Used = use;
            try { mod.Save(); } catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; Program.Log(ex); }   // for this run then
            ShowPortraitsAgain();
        }
        private void ShowPortraitsAgain() { portraitsRequested = true; EnsurePortraits(true); }

        // ---- The tiles' menu: the game or the chosen mod (nothing to choose before a mod was picked)
        private void WirePortraitMenu()
        {
            var menu = new ContextMenuStrip { BackColor = Palette.Surface, ForeColor = Palette.Text, ShowImageMargin = false, ShowCheckMargin = true, Font = Palette.Normal, Renderer = new ToolStripProfessionalRenderer(new DarkMenuColors()) };
            var game = new ToolStripMenuItem("Portraits from the game"); game.Click += delegate { UsePortraitMod(false); };
            var mod = new ToolStripMenuItem(); mod.Click += delegate { UsePortraitMod(true); };
            menu.Items.Add(game); menu.Items.Add(mod);
            menu.Opening += delegate(object sender, System.ComponentModel.CancelEventArgs e)
            {
                PortraitMod chosen = ChosenPortraitMod(); e.Cancel = chosen == null; if (chosen == null) return;
                mod.Text = (chosen.Name.Length > 60 ? chosen.Name.Substring(0, 59) + "…" : chosen.Name).Replace("&", "&&"); game.Checked = !chosen.Used; mod.Checked = chosen.Used;
            };
            filterPanel.Grid.ContextMenuStrip = menu;
            Disposed += delegate { menu.Dispose(); };
        }

        // The Installed page's copy of a fighter's old picture; the one on screen is left to its next selection.
        private void ForgetDetailPortrait(string code)
        {
            string key = "portrait|" + code; Image old;
            if (!pictureCache.TryGetValue(key, out old)) return;
            pictureCache.Remove(key); pictureOrder.Remove(key);
            if (old != null && old != modPicture && old != detailPicture.Image && !variantPictures.ContainsValue(old) && !pictureCache.ContainsValue(old)) old.Dispose();
        }
#if CHECKS
        // Screenshots of the Filters panel with its pictures loaded. Page "filters", or "filters=48,mod,all": the tile size, the
        // portraits of the given source, every fighter selected (in colour).
        private void ShowPortraitsForScreenshot()
        {
            ShowFilters(true, false);
            foreach (string part in screenshotPage.Substring(7).TrimStart('=').Split(','))
            {
                int size; if (Int32.TryParse(part, out size)) filterPanel.TileSize = size;
                if (part == "all") filterPanel.Grid.SetSelected(filterPanel.Grid.Cards.Select(c => c.Code), false);
                if (part == "mod") { LibraryEntry entry = library.First(e => e.SourcePath == screenshotSource); if (entry.HasPortraits != true) throw new InvalidOperationException("not known as a portrait mod"); UsePortraitsOf(entry); }
            }
            WaitPortraitsForTest(30000);
        }
        internal void WaitPortraitsForTest(int milliseconds)
        {
            var clock = System.Diagnostics.Stopwatch.StartNew();
            while ((PortraitsLoading || PortraitModReading || Indexing) && clock.ElapsedMilliseconds < milliseconds) { Application.DoEvents(); Thread.Sleep(10); }
            Application.DoEvents();
        }
#endif
    }
}
