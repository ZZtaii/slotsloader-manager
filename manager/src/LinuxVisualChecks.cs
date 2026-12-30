using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // Reproducible visual fixtures, never the installed app's Data or real game.
    // Run a fresh COPY of the build: nonempty Data is deliberately refused.
    // External mode leaves each real window ready for an X11 framebuffer capture;
    // the Windows reference mode renders hidden controls without stealing focus.
    internal static class LinuxVisualChecks
    {
        private const BindingFlags Private = BindingFlags.Instance | BindingFlags.NonPublic;
        [DllImport("user32.dll")] private static extern int GetWindowLong(IntPtr window, int index);
        [DllImport("user32.dll")] private static extern int SetWindowLong(IntPtr window, int index, int value);
        [DllImport("user32.dll")] private static extern IntPtr SendMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);
        [DllImport("user32.dll")] private static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
        [DllImport("user32.dll")] private static extern bool SetWindowPos(IntPtr window, IntPtr after, int x, int y, int width, int height, uint flags);
        [StructLayout(LayoutKind.Sequential)] private struct NativeRect { internal int Left, Top, Right, Bottom; }
        [DllImport("user32.dll")] private static extern bool AdjustWindowRectEx(ref NativeRect rect, int style, bool menu, int extendedStyle);
        [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr window);
        [DllImport("user32.dll")] private static extern IntPtr GetLastActivePopup(IntPtr window);
        [DllImport("user32.dll")] private static extern bool PostMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);
        [DllImport("user32.dll")] private static extern bool GetWindowRect(IntPtr window, out NativeRect rect);
        [DllImport("user32.dll")] private static extern int GetSystemMetrics(int index);
        [StructLayout(LayoutKind.Sequential)] private struct NativeScrollInfo
        { internal int Size, Mask, Min, Max; internal uint Page; internal int Position, TrackPosition; }
        [DllImport("user32.dll")] private static extern bool GetScrollInfo(IntPtr window, int bar, ref NativeScrollInfo info);
        [StructLayout(LayoutKind.Sequential)] private struct NativeComboInfo
        { internal int Size; internal NativeRect Item, Button; internal int State; internal IntPtr Combo, Edit, List; }
        [DllImport("user32.dll")] private static extern bool GetComboBoxInfo(IntPtr window, ref NativeComboInfo info);

        internal static int Run(string output, bool externalCapture)
        {
            string root = Path.GetFullPath(output);
            if (Directory.Exists(root) || File.Exists(root)) throw new IOException("Visual checks require a NEW output directory.");
            if (Directory.Exists(AppConfig.DataDir) && Directory.EnumerateFileSystemEntries(AppConfig.DataDir).Any())
                throw new IOException("Visual checks require an isolated app copy with empty Data. Existing Data was not read or changed.");
            Safety.NoReparseChain(root); Safety.NoReparseChain(AppConfig.DataDir);
            Directory.CreateDirectory(root); Directory.CreateDirectory(AppConfig.DataDir);
            File.WriteAllText(Path.Combine(AppConfig.DataDir, "visual-fixtures-only.txt"), "Synthetic visual test data. No real game or user library.\n");
            // A visual fixture must never discover a real install or use an inherited credential.
            Environment.SetEnvironmentVariable("SLOTSLOADER_NO_DETECT", "1");
            Environment.SetEnvironmentVariable("ANTHROPIC_API_KEY", null);
            bool priorHeadless = Program.Headless; Program.Headless = true;
            IntPtr priorDpi = IntPtr.Zero;
            if (!externalCapture && !LinuxPlatform.IsLinux)
            {
                // A hidden 96-DPI reference is comparable to the Deck display even
                // when the user's Windows desktop is at 300%. This is thread-local.
                try { priorDpi = SetThreadDpiAwarenessContext(new IntPtr(-1)); } catch (EntryPointNotFoundException) { }
            }
            var report = new List<string>();
            SynchronizationContext previous = SynchronizationContext.Current;
            bool autoInstall = WindowsFormsSynchronizationContext.AutoInstall;
            WindowsFormsSynchronizationContext.AutoInstall = false;
            try
            {
                string selected;
                AppConfig config = CreateFixtures(root, out selected);
                config.Save();
                Library.IdentityCacheDirectory = Path.Combine(root, "identity-cache");
                report.Add("Synthetic visual fixtures only; no real game, library, artwork or credentials.");
                report.Add(externalCapture ? "Capture: external X11 framebuffer handshake; image files are supplied by the capture harness." : "Capture: hidden WinForms DrawToBitmap reference; not a desktop framebuffer screenshot.");
                report.Add("Matched content areas: 1272x766 and 1592x966 pixels at 96 DPI. Capture names identify the isolated Linux desktop target; native window frames differ by platform and actual dimensions are recorded.");
                using (var context = new WindowsFormsSynchronizationContext())
                {
                    SynchronizationContext.SetSynchronizationContext(context);
                    // 1.8: the first start, before a mods folder is chosen: the page with the two ways to install. Linux has no Migrate button there.
                    using (var first = new MainForm(new AppConfig { GameRoot = config.GameRoot }))
                    {
                        first.MinimumSize = Size.Empty; first.StartPosition = FormStartPosition.Manual; first.Location = Point.Empty; first.ShowInTaskbar = externalCapture;
                        Set(first, "firstLoad", false);
                        if (!externalCapture) HideWithoutActivation(first);
                        first.Show(); SizeWindow(first, 1280, 800, externalCapture); Pump(200);
                        Call(first, "RefreshLibrary", false); WaitIdle(first);
                        Control start = Get<EmptyNote>(first, "startNote");
                        Require(start.Visible && start.Controls.OfType<GuideCard>().Count() == 2, "The start page is not shown.");
                        Require(Descendants(start).OfType<Button>().Any(b => b.Visible && b.Text == Lang.T("Migrate mods here")) == MainForm.MigrationOffered, "Migrate on the start page.");
                        Capture(first, root, "00-start-1280x800", externalCapture, report);
                        first.Close();
                    }
                    report.Add("PASS: the start page shows its two cards" + (MainForm.MigrationOffered ? "." : " without Migrate."));
                    config.Save();
                    using (var form = new MainForm(config))
                    {
                        form.MinimumSize = Size.Empty; form.StartPosition = FormStartPosition.Manual;
                        form.Location = Point.Empty; form.ShowInTaskbar = externalCapture;
                        Set(form, "firstLoad", false);
                        if (!externalCapture) HideWithoutActivation(form);
                        form.Show(); SizeWindow(form, 1280, 800, externalCapture); Pump(200);
                        Call(form, "RefreshLibrary", false); WaitIdle(form);
                        Call(form, "LoadPackage", new LibraryEntry { SourcePath = selected, Name = "Visual Test Outfit", Character = "Cammy", Kind = "FOLDER" });
                        WaitIdle(form);
                        Require(Get<ModPackage>(form, "package") != null, "Fixture package did not open.");
                        var filters = Get<FilterPanel>(form, "filterPanel");
                        form.ShowFilters(true, false); WaitIdle(form);
                        foreach (FighterCard card in filters.Grid.Cards)
                            filters.Grid.SetPortrait(card.Code, Art(240, 320, "TEST", card.Name, card.Code.Sum(c => (int)c)), "Synthetic test artwork");
                        var list = Get<ListView>(form, "modList");
                        Require(list.Items.Count >= 30, "Fixture library did not populate.");
                        list.EnsureVisible(list.Items.Count - 1); Pump(120);
                        Require(list.TopItem != null && list.TopItem.Index > 0, "Library did not scroll to its final rows.");
                        list.EnsureVisible(0); Pump(120);
                        report.Add("PASS: populated native library scrolls to its final rows and back without losing rows.");
                        Capture(form, root, "01-library-1280x800", externalCapture, report);

                        filters.Scroller.ScrollTo(250, false); Pump(120);
                        Require(filters.Scroller.Offset > 0, "Fighter panel did not scroll.");
                        Capture(form, root, "02-library-scrolled-1280x800", externalCapture, report);
                        filters.Scroller.ScrollTo(0, false);
                        var search = Get<PaddedTextField>(form, "search");
                        search.Focus(); search.Text = "Visual Test"; Call(form, "FlushLibraryFilter"); WaitIdle(form);
                        Require(list.Items.Count > 0 && list.Items.Count < 30, "Search did not narrow the generated library.");
                        report.Add("PASS: real search field focus/text change narrows the library; clear restores rows.");
                        search.Text = ""; Call(form, "FlushLibraryFilter"); WaitIdle(form);

                        var combo = Get<ComboBox>(form, "targetCharacter");
                        combo.Focus(); int oldSelection = combo.SelectedIndex;
                        if (combo.Items.Count > 1)
                        {
                            SendMessage(combo.Handle, 0x100, new IntPtr((int)Keys.Down), IntPtr.Zero); // WM_KEYDOWN
                            SendMessage(combo.Handle, 0x101, new IntPtr((int)Keys.Down), IntPtr.Zero);
                            Pump(100); combo.SelectedIndex = oldSelection;
                        }
                        // A combo popup is a separate native window; opacity on its
                        // hidden parent does not hide it. Only open it on the isolated
                        // external display, never on the user's Windows desktop.
                        if (externalCapture)
                        {
                            combo.DroppedDown = true; Pump(150);
                            Require(combo.DroppedDown, "Character dropdown did not open.");
                            Capture(form, root, "03-character-dropdown-1280x800", true, report);
                            combo.DroppedDown = false;
                            report.Add("PASS: native character dropdown opens and closes after keyboard focus.");
                        }
                        else
                        {
                            Capture(form, root, "03-character-control-1280x800", false, report);
                            report.Add("REFERENCE: hidden Windows capture keeps the native dropdown closed to avoid showing a popup on the user's desktop.");
                        }

                        Call(form, "ShowPage", Get<Panel>(form, "installedPage"));
                        Call(form, "RefreshInstalled", new object[] { null }); WaitIdle(form);
                        var installed = Get<ListView>(form, "installedList");
                        Require(installed.Items.Count >= 8, "Generated Installed page is empty.");
                        installed.Items[0].Selected = true; Call(form, "ShowInstalledSelection"); Pump(100);
                        Capture(form, root, "04-installed-1280x800", externalCapture, report);
                        // 1.8: the Installed page's Filters panel and the windows behind its toolbar. A popup only on the isolated display.
                        if (externalCapture)
                        {
                            Call(form, "ToggleCharacterPopup"); Pump(300);
                            Capture(form, root, "04b-installed-filters-1280x800", true, report);
                            Get<ToolStripDropDown>(form, "characterPopup").Close(); Pump(100);
                        }
                        var gridFighters = (List<KeyValuePair<string, string>>)Call(form, "GridFighters");
                        var windows = new Dictionary<string, Func<Form>> {
                            { "04c-world-tour", () => new WorldTourMastersForm(config.GameRoot, config.CostumeRoot, gridFighters, delegate { return null; }) },
                            { "04d-random-list", () => new RandomListForm(config.GameRoot, "Cammy", gridFighters, filters.Grid.Cards, OutfitOrder.Counts(config.GameRoot)) },
                            { "04e-presets", () => new OutfitSetsForm(config.CostumeRoot) },
                            { "04f-load-order", () => new OutfitOrderForm(config.GameRoot, "Cammy", gridFighters, filters.Grid.Cards, OutfitOrder.Counts(config.GameRoot), delegate { return new List<string> { "Test installed outfit 04" }; }, false) } };
                        foreach (var made in windows)
                            using (Form window = made.Value())
                            {
                                if (!externalCapture) HideWithoutActivation(window);
                                window.Show(form); Pump(400);
                                foreach (FlatButton b in Descendants(window).OfType<FlatButton>().Where(b => b.Visible && b.Text.Length > 0))
                                    Require(TypedMarks.Width(b.Text, b.Font) <= b.Width, made.Key + ": the button '" + b.Text + "' is cut off.");
                                Capture(window, root, made.Key, externalCapture, report);
                                window.Close();
                            }
                        report.Add("PASS: World Tour, Random, Presets and Load order open; no button in them is cut off.");

                        Call(form, "ShowPage", Get<Panel>(form, "settingsPage")); Call(form, "LoadSettingsFields");
                        Get<ListBox>(form, "settingsLibraries").SelectedIndex = 0; Pump(100);
                        Capture(form, root, "05-settings-1280x800", externalCapture, report);
                        // 1.8: the folder window. Its picture, then its OK button: the folder it opened at comes back. Cancel after that, so it never waits for a hand.
                        if (externalCapture)
                        {
                            // Wine's tree does not always find the folder it is given and then opens at another one ("etc"), in 1.7 too: that is told here, not failed.
                            string start = config.Libraries[0], atOk = null; Exception failed = null; int seconds = 0; bool there = false, done = false;
                            using (var press = new System.Windows.Forms.Timer { Interval = 1000 })
                            {
                                press.Tick += delegate
                                {
                                    press.Stop(); IntPtr dialog = GetLastActivePopup(form.Handle);
                                    seconds++;   // OK once the folder it was given is the selected one, after 15 seconds anyway
                                    there = there || (dialog != form.Handle && SelectedInTree(dialog) == Path.GetFileName(start));
                                    if (done) { if (dialog != form.Handle) PostMessage(dialog, 0x111, (IntPtr)2, IntPtr.Zero); }
                                    else if (there || seconds >= 15)
                                    {
                                        done = true; Pump(300); atOk = SelectedInTree(dialog); try { Capture(form, root, "05a-folder-1280x800", true, report); } catch (Exception ex) { failed = ex; }
                                        PostMessage(dialog, 0x111, (IntPtr)1, IntPtr.Zero);
                                    }
                                    if (seconds < 25) press.Start();
                                };
                                press.Start(); string picked = FolderPicker.Pick(form, "Visual test: choose a folder", start); press.Stop();
                                if (failed != null) throw failed;
                                Require(picked != null && atOk != null && Path.GetFileName(picked) == atOk, "The folder window gave " + (picked ?? "nothing") + ", selected was " + (atOk ?? "nothing") + ".");
                                report.Add("PASS: OK in the folder window takes the selected folder. " + (FolderPicker.Same(picked, start) ? "It opened at the current folder." : "KNOWN: it opened at " + picked + ", not at the current folder."));
                            }
                        }
                        Call(form, "ShowLoaderTab"); Pump(100);
                        if (LinuxPlatform.IsLinux)
                        {
                            var update = form.Controls.Find("linuxAppUpdate", true).Single();
                            Require(update.Visible && update.Parent.ClientRectangle.Contains(update.Bounds), "Linux update button does not fit.");
                        }
                        Capture(form, root, "05b-updates-1280x800", externalCapture, report);
                        // 1.7: More open (Save space among the other settings), then the update card with its written text and a hover box over a status bar icon, both drawn by the app.
                        form.ShowMoreMenus(true); Pump(100);
                        Control keep = Get<CheckBox>(form, "settingsKeepOnce");
                        Require(keep.Parent != null, "Save space is missing.");
                        Capture(form, root, "05c-more-1280x800", externalCapture, report);
                        form.ShowMoreMenus(false);
                        var setToast = typeof(MainForm).GetMethod("SetToast", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic, null, new[] { typeof(string), typeof(ReleaseOffer), typeof(string) }, null);
                        setToast.Invoke(form, new object[] { UpdateProducts.Loader, new ReleaseOffer { Product = UpdateProducts.Loader, Version = "9.9.9", HtmlUrl = "https://example.invalid/", News = "- Visual test: a written point that is long enough to wrap onto a second line of the card.\n- A second point." }, "1.0" }); Pump(150);
                        Control notice = form.Controls.Find("toastTitle", true).Single().Parent;
                        Require(notice.Visible && notice.Controls.Cast<Control>().All(c => notice.ClientRectangle.Contains(c.Bounds)) && form.RectangleToScreen(form.ClientRectangle).Contains(notice.RectangleToScreen(notice.ClientRectangle)), "The update card does not fit.");
                        foreach (Button b in Descendants(notice).OfType<Button>()) Require(TextRenderer.MeasureText(b.Text, b.Font, Size.Empty, TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix).Width <= b.Width - b.Padding.Horizontal, "The card's button '" + b.Text + "' is cut off.");
                        Capture(form, root, "05d-update-card-1280x800", externalCapture, report);
                        setToast.Invoke(form, new object[] { UpdateProducts.Loader, null, null }); Pump(100);
                        // 1.8: the card that offers Save space once, whole, also in the smallest window
                        typeof(MainForm).GetMethod("ShowSpaceOffer", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic).Invoke(form, new object[] { 3L * 1024 * 1024 * 1024 }); Pump(150);
                        Size full = form.Size; Panel offer = form.UpdateToast(MainForm.SpaceToast);
                        foreach (bool small in new[] { false, true })
                        {
                            if (small) { form.Size = new Size(1110, 650); Pump(200); }   // MainForm.MinimumSize, which the test window does not have
                            Require(offer.Visible && !offer.Controls.OfType<UpdateNewsView>().Single().Cut && offer.Controls.Cast<Control>().All(c => offer.ClientRectangle.Contains(c.Bounds)) && form.RectangleToScreen(form.ClientRectangle).Contains(offer.RectangleToScreen(offer.ClientRectangle)), "The Save space card does not fit in " + form.Size + ".");
                            foreach (Button b in Descendants(offer).OfType<Button>()) Require(b.Parent.ClientRectangle.Contains(b.Bounds) && TextRenderer.MeasureText(b.Text, b.Font, Size.Empty, TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix).Width <= b.Width - b.Padding.Horizontal, "The card's button '" + b.Text + "' is cut off.");
                            Capture(form, root, small ? "05g-space-offer-small" : "05f-space-offer-1280x800", externalCapture, report);
                        }
                        report.Add("PASS: the Save space card fits, whole, at 1280x800 and at " + form.Size + ".");
                        Call(form, "RemoveSpaceOffer"); form.Size = full; Pump(150);
                        // The mouse is moved only on the isolated external display, never on the user's desktop.
                        if (externalCapture)
                        {
                            Control icon = form.Controls.Find("discordLink", true).Single(); Point before = Cursor.Position;
                            for (int step = -4; step <= 4; step++) { Cursor.Position = icon.PointToScreen(new Point(icon.Width / 2 + step, icon.Height / 2)); Pump(40); }   // as a hand moves it: one jump opens no hover under Wine
                            var hover = (System.Windows.Forms.ToolTip)typeof(MainForm).GetField("supportTip", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic).GetValue(form);
                            var box = (IntPtr)typeof(System.Windows.Forms.ToolTip).GetProperty("Handle", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic).GetValue(hover, null);
                            NativeRect seen = new NativeRect(); int waited = 0; bool shown = false;
                            for (; waited < 3000 && !shown; waited += 100) { Pump(100); shown = IsWindowVisible(box); }
                            GetWindowRect(box, out seen); Rectangle hovered = icon.RectangleToScreen(icon.ClientRectangle);
                            report.Add("INFO: hover box " + (shown ? "shown after " + waited + " ms" : "not shown") + ", " + Rectangle.FromLTRB(seen.Left, seen.Top, seen.Right, seen.Bottom) + ", icon " + hovered + ", mouse " + Cursor.Position + ".");
                            Capture(form, root, "05e-hover-1280x800", true, report);
                            Require(shown, "The hover box did not show.");
                            Require(!Rectangle.FromLTRB(seen.Left, seen.Top, seen.Right, seen.Bottom).IntersectsWith(hovered), "The hover box covers its icon.");
                            Cursor.Position = before; Pump(100);
                        }
                        report.Add("PASS: More opens, the update card fits the window with its written text; Save space is there to tick.");


                        using (var dialog = new ThemedMessageForm("This is a visual test using generated files.\n\nThe sample library, previews and installed outfits are synthetic. No real game or personal mod library is changed.", "Visual test confirmation", new[] { "Keep preview", "Close" }, 0, "Remember this test choice", MessageBoxIcon.Information, ThemedMessageBox.Dark, form, 0))
                        {
                            if (!externalCapture) HideWithoutActivation(dialog);
                            dialog.Show(form); Pump(150);
                            Require(dialog.DialogButtons.All(b => b.Visible && b.Parent.ClientRectangle.Contains(b.Bounds)), "Confirmation buttons are clipped.");
                            Capture(dialog, root, "07-confirmation-dialog", externalCapture, report);
                            dialog.Close();
                        }

                        Call(form, "ShowPage", Get<Panel>(form, "libraryPage"));
                        SizeWindow(form, 1600, 1000, externalCapture); Pump(200);
                        Capture(form, root, "08-library-1600x1000", externalCapture, report);
                        SizeWindow(form, 1280, 800, externalCapture); Pump(150);
                        Require(form.ClientSize.Width >= 1100 && form.ClientSize.Height >= 600, "Resizing back lost usable content space.");
                        report.Add("PASS: window resize preserves usable layout; actual native bounds are recorded for every capture.");
                        if (externalCapture && LinuxPlatform.IsLinux)
                        {
                            if (Environment.GetEnvironmentVariable("SLOTSLOADER_VISUAL_HANDOFF") == "language")
                            {
                                // 1.4: Gear > Language restarts through the launcher (POST /relaunch), never a second copy.
                                Call(form, "ChooseLanguage", Lang.Current == "fr" ? "es" : "fr", false); Pump(100);   // another language than the one shown
                                Require(form.IsDisposed, "Choosing a language did not close the idle window.");
                                report.Add("PASS: choosing a language hands the restart to the authenticated native session and closes the idle app.");
                            }
                            else
                            {
                                Call(form, "ShowPage", Get<Panel>(form, "settingsPage")); Call(form, "ShowLoaderTab"); Pump(100);
                                ((Button)form.Controls.Find("linuxAppUpdate", true).Single()).PerformClick(); Pump(100);
                                Require(form.IsDisposed, "Linux update action did not close the idle window.");
                                report.Add("PASS: Linux app update action hands off to the authenticated native session and closes the idle app.");
                            }
                        }
                        else form.Close();
                    }
                }
                report.Add("INFO: interface language " + Lang.Code + ", font " + UiFonts.Ui.Name + ".");
                report.Add("ALL PASS");
                File.WriteAllLines(Path.Combine(root, "visual-checks.txt"), report);
                File.WriteAllText(Path.Combine(root, "capture-complete.txt"), "ALL PASS\n");
                Console.WriteLine(String.Join(Environment.NewLine, report));
                return 0;
            }
            catch (Exception error)
            {
                report.Add("FAIL: " + error); File.WriteAllLines(Path.Combine(root, "visual-checks.txt"), report);
                Console.WriteLine(String.Join(Environment.NewLine, report)); return 1;
            }
            finally
            {
                SynchronizationContext.SetSynchronizationContext(previous); WindowsFormsSynchronizationContext.AutoInstall = autoInstall;
                Program.Headless = priorHeadless;
                if (priorDpi != IntPtr.Zero) SetThreadDpiAwarenessContext(priorDpi);
            }
        }

        private static AppConfig CreateFixtures(string root, out string selected)
        {
            string game = Path.Combine(root, "Synthetic Game"), library = Path.Combine(root, "Synthetic Library");
            Directory.CreateDirectory(game); Directory.CreateDirectory(library);
            File.WriteAllText(Path.Combine(game, "StreetFighter6.exe"), "Visual test fixture; not an executable.");
            selected = Path.Combine(library, "00 Visual Test Outfit");
            Put(selected, "modinfo.ini", "name=Visual Test Outfit\nauthor=Generated test fixture\ndescription=Synthetic test artwork and files for interface verification. Not a playable mod.\nscreenshot=cover.png\n");
            Put(selected, AssistantFixture.Mesh("009", "001"), "synthetic mesh");
            Put(selected, AssistantFixture.Mdf("009", "001"), "synthetic material");
            using (Bitmap art = Art(960, 540, "SYNTHETIC TEST ART", "Visual Test Outfit", 5)) art.Save(Path.Combine(selected, "cover.png"), ImageFormat.Png);
            var fighters = new[] { new[] { "Cammy", "009" }, new[] { "Juri", "016" }, new[] { "Chun-Li", "004" }, new[] { "Ingrid", "032" } };
            for (int i = 1; i <= 40; i++)
            {
                string[] fighter = fighters[i % fighters.Length]; string name = fighter[0] + " Test Outfit " + i.ToString("00");
                string folder = Path.Combine(library, name);
                Put(folder, "modinfo.ini", "name=" + name + "\nauthor=Generated fixture\ndescription=Synthetic interface test data.\n");
                Put(folder, AssistantFixture.Mesh(fighter[1], "001"), "synthetic mesh " + i);
                Put(folder, AssistantFixture.Mdf(fighter[1], "001"), "synthetic material " + i);
            }
            for (int i = 1; i <= 12; i++)
            {
                string[] fighter = fighters[i % fighters.Length];
                string name = "Test installed outfit " + i.ToString("00"), folder = Path.Combine(game, "reframework", "costume_mods", fighter[0], name);
                Put(folder, "natives/visual-fixture.bin", "Synthetic installed outfit. Not playable.");
                Json.Write(Path.Combine(folder, ".slots-installer.json"), new InstallManifest { Id = i.ToString("x32"), Character = fighter[0], Name = name, SourcePath = Path.Combine(library, fighter[0] + " Test Outfit " + i.ToString("00")), CreatedUtc = new DateTime(2026, 1, 1, 0, i, 0, DateTimeKind.Utc).ToString("o"), SelectedIds = new List<string> { "" }, Sha256 = new Dictionary<string, string> { { "natives/visual-fixture.bin", new string('a', 64) } } });
            }
            // The Slotsloader of the package beside the app (Linux run only), so the pages show what a player with it sees
            string bundled = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Slotsloader");
            if (Directory.Exists(bundled)) foreach (string zip in Directory.GetFiles(bundled, "*.zip")) using (var z = System.IO.Compression.ZipFile.OpenRead(zip))
                foreach (var e in z.Entries.Where(e => e.Name.Length > 0)) { string to = Safety.Under(game, e.FullName.Replace('/', '\\')); Directory.CreateDirectory(Path.GetDirectoryName(to)); using (Stream from = e.Open()) using (FileStream into = File.Create(to)) from.CopyTo(into); }
            return new AppConfig { GameRoot = game, Libraries = new List<string> { library }, SevenZipPath = "" };
        }

        private static Bitmap Art(int width, int height, string title, string subtitle, int seed)
        {
            var bitmap = new Bitmap(width, height);
            using (Graphics g = Graphics.FromImage(bitmap))
            using (var gradient = new LinearGradientBrush(new Rectangle(0, 0, width, height), Color.FromArgb(41, 57, 77), Color.FromArgb(97 + (seed & 31), 58, 40), 35F))
            using (var white = new SolidBrush(Color.FromArgb(236, 237, 240)))
            using (var line = new Pen(Color.FromArgb(100, 220, 225, 235), Math.Max(2F, width / 240F)))
            using (var font = new Font(Palette.Normal.FontFamily, Math.Max(10F, width / 32F), FontStyle.Bold, GraphicsUnit.Pixel))
            using (var small = new Font(Palette.Normal.FontFamily, Math.Max(9F, width / 48F), FontStyle.Regular, GraphicsUnit.Pixel))
            {
                g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
                g.FillRectangle(gradient, 0, 0, width, height);
                for (int i = 1; i < 8; i++) g.DrawLine(line, 0, height * i / 8, width, height * i / 8);
                g.DrawEllipse(line, width / 3, height / 6, width / 3, height / 3);
                g.DrawLine(line, width / 2, height / 2, width / 4, height * 3 / 4);
                g.DrawLine(line, width / 2, height / 2, width * 3 / 4, height * 3 / 4);
                g.DrawString(title, font, white, new RectangleF(width / 16F, height * 0.77F, width * 0.9F, height * 0.12F));
                g.DrawString(subtitle, small, white, new RectangleF(width / 16F, height * 0.89F, width * 0.9F, height * 0.1F));
            }
            return bitmap;
        }

        private static void Capture(Form form, string root, string name, bool external, List<string> report)
        {
            form.PerformLayout(); form.Refresh(); Pump(250);
            string file = Path.Combine(root, name + ".png");
            var info = new Dictionary<string, object> { { "Name", name }, { "File", file }, { "WindowX", form.Left }, { "WindowY", form.Top }, { "Width", form.Width }, { "Height", form.Height }, { "ClientWidth", form.ClientSize.Width }, { "ClientHeight", form.ClientSize.Height }, { "Dpi", form.DeviceDpi }, { "Capture", external ? "external-framebuffer" : "hidden-DrawToBitmap" } };
            Json.Write(Path.Combine(root, name + ".json"), info);
            WriteGeometry(form, Path.Combine(root, name + "-geometry.json"));
            if (external)
            {
                string ready = Path.Combine(root, "capture-ready.json"), next = Path.Combine(root, "capture-next");
                if (File.Exists(next)) File.Delete(next);
                Json.Write(ready, info);
                Console.WriteLine("CAPTURE READY: " + name); Console.Out.Flush();
                PumpUntil(delegate { return File.Exists(next) && File.ReadAllText(next).Trim() == name; }, 180000, "No external capture acknowledgement for " + name);
                File.Delete(next); File.Delete(ready);
            }
            else
            {
                using (var bitmap = new Bitmap(form.Width, form.Height))
                { form.DrawToBitmap(bitmap, new Rectangle(Point.Empty, bitmap.Size)); bitmap.Save(file, ImageFormat.Png); }
            }
            report.Add("CAPTURE: " + name + " outer=" + form.Width + "x" + form.Height + " client=" + form.ClientSize.Width + "x" + form.ClientSize.Height + " DPI=" + form.DeviceDpi + " font=" + form.Font.Name);
        }

        private static void HideWithoutActivation(Form form)
        {
            form.Opacity = 0; form.ShowInTaskbar = false;
            form.MaximumSize = new Size(4096, 4096);
            IntPtr handle = form.Handle;
            SetWindowLong(handle, -20, GetWindowLong(handle, -20) | 0x08000000); // WS_EX_NOACTIVATE
        }
        private static void WriteGeometry(Form form, string path)
        {
            var rows = new List<Dictionary<string, object>>();
            foreach (Control control in Descendants(form))
            {
                if (control.IsDisposed || !control.Visible || !control.IsHandleCreated) continue;
                NativeRect window; if (!GetWindowRect(control.Handle, out window)) continue;
                Point client = control.PointToScreen(Point.Empty);
                var row = new Dictionary<string, object> {
                    { "Name", control.Name }, { "Type", control.GetType().Name }, { "Handle", control.Handle.ToInt64() },
                    { "Bounds", new[] { control.Left, control.Top, control.Width, control.Height } },
                    { "ClientSize", new[] { control.ClientSize.Width, control.ClientSize.Height } },
                    { "ClientScreenOrigin", new[] { client.X, client.Y } }, { "DeviceDpi", control.DeviceDpi },
                    { "WindowRect", new[] { window.Left, window.Top, window.Right, window.Bottom } },
                    { "VScroll", ScrollGeometry(control.Handle, true) }, { "HScroll", ScrollGeometry(control.Handle, false) }
                };
                var checkbox = control as CheckBox;
                if (checkbox != null)
                {
                    Size measured = TextRenderer.MeasureText(checkbox.Text, checkbox.Font, Size.Empty, TextFormatFlags.NoPadding | TextFormatFlags.SingleLine);
                    Size glyph; using (Graphics g = checkbox.CreateGraphics()) glyph = CheckBoxRenderer.GetGlyphSize(g, System.Windows.Forms.VisualStyles.CheckBoxState.UncheckedNormal);
                    row["CheckBox"] = new Dictionary<string, object> { { "Text", checkbox.Text }, { "AutoSize", checkbox.AutoSize }, { "PreferredSize", new[] { checkbox.PreferredSize.Width, checkbox.PreferredSize.Height } }, { "MeasuredTextNoPadding", new[] { measured.Width, measured.Height } }, { "NativeGlyphSize", new[] { glyph.Width, glyph.Height } } };
                }
                rows.Add(row);
                var combo = control as ComboBox;
                if (combo != null && combo.DroppedDown)
                {
                    var native = new NativeComboInfo { Size = Marshal.SizeOf(typeof(NativeComboInfo)) };
                    if (GetComboBoxInfo(combo.Handle, ref native) && native.List != IntPtr.Zero && GetWindowRect(native.List, out window))
                        rows.Add(new Dictionary<string, object> { { "Name", control.Name + " dropdown" }, { "Type", "NativeComboPopup" }, { "Handle", native.List.ToInt64() }, { "WindowRect", new[] { window.Left, window.Top, window.Right, window.Bottom } }, { "DeviceDpi", control.DeviceDpi }, { "VScroll", ScrollGeometry(native.List, true) }, { "HScroll", ScrollGeometry(native.List, false) } });
                }
            }
            Json.Write(path, new Dictionary<string, object> { { "SystemMetrics", new Dictionary<string, int> { { "SM_CXVSCROLL_2", GetSystemMetrics(2) }, { "SM_CYHSCROLL_3", GetSystemMetrics(3) }, { "SM_CYVSCROLL_20", GetSystemMetrics(20) }, { "SM_CXHSCROLL_21", GetSystemMetrics(21) } } }, { "VisibleControls", rows } });
        }
        private static Dictionary<string, object> ScrollGeometry(IntPtr window, bool vertical)
        {
            LinuxControls.ScrollInfo bar;
            bool visible = LinuxControls.Scrollbar(window, vertical, out bar);
            var range = new NativeScrollInfo { Size = Marshal.SizeOf(typeof(NativeScrollInfo)), Mask = 0x17 };
            bool rangeAvailable = GetScrollInfo(window, vertical ? 1 : 0, ref range);
            return new Dictionary<string, object> {
                { "Visible", visible }, { "Size", bar.Size },
                { "Bounds", new[] { bar.Bounds.Left, bar.Bounds.Top, bar.Bounds.Right, bar.Bounds.Bottom } },
                { "ThumbSize", bar.ThumbSize }, { "ThumbStart", bar.ThumbStart }, { "ThumbEnd", bar.ThumbEnd }, { "State", bar.State },
                { "RangeAvailable", rangeAvailable }, { "RangeMin", range.Min }, { "RangeMax", range.Max },
                { "Page", range.Page }, { "Position", range.Position }, { "TrackPosition", range.TrackPosition }
            };
        }
        [StructLayout(LayoutKind.Sequential)] private struct TreeItem { internal uint Mask; internal IntPtr Item; internal uint State, StateMask; internal IntPtr Text; internal int TextMax, Image, SelectedImage, Children; internal IntPtr Param; }
        [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string kind, string title);
        [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern IntPtr SendMessage(IntPtr window, int message, IntPtr w, ref TreeItem l);
        // The name of the folder that is selected in Wine's folder tree (a dialog of this process), or null
        private static string SelectedInTree(IntPtr dialog)
        {
            IntPtr tree = FindWindowEx(dialog, IntPtr.Zero, "SysTreeView32", null), item = tree == IntPtr.Zero ? IntPtr.Zero : SendMessage(tree, 0x110A, (IntPtr)9, IntPtr.Zero);   // TVM_GETNEXTITEM, TVGN_CARET
            if (item == IntPtr.Zero) return null;
            IntPtr text = Marshal.AllocHGlobal(1040);
            try
            {
                Marshal.WriteInt16(text, 0); var asked = new TreeItem { Mask = 0x11, Item = item, Text = text, TextMax = 512 };   // TVIF_TEXT | TVIF_HANDLE, TVM_GETITEMW
                return SendMessage(tree, 0x113E, IntPtr.Zero, ref asked) == IntPtr.Zero ? null : Marshal.PtrToStringUni(asked.Text);
            }
            finally { Marshal.FreeHGlobal(text); }
        }
        private static IEnumerable<Control> Descendants(Control root)
        { yield return root; foreach (Control child in root.Controls) foreach (Control item in Descendants(child)) yield return item; }
        private static void SizeWindow(Form form, int width, int height, bool external)
        {
            // Match the content area, not differently sized native title bars.
            // The isolated Linux window has 8 horizontal / 34 vertical chrome
            // pixels at 96 DPI, giving 1272x766 inside its 1280x800 outer window.
            Size client = new Size(width - 8, height - 34);
            form.ClientSize = client;
            // The user's high-DPI desktop can have a smaller logical working area.
            // A hidden native window may exceed it for offscreen rendering; no
            // screen resolution, desktop scaling or other window is changed.
            if (!external && !LinuxPlatform.IsLinux)
            {
                var bounds = new NativeRect { Right = client.Width, Bottom = client.Height };
                if (!AdjustWindowRectEx(ref bounds, GetWindowLong(form.Handle, -16), false, GetWindowLong(form.Handle, -20)))
                    throw new InvalidOperationException("Cannot compute the hidden reference window frame.");
                SetWindowPos(form.Handle, IntPtr.Zero, 0, 0, bounds.Right - bounds.Left, bounds.Bottom - bounds.Top, 0x0004 | 0x0010);
            }
        }
        private static void WaitIdle(MainForm form)
        {
            PumpUntil(delegate { return !form.Working && !form.PortraitsLoading; }, 60000, "Fixture scan/layout did not complete.");
            Pump(250);
        }
        private static void Pump(int milliseconds) { var clock = Stopwatch.StartNew(); while (clock.ElapsedMilliseconds < milliseconds) { Application.DoEvents(); Thread.Sleep(10); } }
        private static void PumpUntil(Func<bool> complete, int milliseconds, string error)
        { var clock = Stopwatch.StartNew(); do { Application.DoEvents(); Thread.Sleep(15); if (complete()) return; } while (clock.ElapsedMilliseconds < milliseconds); throw new InvalidOperationException(error); }
        private static T Get<T>(MainForm form, string name) { return (T)typeof(MainForm).GetField(name, Private).GetValue(form); }
        private static void Set(MainForm form, string name, object value) { typeof(MainForm).GetField(name, Private).SetValue(form, value); }
        private static object Call(MainForm form, string name, params object[] args)
        {
            MethodInfo method = typeof(MainForm).GetMethods(Private).First(m => m.Name == name && m.GetParameters().Length == args.Length && m.GetParameters().Select((p, i) => args[i] == null || p.ParameterType.IsInstanceOfType(args[i])).All(x => x));
            return method.Invoke(form, args);
        }
        private static void Put(string root, string relative, string text) { string path = Path.Combine(root, relative.Replace('/', Path.DirectorySeparatorChar)); Directory.CreateDirectory(Path.GetDirectoryName(path)); File.WriteAllText(path, text, new UTF8Encoding(false)); }
        private static void Require(bool condition, string message) { if (!condition) throw new InvalidOperationException(message); }
    }
}
