using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 2.3.0 library Filters panel: shown to the right of the library list, in place of the options column
    // (the inspector and footer stay). One screen, top to bottom: the "FIGHTERS" line (summary, Clear), the
    // fighter grid, and three tiles in the same style: REFramework & code and Misc (kinds; each shows its kind chips
    // when selected) and Installed (a narrowing toggle). The panel scrolls only when the window is too short for it.
    internal sealed class FilterPanel : Panel
    {
        // 1.0.16: the "tools" tile is "REFramework & code" (LibraryCode; was "Tool mods"); its id stays, so saved views keep it.
        internal const string ToolsKind = "tools", MiscKind = "misc", InstalledKind = "installed", LibraryPrefix = "lib:";
        internal const string CodeTile = "REFramework & code";
        internal static readonly string[] CodeTileLines = { "REFramework", "& code" };   // too wide for one line on a tile
        internal static readonly string[] CodeTileShort = { "REF" };   // 1.8: on the smallest tiles (the caption above has it in full)
        private static List<KeyValuePair<string, string>> KindTiles() { return new List<KeyValuePair<string, string>> { new KeyValuePair<string, string>(ToolsKind, CodeTile), new KeyValuePair<string, string>(MiscKind, "Misc"), new KeyValuePair<string, string>(InstalledKind, "Installed") }; }
        private void SetTiles(List<KeyValuePair<string, string>> tiles) { Kinds.SetFighters(tiles); foreach (FighterCard c in Kinds.Cards) if (c.Code == ToolsKind) { c.Lines = CodeTileLines; c.ShortLines = CodeTileShort; } }
        // Hover text of the tiles (library tiles: the full path).
        internal event EventHandler FiltersChanged;
        internal readonly FighterGrid Grid = new FighterGrid { ClickReplaces = true };   // one fighter at a time; Ctrl+click adds
        internal readonly FighterGrid Kinds = new FighterGrid { KeepOrder = true };
        // 1.0.16: CodeChips (Scripts, Plugins, REFramework, Code injectors; Tag = the LibraryCode kind) show under the
        // tiles while REFramework & code is selected, like the Misc chips; MainForm.RefreshFacetRows fills both.
        internal readonly FlowLayoutPanel MiscChips, CodeChips;
        internal readonly Label Title, KindsTitle;
        // 1.0.8: MY FILTERS, the user's keyword filters (LibraryFilters.cs): one chip each, "+ New filter", and the
        // inline editor below them (MainFormCustomFilters.cs fills and drives them).
        internal readonly FlowLayoutPanel CustomChips;
        internal readonly Label CustomTitle;
        internal readonly CustomFilterEditor Editor;
        private readonly Panel body, header, kindsHeader;
        // 1.8 (the user: "portraits size resizable"): the slider at the right of the FIGHTERS row and Ctrl+wheel over the
        // panel; both grids share the size, kept in view-settings.json.
        internal readonly SizeSlider Sizer;
        internal event EventHandler TileSizeChanged;
        internal int TileSize { get { return Grid.TileSize; } set { Grid.TileSize = Kinds.TileSize = value; Sizer.Value = Grid.TileSize; Arrange(); } }
        private void ChooseTileSize(int size) { int before = TileSize; TileSize = size; if (TileSize == before) return; Update(); var handler = TileSizeChanged; if (handler != null) handler(this, EventArgs.Empty); }
        private int wheel;
        private void WheelTileSize(int delta)
        {
            wheel += delta; int steps = wheel / 120; wheel -= steps * 120;   // a touchpad sends parts of a notch
            for (int i = 0; i < Math.Abs(steps); i++) ChooseTileSize(Grid.SteppedSize(Math.Sign(steps)));
        }
        protected override void OnMouseWheel(MouseEventArgs e)
        {
            if ((ModifierKeys & Keys.Control) == 0) { base.OnMouseWheel(e); return; }
            WheelTileSize(e.Delta); var handled = e as HandledMouseEventArgs; if (handled != null) handled.Handled = true;
        }
        // 1.0.16: a chip row whose window is made when it first shows can land elsewhere in the native z-order, and
        // WinForms then moves it in Controls (the dock order): the code chips docked under the Misc chips. Arrange keeps it.
        private readonly Control[] dockOrder;
        private bool arranging;

        internal FilterPanel()
        {
            BackColor = Palette.Surface; ForeColor = Palette.Text;
            body = new Panel { Location = Point.Empty, BackColor = Palette.Surface, Margin = Padding.Empty, Padding = Padding.Empty };
            header = new Panel { Dock = DockStyle.Top, Height = 22, BackColor = Palette.Surface, Padding = new Padding(0, 0, 10, 0) };   // clear of the thin scroll bar
            // 2.4.1: the FIGHTERS row is just the heading; Clear is next to Filters above the mod list.
            Title = new Label { UseMnemonic = false, Text = "FIGHTERS", Dock = DockStyle.Fill, Font = new Font(Lang.UiFont, 8F, FontStyle.Bold), ForeColor = Palette.Muted, TextAlign = ContentAlignment.MiddleLeft };
            Sizer = new SizeSlider(FighterGrid.MinSize, FighterGrid.MaxSize) { Dock = DockStyle.Right, Width = 116, Value = FighterGrid.DefaultSize, AccessibleName = "Fighter tile size" };
            Sizer.Moved += delegate(int size) { ChooseTileSize(size); };
            Sizer.Stepped += delegate(int way) { ChooseTileSize(Grid.SteppedSize(way)); };
            Grid.ControlWheel += WheelTileSize; Kinds.ControlWheel += WheelTileSize;
            header.Controls.Add(Title); header.Controls.Add(Sizer);
            Grid.Dock = DockStyle.Top; Grid.AutoScroll = false; Grid.AccessibleName = "Fighters";
            Grid.SelectionChanged += delegate { Raise(); };
            kindsHeader = new Panel { Dock = DockStyle.Top, Height = 22, BackColor = Palette.Surface };
            KindsTitle = new Label { UseMnemonic = false, Text = KindsCaption(false), Dock = DockStyle.Fill, Font = new Font(Lang.UiFont, 8F, FontStyle.Bold), ForeColor = Palette.Muted, TextAlign = ContentAlignment.BottomLeft };
            kindsHeader.Controls.Add(KindsTitle);
            Kinds.Dock = DockStyle.Top; Kinds.AutoScroll = false; Kinds.AccessibleName = KindsAccessibleName(false);
            SetTiles(KindTiles());
            Kinds.AccessibleNames[InstalledKind] = "Installed mods only"; Kinds.GroupBreak = 3;
            Kinds.SetPortrait(ToolsKind, KindArt.Placeholder(ToolsKind), "placeholder");
            Kinds.SetPortrait(MiscKind, KindArt.Placeholder(MiscKind), "placeholder");
            Kinds.SetPortrait(InstalledKind, KindArt.Placeholder(InstalledKind), "placeholder");
            Kinds.SelectionChanged += delegate { MiscChips.Visible = MiscOn; CodeChips.Visible = ToolsOn; Arrange(); Raise(); };
            MiscChips = new FlowLayoutPanel { Dock = DockStyle.Top, WrapContents = true, Visible = false, BackColor = Palette.Surface, Padding = new Padding(4, 2, 0, 4), Margin = Padding.Empty, AccessibleName = "Misc kinds" };
            CodeChips = new FlowLayoutPanel { Dock = DockStyle.Top, WrapContents = true, Visible = false, BackColor = Palette.Surface, Padding = new Padding(4, 2, 0, 4), Margin = Padding.Empty, AccessibleName = "REFramework and code kinds" };
            // The MY FILTERS caption starts the chip row (a line of its own made the panel scroll at 1460x920 with the
            // Misc chips showing); MainFormCustomFilters.FillCustomChips keeps it first and sizes it like a chip.
            CustomTitle = new Label { UseMnemonic = false, Text = "MY FILTERS", AutoSize = false, Font = new Font(Lang.UiFont, 8F, FontStyle.Bold), ForeColor = Palette.Muted, TextAlign = ContentAlignment.MiddleLeft, Margin = Padding.Empty };
            CustomChips = new FlowLayoutPanel { Dock = DockStyle.Top, WrapContents = true, BackColor = Palette.Surface, Padding = new Padding(4, 6, 0, 0), Margin = Padding.Empty, AccessibleName = "My filters" };
            CustomChips.Controls.Add(CustomTitle);
            Editor = new CustomFilterEditor { Dock = DockStyle.Top, Visible = false };
            Editor.HeightChanged += delegate { Arrange(); };
            // Dock order: the last control added is docked first (top).
            body.Controls.Add(Editor); body.Controls.Add(CustomChips);
            body.Controls.Add(MiscChips); body.Controls.Add(CodeChips); body.Controls.Add(Kinds); body.Controls.Add(kindsHeader); body.Controls.Add(Grid); body.Controls.Add(header);
            dockOrder = body.Controls.Cast<Control>().ToArray();
            Scroller = new OverlayScroller { Dock = DockStyle.Fill, ShowAtEdge = true, LeaveControlWheel = true, AccessibleName = "Filters" };
            Controls.Add(Scroller); Scroller.SetContent(body, HeightFor);
        }
        // 1.8 (the user: "i see scroll bar when no mod is selected"): the thin bar that hides, as in the details column, instead of
        // Windows' own with its dark strip. Shown for a moment when the panel opens with more than fits.
        internal readonly OverlayScroller Scroller;
        protected override void OnVisibleChanged(EventArgs e) { base.OnVisibleChanged(e); if (Visible && Scroller != null) { Arrange(); Scroller.ShowThumb(); } }

        internal Panel Body { get { return body; } }
        protected override void OnLayout(LayoutEventArgs e) { Arrange(); base.OnLayout(e); }
        protected override void OnResize(EventArgs e) { base.OnResize(e); Arrange(); }

        // The grids are as tall as their cards, the chips as their rows; the panel scrolls the rest.
        internal void Arrange() { if (Scroller != null) Scroller.Relayout(); }
        private int HeightFor(int width)
        {
            if (arranging) return body.Height;
            arranging = true;
            try
            {
                if (dockOrder != null) for (int i = 0; i < dockOrder.Length; i++) if (body.Controls.GetChildIndex(dockOrder[i], false) != i) body.Controls.SetChildIndex(dockOrder[i], i);
                int gridHeight = Grid.HeightFor(width), kindsHeight = Kinds.HeightFor(width);
                if (Grid.Height != gridHeight) Grid.Height = gridHeight;
                if (Kinds.Height != kindsHeight) Kinds.Height = kindsHeight;
                int chips = 0;
                if (MiscChips.Visible) { chips = MiscChips.GetPreferredSize(new Size(width, 0)).Height; if (MiscChips.Height != chips) MiscChips.Height = chips; }
                if (CodeChips.Visible) { int code = CodeChips.GetPreferredSize(new Size(width, 0)).Height; if (CodeChips.Height != code) CodeChips.Height = code; chips += code; }
                int custom = CustomChips.GetPreferredSize(new Size(width, 0)).Height; if (CustomChips.Height != custom) CustomChips.Height = custom;
                int editor = 0;
                if (Editor.Visible) { editor = Editor.HeightFor(width); if (Editor.Height != editor) Editor.Height = editor; }
                return header.Height + gridHeight + kindsHeader.Height + kindsHeight + chips + custom + editor;
            }
            finally { arranging = false; }
        }

        internal bool ToolsOn { get { return Kinds.Selected.Contains(ToolsKind); } }
        internal bool MiscOn { get { return Kinds.Selected.Contains(MiscKind); } }
        // Installed is a narrowing toggle (AND), not a kind.
        internal bool InstalledOn { get { return Kinds.Selected.Contains(InstalledKind); } }
        // Selected library tiles (full paths); none with a single library, whose tiles are hidden.
        internal HashSet<string> LibrariesSelected { get { return new HashSet<string>(Kinds.Selected.Where(c => c.StartsWith(LibraryPrefix, StringComparison.Ordinal)).Select(c => c.Substring(LibraryPrefix.Length)), StringComparer.OrdinalIgnoreCase); } }
        internal static string LibraryKey(string path)
        {
            string full = path ?? "";
            try { full = System.IO.Path.GetFullPath(full); } catch (Exception ex) { if (!(ex is ArgumentException || ex is NotSupportedException || ex is System.IO.PathTooLongException || ex is System.Security.SecurityException)) throw; }
            return full.TrimEnd(System.IO.Path.DirectorySeparatorChar, System.IO.Path.AltDirectorySeparatorChar);
        }
        // One tile per configured library after Installed (hidden with a single library). The label is the
        // folder name or, when two libraries share it, the nearest folder above that tells them apart; selections
        // of removed libraries go.
        internal void SetLibraries(IList<string> paths)
        {
            var keys = (paths ?? new List<string>()).Where(p => !String.IsNullOrWhiteSpace(p)).Select(LibraryKey).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
            var tiles = KindTiles();
            foreach (string code in Kinds.AccessibleNames.Keys.Where(k => k.StartsWith(LibraryPrefix, StringComparison.Ordinal)).ToList()) Kinds.AccessibleNames.Remove(code);
            if (keys.Count > 1)
            {
                Func<string, string> leaf = delegate(string p) { string n = System.IO.Path.GetFileName(p); return String.IsNullOrEmpty(n) ? p : n; };
                foreach (string key in keys)
                {
                    string label = leaf(key);
                    var same = keys.Where(k => String.Equals(leaf(k), label, StringComparison.OrdinalIgnoreCase)).ToList();
                    if (same.Count > 1)
                    {
                        // The nearest folder above that tells them apart: <drive>\Fluffy\Games\SF6\Mods and
                        // <drive>\Games\Fluffy - Copy\Games\SF6\Mods -> "Fluffy" and "Fluffy - Copy" (the full path is in the tooltip).
                        Func<string, int, string> up = delegate(string p, int levels) { string d = p; for (int i = 0; i < levels && !String.IsNullOrEmpty(d); i++) d = System.IO.Path.GetDirectoryName(d); return String.IsNullOrEmpty(d) ? "" : leaf(d); };
                        for (int levels = 1; levels < 16; levels++)
                        {
                            var names = same.Select(k => up(k, levels)).ToList();
                            if (names.Distinct(StringComparer.OrdinalIgnoreCase).Count() == names.Count) { string mine = up(key, levels); if (mine.Length > 0) label = mine; break; }
                        }
                    }
                    string code = LibraryPrefix + key;
                    tiles.Add(new KeyValuePair<string, string>(code, label));
                    Kinds.AccessibleNames[code] = "Library " + key;
                }
            }
            bool selectionLost = Kinds.Selected.Any(c => c.StartsWith(LibraryPrefix, StringComparison.Ordinal) && !tiles.Any(t => t.Key == c));
            SetTiles(tiles);
            foreach (FighterCard card in Kinds.Cards.Where(c => c.Portrait == null && c.Code.StartsWith(LibraryPrefix, StringComparison.Ordinal)).ToList()) Kinds.SetPortrait(card.Code, KindArt.Placeholder("library"), "placeholder");
            KindsTitle.Text = KindsCaption(keys.Count > 1);
            Kinds.AccessibleName = KindsAccessibleName(keys.Count > 1);
            Arrange();
            if (selectionLost) Raise();
        }
        private static string KindsCaption(bool libraries) { return "REFRAMEWORK & CODE, MISC, INSTALLED" + (libraries ? ", LIBRARIES" : ""); }
        private static string KindsAccessibleName(bool libraries) { return libraries ? "REFramework and code, misc, installed mods and libraries" : "REFramework and code, misc and installed mods"; }
        internal void SetInstalled(bool on)
        {
            var selected = Kinds.Selected;
            if (on) selected.Add(InstalledKind); else selected.Remove(InstalledKind);
            Kinds.SetSelected(selected, true);
        }
        // Selected Misc chips (their Tag is the kind label); empty = every Misc kind.
        internal HashSet<string> MiscSelected { get { return new HashSet<string>(MiscChips.Controls.OfType<FlatButton>().Where(b => b.Active).Select(b => (string)b.Tag), StringComparer.Ordinal); } }
        // 1.0.16: selected REFramework & code chips (Tag = LibraryCode kind); empty = every kind.
        internal HashSet<string> CodeSelected { get { return new HashSet<string>(CodeChips.Controls.OfType<FlatButton>().Where(b => b.Active).Select(b => (string)b.Tag), StringComparer.Ordinal); } }

        internal void ClearSelections()
        {
            Grid.SetSelected(new string[0], false); Kinds.SetSelected(new string[0], false);
            foreach (FlatButton chip in MiscChips.Controls.OfType<FlatButton>().Concat(CodeChips.Controls.OfType<FlatButton>())) chip.SetActive(false);
            MiscChips.Visible = false; CodeChips.Visible = false; Arrange();
        }
        internal void SetKinds(IEnumerable<string> kinds)
        {
            Kinds.SetSelected(kinds, false); MiscChips.Visible = MiscOn; CodeChips.Visible = ToolsOn; Arrange();
        }
        // 1.0.8: scrolls the panel so the open filter editor is in view (its bottom first, then its top).
        internal void ShowEditor()
        {
            if (!Editor.Visible) return;
            int top = Scroller.Offset, view = Scroller.ClientSize.Height, sectionTop = CustomChips.Top, editorBottom = Editor.Bottom;
            int y = top;
            if (editorBottom > top + view) y = editorBottom - view;
            if (sectionTop < y) y = sectionTop;
            if (y != top) Scroller.ScrollTo(y, true);
        }
        internal void RaiseChanged() { Raise(); }
        private void Raise() { var handler = FiltersChanged; if (handler != null) handler(this, EventArgs.Empty); }
    }

    // Placeholder art of the kind tiles, drawn at run time in the app's colours (no asset files). Kept in one
    // place so real images can replace it later.
    internal static class KindArt
    {
        internal static Bitmap Placeholder(string kind)
        {
            int w = FighterPortraits.TileWidth, h = FighterPortraits.TileHeight;
            var b = new Bitmap(w, h, PixelFormat.Format32bppArgb);
            using (Graphics g = Graphics.FromImage(b))
            {
                g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
                using (Brush back = FighterGrid.VerticalGradient(new Rectangle(0, 0, w, h), Color.FromArgb(70, 74, 86), Color.FromArgb(30, 32, 39))) g.FillRectangle(back, 0, 0, w, h);
                var square = new RectangleF(w * 0.27F, h * 0.12F, w * 0.46F, w * 0.46F);   // above a two-line name
                Glyphs.FillRounded(g, Color.FromArgb(235, Palette.Accent), square, w * 0.12F);
                Glyphs.DrawRounded(g, Color.FromArgb(120, Palette.Text), w * 0.012F, square, w * 0.12F);
                Color ink = Palette.Background;
                if (kind == FilterPanel.ToolsKind)
                {
                    using (var font = new Font("Consolas", w * 0.13F, FontStyle.Bold, GraphicsUnit.Pixel))
                    using (var brush = new SolidBrush(ink))
                    using (var format = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center })
                        g.DrawString("</>", font, brush, square, format);
                }
                else if (kind == "library")
                {
                    // A folder: tab and body.
                    float fx = square.X + square.Width * 0.2F, fy = square.Y + square.Height * 0.3F, fw = square.Width * 0.6F, fh = square.Height * 0.44F;
                    Glyphs.FillRounded(g, ink, new RectangleF(fx, fy - fh * 0.14F, fw * 0.42F, fh * 0.3F), fh * 0.08F);
                    Glyphs.FillRounded(g, ink, new RectangleF(fx, fy, fw, fh), fh * 0.1F);
                }
                else if (kind == FilterPanel.InstalledKind)
                {
                    using (var pen = new Pen(ink, w * 0.05F) { StartCap = LineCap.Round, EndCap = LineCap.Round, LineJoin = LineJoin.Round })
                        g.DrawLines(pen, new[] { new PointF(square.X + square.Width * 0.24F, square.Y + square.Height * 0.52F), new PointF(square.X + square.Width * 0.43F, square.Y + square.Height * 0.71F), new PointF(square.X + square.Width * 0.77F, square.Y + square.Height * 0.31F) });
                }
                else
                {
                    // A 2x2 grid of boxes: "everything else".
                    float cell = square.Width * 0.24F, gap = square.Width * 0.08F, x0 = square.X + (square.Width - 2 * cell - gap) / 2, y0 = square.Y + (square.Height - 2 * cell - gap) / 2;
                    for (int i = 0; i < 4; i++) Glyphs.FillRounded(g, ink, new RectangleF(x0 + (i % 2) * (cell + gap), y0 + (i / 2) * (cell + gap), cell, cell), cell * 0.18F);
                }
            }
            return b;
        }
    }
    // Shared base of the fighter grid and the facet lists: owner-drawn items, vertical auto-scroll, a focus
    // item moved by the keyboard, click/Space toggling and one accessible child per item.
    internal abstract class FacetSurface : Panel
    {
        internal event EventHandler SelectionChanged, HoverChanged;
        protected int focusIndex, hoverIndex = -1, anchorIndex = -1;
        protected FacetSurface()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.Selectable, true);
            DoubleBuffered = true; AutoScroll = true; TabStop = true; BackColor = Palette.Surface;
        }
        internal abstract int ItemCount { get; }
        internal abstract Rectangle ItemBounds(int index);           // content coordinates (unscrolled)
        internal abstract string ItemAccessibleName(int index);
        internal abstract bool IsItemSelected(int index);
        protected abstract void ToggleItem(int index);
        protected abstract void SelectRange(int from, int to);
        protected abstract Size ContentSize();
        protected abstract void PaintItems(Graphics g, Rectangle visible);
        protected virtual bool HitItem(int index, Point content) { return ItemBounds(index).Contains(content); }
        internal int FocusIndex { get { return focusIndex; } }
        internal int HoverIndex { get { return hoverIndex; } }
        protected int Px(int logical) { return DpiMetrics.Px(this, logical); }

        protected void RaiseSelectionChanged()
        {
            Invalidate(); var handler = SelectionChanged; if (handler != null) handler(this, EventArgs.Empty);
            if (IsHandleCreated && focusIndex >= 0 && focusIndex < ItemCount) AccessibilityNotifyClients(AccessibleEvents.StateChange, focusIndex);
        }

        protected void UpdateScrollExtent()
        {
            if (!AutoScroll) return;
            Size size = ContentSize();
            Size wanted = new Size(0, size.Height > ClientSize.Height ? size.Height : 0);
            if (AutoScrollMinSize != wanted) AutoScrollMinSize = wanted;
        }

        internal Point ToContent(Point client) { return new Point(client.X - AutoScrollPosition.X, client.Y - AutoScrollPosition.Y); }
        internal int HitTest(Point client)
        {
            Point p = ToContent(client);
            for (int i = 0; i < ItemCount; i++) if (HitItem(i, p)) return i;
            return -1;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            using (Brush back = new SolidBrush(BackColor)) e.Graphics.FillRectangle(back, ClientRectangle);
            GraphicsState state = e.Graphics.Save();
            e.Graphics.TranslateTransform(AutoScrollPosition.X, AutoScrollPosition.Y);
            Rectangle visible = new Rectangle(-AutoScrollPosition.X, -AutoScrollPosition.Y, ClientSize.Width, ClientSize.Height);
            PaintItems(e.Graphics, visible);
            e.Graphics.Restore(state);
        }

        protected override void OnLayout(LayoutEventArgs e) { base.OnLayout(e); UpdateScrollExtent(); }
        protected override void OnResize(EventArgs e) { base.OnResize(e); UpdateScrollExtent(); Invalidate(); }
        protected override void OnGotFocus(EventArgs e) { base.OnGotFocus(e); Invalidate(); if (focusIndex >= 0 && focusIndex < ItemCount) AccessibilityNotifyClients(AccessibleEvents.Focus, focusIndex); }
        protected override void OnLostFocus(EventArgs e) { base.OnLostFocus(e); Invalidate(); }
        protected override void OnMouseMove(MouseEventArgs e)
        {
            base.OnMouseMove(e);
            int hit = HitTest(e.Location);
            if (hit != hoverIndex) { hoverIndex = hit; Invalidate(); var hover = HoverChanged; if (hover != null) hover(this, EventArgs.Empty); }
            Cursor = hit >= 0 ? Cursors.Hand : Cursors.Default;
        }
        protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); if (hoverIndex != -1) { hoverIndex = -1; Invalidate(); } }
        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            if (CanFocus) Focus();
            if (e.Button != MouseButtons.Left) return;
            int hit = HitTest(e.Location);
            if (hit < 0) return;
            Activate(hit, (ModifierKeys & Keys.Shift) != 0, (ModifierKeys & Keys.Control) != 0);
        }
        // Click toggles (with ClickReplaces it picks only that item, Ctrl+click toggles); Shift+click selects the
        // range from the last clicked item.
        internal bool ClickReplaces;
        internal void Activate(int index, bool range, bool add = false)
        {
            if (index < 0 || index >= ItemCount) return;
            focusIndex = index;
            if (range && anchorIndex >= 0 && anchorIndex < ItemCount) SelectRange(anchorIndex, index);
            else { if (ClickReplaces && !add) SelectOnly(index); else ToggleItem(index); anchorIndex = index; }
            RaiseSelectionChanged();
        }
        // Selects only this item; clicking the one selected item clears it.
        private void SelectOnly(int index)
        {
            bool only = IsItemSelected(index);
            for (int i = 0; i < ItemCount && only; i++) if (i != index && IsItemSelected(i)) only = false;
            for (int i = 0; i < ItemCount; i++) if (i != index && IsItemSelected(i)) ToggleItem(i);
            if (only || !IsItemSelected(index)) ToggleItem(index);
        }
        protected override bool IsInputKey(Keys keyData)
        {
            Keys key = keyData & Keys.KeyCode;
            if (key == Keys.Up || key == Keys.Down || key == Keys.Left || key == Keys.Right || key == Keys.Home || key == Keys.End || key == Keys.PageUp || key == Keys.PageDown || key == Keys.Space || key == Keys.Enter) return true;
            return base.IsInputKey(keyData);
        }
        protected virtual int Columns { get { return 1; } }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            base.OnKeyDown(e);
            int count = ItemCount; if (count == 0) return;
            int columns = Math.Max(1, Columns), next = Math.Max(0, Math.Min(count - 1, focusIndex));
            int page = Math.Max(1, ClientSize.Height / Math.Max(1, ItemBounds(0).Height)) * columns;
            Keys key = WasdArrow(e);
            if (key != e.KeyCode) e.SuppressKeyPress = true;
            switch (key)
            {
                case Keys.Left: next = Math.Max(0, next - 1); break;
                case Keys.Right: next = Math.Min(count - 1, next + 1); break;
                case Keys.Up: next = next - columns >= 0 ? next - columns : next; break;
                case Keys.Down: next = next + columns < count ? next + columns : next; break;
                case Keys.Home: next = 0; break;
                case Keys.End: next = count - 1; break;
                case Keys.PageUp: next = Math.Max(0, next - page); break;
                case Keys.PageDown: next = Math.Min(count - 1, next + page); break;
                case Keys.Space: case Keys.Enter: Activate(next, e.Shift, e.Control); e.Handled = e.SuppressKeyPress = true; return;
                default: return;
            }
            e.Handled = true;
            if (next != focusIndex) { focusIndex = next; EnsureVisible(next); Invalidate(); if (Focused) AccessibilityNotifyClients(AccessibleEvents.Focus, next); }
        }
        // 2.3.1: W/A/S/D move like Up/Left/Down/Right (no modifier; only while a grid, tile or chip has the focus,
        // never in the search box or any text field).
        internal static Keys WasdArrow(KeyEventArgs e)
        {
            if (e.Modifiers != Keys.None) return e.KeyCode;
            switch (e.KeyCode) { case Keys.W: return Keys.Up; case Keys.A: return Keys.Left; case Keys.S: return Keys.Down; case Keys.D: return Keys.Right; default: return e.KeyCode; }
        }
        internal void EnsureVisible(int index)
        {
            if (index < 0 || index >= ItemCount) return;
            Rectangle r = ItemBounds(index); int top = -AutoScrollPosition.Y, pad = Px(4);
            if (!AutoScroll)
            {
                for (Control c = Parent; c != null; c = c.Parent)
                {
                    var column = c as OverlayScroller; if (column == null) continue;
                    int y0 = column.Content.PointToClient(PointToScreen(r.Location)).Y; column.ShowArea(Math.Max(0, y0 - pad), y0 + r.Height + pad); return;
                }
                ScrollableControl scroller = Parent as ScrollableControl; while (scroller != null && !scroller.AutoScroll) scroller = scroller.Parent as ScrollableControl;
                if (scroller == null) return;
                Point at = scroller.PointToClient(PointToScreen(r.Location));
                int y = -scroller.AutoScrollPosition.Y;
                if (at.Y - pad < 0) scroller.AutoScrollPosition = new Point(0, Math.Max(0, y + at.Y - pad));
                else if (at.Y + r.Height + pad > scroller.ClientSize.Height) scroller.AutoScrollPosition = new Point(0, y + at.Y + r.Height + pad - scroller.ClientSize.Height);
                return;
            }
            if (r.Top - pad < top) AutoScrollPosition = new Point(0, Math.Max(0, r.Top - pad));
            else if (r.Bottom + pad > top + ClientSize.Height) AutoScrollPosition = new Point(0, r.Bottom + pad - ClientSize.Height);
        }
        protected void DrawFocusRing(Graphics g, GraphicsPath path)
        {
            using (var pen = new Pen(Palette.Text, Math.Max(1.5F, Px(2))) { DashStyle = DashStyle.Dot }) g.DrawPath(pen, path);
        }
        protected bool ShowItemFocus(int index) { return Focused && index == focusIndex; }

        protected override AccessibleObject CreateAccessibilityInstance() { return new SurfaceAccessible(this); }
        private sealed class SurfaceAccessible : ControlAccessibleObject
        {
            private readonly FacetSurface owner;
            internal SurfaceAccessible(FacetSurface owner) : base(owner) { this.owner = owner; }
            public override AccessibleRole Role { get { return AccessibleRole.List; } }
            public override int GetChildCount() { return owner.ItemCount; }
            public override AccessibleObject GetChild(int index) { return index >= 0 && index < owner.ItemCount ? new ItemAccessible(owner, index, this) : null; }
            public override AccessibleObject GetFocused() { return owner.Focused && owner.focusIndex >= 0 && owner.focusIndex < owner.ItemCount ? GetChild(owner.focusIndex) : base.GetFocused(); }
            public override AccessibleObject HitTest(int x, int y) { int hit = owner.HitTest(owner.PointToClient(new Point(x, y))); return hit >= 0 ? GetChild(hit) : base.HitTest(x, y); }
        }
        internal sealed class ItemAccessible : AccessibleObject
        {
            private readonly FacetSurface owner; private readonly int index; private readonly AccessibleObject parent;
            internal ItemAccessible(FacetSurface owner, int index, AccessibleObject parent) { this.owner = owner; this.index = index; this.parent = parent; }
            public override string Name { get { return owner.ItemAccessibleName(index); } }
            public override AccessibleRole Role { get { return AccessibleRole.CheckButton; } }
            public override AccessibleObject Parent { get { return parent; } }
            public override string DefaultAction { get { return owner.IsItemSelected(index) ? "Clear" : "Select"; } }
            public override void DoDefaultAction() { owner.Activate(index, false, true); }
            public override AccessibleStates State
            {
                get
                {
                    AccessibleStates s = AccessibleStates.Focusable | AccessibleStates.Selectable;
                    if (owner.IsItemSelected(index)) s |= AccessibleStates.Checked | AccessibleStates.Selected;
                    if (owner.Focused && owner.focusIndex == index) s |= AccessibleStates.Focused;
                    Rectangle r = owner.ItemBounds(index); r.Offset(owner.AutoScrollPosition);
                    if (!owner.ClientRectangle.IntersectsWith(r)) s |= AccessibleStates.Offscreen;
                    return s;
                }
            }
            public override Rectangle Bounds { get { Rectangle r = owner.ItemBounds(index); r.Offset(owner.AutoScrollPosition); return owner.RectangleToScreen(r); } }
            public override void Select(AccessibleSelection flags) { if ((flags & AccessibleSelection.TakeFocus) != 0) { owner.Focus(); owner.focusIndex = index; owner.Invalidate(); } }
        }
    }

    internal sealed class FighterCard
    {
        internal string Code, Name;
        internal string[] ShortLines;   // 1.8: instead of Lines when those are too wide too
        internal string[] Lines;   // 1.0.16: the name on two lines when it is too wide for one (FighterGrid.NameLines); null = none
        internal int Count;
        internal bool Selected;
        internal Bitmap Portrait;   // owned by the grid
        internal string PortraitNote = "";
    }

    // 1.8: the tiles' size: a small and a large card with a track between them, quiet until the pointer is on it. Drag or
    // click (Moved, the size), or the arrow keys (Stepped, one column more or fewer).
    internal sealed class SizeSlider : Control
    {
        private readonly int least, most; private int value; private bool hot;
        internal event Action<int> Moved, Stepped;
        internal SizeSlider(int least, int most)
        {
            this.least = least; this.most = most; value = least;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.Selectable, true);
            TabStop = true; BackColor = Palette.Surface; Cursor = Cursors.Hand; AccessibleRole = AccessibleRole.Slider;
        }
        internal int Value { get { return value; } set { int v = Math.Max(least, Math.Min(most, value)); if (v == this.value) return; this.value = v; Invalidate(); if (IsHandleCreated) AccessibilityNotifyClients(AccessibleEvents.ValueChange, -1); } }
        private float Dpi { get { return DeviceDpi / 96F; } }
        private RectangleF Track { get { float d = Dpi; return new RectangleF(20 * d, Height / 2F - d, Math.Max(1, Width - 46 * d), 2 * d); } }
        // Even steps of the slider are even ratios of the size.
        private float KnobX { get { RectangleF t = Track; return t.X + t.Width * (float)(Math.Log(value / (double)least) / Math.Log(most / (double)least)); } }
        internal int ValueAt(int x) { RectangleF t = Track; double part = Math.Max(0, Math.Min(1, (x - t.X) / t.Width)); return (int)Math.Round(least * Math.Pow(most / (double)least, part)); }
        private void MoveTo(int x) { Value = ValueAt(x); var handler = Moved; if (handler != null) handler(value); }
        protected override void OnMouseDown(MouseEventArgs e) { base.OnMouseDown(e); if (CanFocus) Focus(); if (e.Button == MouseButtons.Left) MoveTo(e.X); }
        protected override void OnMouseMove(MouseEventArgs e) { base.OnMouseMove(e); if (e.Button == MouseButtons.Left && Capture) MoveTo(e.X); }
        protected override void OnMouseEnter(EventArgs e) { hot = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hot = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnGotFocus(EventArgs e) { Invalidate(); base.OnGotFocus(e); }
        protected override void OnLostFocus(EventArgs e) { Invalidate(); base.OnLostFocus(e); }
        protected override bool IsInputKey(Keys keyData) { Keys k = keyData & Keys.KeyCode; return k == Keys.Left || k == Keys.Right || k == Keys.Up || k == Keys.Down || base.IsInputKey(keyData); }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            int way = e.KeyCode == Keys.Right || e.KeyCode == Keys.Up ? 1 : e.KeyCode == Keys.Left || e.KeyCode == Keys.Down ? -1 : 0; var handler = Stepped;
            if (way != 0 && handler != null) { e.Handled = e.SuppressKeyPress = true; handler(way); }
            base.OnKeyDown(e);
        }
        protected override AccessibleObject CreateAccessibilityInstance() { return new SliderAccessible(this); }
        private sealed class SliderAccessible : ControlAccessibleObject
        {
            private readonly SizeSlider owner;
            internal SliderAccessible(SizeSlider owner) : base(owner) { this.owner = owner; }
            public override string Value { get { return owner.value.ToString(); } set { int v; if (Int32.TryParse(value, out v)) { owner.Value = v; var handler = owner.Moved; if (handler != null) handler(owner.value); } } }
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics; float d = Dpi, middle = Height / 2F; RectangleF track = Track;
            using (Brush back = new SolidBrush(BackColor)) g.FillRectangle(back, ClientRectangle);
            g.SmoothingMode = SmoothingMode.AntiAlias; g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            Color ink = hot || Focused ? Palette.Text : Palette.Muted;
            using (var brush = new SolidBrush(ink))
            {
                Card(g, brush, 7 * d, middle, 7 * d); Card(g, brush, Width - 13 * d, middle, 12 * d);
                using (var line = new SolidBrush(Palette.Border)) g.FillRectangle(line, track);
                float knob = 10 * d, x = KnobX;
                g.FillEllipse(brush, x - knob / 2, middle - knob / 2, knob, knob);
                if (Focused && ShowFocusCues) using (var pen = new Pen(Palette.Text, Math.Max(1F, d))) g.DrawEllipse(pen, x - knob / 2 - 2.5F * d, middle - knob / 2 - 2.5F * d, knob + 5 * d, knob + 5 * d);
            }
        }
        private static void Card(Graphics g, Brush brush, float x, float y, float size)
        {
            float lean = size * 0.12F, half = size / 2;
            g.FillPolygon(brush, new[] { new PointF(x - half + lean, y - half), new PointF(x + half + lean, y - half), new PointF(x + half - lean, y + half), new PointF(x - half - lean, y + half) });
        }
    }

    // The fighter roster: slanted cards (1.8: a little taller than wide, was 5:7) in code order (the game's release order), grayscale portraits
    // turning to colour on hover and when selected, name and mod count on each card, dimmed without mods.
    internal sealed class FighterGrid : FacetSurface
    {
        internal const int MinSize = 48, DefaultSize = 76, MaxSize = 160, Gap = 6, Margin0 = 6;
        internal const double Tall = 1.12;           // card height per width
        // 1.8: the wanted card width in logical pixels; the cards fill the row with the number of columns nearest to it.
        private int tileSize = DefaultSize;
        internal int TileSize { get { return tileSize; } set { int v = Math.Max(MinSize, Math.Min(MaxSize, value)); if (v == tileSize) return; Measure(); int before = cardWidth; tileSize = v; Measure(); if (cardWidth != before) { UpdateScrollExtent(); Invalidate(); } } }
        // The size with one column fewer (1, larger cards) or more (-1), within the limits.
        internal int SteppedSize(int way)
        {
            int now = Columns, wanted = tileSize, avail = Math.Max(1, ClientSize.Width - 2 * Px(Margin0));
            if (now - way >= 1) wanted = (int)Math.Round(CardWidthFor(avail, now - way) * 96.0 / DeviceDpi);
            return Math.Max(MinSize, Math.Min(MaxSize, wanted));
        }
        private double CardWidthFor(int avail, int columns) { return (avail - (columns - 1) * Px(Gap)) / (columns + Slant * Tall); }
        internal event Action<int> ControlWheel;
        protected override void OnMouseWheel(MouseEventArgs e)
        {
            var handler = ControlWheel; var handled = e as HandledMouseEventArgs;
            if (handler == null || (ModifierKeys & Keys.Control) == 0) { base.OnMouseWheel(e); return; }
            handler(e.Delta); if (handled != null) handled.Handled = true;
        }
        internal const double Slant = 0.12;          // horizontal lean per unit of card height
        private readonly List<FighterCard> cards = new List<FighterCard>();
        internal bool KeepOrder;   // kind tiles keep their given order
        private readonly Dictionary<string, Bitmap> colour = new Dictionary<string, Bitmap>(StringComparer.Ordinal), gray = new Dictionary<string, Bitmap>(StringComparer.Ordinal);
        private Size renderedSize;
        private int columns = 1, cardWidth, cardHeight, slant, originX;

        internal IList<FighterCard> Cards { get { return cards; } }
        internal int CardWidth { get { Measure(); return cardWidth; } }
        internal int CardHeight { get { Measure(); return cardHeight; } }
        protected override int Columns { get { Measure(); return columns; } }
        internal int ColumnCount { get { return Columns; } }
        internal override int ItemCount { get { return cards.Count; } }

        internal HashSet<string> Selected { get { return new HashSet<string>(cards.Where(c => c.Selected).Select(c => c.Code), StringComparer.Ordinal); } }

        // Fighters in code order; keeps selection, counts and portraits of fighters already shown.
        internal void SetFighters(IEnumerable<KeyValuePair<string, string>> fighters)
        {
            var old = cards.ToDictionary(c => c.Code, StringComparer.Ordinal);
            var next = new List<FighterCard>();
            var unique = fighters.GroupBy(f => f.Key).Select(g => g.First());
            foreach (var f in KeepOrder ? unique : unique.OrderBy(f => f.Key, StringComparer.Ordinal))
            {
                FighterCard card;
                if (!old.TryGetValue(f.Key, out card)) card = new FighterCard { Code = f.Key };
                card.Name = f.Value; next.Add(card); old.Remove(f.Key);
            }
            foreach (FighterCard gone in old.Values) { if (gone.Portrait != null) gone.Portrait.Dispose(); ForgetRender(gone.Code); }
            cards.Clear(); cards.AddRange(next); smallFont = null;
            focusIndex = Math.Max(0, Math.Min(focusIndex, cards.Count - 1));
            UpdateScrollExtent(); Invalidate();
        }

        internal void SetCounts(IDictionary<string, int> counts)
        {
            bool changed = false;
            foreach (FighterCard c in cards) { int n; n = counts != null && counts.TryGetValue(c.Code, out n) ? n : 0; if (c.Count != n) { c.Count = n; changed = true; } }
            if (changed) Invalidate();
        }

        internal void SetSelected(IEnumerable<string> codes, bool raise)
        {
            var set = new HashSet<string>(codes ?? new string[0], StringComparer.Ordinal); bool changed = false;
            foreach (FighterCard c in cards) { bool s = set.Contains(c.Code); if (c.Selected != s) { c.Selected = s; changed = true; } }
            if (changed) { if (raise) RaiseSelectionChanged(); else Invalidate(); }
        }

        // Takes ownership of `portrait` (null = name tile).
        internal bool SetPortrait(string code, Bitmap portrait, string note)
        {
            FighterCard card = cards.FirstOrDefault(c => c.Code == code);
            if (card == null) { if (portrait != null) portrait.Dispose(); return false; }
            if (card.Portrait != null && !Object.ReferenceEquals(card.Portrait, portrait)) card.Portrait.Dispose();
            card.Portrait = portrait; card.PortraitNote = note ?? ""; ForgetRender(code);
            int i = cards.IndexOf(card);
            if (IsHandleCreated) { Rectangle r = ItemBounds(i); r.Offset(AutoScrollPosition); r.Inflate(Px(2), Px(2)); Invalidate(r); }
            return true;
        }
        internal int PortraitCount { get { return cards.Count(c => c.Portrait != null); } }

        protected override void ToggleItem(int index) { cards[index].Selected = !cards[index].Selected; }
        protected override void SelectRange(int from, int to)
        {
            int a = Math.Min(from, to), b = Math.Max(from, to);
            for (int i = a; i <= b; i++) cards[i].Selected = true;
        }
        internal override bool IsItemSelected(int index) { return cards[index].Selected; }
        internal readonly Dictionary<string, string> AccessibleNames = new Dictionary<string, string>(StringComparer.Ordinal);
        internal override string ItemAccessibleName(int index)
        {
            FighterCard c = cards[index]; string name;
            return (AccessibleNames.TryGetValue(c.Code, out name) ? name : c.Name) + ", " + (c.Count == 1 ? "1 mod" : c.Count + " mods") + (c.Selected ? ", selected" : "");
        }

        private void Measure() { Measure(ClientSize.Width); }
        // Height of all cards for a control width (the panel sizes the grid with it).
        internal int HeightFor(int width)
        {
            Measure(width);
            int rows = RowCount();
            return 2 * Px(Margin0) + rows * cardHeight + Math.Max(0, rows - 1) * Px(Gap);
        }
        // Cards from GroupBreak on (the library tiles) start after a small gap and wrap with the row.
        internal int GroupBreak = -1;
        internal const int GroupGap = 14;
        private readonly List<Point> slots = new List<Point>();   // x offset from originX, row
        private int RowCount() { return GroupBreak < 0 ? (cards.Count + columns - 1) / Math.Max(1, columns) : (slots.Count == 0 ? 0 : slots.Max(s => s.Y) + 1); }
        private void Measure(int width)
        {
            int avail = Math.Max(1, width - 2 * Px(Margin0));
            int gap = Px(Gap), cols = 1;
            double wanted = Math.Max(1, tileSize * DeviceDpi / 96.0), w = CardWidthFor(avail, 1);
            for (int c = 2; c <= 60; c++)
            {
                double each = CardWidthFor(avail, c);
                if (each <= 0 || each * w < wanted * wanted) break;   // the wider one is nearer
                cols = c; w = each;
            }
            columns = cols; cardWidth = Math.Max(1, (int)w); cardHeight = (int)Math.Round(cardWidth * Tall); slant = (int)Math.Round(cardHeight * Slant);
            int total = cols * cardWidth + (cols - 1) * gap + slant;
            originX = Px(Margin0) + Math.Max(0, (avail - total) / 2);
            slots.Clear();
            if (GroupBreak >= 0)
            {
                int x = 0, row = 0, limit = Math.Max(total, cardWidth + slant);
                for (int i = 0; i < cards.Count; i++)
                {
                    if (i == GroupBreak && i > 0) x += Px(GroupGap);
                    if (i > 0 && x + cardWidth + slant > limit) { row++; x = 0; }
                    slots.Add(new Point(x, row)); x += cardWidth + gap;
                }
            }
            Size size = new Size(cardWidth + slant, cardHeight);
            if (size != renderedSize) { renderedSize = size; if (IsHandleCreated && colour.Count + gray.Count > 0) ScaleForNow(); else ClearRenders(); }
        }

        // 1.8: while the size changes (the slider, a splitter) the cards already rendered are stretched; once it rests they
        // are rendered again, a few per tick.
        private bool quick; private Timer sharpen;
        private void ScaleForNow()
        {
            quick = true;
            if (sharpen == null) { sharpen = new Timer(); sharpen.Tick += delegate { sharpen.Interval = 15; if (Sharpen(25)) Invalidate(); }; }
            sharpen.Stop(); sharpen.Interval = 120; sharpen.Start();
        }
        // True when every card is rendered at the current size.
        private bool Sharpen(int milliseconds)
        {
            var clock = System.Diagnostics.Stopwatch.StartNew(); quick = false;
            foreach (FighterCard card in cards)
                foreach (bool inColour in new[] { false, true })
                {
                    Bitmap b; if (!(inColour ? colour : gray).TryGetValue(card.Code, out b) || b.Size == renderedSize) continue;
                    if (clock.ElapsedMilliseconds >= milliseconds) { quick = true; return false; }
                    Rendered(card, inColour);
                }
            if (sharpen != null) sharpen.Stop();
            return true;
        }
        protected override void OnPrint(PaintEventArgs e) { Measure(); if (quick) Sharpen(Int32.MaxValue); base.OnPrint(e); }   // a picture of the grid is never a stretched one

        internal override Rectangle ItemBounds(int index)
        {
            Measure();
            int gap = Px(Gap);
            if (GroupBreak >= 0 && index < slots.Count) return new Rectangle(originX + slots[index].X, Px(Margin0) + slots[index].Y * (cardHeight + gap), cardWidth + slant, cardHeight);
            int row = index / columns, col = index % columns;
            return new Rectangle(originX + col * (cardWidth + gap), Px(Margin0) + row * (cardHeight + gap), cardWidth + slant, cardHeight);
        }
        // The name band's width, and its font: the normal small font, or the tiny one when the name would be cut
        // ("Fluffy - Copy"); longer names still end in an ellipsis.
        internal int NameWidth() { Measure(); return cardWidth - Px(4); }
        internal Font NameFont(string name)
        {
            const TextFormatFlags flags = TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix;
            int width = NameWidth();
            Func<Font, bool> fits = delegate(Font f) { return TextRenderer.MeasureText(name, f, Size.Empty, flags).Width <= width; };
            if (cardWidth >= Px(110) && fits(Palette.Normal)) return Palette.Normal;   // 1.8: large cards
            if (cardWidth < Px(68)) return SmallFont();
            return fits(Palette.Small) ? Palette.Small : fits(Palette.Tiny) ? Palette.Tiny : fits(Fitted(7.5F)) ? Fitted(7.5F) : fits(Fitted(7F)) ? Fitted(7F) : Palette.Tiny;
        }
        // 1.8: small cards share the largest font that fits every fighter's name (not under 6 pt).
        private Font smallFont; private int smallFontWidth;
        private Font SmallFont()
        {
            if (smallFont != null && smallFontWidth == cardWidth) return smallFont;
            var names = cards.Where(c => c.Lines == null && !c.Code.StartsWith(FilterPanel.LibraryPrefix, StringComparison.Ordinal)).Select(c => c.Name).ToList(); float size = 8.5F;
            do smallFont = Fitted(size -= 0.5F); while (size > SmallestName && names.Any(n => TextRenderer.MeasureText(n, smallFont, Size.Empty, TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix).Width > NameWidth()));
            smallFontWidth = cardWidth; return smallFont;
        }
        private const float SmallestName = 6F;
        private static Font Fitted(float size) { Font font; lock (fittedFonts) if (!fittedFonts.TryGetValue(size, out font)) fittedFonts[size] = font = new Font(Lang.UiFont, size); return font; }
        private bool Small { get { return cardWidth < Px(62); } }
        internal bool NameFits(string name) { return TextRenderer.MeasureText(name, NameFont(name), Size.Empty, TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix).Width <= NameWidth(); }
        // 1.0.16: a card with Lines ("REFramework" / "& code") uses them when its name doesn't fit on one line; the lines
        // share the normal small font, the tiny one, or the largest smaller one (not under 6.5 pt) that fits them all.
        internal string[] NameLines(FighterCard card)
        {
            if (card.Lines == null || card.Lines.Length < 2 || NameFits(card.Name)) return new[] { card.Name };
            return card.ShortLines != null && !LinesFit(card.Lines) ? card.ShortLines : card.Lines;
        }
        private static readonly Dictionary<float, Font> fittedFonts = new Dictionary<float, Font>();
        internal Font LinesFont(string[] lines)
        {
            if (lines.Length < 2) return NameFont(lines[0]);
            const TextFormatFlags flags = TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix;
            int width = NameWidth();
            if (cardWidth < Px(68) && lines.All(l => TextRenderer.MeasureText(l, SmallFont(), Size.Empty, flags).Width <= width)) return SmallFont();
            if (lines.All(l => TextRenderer.MeasureText(l, Palette.Small, Size.Empty, flags).Width <= width)) return Palette.Small;
            int widest = lines.Max(l => TextRenderer.MeasureText(l, Palette.Tiny, Size.Empty, flags).Width);
            if (widest <= width) return Palette.Tiny;
            float least = Small ? SmallestName : 6.5F, size = Math.Max(least, (float)Math.Floor(Palette.Tiny.SizeInPoints * width / widest * 2) / 2);
            Font font = Fitted(size);
            // Rounded font metrics can still be a pixel wider than the estimate: step down until every line fits.
            while (size > least && lines.Any(l => TextRenderer.MeasureText(l, font, Size.Empty, flags).Width > width)) font = Fitted(size -= 0.5F);
            return font;
        }
        internal bool CardNameFits(FighterCard card)
        {
            return LinesFit(NameLines(card));
        }
        private bool LinesFit(string[] lines)
        {
            Font font = LinesFont(lines);
            return lines.All(l => TextRenderer.MeasureText(l, font, Size.Empty, TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix).Width <= NameWidth());
        }
        // The name band's height: one line as before, two lines plus a little room.
        internal int BandHeight(string[] lines)
        {
            if (lines.Length < 2) return Px(Small ? 16 : 22);
            int line = TextRenderer.MeasureText("Ag", LinesFont(lines), Size.Empty, TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix).Height;
            return Math.Max(Px(Small ? 16 : 22), lines.Length * line + Px(4));
        }
        // The slanted card: top edge shifted right by the slant.
        internal GraphicsPath CardPath(Rectangle box)
        {
            var path = new GraphicsPath();
            path.AddPolygon(new[] { new Point(box.Left + slant, box.Top), new Point(box.Right, box.Top), new Point(box.Right - slant, box.Bottom), new Point(box.Left, box.Bottom) });
            return path;
        }
        protected override bool HitItem(int index, Point content)
        {
            Rectangle box = ItemBounds(index);
            if (!box.Contains(content)) return false;
            using (GraphicsPath path = CardPath(box)) return path.IsVisible(content);
        }
        protected override Size ContentSize()
        {
            Measure();
            int rows = RowCount();
            return new Size(ClientSize.Width, 2 * Px(Margin0) + rows * cardHeight + Math.Max(0, rows - 1) * Px(Gap));
        }

        private void ForgetRender(string code)
        {
            Bitmap b;
            if (colour.TryGetValue(code, out b)) { b.Dispose(); colour.Remove(code); }
            if (gray.TryGetValue(code, out b)) { b.Dispose(); gray.Remove(code); }
        }
        private void ClearRenders()
        {
            foreach (Bitmap b in colour.Values.Concat(gray.Values)) b.Dispose();
            colour.Clear(); gray.Clear();
        }
        internal bool IsRendered(FighterCard card, bool inColour) { Measure(); Bitmap b; return (inColour ? colour : gray).TryGetValue(card.Code, out b) && (quick || b.Size == renderedSize); }   // 1.0.1: warm-up (MainFormCharacterPicker.cs)
        // The portrait scaled to the card box (cover, top-aligned), in colour or grayscale (ColorMatrix).
        internal Bitmap Rendered(FighterCard card, bool inColour)
        {
            if (card.Portrait == null) return null;
            Measure();
            var cache = inColour ? colour : gray; Bitmap b;
            if (cache.TryGetValue(card.Code, out b)) { if (quick || b.Size == renderedSize) return b; b.Dispose(); cache.Remove(card.Code); }   // quick: PaintCard stretches it
            int w = Math.Max(1, renderedSize.Width), h = Math.Max(1, renderedSize.Height);
            b = new Bitmap(w, h, PixelFormat.Format32bppPArgb);
            using (Graphics g = Graphics.FromImage(b))
            using (var attributes = new ImageAttributes())
            {
                g.Clear(Color.Transparent);
                g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = PixelOffsetMode.HighQuality; g.CompositingQuality = CompositingQuality.HighQuality;
                if (!inColour)
                    attributes.SetColorMatrix(new ColorMatrix(new[] {
                        new[] { 0.299F, 0.299F, 0.299F, 0, 0 }, new[] { 0.587F, 0.587F, 0.587F, 0, 0 }, new[] { 0.114F, 0.114F, 0.114F, 0, 0 },
                        new[] { 0F, 0, 0, 1, 0 }, new[] { 0F, 0, 0, 0, 1 } }));
                attributes.SetWrapMode(WrapMode.TileFlipXY);
                int drawHeight = (int)Math.Round(w * (double)card.Portrait.Height / card.Portrait.Width);
                Rectangle target = drawHeight >= h ? new Rectangle(0, 0, w, drawHeight) : new Rectangle((w - (int)Math.Round(h * (double)card.Portrait.Width / card.Portrait.Height)) / 2, 0, (int)Math.Round(h * (double)card.Portrait.Width / card.Portrait.Height), h);
                g.DrawImage(card.Portrait, target, 0, 0, card.Portrait.Width, card.Portrait.Height, GraphicsUnit.Pixel, attributes);
            }
            cache[card.Code] = b;
            return b;
        }

        protected override void PaintItems(Graphics g, Rectangle visible)
        {
            Measure();
            g.SmoothingMode = SmoothingMode.AntiAlias;
            for (int i = 0; i < cards.Count; i++)
            {
                Rectangle box = ItemBounds(i);
                if (!box.IntersectsWith(Rectangle.Inflate(visible, Px(4), Px(4)))) continue;
                PaintCard(g, cards[i], box, i == hoverIndex, ShowItemFocus(i));
            }
        }

        // 2.3.1: a LinearGradientBrush over exactly the filled rectangle wraps at its first row and paints it in the end
        // colour: the name band drew a thin dark line across every portrait at its top edge (about 72 % down the card).
        // The brush now spans one pixel more on each side and flips instead of wrapping.
        internal static LinearGradientBrush VerticalGradient(Rectangle fill, Color top, Color bottom)
        {
            var span = new Rectangle(fill.X, fill.Y - 1, Math.Max(1, fill.Width), fill.Height + 2);
            return new LinearGradientBrush(span, top, bottom, 90F) { WrapMode = WrapMode.TileFlipXY };
        }

        private void PaintCard(Graphics g, FighterCard card, Rectangle box, bool hover, bool focus)
        {
            bool dim = card.Count == 0;
            using (GraphicsPath path = CardPath(box))
            {
                GraphicsState state = g.Save();
                g.SetClip(path, CombineMode.Intersect);
                using (Brush back = VerticalGradient(box, Color.FromArgb(58, 61, 72), Color.FromArgb(26, 28, 34))) g.FillRectangle(back, box);
                Bitmap image = Rendered(card, card.Selected || hover);
                if (image != null && image.Size == box.Size) g.DrawImage(image, box.Location);
                else if (image != null) { InterpolationMode before = g.InterpolationMode; g.InterpolationMode = InterpolationMode.Low; g.DrawImage(image, box); g.InterpolationMode = before; }
                else
                {
                    // Name tile: until (or without) a portrait from the game.
                    using (var font = new Font(Lang.UiFont, Math.Max(6.5F, Math.Min(14F, 11F * cardWidth / Px(73))), FontStyle.Bold))
                        TextRenderer.DrawText(g, card.Name, font, new Rectangle(box.Left + slant / 2 + Px(2), box.Top + Px(18), box.Width - slant - Px(4), box.Height - Px(22)), dim ? Palette.Muted : card.Selected ? Palette.Accent : Palette.Text, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix);
                }
                if (dim) using (Brush veil = new SolidBrush(Color.FromArgb(150, Palette.Background))) g.FillRectangle(veil, box);
                // Name band at the bottom (1.0.16: two lines for a card with Lines that don't fit on one).
                string[] lines = image != null ? NameLines(card) : new[] { card.Name };
                int band = BandHeight(lines);
                Rectangle bandRect = new Rectangle(box.Left, box.Bottom - band - Px(10), box.Width, band + Px(10));
                using (Brush shade = VerticalGradient(bandRect, Color.FromArgb(0, 0, 0, 0), Color.FromArgb(235, 8, 9, 12))) g.FillRectangle(shade, bandRect);
                Color nameColor = dim ? Palette.Muted : card.Selected ? Palette.Accent : Palette.Text;
                const TextFormatFlags nameFlags = TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix;
                if (image != null && lines.Length == 1) TextRenderer.DrawText(g, lines[0], NameFont(lines[0]), new Rectangle(box.Left + Px(3), box.Bottom - band, NameWidth(), band), nameColor, nameFlags);
                else if (image != null)
                {
                    Font font = LinesFont(lines); int line = (band - Px(4)) / lines.Length;
                    for (int i = 0; i < lines.Length; i++) TextRenderer.DrawText(g, lines[i], font, new Rectangle(box.Left + Px(3), box.Bottom - band + Px(1) + i * line, NameWidth(), line), nameColor, nameFlags);
                }
                // Mod count, top right.
                string count = card.Count.ToString();
                Font countFont = Small ? Fitted(6.5F) : Palette.Tiny; int pillHeight = Px(Small ? 13 : 16), edge = Px(Small ? 2 : 4);
                Size textSize = TextRenderer.MeasureText(g, count, countFont, Size.Empty, TextFormatFlags.NoPadding | TextFormatFlags.SingleLine);
                Rectangle pill = new Rectangle(box.Right - textSize.Width - Px(8) - edge, box.Top + edge, textSize.Width + Px(8), pillHeight);
                Glyphs.FillRounded(g, dim ? Color.FromArgb(170, Palette.Raised) : card.Selected ? Palette.Accent : Color.FromArgb(215, Palette.Background), pill, pillHeight * 7 / 16);
                TextRenderer.DrawText(g, count, countFont, pill, dim ? Palette.Muted : card.Selected ? Palette.Background : Palette.Text, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.NoPadding);
                g.Restore(state);
                if (card.Selected) using (var pen = new Pen(Palette.Accent, Math.Max(2F, Px(2)))) g.DrawPath(pen, path);
                else if (hover) using (var pen = new Pen(Color.FromArgb(160, Palette.Text), Math.Max(1F, Px(1)))) g.DrawPath(pen, path);
                else using (var pen = new Pen(Palette.Border, 1F)) g.DrawPath(pen, path);
                if (focus && ShowFocusCues) using (GraphicsPath ring = CardPath(Rectangle.Inflate(box, -Px(3), -Px(3)))) DrawFocusRing(g, ring);
            }
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing) { if (sharpen != null) sharpen.Dispose(); ClearRenders(); foreach (FighterCard c in cards) if (c.Portrait != null) c.Portrait.Dispose(); cards.Clear(); }
            base.Dispose(disposing);
        }
    }
}
