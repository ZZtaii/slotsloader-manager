using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8 (the user: "icons that are typed today, should probably be drawn instead"): the signs in the app's own texts (a tick, a
    // cross, sort and fold arrows, the running dot) are painted as lines like the other icons, so they no longer depend on what the
    // font has. The text keeps its character: screen readers, translations and the checks read it as before.
    internal static class TypedMarks
    {
        // Standing alone between spaces, these are always signs; the two arrows only at the start or the end ("Settings → Restore"
        // is a path and stays text).
        private const string Anywhere = "✓✕×●◐▸▾↻↗↑↓", Ends = "→←";
        private const TextFormatFlags Bare = TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding | TextFormatFlags.VerticalCenter;
        private static readonly Size Free = new Size(Int32.MaxValue, Int32.MaxValue);

        private struct Part { internal string Text; internal char Mark; internal int Width; }

        // Linux: a text that went through Lang.T has near signs in place of three Inter lacks (Lang.Drawn). Drawn, they are the real ones again.
        private static char Sign(char c) { return !LinuxPlatform.IsLinux ? c : c == '\u25B6' ? '\u25B8' : c == '\u25BC' ? '\u25BE' : c == '\u25CB' ? '\u25D0' : c; }
        // null: nothing to draw, the text is plain.
        private static List<string> Split(string text)
        {
            if (String.IsNullOrEmpty(text)) return null;
            bool any = false;
            foreach (char t in text) { char c = Sign(t); if (Anywhere.IndexOf(c) >= 0 || Ends.IndexOf(c) >= 0 || c == '+') { any = true; break; } }
            if (!any) return null;
            var parts = new List<string>(); int from = 0; any = false;
            for (int i = 0; i < text.Length; i++)
            {
                char c = Sign(text[i]);
                bool alone = (i == 0 || text[i - 1] == ' ') && (i == text.Length - 1 || text[i + 1] == ' ');
                bool sign = alone && (Anywhere.IndexOf(c) >= 0 || Ends.IndexOf(c) >= 0 && (i == 0 || i == text.Length - 1) || c == '+' && i == 0);
                if (!sign) continue;
                any = true;
                string before = text.Substring(from, i - from).Trim(); if (before.Length > 0) parts.Add(before);
                parts.Add(c.ToString()); from = i + 1;
            }
            if (!any) return null;
            string rest = text.Substring(from).Trim(); if (rest.Length > 0) parts.Add(rest);
            return parts;
        }
        private static bool IsMark(string part) { return part.Length == 1 && (Anywhere.IndexOf(part[0]) >= 0 || Ends.IndexOf(part[0]) >= 0 || part[0] == '+'); }
        internal static bool Has(string text) { return Split(text) != null; }

        private static int Em(Graphics g, Font font) { return Math.Max(6, System.Windows.Forms.TextRenderer.MeasureText(g, "x", font, Free, Bare).Height); }
        private static int MarkWidth(char mark, int em) { return (int)Math.Round(em * (mark == '✓' || mark == '✕' || mark == '↻' ? 0.68 : 0.56)); }
        private static List<Part> Measure(Graphics g, List<string> texts, Font font, out int gap, out int total)
        {
            int em = Em(g, font); gap = Math.Max(2, (int)Math.Round(em * 0.28)); total = 0;
            var parts = new List<Part>();
            foreach (string text in texts)
            {
                bool mark = IsMark(text);
                var part = new Part { Text = text, Mark = mark ? text[0] : '\0', Width = mark ? MarkWidth(text[0], em) : System.Windows.Forms.TextRenderer.MeasureText(g, text, font, Free, Bare).Width };
                total += part.Width + (parts.Count > 0 ? gap : 0); parts.Add(part);
            }
            return parts;
        }
        // As wide as DrawText paints it, without side padding.
        internal static int Width(string text, Font font)
        {
            text = Lang.Signs(text); List<string> texts = Split(text);
            if (texts == null) return System.Windows.Forms.TextRenderer.MeasureText(Lang.Drawn(text), font, Free, Bare).Width;
            using (var bitmap = new Bitmap(1, 1)) using (Graphics g = Graphics.FromImage(bitmap)) { int gap, total; Measure(g, texts, font, out gap, out total); return total; }
        }

        // TextRenderer.DrawText for one line, with its signs drawn. Left, centred or right as the flags say.
        internal static void DrawText(Graphics g, string text, Font font, Rectangle bounds, Color color, TextFormatFlags flags)
        {
            text = Lang.Signs(text); List<string> texts = Split(text);
            if (texts == null) { System.Windows.Forms.TextRenderer.DrawText(g, Lang.Drawn(text), font, bounds, color, flags); return; }
            int gap, total; List<Part> parts = Measure(g, texts, font, out gap, out total);
            int pad = (flags & TextFormatFlags.NoPadding) != 0 ? 0 : (int)Math.Ceiling(Em(g, font) / 6.0);
            Rectangle inner = Rectangle.FromLTRB(bounds.Left + pad, bounds.Top, Math.Max(bounds.Left + pad, bounds.Right - pad), bounds.Bottom);
            int x = total >= inner.Width ? inner.Left : (flags & TextFormatFlags.HorizontalCenter) != 0 ? inner.Left + (inner.Width - total) / 2 : (flags & TextFormatFlags.Right) != 0 ? inner.Right - total : inner.Left;
            int em = Em(g, font), after = 0; for (int i = 1; i < parts.Count; i++) after += parts[i].Width + gap;
            for (int i = 0; i < parts.Count; i++)
            {
                Part part = parts[i];
                if (part.Mark != '\0') Draw(g, part.Mark, new RectangleF(x, bounds.Top, part.Width, bounds.Height), em, color);
                else
                {
                    // Too long: the text before a sign gives way, so the sign at the end stays.
                    int width = Math.Min(part.Width, Math.Max(0, inner.Right - x - after));
                    System.Windows.Forms.TextRenderer.DrawText(g, part.Text, font, new Rectangle(x, bounds.Top, width + 1, bounds.Height), color, Bare | TextFormatFlags.EndEllipsis);
                    part.Width = width;
                }
                x += part.Width + gap; if (i + 1 < parts.Count) after -= parts[i + 1].Width + gap;
            }
        }

        internal static void Draw(Graphics g, char mark, RectangleF cell, int em, Color color)
        {
            float cx = cell.Left + cell.Width / 2F, cy = cell.Top + cell.Height / 2F + em * 0.03F, u = em / 16F, w = Math.Max(1.2F, em * 0.095F);   // u: 1/16 of the line's height
            SmoothingMode previous = g.SmoothingMode; g.SmoothingMode = SmoothingMode.AntiAlias;
            Func<float, float, PointF> p = delegate(float dx, float dy) { return new PointF(cx + dx * u, cy + dy * u); };
            using (var pen = new Pen(color, w) { StartCap = LineCap.Round, EndCap = LineCap.Round, LineJoin = LineJoin.Round })
            using (var brush = new SolidBrush(color))
                switch (mark)
                {
                    case '✓': g.DrawLines(pen, new[] { p(-4.2F, 0.3F), p(-1.2F, 3.3F), p(4.4F, -3.2F) }); break;
                    case '✕': g.DrawLine(pen, p(-3.6F, -3.6F), p(3.6F, 3.6F)); g.DrawLine(pen, p(3.6F, -3.6F), p(-3.6F, 3.6F)); break;
                    case '×': g.DrawLine(pen, p(-2.7F, -2.7F), p(2.7F, 2.7F)); g.DrawLine(pen, p(2.7F, -2.7F), p(-2.7F, 2.7F)); break;
                    case '+': g.DrawLine(pen, p(-3.4F, 0), p(3.4F, 0)); g.DrawLine(pen, p(0, -3.4F), p(0, 3.4F)); break;
                    case '●': g.FillEllipse(brush, cx - 2.9F * u, cy - 2.9F * u, 5.8F * u, 5.8F * u); break;
                    case '◐': g.DrawEllipse(pen, cx - 3.4F * u, cy - 3.4F * u, 6.8F * u, 6.8F * u); g.FillPie(brush, cx - 3.4F * u, cy - 3.4F * u, 6.8F * u, 6.8F * u, 90, 180); break;
                    case '▸': g.DrawLines(pen, new[] { p(-1.6F, -3.2F), p(1.6F, 0), p(-1.6F, 3.2F) }); break;
                    case '▾': g.DrawLines(pen, new[] { p(-3.2F, -1.6F), p(0, 1.6F), p(3.2F, -1.6F) }); break;
                    case '↑': g.DrawLine(pen, p(0, 3.8F), p(0, -3.8F)); g.DrawLines(pen, new[] { p(-2.8F, -1), p(0, -3.8F), p(2.8F, -1) }); break;
                    case '↓': g.DrawLine(pen, p(0, -3.8F), p(0, 3.8F)); g.DrawLines(pen, new[] { p(-2.8F, 1), p(0, 3.8F), p(2.8F, 1) }); break;
                    case '→': g.DrawLine(pen, p(-3.8F, 0), p(3.8F, 0)); g.DrawLines(pen, new[] { p(1, -2.8F), p(3.8F, 0), p(1, 2.8F) }); break;
                    case '←': g.DrawLine(pen, p(3.8F, 0), p(-3.8F, 0)); g.DrawLines(pen, new[] { p(-1, -2.8F), p(-3.8F, 0), p(-1, 2.8F) }); break;
                    case '↗': g.DrawLine(pen, p(-3.2F, 3.2F), p(3.2F, -3.2F)); g.DrawLines(pen, new[] { p(-1.8F, -3.2F), p(3.2F, -3.2F), p(3.2F, 1.8F) }); break;
                    case '↻': Glyphs.Draw(g, ButtonGlyph.Refresh, Rectangle.Round(new RectangleF(cx - 8 * u, cy - 8 * u, 16 * u, 16 * u)), color, (int)Math.Round(58 * u)); break;   // the user: "a bittt big" at 72
                }
            g.SmoothingMode = previous;
        }
    }

    // A one-line label whose signs are drawn: the status line, the running state in the header, the cross of a search field.
    internal sealed class MarkLabel : Label
    {
        internal MarkLabel() { SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true); UseMnemonic = false; }
        protected override void OnPaint(PaintEventArgs e)
        {
            if (!TypedMarks.Has(Text) || Height > 2 * Font.Height && TypedMarks.Width(Text, Font) > ClientSize.Width) { base.OnPaint(e); return; }   // a text over several lines stays one text
            bool right = TextAlign == ContentAlignment.MiddleRight, centre = TextAlign == ContentAlignment.MiddleCenter;
            TypedMarks.DrawText(e.Graphics, Text, Font, ClientRectangle, ForeColor, TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | (right ? TextFormatFlags.Right : centre ? TextFormatFlags.HorizontalCenter : TextFormatFlags.Left));
        }
    }
}
