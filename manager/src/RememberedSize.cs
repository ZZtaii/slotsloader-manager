using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    public sealed class WindowSize { public string Window; public int Width, Height; public bool Maximized; }
    public sealed class WindowSizeFile { public string Format = "slotsloader-window-sizes-v1"; public List<WindowSize> Windows = new List<WindowSize>(); }

    // 1.8 (the user: "I can't resize the window, so I only see about 7 outfits at a time ... make it resizable, or have it remember
    // its size"): the pop-up windows with a list can be resized and open at the size they were left in
    // (Data\window-sizes.json, logical pixels). A window nobody resized keeps the size its content asks for.
    internal static class RememberedSize
    {
        internal static string FileOverride;   // checks
        private static string PathOf { get { return FileOverride ?? Path.Combine(AppConfig.DataDir, "window-sizes.json"); } }
        private static WindowSizeFile Load()
        {
            try
            {
                WindowSizeFile f = File.Exists(PathOf) ? Json.Read<WindowSizeFile>(PathOf) : null;
                if (f != null && f.Windows != null) { f.Windows.RemoveAll(w => w == null || String.IsNullOrEmpty(w.Window)); return f; }
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            return new WindowSizeFile();
        }
        // Call last in the constructor. `minimum`: the smallest client size (logical), or empty for the window's own MinimumSize.
        internal static void Attach(Form form, Size minimum, string name = null)
        {
            name = name ?? form.Name; bool remember = !Program.Headless || FileOverride != null;
            form.FormBorderStyle = FormBorderStyle.Sizable; form.MaximizeBox = true;
            WindowSize saved = remember ? Load().Windows.FirstOrDefault(w => w.Window == name && w.Width > 0 && w.Height > 0) : null;
            Size opened = Size.Empty, normal = Size.Empty;   // logical pixels; normal: when not maximized
            Func<Size> inside = () => new Size((int)Math.Round(form.ClientSize.Width * 96.0 / form.DeviceDpi), (int)Math.Round(form.ClientSize.Height * 96.0 / form.DeviceDpi));
            form.Load += delegate
            {
                Rectangle area = Screen.FromControl(form).WorkingArea; Size frame = form.Size - form.ClientSize; var middle = new Point(form.Left + form.Width / 2, form.Top + form.Height / 2);
                if (!minimum.IsEmpty)
                {
                    Size least = new Size(DpiMetrics.Px(form, minimum.Width), DpiMetrics.Px(form, minimum.Height)) + frame;
                    form.MinimumSize = new Size(Math.Min(least.Width, area.Width), Math.Min(least.Height, area.Height));
                }
                Size size = saved == null ? form.Size : new Size(DpiMetrics.Px(form, saved.Width), DpiMetrics.Px(form, saved.Height)) + frame;
                size = new Size(Math.Min(Math.Max(size.Width, form.MinimumSize.Width), area.Width), Math.Min(Math.Max(size.Height, form.MinimumSize.Height), area.Height));
                form.Bounds = new Rectangle(Math.Max(area.Left, Math.Min(middle.X - size.Width / 2, area.Right - size.Width)), Math.Max(area.Top, Math.Min(middle.Y - size.Height / 2, area.Bottom - size.Height)), size.Width, size.Height);
                opened = normal = inside();
                if (saved != null && saved.Maximized) form.WindowState = FormWindowState.Maximized;
            };
            if (!remember) return;
            form.Resize += delegate { if (!opened.IsEmpty && form.WindowState == FormWindowState.Normal) normal = inside(); };
            form.FormClosed += delegate
            {
                try
                {
                    if (opened.IsEmpty) return;
                    bool max = form.WindowState == FormWindowState.Maximized;
                    // Only what the user changed: a smaller display's width or height doesn't replace the one chosen on a large one
                    bool wide = Math.Abs(normal.Width - opened.Width) > 2, high = Math.Abs(normal.Height - opened.Height) > 2;
                    if (!wide && !high && max == (saved != null && saved.Maximized)) return;
                    var now = new WindowSize { Window = name, Width = wide || saved == null ? normal.Width : saved.Width, Height = high || saved == null ? normal.Height : saved.Height, Maximized = max };
                    WindowSizeFile file = Load(); file.Windows.RemoveAll(w => w.Window == name); file.Windows.Add(now);
                    Directory.CreateDirectory(Path.GetDirectoryName(PathOf)); Json.Write(PathOf, file);
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            };
        }

        // A note above a list takes the lines its text needs at this width, and none when it says nothing.
        internal static void FitNote(Label note)
        {
            int width = Math.Max(1, note.Width - note.Padding.Horizontal);
            int height = String.IsNullOrEmpty(note.Text) ? 0 : TextRenderer.MeasureText(note.Text, note.Font, new Size(width, Int32.MaxValue), TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix).Height + note.Padding.Vertical;
            if (note.Height != height) note.Height = height;
        }
    }
}
