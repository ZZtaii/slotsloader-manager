using System; using System.Collections.Generic; using System.Drawing; using System.IO; using System.Linq; using System.Reflection; using System.Runtime.InteropServices; using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8 (the user: "as you're hovering over these, there's a slight flicker. i would love to fix this and all other hover issues"):
    // a hover may repaint only what it changes. A repaint that shows the same thing is what flickers on a real desktop, where Windows
    // composes it (a hidden one shows no flicker, so the checks count repaints). SLM_HOVER_AUDIT=<file> (the process id is added): every window a check opens
    // is audited when it closes (LangControls.Form).
    internal static class HoverChecks
    {
        private const int Paint = 0x0F, Move = 0x200, Leave = 0x2A3;
        [DllImport("user32.dll")] private static extern IntPtr SendMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);
        [DllImport("user32.dll")] private static extern IntPtr GetDC(IntPtr window);
        [DllImport("user32.dll")] private static extern int ReleaseDC(IntPtr window, IntPtr dc);
        [DllImport("gdi32.dll")] private static extern bool BitBlt(IntPtr to, int x, int y, int w, int h, IntPtr from, int sx, int sy, int how);

        // Counts a window's repaints. The real mouse is elsewhere, so Windows says it left at once: only the audit's own leave gets through.
        private sealed class Spy : NativeWindow
        {
            internal int Paints; internal bool LetLeave; internal readonly Control Of;
            internal Spy(Control c) { Of = c; AssignHandle(c.Handle); }
            protected override void WndProc(ref Message m) { if (m.Msg == Leave && !LetLeave) return; if (m.Msg == Paint) Paints++; base.WndProc(ref m); }
        }
        internal static List<string> Findings(Control root)
        {
            var found = new List<string>(); if (!root.IsHandleCreated || !root.Visible) return found;
            List<Control> all = Walk(root).Where(c => c.Visible && c.IsHandleCreated && c.Width > 4 && c.Height > 4).ToList(); List<Spy> spies = all.Select(c => new Spy(c)).ToList();
            try
            {
                Settle(all); foreach (Spy s in spies.ToList()) if (s.Of.Enabled && !s.Of.IsDisposed) One(root, s, spies, all, found);
            }
            finally { foreach (Spy s in spies) s.ReleaseHandle(); }
            return found;
        }
        private static void One(Control root, Spy spy, List<Spy> spies, List<Control> all, List<string> found)
        {
            Control c = spy.Of; Rectangle seen = Seen(root, c); if (seen.Width < 6 || seen.Height < 6) return;
            // Over three rows, then a little further in the same place, and away again
            int row = Math.Max(12, c.DeviceDpi * 28 / 96), x = seen.Left + seen.Width / 3; var points = new List<Point>();
            for (int y = seen.Top + Math.Min(row / 2, seen.Height / 2); y < seen.Bottom && points.Count < 4; y += row) points.Add(new Point(x, y));
            points.Add(new Point(seen.Left + seen.Width * 4 / 5, points[0].Y)); points.Add(new Point(points[points.Count - 1].X + 1, points[0].Y));
            Action<Action, string, bool> step = delegate(Action act, string what, bool still)
            {
                foreach (Spy s in spies) s.Paints = 0; using (Bitmap before = Look(c)) using (Bitmap drawn = Draw(c))
                {
                    act(); Settle(all); int own = spy.Paints; Spy[] others = spies.Where(s => s != spy && s.Paints > 0).ToArray(); if (own == 0 && others.Length == 0) return;
                    bool same; using (Bitmap after = Look(c)) same = Same(before, after); if (same) using (Bitmap now = Draw(c)) same = Same(drawn, now);   // a see-through window shows nothing of the change
                    if (own > 0 && same) found.Add(Name(root, c) + ": " + what + " repaints it, nothing changes"); else if (own > 1) found.Add(Name(root, c) + ": " + what + " repaints it " + own + " times");
                    if (others.Length > 0) found.Add(Name(root, c) + ": " + what + " repaints " + String.Join(", ", others.Take(4).Select(s => Name(root, s.Of))) + (others.Length > 4 ? " and " + (others.Length - 4) + " more" : ""));
                }
            };
            foreach (Point p in points) step(delegate { SendMessage(c.Handle, Move, IntPtr.Zero, (IntPtr)((p.Y << 16) | (p.X & 0xffff))); }, p == points[points.Count - 1] ? "a move in the same place" : "a hover", false);
            step(delegate { spy.LetLeave = true; SendMessage(c.Handle, Leave, IntPtr.Zero, IntPtr.Zero); spy.LetLeave = false; }, "leaving it", false);
        }
        private static void Settle(List<Control> all) { for (int i = 0; i < 2; i++) { Application.DoEvents(); foreach (Control c in all) if (!c.IsDisposed) c.Update(); } }
        private static Bitmap Look(Control c)
        {
            var b = new Bitmap(Math.Max(1, c.ClientSize.Width), Math.Max(1, c.ClientSize.Height), System.Drawing.Imaging.PixelFormat.Format32bppRgb); IntPtr from = GetDC(c.Handle);
            using (Graphics g = Graphics.FromImage(b)) { IntPtr to = g.GetHdc(); BitBlt(to, 0, 0, b.Width, b.Height, from, 0, 0, 0x00CC0020); g.ReleaseHdc(to); }
            ReleaseDC(c.Handle, from); return b;
        }
        private static Bitmap Draw(Control c) { var b = new Bitmap(Math.Max(1, c.Width), Math.Max(1, c.Height), System.Drawing.Imaging.PixelFormat.Format32bppRgb); c.DrawToBitmap(b, new Rectangle(0, 0, b.Width, b.Height)); return b; }
        private static bool Same(Bitmap a, Bitmap b)
        {
            if (a.Size != b.Size) return false; Func<Bitmap, byte[]> bytes = m => { var d = m.LockBits(new Rectangle(0, 0, m.Width, m.Height), System.Drawing.Imaging.ImageLockMode.ReadOnly, System.Drawing.Imaging.PixelFormat.Format32bppRgb); var r = new byte[d.Stride * d.Height]; Marshal.Copy(d.Scan0, r, 0, r.Length); m.UnlockBits(d); return r; };
            return bytes(a).SequenceEqual(bytes(b));
        }
        // The part of it that shows, in its own coordinates
        private static Rectangle Seen(Control root, Control c)
        {
            Rectangle r = c.RectangleToScreen(c.ClientRectangle); for (Control p = c; p != null; p = p.Parent) { r.Intersect(p.RectangleToScreen(p.ClientRectangle)); if (p == root) break; }
            return r.IsEmpty ? r : c.RectangleToClient(r);
        }
        private static IEnumerable<Control> Walk(Control c) { yield return c; foreach (Control x in c.Controls) foreach (Control y in Walk(x)) yield return y; }
        private static string Name(Control root, Control c)
        {
            string text = (c.Text ?? "").Replace("\r", " ").Replace("\n", " "), field = ""; for (Type t = root.GetType(); field == "" && t != null && t.Assembly == typeof(HoverChecks).Assembly; t = t.BaseType) foreach (FieldInfo f in t.GetFields(BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public | BindingFlags.DeclaredOnly)) if (typeof(Control).IsAssignableFrom(f.FieldType) && f.GetValue(root) == c) { field = f.Name; break; }
            return root.GetType().Name + "/" + (field != "" ? field : c.Name != "" ? c.Name : c.AccessibleName ?? "") + " (" + c.GetType().Name + (text == "" ? "" : " '" + text.Substring(0, Math.Min(24, text.Length)) + "'") + ")";
        }

        private static readonly string log = String.IsNullOrEmpty(Environment.GetEnvironmentVariable("SLM_HOVER_AUDIT")) ? "" : Environment.GetEnvironmentVariable("SLM_HOVER_AUDIT") + "." + System.Diagnostics.Process.GetCurrentProcess().Id; private static readonly Dictionary<string, int> audited = new Dictionary<string, int>(); private static bool auditing;
        internal static void Closing(Form form)
        {
            if (String.IsNullOrEmpty(log) || auditing || form.IsDisposed || form.InvokeRequired) return;
            if (!form.Visible) { auditing = true; try { form.ShowInTaskbar = false; form.Show(); Application.DoEvents(); } catch (Exception e) { File.AppendAllText(log, "!! " + form.GetType().Name + " can't be shown: " + e.Message + "\r\n"); return; } finally { auditing = false; } }   // a check that only builds it
            string key = form.GetType().Name + String.Join("|", form.Controls.Cast<Control>().SelectMany(Walk).Where(c => c.Visible && c is Panel && c.Name != "").Select(c => c.Name)); int n; audited.TryGetValue(key, out n); if (n >= 2) return; audited[key] = n + 1;
            auditing = true;
            try { form.Opacity = 1; List<string> found = Findings(form); File.AppendAllText(log, "== " + form.GetType().Name + ", " + Walk(form).Count(c => c.Visible) + " controls\r\n" + String.Concat(found.Select(f => f + "\r\n"))); }
            catch (Exception e) { File.AppendAllText(log, "!! " + form.GetType().Name + ": " + e.GetType().Name + " " + e.Message + "\r\n"); }
            finally { auditing = false; }
        }
    }
}
