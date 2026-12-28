using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 28 Dec 2026 (the user: "allows more info that we can hand type so user gets quick glimpse on what update is about"): the
    // short text in the update notice. The Manager's is the "## In short" section of its GitHub release's notes, written by hand:
    // plain lines and "- " points. Slotsloader's and Native Core's is one line, the `note` of their entry in dependencies.json (the
    // user: "a single line description should be good from now on"). Nothing is made up without one: the notice shows the version alone.
    internal static class UpdateNews
    {
        internal const int MaxLines = 8, MaxChars = 220;
        private static readonly Regex Heading = new Regex(@"^\s{0,3}(#{1,6})\s+(.*?)\s*#*\s*$");

        // The section's lines, a point with "- " before it; "" when the notes have none.
        internal static string From(string notes)
        {
            var lines = new List<string>(); bool inside = false;
            foreach (string raw in Regex.Replace(notes ?? "", "<!--.*?(-->|$)", "", RegexOptions.Singleline).Replace("\r\n", "\n").Split('\n'))
            {
                Match h = Heading.Match(raw);
                if (h.Success) { if (inside) break; inside = Regex.IsMatch(Plain(h.Groups[2].Value), "^in short[:.]?$", RegexOptions.IgnoreCase); continue; }
                if (!inside) continue;
                if (Regex.IsMatch(raw, @"^\s*([-*_])(\s*\1){2,}\s*$")) break;   // a line across the page
                Match point = Regex.Match(raw, @"^\s*[-*+•]\s+(.*)$");
                string text = Plain(point.Success ? point.Groups[1].Value : raw);
                if (text.Length > 0) lines.Add((point.Success ? "- " : "") + Short(text));
                if (lines.Count == MaxLines) break;
            }
            return String.Join("\n", lines);
        }
        // One line, whatever was written
        internal static string Line(string note) { return Short(Plain(note)); }
        private static string Short(string text)
        {
            if (text.Length <= MaxChars) return text;
            int cut = text.LastIndexOf(' ', MaxChars - 1); return text.Substring(0, cut > MaxChars / 2 ? cut : MaxChars - 1).TrimEnd(' ', ',', ';', ':', '.') + "…";
        }
        // GitHub's marks taken off: pictures go, a link keeps its words.
        private static string Plain(string text)
        {
            text = Regex.Replace(text ?? "", @"!\[[^\]]*\]\([^)]*\)|</?[A-Za-z][^>]*>", "");
            text = Regex.Replace(text, @"\[([^\]]+)\]\([^)]*\)", "$1");
            text = Regex.Replace(text, @"(\*\*|__|`)", "");
            text = Regex.Replace(text, @"(?<![\w*])\*(?=\S)([^*]+?)(?<=\S)\*(?![\w*])", "$1");
            text = Regex.Replace(text, @"\\([\\*_`#\[\]()+.!-])", "$1");
            return Regex.Replace(Regex.Replace(text, @"[\p{Cc}\p{Cf}]", " "), @"\s+", " ").Trim();
        }
    }

    // The text on the notice: whole lines only, as many as the room takes, then where the rest is.
    internal sealed class UpdateNewsView : Control
    {
        private const TextFormatFlags Wrap = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding | TextFormatFlags.Left | TextFormatFlags.Top;
        private readonly string[] lines; private readonly string more; private int shown;
        internal UpdateNewsView(string news, string more)
        {
            this.more = more ?? "";
            lines = (news ?? "").Split(new[] { '\n' }, StringSplitOptions.RemoveEmptyEntries); shown = lines.Length;
            SetStyle(ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.ResizeRedraw, true); SetStyle(ControlStyles.Selectable, false);
            Font = Palette.Normal; ForeColor = Palette.Text; BackColor = Palette.Raised; TabStop = false; AccessibleRole = AccessibleRole.StaticText; AccessibleName = String.Join(" ", lines.Select(Text_));
        }
        internal int Shown { get { return shown; } }
        internal bool Cut { get { return shown < lines.Length; } }
        private static bool Point_(string line) { return line.StartsWith("- "); }
        private static string Text_(string line) { return Point_(line) ? line.Substring(2) : line; }
        private int Px(int logical) { return DpiMetrics.Px(this, logical); }
        private int Indent(string line) { return Point_(line) ? Px(16) : 0; }
        private int HeightOf(Graphics g, string text, int width) { return TextRenderer.MeasureText(g, text, Font, new Size(Math.Max(1, width), Int32.MaxValue), Wrap).Height; }
        private int HeightOf(Graphics g, int count, int width)
        {
            int height = 0;
            for (int i = 0; i < count; i++) height += (i > 0 ? Px(5) : 0) + HeightOf(g, Text_(lines[i]), width - Indent(lines[i]));
            return count < lines.Length && more.Length > 0 ? height + (count > 0 ? Px(5) : 0) + HeightOf(g, more, width) : height;
        }
        // Takes at most `room` pixels at this width; gives the height it took (0: not even one line fits).
        internal int Fit(int width, int room)
        {
            using (Graphics g = CreateGraphics())
            {
                shown = lines.Length; int height = HeightOf(g, shown, width);
                while (shown > 0 && height > room) height = --shown == 0 ? 0 : HeightOf(g, shown, width);
                Size = new Size(width, height); Visible = height > 0; Invalidate(); return height;
            }
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            int y = 0;
            for (int i = 0; i < shown; i++)
            {
                string text = Text_(lines[i]); int indent = Indent(lines[i]), height = HeightOf(e.Graphics, text, Width - indent), line = HeightOf(e.Graphics, "Ag", Width), dot = Px(5);
                if (indent > 0) using (var brush = new SolidBrush(Palette.Accent)) { e.Graphics.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias; e.Graphics.FillEllipse(brush, Px(3), y + (line - dot) / 2F + Px(1), dot, dot); }
                TextRenderer.DrawText(e.Graphics, text, Font, new Rectangle(indent, y, Width - indent, height), ForeColor, BackColor, Wrap);
                y += height + Px(5);
            }
            if (Cut && more.Length > 0) TextRenderer.DrawText(e.Graphics, more, Font, new Rectangle(0, y, Width, Math.Max(1, Height - y)), Palette.Muted, BackColor, Wrap);
        }
    }
}
