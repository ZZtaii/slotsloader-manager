using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // A number set with − and +: one pill, − | 2× | +. Drawn in the Random list's rows (RandomListForm.cs) and, as a control of
    // its own, beside the outfits "Other players see your extra outfits as" draws from (MainFormLoaderTab.cs, 30 Dec 2026).
    internal sealed class CountPill : Control
    {
        internal const int End = 19, Middle = 27, Tall = 20;
        internal int Min = 0, Max = RandomList.MaxRepeat;
        internal event EventHandler ValueChanged;
        private int count = 1;
        internal CountPill()
        {
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.ResizeRedraw | ControlStyles.Selectable, true);
            SetStyle(ControlStyles.StandardDoubleClick, false);   // two quick clicks are two steps
            TabStop = true; Size = new Size(2 * End + Middle, Tall); AccessibleRole = AccessibleRole.SpinButton;
        }
        internal int Count { get { return count; } set { int v = Math.Max(Min, Math.Min(Max, value)); if (v == count) return; count = v; Invalidate(); AccessibilityNotifyClients(AccessibleEvents.ValueChange, -1); } }
        private void Step(int by) { int was = count; Count = count + by; if (count != was && ValueChanged != null) ValueChanged(this, EventArgs.Empty); }
        private int Px(int v) { return DpiMetrics.Px(this, v); }
        private Rectangle MinusBox { get { int h = Math.Min(Height, Px(Tall)); return new Rectangle(0, (Height - h) / 2, Px(End), h); } }
        private Rectangle CountBox { get { Rectangle m = MinusBox; return new Rectangle(m.Right, m.Top, Math.Max(1, Math.Min(Width, 2 * Px(End) + Px(Middle)) - 2 * Px(End)), m.Height); } }
        private Rectangle PlusBox { get { Rectangle n = CountBox; return new Rectangle(n.Right, n.Top, Px(End), n.Height); } }
        internal Point MinusPointForTest { get { return new Point(MinusBox.Left + 3, MinusBox.Top + 3); } }
        internal Point PlusPointForTest { get { return new Point(PlusBox.Left + 3, PlusBox.Top + 3); } }

        protected override void OnPaint(PaintEventArgs e)
        {
            Draw(e.Graphics, MinusBox, CountBox, PlusBox, count, Min, Max, count == 0, Px);
            if (Focused && ShowFocusCues) { Rectangle r = Rectangle.FromLTRB(0, MinusBox.Top, PlusBox.Right, PlusBox.Bottom); using (var pen = new Pen(Palette.Accent)) e.Graphics.DrawRectangle(pen, r.Left, r.Top, r.Width - 1, r.Height - 1); }
        }
        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e);
            if (e.Button != MouseButtons.Left) return;
            Focus();
            if (MinusBox.Contains(e.Location)) Step(-1); else if (PlusBox.Contains(e.Location)) Step(1);
        }
        protected override void OnMouseMove(MouseEventArgs e) { base.OnMouseMove(e); Cursor = MinusBox.Contains(e.Location) || PlusBox.Contains(e.Location) ? Cursors.Hand : Cursors.Default; }
        protected override bool IsInputKey(Keys k) { return k == Keys.Left || k == Keys.Right || k == Keys.Up || k == Keys.Down || base.IsInputKey(k); }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            int by = e.KeyCode == Keys.Right || e.KeyCode == Keys.Up || e.KeyCode == Keys.Add || e.KeyCode == Keys.Oemplus ? 1 : e.KeyCode == Keys.Left || e.KeyCode == Keys.Down || e.KeyCode == Keys.Subtract || e.KeyCode == Keys.OemMinus ? -1 : 0;
            if (by != 0) { Step(by); e.Handled = true; }
            base.OnKeyDown(e);
        }
        protected override void OnGotFocus(EventArgs e) { base.OnGotFocus(e); Invalidate(); }
        protected override void OnLostFocus(EventArgs e) { base.OnLostFocus(e); Invalidate(); }
        protected override AccessibleObject CreateAccessibilityInstance() { return new Spin(this); }
        private sealed class Spin : ControlAccessibleObject
        {
            internal Spin(CountPill owner) : base(owner) { }
            public override string Value { get { return ((CountPill)Owner).count.ToString(CultureInfo.InvariantCulture); } set { } }
        }

        // `off`: drawn muted. 1.0.24 (the user: "there's probably a better way to design this").
        internal static void Draw(Graphics g, Rectangle m, Rectangle n, Rectangle p, int count, int min, int max, bool off, Func<int, int> px)
        {
            var pill = new Rectangle(m.Left, m.Top, p.Right - m.Left, m.Height);
            Color line = off ? Palette.Border : Color.FromArgb(72, 77, 88);
            // the pill: rounded, on whole pixels (the edge anti-aliased, the inside crisp)
            g.SmoothingMode = SmoothingMode.AntiAlias;
            using (GraphicsPath path = Rounded(new RectangleF(pill.Left + 0.5F, pill.Top + 0.5F, pill.Width - 1, pill.Height - 1), px(6)))
            {
                using (var fill = new SolidBrush(Palette.Surface)) g.FillPath(fill, path);
                using (var pen = new Pen(line)) g.DrawPath(pen, path);
            }
            g.SmoothingMode = SmoothingMode.None;
            using (var sep = new SolidBrush(line)) { g.FillRectangle(sep, n.Left, n.Top + px(5), 1, n.Height - px(10)); g.FillRectangle(sep, n.Right - 1, n.Top + px(5), 1, n.Height - px(10)); }
            // − and + as lines (a font's minus sits off centre); the end that can't go further is dimmed
            int arm = px(4), bar = Math.Max(2, px(2)) / 2 * 2;   // even, so it centres
            Color live = off ? Palette.Muted : Palette.Text, dead = Palette.Border;
            using (var b = new SolidBrush(count > min ? live : dead))
                g.FillRectangle(b, m.Left + m.Width / 2 - arm, m.Top + m.Height / 2 - bar / 2, 2 * arm, bar);
            using (var b = new SolidBrush(count < max ? live : dead))
            {
                g.FillRectangle(b, p.Left + p.Width / 2 - arm, p.Top + p.Height / 2 - bar / 2, 2 * arm, bar);
                g.FillRectangle(b, p.Left + p.Width / 2 - bar / 2, p.Top + p.Height / 2 - arm, bar, 2 * arm);
            }
            TextRenderer.DrawText(g, count.ToString(CultureInfo.InvariantCulture) + "×", off ? Palette.Small : Palette.Strong, n, off ? Palette.Muted : Palette.Text, Centred);
        }
        // Text centred in a box without Windows' extra padding (it shifted the numbers unevenly)
        private const TextFormatFlags Centred = TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding | TextFormatFlags.SingleLine;
        private static GraphicsPath Rounded(RectangleF r, float radius)
        {
            float d = radius * 2; var path = new GraphicsPath();
            path.AddArc(r.Left, r.Top, d, d, 180, 90); path.AddArc(r.Right - d, r.Top, d, d, 270, 90);
            path.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90); path.AddArc(r.Left, r.Bottom - d, d, d, 90, 90);
            path.CloseFigure(); return path;
        }
    }
}
