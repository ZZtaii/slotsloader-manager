using System;
using System.Drawing;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: an empty page or list that offers the next step: a title, one line when it helps, and the button for it (a second
    // quiet one where there are two ways). In the middle of its space; nothing to dismiss, it goes with the state it names.
    internal sealed class EmptyNote : Panel
    {
        internal readonly Label Title, Body, Foot;
        internal readonly FlatButton Main, Other;
        private Action mainClick, otherClick;
        private const TextFormatFlags Wrap = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.HorizontalCenter;

        internal EmptyNote(string name, Font titleFont)
        {
            Name = name; Dock = DockStyle.Fill; BackColor = Palette.Surface; Visible = false;
            Title = Line(name + "Title", titleFont, Palette.Text); Body = Line(name + "Text", Palette.Normal, Palette.Muted); Foot = Line(name + "Foot", Palette.Small, Palette.Muted);
            Main = new FlatButton("", true) { Name = name + "Button", Font = Palette.Small, Margin = Padding.Empty }; Main.Click += delegate { if (mainClick != null) mainClick(); };
            Other = new FlatButton("", false) { Name = name + "Other", Font = Palette.Small, Margin = Padding.Empty }; Other.Click += delegate { if (otherClick != null) otherClick(); };
            Controls.Add(Title); Controls.Add(Body); Controls.Add(Main); Controls.Add(Other); Controls.Add(Foot);
        }
        private static Label Line(string name, Font font, Color color) { return new Label { UseMnemonic = false, AutoSize = false, Name = name, Font = font, ForeColor = color, TextAlign = ContentAlignment.TopCenter }; }

        internal void Say(string title, string body, string main, Action onMain, string other = null, Action onOther = null, string foot = null)
        {
            Title.Text = title; Body.Text = body ?? ""; Foot.Text = foot ?? "";
            Main.Text = main ?? ""; mainClick = onMain; Main.Visible = main != null;
            Other.Text = other ?? ""; otherClick = onOther; Other.Visible = other != null;
            PerformLayout();
        }

        // Top to bottom in one centred column, a little above the middle.
        protected override void OnLayout(LayoutEventArgs e)
        {
            base.OnLayout(e);
            if (Title == null || Foot == null || ClientSize.Width <= 0) return;
            int width = Math.Max(1, Math.Min(ClientSize.Width - Px(24), Px(460))), left = (ClientSize.Width - width) / 2, gap = Px(8), button = Px(36);
            int title = Tall(Title, width), body = Tall(Body, width), foot = Tall(Foot, width);
            bool main = Main.Text.Length > 0, other = Other.Text.Length > 0;
            int mainWidth = main ? Wide(Main, width) : 0, otherWidth = other ? Wide(Other, width) : 0;
            bool stacked = main && other && mainWidth + gap + otherWidth > width;
            int buttons = !main && !other ? 0 : stacked ? 2 * button + gap : button;
            int all = title + (body > 0 ? gap + body : 0) + (buttons > 0 ? 2 * gap + buttons : 0) + (foot > 0 ? 2 * gap + foot : 0);
            int y = Math.Max(Px(12), (ClientSize.Height - all) * 2 / 5);
            Title.SetBounds(left, y, width, title); y += title;
            Body.SetBounds(left, y + gap, width, body); if (body > 0) y += gap + body;
            if (buttons > 0)
            {
                y += 2 * gap;
                int row = stacked ? 0 : mainWidth + (main && other ? gap : 0) + otherWidth, x = left + (width - row) / 2;
                Main.SetBounds(stacked ? left + (width - mainWidth) / 2 : x, y, mainWidth, button);
                Other.SetBounds(stacked ? left + (width - otherWidth) / 2 : x + mainWidth + gap, stacked ? y + button + gap : y, otherWidth, button);
                y += buttons;
            }
            Foot.SetBounds(left, y + 2 * gap, width, foot);
        }
        private int Px(int logical) { return DpiMetrics.Px(this, logical); }
        private static int Tall(Label l, int width) { return l.Text.Length == 0 ? 0 : TextRenderer.MeasureText(l.Text, l.Font, new Size(width, Int32.MaxValue), Wrap).Height + 2; }
        private int Wide(FlatButton b, int most) { return Math.Min(most, TextRenderer.MeasureText(b.Text, b.Font, Size.Empty, TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine).Width + Px(44)); }
    }
}
