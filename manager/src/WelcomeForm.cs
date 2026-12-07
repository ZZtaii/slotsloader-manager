using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.0.11 (the user): only what a new user must know, as three topics: using the Manager beside an external mod
    // manager, on its own, and what to do when something breaks. Shown once at the first start (ViewPreferences
    // .WelcomeSeen, so also once after updating from 1.0.10) and from Settings → General → Show welcome. Esc, ✕ or Done
    // close it; the footer's Help link closes it and opens the Help page.
    // A borderless card over the dimmed main window (the user: no title bar, no window chrome).
    internal sealed class WelcomeForm : Form
    {
        internal sealed class Topic
        {
            internal string Tab, Title, Lead, Badge = "";
            internal string[] Points;
            internal int Highlight = -1;   // this point is a card with Badge above its text
        }

        internal static readonly Topic[] Topics =
        {
            // 26 Nov 2026 (the user: "some people thought they have to choose between modes"): the tabs were "As companion" and
            // "As standalone", which read as a setting to pick. Now: how installing works (INSTALL AS is per mod, one click
            // sets the game up), then what changes with another mod manager, then repairs.
            // The user: no "Per mod" card (the lead already said it); the choice per mod is said once, in the second point.
            new Topic { Tab = "Start", Title = "Install mods in a few clicks", Lead = "Pick a mod, tick its options, click Install.", Points = new[] {
                "Extra outfits need REFramework and Slotsloader. If either is missing, the line under INSTALL AS says so: one click installs everything missing.",
                "INSTALL AS is chosen for each mod, not once for the app: Extra outfit adds a new costume slot and keeps the original, Replace original swaps the game's own files.",
                "New outfits show on the character select screen the next time SF6 starts." } },
            new Topic { Tab = "Other mod managers", Title = "Have another mod manager?", Lead = "Keep it if you like. This Manager works beside it.", Points = new[] {
                "Its mods stay its own: manage them there. Close it while you install replacements here.",
                "While it has mods installed, Replace original is off here. Extra outfits still install.",
                // Linux: Migrate installed mods is not offered (MainForm.MigrationOffered).
                MainForm.MigrationOffered ? "Want everything in one place? Settings → Migrate installed mods moves its mods here."
                    : "Want everything in one place? Uninstall its mods there, then install them here with Replace original." } },
            new Topic { Tab = "Repair", Title = "When something breaks", Lead = "Start with the smallest fix.", Points = new[] {
                "After an SF6 update, click Reapply in the \"Game files changed\" banner.",
                "Game won't start? Gear → Restore → Remove this Manager's mods. You can undo it.",
                "Still broken? Gear → Restore → Restore game to vanilla. REFramework, Slotsloader and Native Core stay if SLM installed them." } },
        };

        internal const double DimOpacity = 0.65;   // the user: the window behind faded well back
        internal const string Title = "Welcome to Slotsloader Manager (SLM)";
        internal static string PointText(string text) { return text; }
        private readonly WelcomePage page;
        private readonly PictureBox logo;
        private readonly FlatButton next;
        internal int Index { get { return page.Index; } }
        internal bool HelpRequested { get; private set; }   // the footer's Help link closed it

        // `openHelp` runs after the card closed through its Help link (the main window's Help page); returns whether it did.
        internal static bool ShowWelcome(Form owner, Action openHelp)
        {
            if (Program.Headless) return false;
            bool help;
            // The main window dims behind the card: a black layer (DimOpacity) over its client area, owning the card.
            using (var dim = new Form { FormBorderStyle = FormBorderStyle.None, BackColor = Color.Black, Opacity = DimOpacity, ShowInTaskbar = false, StartPosition = FormStartPosition.Manual, Bounds = owner.RectangleToScreen(owner.ClientRectangle) })
            using (var form = new WelcomeForm())
            {
                dim.Show(owner);
                form.ShowDialog(dim);
                help = form.HelpRequested;
            }
            if (help && openHelp != null) openHelp();
            return help;
        }

        internal WelcomeForm()
        {
            SuspendLayout();
            AutoScaleDimensions = new SizeF(96F, 96F); AutoScaleMode = AutoScaleMode.Dpi;
            Text = Title; StartPosition = FormStartPosition.CenterParent;
            BackColor = Palette.Surface; ForeColor = Palette.Text; ShowInTaskbar = false; Padding = new Padding(28, 14, 28, 19); FormBorderStyle = FormBorderStyle.None;
            AppBranding.Apply(this); WindowChrome.Round(this);
            // 1.0.11 (the user): ✕ is the only close and the tabs move back, so the footer has just Next / Done; both buttons compact.
            // The user: the app icon and a plain title (not a caps section label), ✕ on the same line.
            var header = new Panel { Dock = DockStyle.Top, Height = 32, Padding = new Padding(0, 3, 0, 3) };
            logo = new PictureBox { Dock = DockStyle.Left, Width = 20, SizeMode = PictureBoxSizeMode.CenterImage, Name = "welcomeIcon" };
            var title = new Label { UseMnemonic = false, Dock = DockStyle.Fill, Font = new Font(UiFonts.Family, 11F, FontStyle.Bold), ForeColor = Palette.Text, TextAlign = ContentAlignment.MiddleLeft, AutoEllipsis = true, Text = Title, Name = "welcomeTitle", Padding = new Padding(8, 0, 0, 0) };
            var dismiss = new FlatButton(LinuxPlatform.IsLinux ? "×" : "✕", false) { Width = 26, Padding = Padding.Empty, Dock = DockStyle.Right, Font = Palette.Tiny, Name = "welcomeDismiss", AccessibleName = "Close the welcome" }; dismiss.Click += delegate { Close(); };
            header.Controls.Add(title); header.Controls.Add(logo); header.Controls.Add(dismiss);
            page = new WelcomePage { Dock = DockStyle.Fill, Name = "welcomePage" };
            page.IndexChanged += delegate { UpdateButtons(); };
            var footer = new Panel { Dock = DockStyle.Bottom, Height = 46, Padding = new Padding(0, 16, 0, 0) };
            // 1.0.11 (the user): the footer links the in-app Help (gear → Help, F1); the welcome itself is in Settings → General.
            // As tall as the footer (not AutoSize), so its text centres on Next's line; as wide as its text, so only the text is clickable.
            var help = new Label { UseMnemonic = false, Dock = DockStyle.Left, AutoSize = false, ForeColor = Palette.Accent, Font = Palette.Small, TextAlign = ContentAlignment.MiddleLeft, Cursor = Cursors.Hand, Text = "Help and troubleshooting (F1)", Name = "welcomeHelp", AccessibleName = "Open Help and troubleshooting", AccessibleRole = AccessibleRole.Link };
            help.Width = help.PreferredWidth + 4;
            help.MouseEnter += delegate { help.ForeColor = Palette.Text; }; help.MouseLeave += delegate { help.ForeColor = Palette.Accent; };
            help.Click += delegate { HelpRequested = true; Close(); };
            next = new FlatButton("Next", true) { Width = 88, Dock = DockStyle.Right, Font = Palette.Small, Name = "welcomeNext" }; next.Click += delegate { if (page.Index == Topics.Length - 1) Close(); else page.Index++; };
            footer.Controls.Add(help); footer.Controls.Add(next);
            Controls.Add(page); Controls.Add(header); Controls.Add(footer);
            ClientSize = new Size(662, 500);   // 1.0.11 (the user): the card's size; the height follows the tallest topic (OnLoad)
            AcceptButton = next;
            KeyPreview = true;
            KeyDown += delegate(object s, KeyEventArgs e)
            {
                if (e.KeyCode == Keys.Escape) { e.Handled = true; Close(); }
                else if (e.KeyCode == Keys.Left || e.KeyCode == Keys.Right) { e.Handled = true; page.Index += e.KeyCode == Keys.Right ? 1 : -1; }
            };
            DarkTheme.Apply(this); ResumeLayout(true); PerformAutoScale();
            UpdateButtons();
            ActiveControl = next;
        }

        // The page takes the height of its tallest topic, so the window never changes size between topics.
        protected override void OnLoad(EventArgs e)
        {
            base.OnLoad(e);
            // The app icon at 20 px for this screen's DPI, from the size in the .ico closest to it.
            if (Icon != null)
            {
                int px = DpiMetrics.Px(this, 20);
                using (var sized = new Icon(Icon, px, px)) using (Bitmap source = sized.ToBitmap())
                {
                    var image = new Bitmap(px, px);
                    using (Graphics g = Graphics.FromImage(image)) { g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.DrawImage(source, 0, 0, px, px); }
                    logo.Image = image; Disposed += delegate { image.Dispose(); };
                }
            }
            int extra = page.TallestHeight() - page.Height;
            if (extra != 0) { ClientSize = new Size(ClientSize.Width, ClientSize.Height + extra); if (Owner != null) CenterToParent(); }
        }

        // A 1 px frame in the border colour (the window has no chrome of its own).
        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            using (var pen = new Pen(Palette.Border, Math.Max(1, DpiMetrics.Px(this, 1)))) e.Graphics.DrawRectangle(pen, 0, 0, ClientSize.Width - 1, ClientSize.Height - 1);
        }

        private void UpdateButtons()
        {
            next.Text = page.Index == Topics.Length - 1 ? "Done" : "Next";
        }
    }

    // One topic: tabs naming all three (click to switch), the title, a short lead and the points. The highlighted point
    // is a raised card with an accent outline and its badge above the text.
    internal sealed class WelcomePage : Control
    {
        private const TextFormatFlags Wrap = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;
        private const TextFormatFlags Line = TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix | TextFormatFlags.EndEllipsis | TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter;
        private static readonly Font TitleFont = new Font(UiFonts.Family, 14.5F, FontStyle.Bold), BadgeFont = new Font(UiFonts.Family, 8F, FontStyle.Bold), Body = new Font(UiFonts.Family, 10.25F);
        private int index, hover = -1;
        internal event EventHandler IndexChanged;

        internal WelcomePage()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
            BackColor = Palette.Surface; AccessibleRole = AccessibleRole.Grouping;
            Describe();
        }

        internal int Index
        {
            get { return index; }
            set
            {
                int next = Math.Max(0, Math.Min(WelcomeForm.Topics.Length - 1, value));
                if (next == index) return;
                index = next; Describe(); Invalidate();
                var handler = IndexChanged; if (handler != null) handler(this, EventArgs.Empty);
            }
        }

        private void Describe()
        {
            WelcomeForm.Topic t = WelcomeForm.Topics[index];
            AccessibleName = t.Tab + ": " + t.Title;
            AccessibleDescription = t.Lead + " " + String.Join(" ", t.Points.Select(WelcomeForm.PointText));
        }

        private int Px(int logical) { return DpiMetrics.Px(this, logical); }
        private int TabsHeight { get { return Px(36); } }
        private Rectangle TabBounds(int i) { int w = ClientSize.Width / WelcomeForm.Topics.Length; return new Rectangle(i * w, 0, i == WelcomeForm.Topics.Length - 1 ? ClientSize.Width - i * w : w, TabsHeight); }
        private int TabAt(Point p) { for (int i = 0; i < WelcomeForm.Topics.Length; i++) if (TabBounds(i).Contains(p)) return i; return -1; }

        internal int TallestHeight()
        {
            using (Graphics g = CreateGraphics())
                return Enumerable.Range(0, WelcomeForm.Topics.Length).Max(i => Lay(g, WelcomeForm.Topics[i], false));
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics; g.SmoothingMode = SmoothingMode.AntiAlias;
            using (var b = new SolidBrush(BackColor)) g.FillRectangle(b, ClientRectangle);
            Lay(g, WelcomeForm.Topics[index], true);
        }

        // Walks one topic top to bottom at the control's width: draws it when asked, and returns the height it needs.
        private int Lay(Graphics g, WelcomeForm.Topic t, bool draw)
        {
            int width = ClientSize.Width, y = 0;
            if (draw)
            {
                using (var line = new SolidBrush(Palette.Border)) g.FillRectangle(line, 0, TabsHeight - Math.Max(1, Px(1)), width, Math.Max(1, Px(1)));
                for (int i = 0; i < WelcomeForm.Topics.Length; i++)
                {
                    Rectangle r = TabBounds(i);
                    TextRenderer.DrawText(g, WelcomeForm.Topics[i].Tab, Body, new Rectangle(r.X, r.Y, r.Width, r.Height - Px(3)), i == index ? Palette.Accent : i == hover ? Palette.Text : Palette.Muted, Line);
                    if (i == index) using (var accent = new SolidBrush(Palette.Accent)) g.FillRectangle(accent, r.X + Px(24), r.Bottom - Px(2), r.Width - Px(48), Px(2));
                }
            }
            y += TabsHeight + Px(20);
            int h = TextRenderer.MeasureText(g, t.Title, TitleFont, new Size(width, Int32.MaxValue), Wrap).Height;
            if (draw) TextRenderer.DrawText(g, t.Title, TitleFont, new Rectangle(0, y, width, h), Palette.Text, Wrap);
            y += h + Px(4);
            h = TextRenderer.MeasureText(g, t.Lead, Body, new Size(width, Int32.MaxValue), Wrap).Height;
            if (draw) TextRenderer.DrawText(g, t.Lead, Body, new Rectangle(0, y, width, h), Palette.Muted, Wrap);
            y += h + Px(14);
            for (int k = 0; k < t.Points.Length; k++)
            {
                string point = WelcomeForm.PointText(t.Points[k]);
                bool card = k == t.Highlight;
                // 26 Nov 2026 (the user: "misaligned text/card"): every point has the card's inset, so the bullets and the
                // text of plain points and the card's stand in one column.
                int inset = Px(16), bullet = Px(22), textLeft = inset + bullet, textWidth = width - textLeft - inset;
                int top = y + (card ? Px(8) : 0), textTop = top + Px(card ? 14 : 12), badge = card ? Px(20) : 0;
                int textHeight = TextRenderer.MeasureText(g, point, Body, new Size(textWidth, Int32.MaxValue), Wrap).Height;
                int bottom = textTop + badge + textHeight + Px(card ? 14 : 12);
                if (draw)
                {
                    if (card)
                    {
                        var rect = new RectangleF(Px(1), top, width - Px(2), bottom - top);
                        Glyphs.FillRounded(g, Palette.Raised, rect, Px(8));
                        Glyphs.DrawRounded(g, Palette.Accent, Math.Max(1F, Px(1)), rect, Px(8));
                        TextRenderer.DrawText(g, t.Badge.ToUpperInvariant(), BadgeFont, new Point(textLeft, textTop), Palette.Accent, TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding);
                    }
                    else if (k > 0 && k - 1 != t.Highlight)
                        using (var line = new SolidBrush(Palette.Border)) g.FillRectangle(line, 0, y, width, Math.Max(1, Px(1)));
                    int dot = Px(6);
                    using (var accent = new SolidBrush(Palette.Accent)) g.FillEllipse(accent, inset + Px(3), textTop + badge + Px(9), dot, dot);
                    TextRenderer.DrawText(g, point, Body, new Rectangle(textLeft, textTop + badge, textWidth, textHeight), Palette.Text, Wrap);
                }
                y = bottom + (card ? Px(8) : 0);
            }
            return y;
        }

        protected override void OnMouseMove(MouseEventArgs e) { base.OnMouseMove(e); int h = TabAt(e.Location); if (h != hover) { hover = h; Cursor = h >= 0 && h != index ? Cursors.Hand : Cursors.Default; Invalidate(); } }
        protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); hover = -1; Invalidate(); }
        protected override void OnMouseDown(MouseEventArgs e) { base.OnMouseDown(e); int i = TabAt(e.Location); if (e.Button == MouseButtons.Left && i >= 0) Index = i; }
    }
}
