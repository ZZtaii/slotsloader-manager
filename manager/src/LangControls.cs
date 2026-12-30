using System;
using System.Collections.Generic;
using System.Linq;
using System.ComponentModel;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.3: the WinForms types that show text, shadowed in this namespace so the app's own code (all of it in
    // SlotsInstaller) creates these and every text they show passes through Lang.T (Lang.cs). A name declared in the
    // namespace wins over `using System.Windows.Forms`, so no call site changes. In English T returns the text itself.
    // Code that reads a control's Text back gets the translation: compare against data, not against a label.

    public class Label : System.Windows.Forms.Label
    {
        public override string Text { get { return base.Text; } set { base.Text = Lang.T(value); } }
    }

    public class Button : System.Windows.Forms.Button
    {
        public override string Text { get { return base.Text; } set { base.Text = Lang.T(value); } }
    }

    public class CheckBox : System.Windows.Forms.CheckBox
    {
        public override string Text { get { return base.Text; } set { base.Text = Lang.T(value); } }
    }

    public class RadioButton : System.Windows.Forms.RadioButton
    {
        public override string Text { get { return base.Text; } set { base.Text = Lang.T(value); } }
    }

    public class Form : System.Windows.Forms.Form
    {
        public override string Text { get { return base.Text; } set { base.Text = Lang.T(value); } }
#if CHECKS
        protected override void Dispose(bool disposing) { if (disposing) HoverChecks.Closing(this); base.Dispose(disposing); }
#endif
    }

    // 28 Dec 2026 (the user: the hover text "is kinda hard to see and its white, doesn't follow app theme"): Windows drew it in its
    // own small white box. Every hover of the app is drawn here: the raised panel colour, an outline, the app's text at 9 pt. It opens at
    // once, beside what it names and never on it (the user's picture: over the status bar's icons, see-through while it faded in).
    internal static class HoverText
    {
        internal static readonly Color Outline = Color.FromArgb(92, 98, 111);
        private const TextFormatFlags Flags = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.Left | TextFormatFlags.VerticalCenter;
        private static Font FontAt(int dpi) { return new Font(UiFonts.Ui, 12.2F * dpi / 96F, GraphicsUnit.Pixel); }
        internal static Size Measure(string text, int dpi)
        {
            using (Font font = FontAt(dpi))
            {
                Size s = TextRenderer.MeasureText(text ?? "", font, new Size(380 * dpi / 96, Int32.MaxValue), Flags);
                return new Size(s.Width + 20 * dpi / 96, s.Height + 12 * dpi / 96);
            }
        }
        internal static void Paint(Graphics g, Rectangle bounds, string text, int dpi)
        {
            using (var back = new SolidBrush(Palette.Raised)) g.FillRectangle(back, bounds);
            using (var line = new Pen(Outline)) g.DrawRectangle(line, bounds.X, bounds.Y, bounds.Width - 1, bounds.Height - 1);
            int x = 10 * dpi / 96, y = 6 * dpi / 96;
            using (Font font = FontAt(dpi)) TextRenderer.DrawText(g, text ?? "", font, new Rectangle(bounds.X + x, bounds.Y + y, bounds.Width - 2 * x, bounds.Height - 2 * y), Palette.Text, Palette.Raised, Flags);
        }
        private static int DpiOf(Control c) { return c == null ? 96 : c.DeviceDpi; }
        // Under the control, or over it where the window ends; never past the window's right edge or off the screen.
        internal static Point Place(Rectangle target, Size box, Rectangle window, Rectangle screen, int gap)
        {
            Rectangle inside = Rectangle.Intersect(window, screen); if (inside.Width < box.Width || inside.Height < box.Height) inside = screen;
            int y = target.Bottom + gap; if (y + box.Height > inside.Bottom) y = target.Top - gap - box.Height;
            if (y < screen.Top) y = Math.Min(target.Bottom + gap, screen.Bottom - box.Height);
            return new Point(Math.Max(inside.Left, Math.Min(target.Left, inside.Right - gap - box.Width)), y);
        }
        internal static Point Place(Control target, Size box)
        {
            System.Windows.Forms.Form form = target.FindForm(); var toggle = target as SegmentedToggle;   // 1.8: under the side it explains
            Rectangle at = target.RectangleToScreen(toggle != null && toggle.HoverIndex >= 0 ? toggle.SegmentBounds(toggle.HoverIndex) : target.ClientRectangle), screen = Screen.FromControl(target).WorkingArea;
            return Place(at, box, form == null ? screen : form.Bounds, screen, 6 * DpiOf(target) / 96);
        }
        internal static void OnPopup(object sender, PopupEventArgs e)
        {
            string text = e.AssociatedControl == null ? "" : ((System.Windows.Forms.ToolTip)sender).GetToolTip(e.AssociatedControl);
            if (!String.IsNullOrEmpty(text)) e.ToolTipSize = Measure(text, DpiOf(e.AssociatedControl));
        }
        internal static void OnDraw(object sender, DrawToolTipEventArgs e) { Paint(e.Graphics, e.Bounds, e.ToolTipText, DpiOf(e.AssociatedControl)); }
    }

    public class ToolTip : System.Windows.Forms.ToolTip
    {
        private readonly Beside beside = new Beside();
        public ToolTip() { Themed(); }
        public ToolTip(IContainer container) : base(container) { Themed(); }
        private void Themed() { OwnerDraw = true; UseFading = false; UseAnimation = false; Popup += HoverText.OnPopup; Popup += Follow; Draw += HoverText.OnDraw; }
        // Windows opens a hover at the mouse, on the control itself near the screen's edge, and has no setting for the place: the box's
        // window is told where to go whenever it is about to move. Without its handle (another .NET) it stays Windows' place.
        private static readonly System.Reflection.PropertyInfo BoxHandle = typeof(System.Windows.Forms.ToolTip).GetProperty("Handle", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic);
        private void Follow(object sender, PopupEventArgs e)
        {
            beside.Target = e.AssociatedControl; if (BoxHandle == null) return;
            var handle = (IntPtr)BoxHandle.GetValue(this, null); if (handle == beside.Handle || handle == IntPtr.Zero) return;
            beside.ReleaseHandle(); beside.AssignHandle(handle);
        }
        private sealed class Beside : NativeWindow
        {
            internal Control Target;
            [StructLayout(LayoutKind.Sequential)] private struct WindowPos { internal IntPtr Window, After; internal int X, Y, Width, Height, Flags; }
            [StructLayout(LayoutKind.Sequential)] private struct Edges { internal int Left, Top, Right, Bottom; }
            [DllImport("user32.dll")] private static extern bool GetWindowRect(IntPtr window, out Edges edges);
            protected override void WndProc(ref Message m)
            {
                base.WndProc(ref m);
                if (m.Msg != 0x46 || Target == null || Target.IsDisposed || !Target.IsHandleCreated) return;   // WM_WINDOWPOSCHANGING
                var p = (WindowPos)Marshal.PtrToStructure(m.LParam, typeof(WindowPos)); if ((p.Flags & 0x80) != 0) return;   // it hides
                Edges now; var box = new Size(p.Width, p.Height); if ((p.Flags & 1) != 0) { if (!GetWindowRect(Handle, out now)) return; box = new Size(now.Right - now.Left, now.Bottom - now.Top); }
                Point at = HoverText.Place(Target, box); p.X = at.X; p.Y = at.Y; p.Flags &= ~2; Marshal.StructureToPtr(p, m.LParam, false);
            }
        }
        public new void SetToolTip(Control control, string caption) { base.SetToolTip(control, Lang.T(caption)); if (LinuxPlatform.IsLinux && relayed.Add(control)) control.MouseMove += Relay; }
        // Linux: the box gets no mouse moves from controls made with the window (the status bar's icons, seen 28 Dec 2026 under Wine 11), so
        // it never opened over them. They are handed over here, as a program without TTF_SUBCLASS does. Where they arrive twice nothing changes.
        private readonly System.Collections.Generic.HashSet<Control> relayed = new System.Collections.Generic.HashSet<Control>();
        [StructLayout(LayoutKind.Sequential)] private struct MouseEvent { internal IntPtr Window; internal int Message; internal IntPtr WParam, LParam; internal int Time; internal Point At; }
        [DllImport("user32.dll", EntryPoint = "SendMessageW")] private static extern IntPtr SendMouse(IntPtr window, int message, IntPtr wParam, ref MouseEvent mouse);
        private void Relay(object sender, MouseEventArgs e)
        {
            var c = (Control)sender; if (BoxHandle == null || c.IsDisposed || !c.IsHandleCreated) return;
            var box = (IntPtr)BoxHandle.GetValue(this, null); if (box == IntPtr.Zero) return;
            var mouse = new MouseEvent { Window = c.Handle, Message = 0x200, LParam = new IntPtr((e.Y << 16) | (e.X & 0xFFFF)), Time = Environment.TickCount, At = Control.MousePosition };
            SendMouse(box, 0x407, IntPtr.Zero, ref mouse);   // WM_MOUSEMOVE through TTM_RELAYEVENT
        }
        public new void Show(string text, IWin32Window window) { base.Show(Lang.T(text), window); }
        public new void Show(string text, IWin32Window window, int duration) { base.Show(Lang.T(text), window, duration); }
        public new void Show(string text, IWin32Window window, Point point) { base.Show(Lang.T(text), window, point); }
        public new void Show(string text, IWin32Window window, Point point, int duration) { base.Show(Lang.T(text), window, point, duration); }
        public new void Show(string text, IWin32Window window, int x, int y) { base.Show(Lang.T(text), window, x, y); }
        public new void Show(string text, IWin32Window window, int x, int y, int duration) { base.Show(Lang.T(text), window, x, y, duration); }
    }

    public class ToolStripMenuItem : System.Windows.Forms.ToolStripMenuItem
    {
        public ToolStripMenuItem() { }
        public ToolStripMenuItem(string text) : base(text) { }
        public ToolStripMenuItem(Image image) : base(image) { }
        public ToolStripMenuItem(string text, Image image) : base(text, image) { }
        public ToolStripMenuItem(string text, Image image, EventHandler onClick) : base(text, image, onClick) { }
        public ToolStripMenuItem(string text, Image image, params ToolStripItem[] dropDownItems) : base(text, image, dropDownItems) { }
        public ToolStripMenuItem(string text, Image image, EventHandler onClick, Keys shortcutKeys) : base(text, image, onClick, shortcutKeys) { }
        public ToolStripMenuItem(string text, Image image, EventHandler onClick, string name) : base(text, image, onClick, name) { }
        public override string Text { get { return base.Text; } set { base.Text = Lang.T(value); } }
        protected override void OnDropDownShow(EventArgs e) { base.OnDropDownShow(e); Lang.TranslateItems(DropDownItems); }
    }

    public class ContextMenuStrip : System.Windows.Forms.ContextMenuStrip
    {
        public ContextMenuStrip() { }
        public ContextMenuStrip(IContainer container) : base(container) { }
        protected override void OnOpening(CancelEventArgs e) { base.OnOpening(e); if (!e.Cancel) Lang.TranslateItems(Items); }
    }

    // A read-only box of notes the code writes (the Installed page's tips and details, migration details): what it is
    // given is translated line by line. Text boxes people type in stay System.Windows.Forms.TextBox.
    internal sealed class NoteTextBox : System.Windows.Forms.TextBox
    {
        private string raw = "";
        private int wrappedFor = -1;
        private bool wrapping, fresh;
        private readonly List<int> soft = new List<int>();   // where Wrap put a line break of its own ("\r" index)

        public override string Text
        {
            get { return base.Text; }
            set
            {
                if (!Lang.NoSpaces) { base.Text = Lang.T(value); return; }
                raw = Lang.T(value) ?? ""; wrappedFor = -1; fresh = true; Rewrap();
            }
        }

        protected override void OnClientSizeChanged(EventArgs e) { base.OnClientSizeChanged(e); if (Lang.NoSpaces) Rewrap(); }
        protected override void OnFontChanged(EventArgs e) { base.OnFontChanged(e); if (Lang.NoSpaces) { wrappedFor = -1; Rewrap(); } }

        // Japanese and Chinese: the Windows text box breaks a line anywhere, even before a comma or a closing mark, so
        // the lines are broken here by the rules labels use (Lang.BreakUnits) and the box only shows them.
        private void Rewrap()
        {
            if (wrapping) return;
            if (!Multiline || !WordWrap) { soft.Clear(); if (base.Text != raw) base.Text = raw; return; }
            int width = ClientSize.Width - 10;
            if (width < 40) { soft.Clear(); if (base.Text != raw) base.Text = raw; return; }
            if (width == wrappedFor) return;
            wrapping = true;
            try
            {
                // A re-wrap of the same text (the box resized) keeps the reader's place.
                int top = !fresh && IsHandleCreated && TextLength > 0 ? RawIndex(GetCharIndexFromPosition(new Point(1, 1))) : -1;
                wrappedFor = width; fresh = false;
                base.Text = Wrap(raw, width);
                if (top > 0) { Select(ShownIndex(top), 0); ScrollToCaret(); }
            }
            finally { wrapping = false; }
        }

        private string Wrap(string text, int width)
        {
            const System.Windows.Forms.TextFormatFlags flags = System.Windows.Forms.TextFormatFlags.NoPadding | System.Windows.Forms.TextFormatFlags.SingleLine;
            var all = new System.Text.StringBuilder();
            soft.Clear();
            string[] paragraphs = text.Replace("\r\n", "\n").Split('\n');
            for (int p = 0; p < paragraphs.Length; p++)
            {
                if (p > 0) all.Append("\r\n");
                var line = new System.Text.StringBuilder();
                foreach (string unit in Lang.BreakUnits(paragraphs[p]))
                {
                    if (line.Length > 0 && System.Windows.Forms.TextRenderer.MeasureText(line.ToString() + unit, Font, new Size(Int32.MaxValue, Int32.MaxValue), flags).Width > width)
                    {
                        all.Append(line.ToString().TrimEnd()); soft.Add(all.Length); all.Append("\r\n");
                        line.Clear(); line.Append(unit.TrimStart());
                    }
                    else line.Append(unit);
                }
                all.Append(line);
            }
            return all.ToString();
        }

        private int RawIndex(int shown) { return shown - 2 * soft.Count(i => i < shown); }
        private int ShownIndex(int rawIndex) { int at = rawIndex; foreach (int i in soft) { if (i <= at) at += 2; else break; } return at; }

        // Copy gives the text as written, without the line breaks Wrap added.
        private void CopyPlain()
        {
            int start = SelectionStart, end = start + SelectionLength;
            if (end <= start) return;
            var b = new System.Text.StringBuilder();
            for (int i = start; i < end; i++)
            {
                if (soft.Contains(i)) { i++; continue; }   // skips "\r\n"
                b.Append(base.Text[i]);
            }
            try { System.Windows.Forms.Clipboard.SetText(b.ToString()); } catch (System.Runtime.InteropServices.ExternalException) { }
        }

        protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
        {
            if (soft.Count > 0 && (keyData == (Keys.Control | Keys.C) || keyData == (Keys.Control | Keys.Insert))) { CopyPlain(); return true; }
            return base.ProcessCmdKey(ref msg, keyData);
        }

        protected override void WndProc(ref Message m)
        {
            const int WmCopy = 0x0301;
            if (m.Msg == WmCopy && soft.Count > 0) { CopyPlain(); return; }
            base.WndProc(ref m);
        }
    }

    // 1.3: a translated label a little wider than its button steps its font down (93%, then 86%) before the
    // ellipsis cuts it. English text is drawn exactly as before.
    internal static class FitText
    {
        private static readonly Dictionary<string, Font> scaled = new Dictionary<string, Font>();
        private static readonly float[] Steps = { 0.93F, 0.86F };
        internal static Font For(IDeviceContext dc, string text, Font font, int width, TextFormatFlags flags)
        {
            if (Lang.IsEnglish || String.IsNullOrEmpty(text) || font == null || width <= 0) return font;
            Size free = new Size(Int32.MaxValue, Int32.MaxValue);
            text = Lang.T(text);
            if (System.Windows.Forms.TextRenderer.MeasureText(dc, text, font, free, flags).Width <= width) return font;
            Font smaller = font;
            foreach (float step in Steps)
            {
                smaller = Scaled(font, step);
                if (System.Windows.Forms.TextRenderer.MeasureText(dc, text, smaller, free, flags).Width <= width) return smaller;
            }
            return smaller;
        }
        private static Font Scaled(Font font, float step)
        {
            string key = font.FontFamily.Name + "|" + font.SizeInPoints.ToString(System.Globalization.CultureInfo.InvariantCulture) + "|" + (int)font.Style + "|" + step.ToString(System.Globalization.CultureInfo.InvariantCulture);
            lock (scaled)
            {
                Font f;
                if (!scaled.TryGetValue(key, out f)) scaled[key] = f = new Font(font.FontFamily, font.SizeInPoints * step, font.Style, GraphicsUnit.Point);
                return f;
            }
        }
    }

    // Painted text: every TextRenderer call in the app lands here. Measuring and drawing translate alike, so sizes
    // match what is drawn. Code that wraps a paragraph word by word (Help, notes, the Assistant's replies) draws
    // through WinText instead: its words are already in the reader's language and must not be looked up one by one.
    internal static class TextRenderer
    {
        public static void DrawText(IDeviceContext dc, string text, Font font, Point pt, Color foreColor) { System.Windows.Forms.TextRenderer.DrawText(dc, Lang.T(text), font, pt, foreColor); }
        public static void DrawText(IDeviceContext dc, string text, Font font, Point pt, Color foreColor, Color backColor) { System.Windows.Forms.TextRenderer.DrawText(dc, Lang.T(text), font, pt, foreColor, backColor); }
        public static void DrawText(IDeviceContext dc, string text, Font font, Point pt, Color foreColor, TextFormatFlags flags) { System.Windows.Forms.TextRenderer.DrawText(dc, Lang.T(text), font, pt, foreColor, flags); }
        public static void DrawText(IDeviceContext dc, string text, Font font, Point pt, Color foreColor, Color backColor, TextFormatFlags flags) { System.Windows.Forms.TextRenderer.DrawText(dc, Lang.T(text), font, pt, foreColor, backColor, flags); }
        public static void DrawText(IDeviceContext dc, string text, Font font, Rectangle bounds, Color foreColor) { System.Windows.Forms.TextRenderer.DrawText(dc, Lang.T(text), font, bounds, foreColor); }
        public static void DrawText(IDeviceContext dc, string text, Font font, Rectangle bounds, Color foreColor, Color backColor) { System.Windows.Forms.TextRenderer.DrawText(dc, Lang.T(text), font, bounds, foreColor, backColor); }
        public static void DrawText(IDeviceContext dc, string text, Font font, Rectangle bounds, Color foreColor, TextFormatFlags flags) { System.Windows.Forms.TextRenderer.DrawText(dc, Lang.T(text), font, bounds, foreColor, flags); }
        public static void DrawText(IDeviceContext dc, string text, Font font, Rectangle bounds, Color foreColor, Color backColor, TextFormatFlags flags) { System.Windows.Forms.TextRenderer.DrawText(dc, Lang.T(text), font, bounds, foreColor, backColor, flags); }
        public static Size MeasureText(string text, Font font) { return System.Windows.Forms.TextRenderer.MeasureText(Lang.T(text), font); }
        public static Size MeasureText(string text, Font font, Size proposedSize) { return System.Windows.Forms.TextRenderer.MeasureText(Lang.T(text), font, proposedSize); }
        public static Size MeasureText(string text, Font font, Size proposedSize, TextFormatFlags flags) { return System.Windows.Forms.TextRenderer.MeasureText(Lang.T(text), font, proposedSize, flags); }
        public static Size MeasureText(IDeviceContext dc, string text, Font font) { return System.Windows.Forms.TextRenderer.MeasureText(dc, Lang.T(text), font); }
        public static Size MeasureText(IDeviceContext dc, string text, Font font, Size proposedSize) { return System.Windows.Forms.TextRenderer.MeasureText(dc, Lang.T(text), font, proposedSize); }
        public static Size MeasureText(IDeviceContext dc, string text, Font font, Size proposedSize, TextFormatFlags flags) { return System.Windows.Forms.TextRenderer.MeasureText(dc, Lang.T(text), font, proposedSize, flags); }
    }
}
