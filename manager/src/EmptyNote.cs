using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: an empty page or list that offers the next step: a title, one line when it helps, and the button for it (a second
    // quiet one where there are two ways). In the middle of its space; nothing to dismiss, it goes with the state it names.
    // Large (the user: "maybe they could be a bit bigger?"): a whole page's note. Cards: what the two ways to install are, below it.
    internal sealed class EmptyNote : Panel
    {
        private static readonly Font LargeTitle = new Font(Lang.UiFont, 20F, FontStyle.Bold), LargeBody = new Font(Lang.UiFont, 11.5F), LargeButton = new Font(Lang.UiFont, 11F, FontStyle.Bold);
        internal readonly Label Title, Body;
        internal readonly FlatButton Main, Other;
        internal readonly List<GuideCard> Cards = new List<GuideCard>();
        private readonly bool large;
        private Action mainClick, otherClick;
        private const TextFormatFlags Wrap = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.HorizontalCenter;

        internal EmptyNote(string name, Font titleFont, bool large = false)
        {
            this.large = large;
            Name = name; Dock = DockStyle.Fill; BackColor = Palette.Surface; Visible = false; AutoScroll = large;
            Title = Line(name + "Title", large ? LargeTitle : titleFont, Palette.Text); Body = Line(name + "Text", large ? LargeBody : Palette.Normal, Palette.Muted);
            Main = new FlatButton("", true) { Name = name + "Button", Font = large ? LargeButton : Palette.Small, Margin = Padding.Empty }; Main.Click += delegate { if (mainClick != null) mainClick(); };
            Other = new FlatButton("", false) { Name = name + "Other", Font = large ? LargeBody : Palette.Small, Margin = Padding.Empty }; Other.Click += delegate { if (otherClick != null) otherClick(); };
            Controls.Add(Title); Controls.Add(Body); Controls.Add(Main); Controls.Add(Other);
        }
        private static Label Line(string name, Font font, Color color) { return new Label { UseMnemonic = false, AutoSize = false, Name = name, Font = font, ForeColor = color, TextAlign = ContentAlignment.TopCenter }; }
        internal GuideCard AddCard(string name, string title) { var card = new GuideCard(title) { Name = name }; Cards.Add(card); Controls.Add(card); return card; }

        internal void Say(string title, string body, string main, Action onMain, string other = null, Action onOther = null)
        {
            Title.Text = title; Body.Text = body ?? "";
            Main.Text = main ?? ""; mainClick = onMain; Main.Visible = main != null;
            Other.Text = other ?? ""; otherClick = onOther; Other.Visible = other != null;
            PerformLayout();
        }

        // Top to bottom in one centred column, a little above the middle.
        protected override void OnLayout(LayoutEventArgs e)
        {
            base.OnLayout(e);
            if (Title == null || Other == null || ClientSize.Width <= 0) return;
            int width = Math.Max(1, Math.Min(ClientSize.Width - Px(24), Px(large ? 620 : 460))), left = (ClientSize.Width - width) / 2, gap = Px(large ? 10 : 8), button = Px(large ? 46 : 36);
            int title = Tall(Title, width), body = Tall(Body, width);
            bool main = Main.Text.Length > 0, other = Other.Text.Length > 0;
            int mainWidth = main ? Wide(Main, width) : 0, otherWidth = other ? Wide(Other, width) : 0;
            bool stacked = main && other && mainWidth + gap + otherWidth > width;
            int buttons = !main && !other ? 0 : stacked ? 2 * button + gap : button;
            // The cards: side by side and equally tall, or one under the other in a narrow window.
            int cardsWidth = Math.Min(ClientSize.Width - Px(32), Px(880)), between = Px(14); bool row = Cards.Count > 1 && cardsWidth >= Px(620);
            int cardWidth = row ? (cardsWidth - between * (Cards.Count - 1)) / Cards.Count : cardsWidth;
            int[] tall = Cards.Select(c => c.HeightFor(cardWidth)).ToArray();
            int cards = tall.Length == 0 ? 0 : row ? tall.Max() : tall.Sum() + between * (tall.Length - 1);
            int all = title + (body > 0 ? gap + body : 0) + (buttons > 0 ? 2 * gap + buttons : 0) + (cards > 0 ? Px(30) + cards : 0);
            int y = Math.Max(Px(12), (ClientSize.Height - all) * 2 / 5) + AutoScrollPosition.Y;
            Title.SetBounds(left, y, width, title); y += title;
            Body.SetBounds(left, y + gap, width, body); if (body > 0) y += gap + body;
            if (buttons > 0)
            {
                y += 2 * gap;
                int line = stacked ? 0 : mainWidth + (main && other ? gap : 0) + otherWidth, x = left + (width - line) / 2;
                Main.SetBounds(stacked ? left + (width - mainWidth) / 2 : x, y, mainWidth, button);
                Other.SetBounds(stacked ? left + (width - otherWidth) / 2 : x + mainWidth + gap, stacked ? y + button + gap : y, otherWidth, button);
                y += buttons;
            }
            int cardLeft = (ClientSize.Width - cardsWidth) / 2; y += Px(30);
            for (int i = 0; i < Cards.Count; i++)
            {
                Cards[i].SetBounds(row ? cardLeft + i * (cardWidth + between) : cardLeft, y, cardWidth, row ? cards : tall[i]);
                if (!row) y += tall[i] + between;
            }
        }
        private int Px(int logical) { return DpiMetrics.Px(this, logical); }
        private static int Tall(Label l, int width) { return l.Text.Length == 0 ? 0 : TextRenderer.MeasureText(l.Text, l.Font, new Size(width, Int32.MaxValue), Wrap).Height + 2; }
        private int Wide(FlatButton b, int most) { return Math.Min(most, TextRenderer.MeasureText(b.Text, b.Font, Size.Empty, TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine).Width + Px(large ? 60 : 44)); }
    }

    // One of the two ways to install on the start page: its name as INSTALL AS writes it, what it does, and the click it needs.
    internal sealed class GuideCard : Panel
    {
        private static readonly Font Heading = new Font(Lang.UiFont, 11.5F, FontStyle.Bold);
        private const TextFormatFlags Wrap = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix;
        internal readonly Label Title, Body, Note, Path;
        internal readonly FlatButton Button;
        private Action click;
        internal GuideCard(string title)
        {
            SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.ResizeRedraw, true);
            BackColor = Palette.Surface;
            Title = Line(Heading, Palette.Text); Body = Line(Palette.Normal, Palette.Text); Note = Line(Palette.Normal, Palette.Muted); Path = Line(Palette.Small, Palette.Muted);
            Title.Text = title; AccessibleName = title; AccessibleRole = AccessibleRole.Grouping;
            Button = new FlatButton("", false) { Font = Palette.Small, Margin = Padding.Empty, OnCard = true, Outside = Palette.Raised, Visible = false }; Button.Click += delegate { if (click != null) click(); };
            foreach (Control c in new Control[] { Title, Body, Note, Button, Path }) Controls.Add(c);
        }
        private static Label Line(Font font, Color color) { return new Label { UseMnemonic = false, AutoSize = false, Font = font, ForeColor = color, BackColor = Palette.Raised, TextAlign = ContentAlignment.TopLeft }; }
        internal void Say(string body, string note, string button, Action onClick, string path = null)
        {
            Body.Text = body ?? ""; Note.Text = note ?? ""; Path.Text = path ?? ""; Button.Text = button ?? ""; click = onClick; Button.Visible = button != null;
            if (Parent != null) Parent.PerformLayout(); PerformLayout();
        }
        internal int HeightFor(int width) { return Lay(width, false); }
        protected override void OnLayout(LayoutEventArgs e) { base.OnLayout(e); if (Path != null && ClientSize.Width > 0) Lay(ClientSize.Width, true); }
        private int Lay(int width, bool place)
        {
            int pad = Px(18), inner = Math.Max(1, width - 2 * pad), y = Px(15);
            foreach (Control c in new Control[] { Title, Body, Note, Button, Path })
            {
                if (c.Text.Length == 0) { if (place) c.SetBounds(pad, y, 0, 0); continue; }
                int before = c == Title ? 0 : Px(c == Body ? 5 : c == Path ? 7 : 9);
                int high = c == Button ? Px(34) : TextRenderer.MeasureText(c.Text, c.Font, new Size(inner, Int32.MaxValue), Wrap).Height + 2;
                int wide = c == Button ? Math.Min(inner - Px(2), TextRenderer.MeasureText(c.Text, c.Font, Size.Empty, TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine).Width + Px(30)) : inner;
                y += before; if (place) c.SetBounds(c == Button ? pad + Px(2) : pad, y, wide, high); y += high;   // a label's text starts a little inside it
            }
            return y + Px(16);
        }
        protected override void OnPaint(PaintEventArgs e) { base.OnPaint(e); Glyphs.FillRounded(e.Graphics, Palette.Raised, new RectangleF(0, 0, Width, Height), Px(8)); }
        private int Px(int logical) { return DpiMetrics.Px(this, logical); }
    }
}
