using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 13 Nov 2026 (the user, about the in-game switches on the former Updates tab: "repurpose this section into slots
    // loader ... and we could also possibly add an image preview section for each option. To help users learn what is
    // what. For now, you could use placeholder images"): Settings > Slotsloader. What a Slotsloader of the suite line may
    // add to the game's menus and the outfit other players see (LoaderFlags.cs) stand here in one column; beside them a
    // picture of the option the pointer or the keyboard is on, with its name and what it does. More loader settings go
    // here later. The update settings stand above them (MainFormUpdates.AddUpdateSettings): there is no Updates tab.
    //
    // Pictures: assets\loader-previews\<id>.jpg or .png (LoaderMenu ids, and "others-see"), embedded by build.ps1 as
    // SlotsInstaller.LoaderPreview.<id>.jpg / .png. An option without a picture gets a drawn placeholder, so a picture can be
    // added later by dropping its file in that folder.
    internal sealed partial class MainForm
    {
        private FlatButton settingsLoaderTab;
        private Panel settingsLoaderPanel;
        private LoaderPreviewPanel settingsLoaderPreview;

        // The whole tab fits the smallest window (UpdateChecks): a row of options is this high there and everywhere.
        private const int OptionRow = 26;
        private Panel BuildLoaderSettings()
        {
            var panel = new Panel { Dock = DockStyle.Fill, Visible = false, Padding = new Padding(0, 8, 0, 0), Name = "settingsLoaderPanel" };
            // Upper section: the update settings (the user, 13 Nov 2026: no Updates tab of their own; above the Slotsloader
            // options, which then do not start right under the tab). Lower section: the options and their picture.
            Action<Control> addRow = delegate(Control c) { c.Dock = DockStyle.Top; panel.Controls.Add(c); c.BringToFront(); };
            AddUpdateSettings(addRow);
            addRow(Rhythm.Gap(Rhythm.Group));
            var lower = new Panel { Dock = DockStyle.Fill, Name = "settingsLoaderLower" };
            var column = new Panel { Dock = DockStyle.Left, Width = 538, AutoScroll = true, Name = "settingsLoaderColumn" };   // (scrolls only with More open in a low window)
            Action<Control> add = delegate(Control c) { c.Dock = DockStyle.Top; column.Controls.Add(c); c.BringToFront(); };
            // Off unless ticked (the user: no added menus in the game unless asked for). The update check inside the game
            // is no option: the user did not want it even as a choice, the Manager always keeps it off.
            Label inGame = Caption("ADDED TO THE GAME'S MENUS"); inGame.Name = "settingsGameCaption"; add(inGame);
            // One box per addition (the user: "split in different options so i can pick and choose"), in two columns: with
            // the update settings above them, one column would not fit the smallest window.
            // 26 Dec 2026: Battle Damage is no menu but the setting itself: it stands with Save space under OTHER SETTINGS.
            // 28 Dec 2026 (the user: ">more after first 4 entries and list them there"): the first four, then the others under More.
            var settings = new List<CheckBox>();
            Func<int, string, TableLayoutPanel> menuGrid = delegate(int count, string name)
            {
                int rows = (count + 1) / 2;
                var made = new TableLayoutPanel { Height = OptionRow * rows, ColumnCount = 2, RowCount = rows, Margin = Padding.Empty, Padding = Padding.Empty, Name = name };
                made.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50)); made.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
                for (int r = 0; r < rows; r++) made.RowStyles.Add(new RowStyle(SizeType.Percent, 100f / rows));
                return made;
            };
            TableLayoutPanel grid = menuGrid(LoaderMenu.Shown.Count(m => m.IsRow && !m.InMore), "settingsGameMenusGrid"), more = menuGrid(LoaderMenu.Shown.Count(m => m.InMore), "settingsGameMoreGrid");
            settingsGameMenus = new CheckBox[LoaderMenu.Shown.Length];
            for (int i = 0; i < settingsGameMenus.Length; i++)
            {
                LoaderMenu menu = LoaderMenu.Shown[i];
                var box = new CheckBox { Text = menu.Label, Dock = DockStyle.Fill, Margin = Padding.Empty, ForeColor = Palette.Text, Font = Palette.Small, Padding = new Padding(2, 0, 0, 0), Name = "settingsGameMenu_" + menu.Id, AccessibleName = menu.IsRow ? "Show in the game: " + menu.Label : menu.Label, AccessibleDescription = menu.About };
                box.CheckedChanged += delegate { SaveLoaderFlags(menu); };
                box.MouseEnter += delegate { ShowLoaderPreview(menu.Id); };
                box.Enter += delegate { ShowLoaderPreview(menu.Id); };
                settingsGameMenus[i] = box;
                TableLayoutPanel into = menu.InMore ? more : grid;
                if (menu.IsRow) into.Controls.Add(box, into.Controls.Count % 2, into.Controls.Count / 2); else settings.Add(box);
            }
            add(grid);
            settingsGameMore = Button("More", false, 140, delegate { ShowMoreMenus(!settingsGameMoreGrid.Visible); });
            settingsGameMore.Height = OptionRow; settingsGameMore.Font = Palette.Small; settingsGameMore.TextAlign = ContentAlignment.MiddleLeft; settingsGameMore.Name = "settingsGameMore"; settingsGameMore.Margin = Padding.Empty;
            var moreRow = new Panel { Height = OptionRow + 6, Padding = new Padding(0, 4, 0, 2), Name = "settingsGameMoreRow" };
            settingsGameMore.Dock = DockStyle.Left; moreRow.Controls.Add(settingsGameMore); add(moreRow);
            more.Visible = false; settingsGameMoreGrid = more; add(more);
            add(Rhythm.Gap(Rhythm.AfterAction));
            // The loader's own game setting "Outfit Others See", set here so its row need not be added to the game's menus.
            // The change is written to the game folder once (LoaderFlags.WriteOthersSee).
            Label othersCaption = Caption("OTHER PLAYERS SEE YOUR EXTRA OUTFITS AS"); othersCaption.Name = "settingsOthersSeeCaption"; add(othersCaption);
            string[] seen = LoaderFlags.OthersSeeChoices;
            // 30 Dec 2026: Random is the sixth, so two rows of three; with it, how often each outfit comes up stands beside that outfit
            const int across = 3;
            var others = new TableLayoutPanel { Height = 2 * OptionRow, ColumnCount = 2 * across, RowCount = 2, Margin = Padding.Empty, Padding = Padding.Empty, Name = "settingsOthersSeeRow" };
            for (int i = 0; i < across; i++) { others.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 17.5f)); others.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100f / across - 17.5f)); }   // the chance close to its own outfit, a gap before the next
            others.RowStyles.Add(new RowStyle(SizeType.Percent, 50f)); others.RowStyles.Add(new RowStyle(SizeType.Percent, 50f));
            settingsOthersSee = new RadioButton[seen.Length]; settingsOthersSeeChances = new CountPill[LoaderFlags.OthersSeeDrawn];
            for (int i = 0; i < seen.Length; i++)
            {
                string value = seen[i];
                var radio = new RadioButton { Text = value, Dock = DockStyle.Fill, Margin = Padding.Empty, ForeColor = Palette.Text, Font = Palette.Small, Padding = new Padding(2, 0, 0, 0), Name = "settingsOthersSee_" + i, AccessibleName = "Other players see your extra outfits as " + value, AccessibleDescription = LoaderMenu.OthersSeeAbout };
                radio.CheckedChanged += delegate { if (radio.Checked) SaveOthersSee(value); };
                radio.MouseEnter += delegate { ShowLoaderPreview(LoaderMenu.OthersSeeId); };
                radio.Enter += delegate { ShowLoaderPreview(LoaderMenu.OthersSeeId); };
                // The arrows go from choice to choice: Windows' own way takes the chances between them for choices and changes a count
                int place = i;
                radio.PreviewKeyDown += delegate(object s, PreviewKeyDownEventArgs e) { if (ArrowStep(e.KeyCode) != 0) e.IsInputKey = true; };
                radio.KeyDown += delegate(object s, KeyEventArgs e)
                {
                    int step = ArrowStep(e.KeyCode); if (step == 0) return;
                    e.Handled = true;
                    for (int k = 1; k < settingsOthersSee.Length; k++)
                    {
                        RadioButton to = settingsOthersSee[(place + step * k + settingsOthersSee.Length * k) % settingsOthersSee.Length];
                        if (!to.AutoCheck) continue;   // not offered
                        to.Focus(); to.Checked = true; return;
                    }
                };
                settingsOthersSee[i] = radio; others.Controls.Add(radio, 2 * (i % across), i / across);
                if (i >= settingsOthersSeeChances.Length) continue;
                var pill = new CountPill { Anchor = AnchorStyles.Left, Margin = Padding.Empty, Visible = false, Name = "settingsOthersSeeChance_" + i, AccessibleName = "How often " + value + " comes up" };
                pill.ValueChanged += delegate { SaveOthersSeeChances(); };
                pill.MouseEnter += delegate { ShowLoaderPreview(LoaderMenu.OthersSeeId); };
                pill.Enter += delegate { ShowLoaderPreview(LoaderMenu.OthersSeeId); };
                settingsOthersSeeChances[i] = pill; others.Controls.Add(pill, 2 * (i % across) + 1, i / across);
            }
            add(others);
            // 29 Dec 2026 (the user: "with a notice that if you don't own these - it won't work"): always in view, under the choices
            settingsOthersSeeNote = new NoteLabel { Height = 22, ForeColor = Palette.Muted, Font = Palette.Small, Name = "settingsOthersSeeNote" };
            add(settingsOthersSeeNote); add(Rhythm.Gap(Rhythm.AfterAction));
            Label otherCaption = Caption("OTHER SETTINGS"); otherCaption.Name = "settingsOtherCaption"; add(otherCaption);
            // 25 Dec 2026 (OutfitLinks.cs): saves about as much space as the installed extra outfits' big textures take
            settingsKeepOnce = new CheckBox { Text = LinkedOutfitsLabel, Dock = DockStyle.Fill, Margin = Padding.Empty, ForeColor = Palette.Text, Font = Palette.Small, Padding = new Padding(2, 0, 0, 0), Name = "settingsKeepOnce", AccessibleName = LinkedOutfitsLabel, AccessibleDescription = LinkedOutfitsAbout };
            settingsKeepOnce.CheckedChanged += delegate { SaveLinkedOutfits(); };
            settingsKeepOnce.MouseEnter += delegate { ShowLoaderPreview(LinkedOutfitsId); };
            settingsKeepOnce.Enter += delegate { ShowLoaderPreview(LinkedOutfitsId); };
            var otherRow = new TableLayoutPanel { Height = OptionRow, ColumnCount = 2, RowCount = 1, Margin = Padding.Empty, Padding = Padding.Empty, Name = "settingsOtherRow" };
            otherRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 27)); otherRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 73)); otherRow.RowStyles.Add(new RowStyle(SizeType.Percent, 100f));
            otherRow.Controls.Add(settings[0], 0, 0); otherRow.Controls.Add(settingsKeepOnce, 1, 0); add(otherRow);
            settingsGameNote = new NoteLabel { Height = 26, ForeColor = Palette.Muted, Font = Palette.Small, Name = "settingsGameNote" };
            add(settingsGameNote);
            settingsLoaderPreview = new LoaderPreviewPanel { Dock = DockStyle.Fill, Name = "settingsLoaderPreview" };
            lower.Controls.Add(column); lower.Controls.Add(settingsLoaderPreview); settingsLoaderPreview.BringToFront();
            panel.Controls.Add(lower); lower.BringToFront();
            ShowLoaderPreview(LoaderMenu.Shown[0].Id);
            return panel;
        }

        private static int ArrowStep(Keys k) { return k == Keys.Right || k == Keys.Down ? 1 : k == Keys.Left || k == Keys.Up ? -1 : 0; }
        // More: closed at every start. Closed, it says how many of its options are on, so none is on unseen.
        private FlatButton settingsGameMore;
        private Control settingsGameMoreGrid;
        internal void ShowMoreMenus(bool open) { settingsGameMoreGrid.Visible = open; UpdateMoreMenus(); }
        private void UpdateMoreMenus()
        {
            if (settingsGameMore == null) return;
            int on = 0; for (int i = 0; i < settingsGameMenus.Length; i++) if (LoaderMenu.Shown[i].InMore && settingsGameMenus[i].Checked) on++;
            bool open = settingsGameMoreGrid.Visible;
            settingsGameMore.Text = open ? "▾  Less" : on == 0 ? "▸  More" : "▸  More (" + on + " on)";
            settingsGameMore.AccessibleName = open ? "Hide the other options" : "Show the other options";
        }

        // The picture and words of one option: a LoaderMenu id, or LoaderMenu.OthersSeeId.
        private void ShowLoaderPreview(string id)
        {
            if (settingsLoaderPreview == null) return;
            LoaderMenu menu = LoaderMenu.ById(id);
            if (menu != null) settingsLoaderPreview.Show(menu.Id, menu.Label, menu.About);
            else if (id == LoaderMenu.OthersSeeId) settingsLoaderPreview.Show(id, LoaderMenu.OthersSeeLabel, LoaderMenu.OthersSeeAbout);
            else if (id == LinkedOutfitsId) settingsLoaderPreview.Show(id, LinkedOutfitsLabel, LinkedOutfitsAbout);
        }

        // 25 Dec 2026: the extra outfits' big textures kept once (OutfitLinks.cs). Off until ticked. Ticking compares every
        // installed outfit with its mod; unticking puts all files back first.
        internal const string LinkedOutfitsId = "keep-once", LinkedOutfitsLabel = "Save space: don't keep big textures twice";
        internal const string LinkedOutfitsAbout = "Slotsloader already copies your extra outfits into its own costume pak. With this on, the big textures in the costume_mods folder are emptied once they are in that pak. Outfits look the same in the game. The Manager puts the files back from the pak or your mod library whenever they are needed, so keep your mods in the library. Outfits with added parts, or whose mod is not in the library, keep all their files. Untick to put everything back.";
        private CheckBox settingsKeepOnce;
        private void SaveLinkedOutfits()
        {
            if (!loadingUpdateFields) SetLinkedOutfits(settingsKeepOnce.Checked, settingsPage);
        }
        // The box, or the one-time notice (MainFormSpaceOffer.cs)
        private void SetLinkedOutfits(bool on, Panel page)
        {
            string root = config.CostumeRoot, sevenZip = config.SevenZipPath;
            if (busy || GameReadOnly || String.IsNullOrWhiteSpace(config.GameRoot) || !Directory.Exists(config.GameRoot)) { LoadLoaderFlagFields(); return; }
            Exception failed = null; bool cancelled = false;   // the box shows the setting as it is, whatever happened
            Work(on ? "Comparing your outfits with the library…" : "Putting textures back…", delegate
            {
                try { return on ? OutfitLinks.TurnOn(root, sevenZip) : OutfitLinks.TurnOff(root, sevenZip); }
                catch (OperationCanceledException) { cancelled = true; return on ? "Cancelled. Nothing was changed." : "Cancelled. The setting stays on."; }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; failed = ex; return ""; }
            }, delegate(string done)
            {
                LoadLoaderFlagFields();
                if (OutfitLinks.On()) RemoveSpaceOffer();
                if (failed != null) Error(failed); else SetPageStatus(page, done, cancelled ? Palette.Muted : Palette.Green);
            });
            if (!busy) LoadLoaderFlagFields();
        }

        private void ShowLoaderTab()
        {
            foreach (Control c in settingsGeneralParts) c.Visible = false;
            settingsReplacePanel.Visible = false;
            HideAboutTab();
            settingsLoaderPanel.Visible = true; settingsLoaderPanel.BringToFront();
            settingsGeneralTab.SetActive(false); settingsReplaceTab.SetActive(false); settingsLoaderTab.SetActive(true);
            LoadUpdateFields();
            LoadLoaderFlagFieldsSoon();
        }
        private void HideLoaderTab() { if (settingsLoaderPanel != null) { settingsLoaderPanel.Visible = false; settingsLoaderTab.SetActive(false); } }
    }

    // One option's picture (16:9, at most 480 wide, smaller in a narrow window), its name and what it does. No picture
    // file yet: a drawn placeholder. Lighter surfaces only (Raised on the page's Surface).
    internal sealed class LoaderPreviewPanel : Control
    {
        private readonly Dictionary<string, Image> pictures = new Dictionary<string, Image>(StringComparer.OrdinalIgnoreCase);
        internal string OptionId { get; private set; }
        internal string Title { get; private set; }
        internal string About { get; private set; }
        internal bool HasPicture { get { return OptionId != null && Picture(OptionId) != null; } }
        // 3 Dec 2026: an option may have more pictures (<id>.2.png, <id>.3.png: the names on Fighter Settings and in
        // Training): they take turns every few seconds, a click shows the next, dots under the picture say which.
        internal int Shown;
        private readonly Timer turns = new Timer { Interval = 4000 };

        internal LoaderPreviewPanel()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
            SetStyle(ControlStyles.Selectable, false);
            BackColor = Palette.Surface; OptionId = Title = About = "";
            turns.Tick += delegate { int n = Count(OptionId); if (n > 1 && Visible) { Shown = (Shown + 1) % n; Invalidate(); } };
        }
        protected override void OnMouseClick(MouseEventArgs e)
        {
            base.OnMouseClick(e);
            int n = Count(OptionId);
            if (n > 1 && PictureBounds.Contains(e.Location)) { Shown = (Shown + 1) % n; turns.Stop(); turns.Start(); Invalidate(); }
        }
        // How many pictures an option has: the first, then .2, .3 ... while there is one
        internal int Count(string id)
        {
            if (String.IsNullOrEmpty(id) || Picture(id) == null) return 0;
            int n = 1; while (Picture(id + "." + (n + 1)) != null) n++;
            return n;
        }

        internal void Show(string id, string title, string about)
        {
            if (OptionId == id && Title == title && About == about) return;
            OptionId = id; Title = title ?? ""; About = about ?? ""; Shown = 0;
            turns.Stop(); if (Count(id) > 1) turns.Start();
            Cursor = Count(id) > 1 ? Cursors.Hand : Cursors.Default;
            AccessibleName = Title; AccessibleDescription = About;
            Invalidate();
        }

        // 3 Dec 2026 (the user: a smaller exe): the pictures are JPEG, about an eighth of a PNG at this size; a PNG still
        // works. The others-see choice shows the Outfit Others See row, so it uses that file. (The user, 3 Dec 2026: Mod names and Mod name on Fighter Settings each have their own picture: the Training costume list, the Fighter Settings screen.)
        private static readonly Dictionary<string, string> SameAs = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) { { LoaderMenu.OthersSeeId, "online-outfit" } };
        internal static string ResourceName(string id, string extension) { string shared; return "SlotsInstaller.LoaderPreview." + (SameAs.TryGetValue(id, out shared) ? shared : id) + extension; }
        private Image Picture(string id)
        {
            Image image;
            if (pictures.TryGetValue(id, out image)) return image;
            try
            {
                foreach (string extension in new[] { ".jpg", ".png" })
                    using (Stream stream = typeof(LoaderPreviewPanel).Assembly.GetManifestResourceStream(ResourceName(id, extension)))
                        if (stream != null) { using (Image decoded = Image.FromStream(stream)) image = new Bitmap(decoded); break; }
            }
            catch (ArgumentException) { image = null; }   // not a picture: the placeholder
            pictures[id] = image;
            return image;
        }

        // Where the picture stands: after a gap from the options, as wide as the panel allows up to 480, and no taller
        // than leaves room under it for the name and three lines of words (a short window gets a smaller picture).
        internal Rectangle PictureBounds
        {
            get
            {
                int left = DpiMetrics.Px(this, 28), top = DpiMetrics.Px(this, 4);
                int byWidth = ClientSize.Width - left - DpiMetrics.Px(this, 12), byHeight = (ClientSize.Height - top - DpiMetrics.Px(this, 100)) * 16 / 9;
                int width = Math.Max(DpiMetrics.Px(this, 120), Math.Min(DpiMetrics.Px(this, 480), Math.Min(byWidth, byHeight)));
                return new Rectangle(left, top, width, width * 9 / 16);
            }
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.Clear(BackColor);
            if (String.IsNullOrEmpty(OptionId)) return;
            Rectangle box = PictureBounds;
            if (OptionId == MainForm.LinkedOutfitsId)   // nothing to picture: its words alone
            {
                const TextFormatFlags words = TextFormatFlags.Left | TextFormatFlags.Top | TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding;
                Size head = TextRenderer.MeasureText(g, Title, Palette.Strong, new Size(box.Width, Int32.MaxValue), words);
                TextRenderer.DrawText(g, Title, Palette.Strong, new Rectangle(box.Left, box.Top, box.Width, head.Height), Palette.Text, words);
                int under = box.Top + head.Height + DpiMetrics.Px(this, 6);
                TextRenderer.DrawText(g, About, Palette.Small, new Rectangle(box.Left, under, box.Width, Math.Max(0, ClientSize.Height - under)), Palette.Muted, words);
                return;
            }
            using (var back = new SolidBrush(Palette.Raised)) g.FillRectangle(back, box);
            int pictureCount = Count(OptionId);
            Image picture = Picture(Shown > 0 && Shown < pictureCount ? OptionId + "." + (Shown + 1) : OptionId);
            if (picture != null)
            {
                // Whole picture, its own proportions, centred.
                float scale = Math.Min((float)box.Width / picture.Width, (float)box.Height / picture.Height);
                int w = Math.Max(1, (int)(picture.Width * scale)), h = Math.Max(1, (int)(picture.Height * scale));
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.DrawImage(picture, new Rectangle(box.Left + (box.Width - w) / 2, box.Top + (box.Height - h) / 2, w, h));
            }
            else DrawPlaceholder(g, box);
            using (var edge = new Pen(Palette.Border)) g.DrawRectangle(edge, box.Left, box.Top, box.Width - 1, box.Height - 1);
            int y = box.Bottom + DpiMetrics.Px(this, 14);
            if (pictureCount > 1)   // which picture: a dot each, the shown one in the accent colour
            {
                int d = DpiMetrics.Px(this, 7), gap = DpiMetrics.Px(this, 6), x = box.Left + (box.Width - (pictureCount * d + (pictureCount - 1) * gap)) / 2;
                g.SmoothingMode = SmoothingMode.AntiAlias;
                for (int i = 0; i < pictureCount; i++) using (var dot = new SolidBrush(i == Shown ? Palette.Accent : Palette.Border)) g.FillEllipse(dot, x + i * (d + gap), box.Bottom + DpiMetrics.Px(this, 6), d, d);
                g.SmoothingMode = SmoothingMode.Default;
                y += DpiMetrics.Px(this, 8);
            }
            const TextFormatFlags flags = TextFormatFlags.Left | TextFormatFlags.Top | TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding;
            Size title = TextRenderer.MeasureText(g, Title, Palette.Strong, new Size(box.Width, Int32.MaxValue), flags);
            TextRenderer.DrawText(g, Title, Palette.Strong, new Rectangle(box.Left, y, box.Width, title.Height), Palette.Text, flags);
            y += title.Height + DpiMetrics.Px(this, 6);
            TextRenderer.DrawText(g, About, Palette.Small, new Rectangle(box.Left, y, box.Width, Math.Max(0, ClientSize.Height - y)), Palette.Muted, flags);
        }

        // A framed "picture" sign and two lines: there is no picture of this option yet.
        private void DrawPlaceholder(Graphics g, Rectangle box)
        {
            int s = DpiMetrics.Px(this, 44);
            var sign = new Rectangle(box.Left + (box.Width - s) / 2, box.Top + box.Height / 2 - s, s, s * 3 / 4);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            using (var pen = new Pen(Palette.Muted, Math.Max(1f, DpiMetrics.Px(this, 2))) { LineJoin = LineJoin.Round })
            {
                g.DrawRectangle(pen, sign);
                g.DrawLines(pen, new[] { new Point(sign.Left + s / 8, sign.Bottom - s / 8), new Point(sign.Left + s * 3 / 8, sign.Top + s * 3 / 8), new Point(sign.Left + s * 5 / 8, sign.Bottom - s / 4), new Point(sign.Left + s * 3 / 4, sign.Top + s / 2 - s / 16), new Point(sign.Right - s / 8, sign.Bottom - s / 8) });
                g.DrawEllipse(pen, sign.Right - s * 5 / 16, sign.Top + s / 8, s / 8, s / 8);
            }
            g.SmoothingMode = SmoothingMode.Default;
            const TextFormatFlags centre = TextFormatFlags.HorizontalCenter | TextFormatFlags.Top | TextFormatFlags.NoPrefix | TextFormatFlags.EndEllipsis;
            int y = sign.Bottom + DpiMetrics.Px(this, 12), line = DpiMetrics.Px(this, 20);
            TextRenderer.DrawText(g, Title, Palette.Small, new Rectangle(box.Left + 8, y, box.Width - 16, line), Palette.Text, centre);
            TextRenderer.DrawText(g, "Picture to come", Palette.Small, new Rectangle(box.Left + 8, y + line, box.Width - 16, line), Palette.Muted, centre);
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing) { turns.Dispose(); foreach (Image image in pictures.Values) if (image != null) image.Dispose(); pictures.Clear(); }
            base.Dispose(disposing);
        }
    }
}
