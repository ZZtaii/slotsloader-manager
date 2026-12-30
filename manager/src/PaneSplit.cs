using System;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: the divider between two panes. The panes follow the drag (WinForms only draws a dotted bar and moves them at the
    // end), a thin line shows in the gap under the pointer, a double-click asks for the automatic width, Esc puts the pane back.
    // SplitterMoving is raised for the user's moves only (mouse or arrow keys), SplitterMoved for every move.
    // Chosen: the width the user gave the fixed pane (logical px, 0 = automatic); a smaller window only clamps what is shown.
    internal sealed class PaneSplit : SplitContainer, IMessageFilter
    {
        [DllImport("user32.dll")] private static extern IntPtr SendMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);
        [DllImport("user32.dll")] private static extern bool RedrawWindow(IntPtr window, IntPtr area, IntPtr region, uint flags);
        internal event EventHandler AutoWidth;
        // The least the user can leave each pane (logical px), on top of Panel1MinSize / Panel2MinSize.
        internal int LeastFirst, LeastSecond;
        internal int Chosen;
        private bool pressed, dragging, hovering;
        private int grab, before, chosenBefore;
        private int Least { get { return Math.Max(Panel1MinSize, DpiMetrics.Px(this, LeastFirst)); } }
        private int Most { get { return Width - SplitterWidth - Math.Max(Panel2MinSize, DpiMetrics.Px(this, LeastSecond)); } }

        internal bool Dragging { get { return dragging; } }
        internal bool LineShown { get { return dragging || hovering || (Focused && ShowFocusCues); } }

        // The user's move: kept inside the limits; the handlers of SplitterMoving note that the width was chosen.
        internal void MoveTo(int distance)
        {
            if (Most < Least) return;
            distance = Math.Max(Least, Math.Min(distance, Most));
            if (distance == SplitterDistance) return;
            // One repaint for the whole step: no half-moved panes or empty strips in between.
            bool hold = IsHandleCreated && Visible;
            if (hold) SendMessage(Handle, 0x000B, IntPtr.Zero, IntPtr.Zero);   // WM_SETREDRAW
            try
            {
                Chosen = (int)Math.Round((FixedPanel == FixedPanel.Panel2 ? Width - SplitterWidth - distance : distance) * 96.0 / DeviceDpi);
                OnSplitterMoving(new SplitterCancelEventArgs(distance, 0, distance, 0)); SplitterDistance = distance;
            }
            finally { if (hold) { SendMessage(Handle, 0x000B, (IntPtr)1, IntPtr.Zero); RedrawWindow(Handle, IntPtr.Zero, IntPtr.Zero, 0x0185); } }   // invalidate, erase, all children, now
        }

        // The chosen width, else `automatic` (logical px), within the limits.
        internal void Place(int automatic)
        {
            if (Most < Least) return;
            int want = DpiMetrics.Px(this, Chosen > 0 ? Chosen : automatic), distance = Math.Max(Least, Math.Min(FixedPanel == FixedPanel.Panel2 ? Width - SplitterWidth - want : want, Most));
            if (SplitterDistance != distance) SplitterDistance = distance;
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            if (e.Button != MouseButtons.Left || IsSplitterFixed) return;
            if (e.Clicks == 2) { Finish(); Chosen = 0; if (AutoWidth != null) AutoWidth(this, EventArgs.Empty); Refresh(); return; }
            pressed = true; grab = e.X - SplitterDistance; before = SplitterDistance; chosenBefore = Chosen;
        }
        protected override void OnMouseMove(MouseEventArgs e)
        {
            if (!pressed) { base.OnMouseMove(e); return; }   // sets the resize cursor
            if (!dragging)
            {
                if (Math.Abs(e.X - grab - before) < Math.Max(2, SystemInformation.DragSize.Width / 2)) return;
                dragging = true; Application.AddMessageFilter(this);
            }
            MoveTo(e.X - grab);
        }
        protected override void OnMouseUp(MouseEventArgs e) { Finish(); }
        protected override void OnMouseCaptureChanged(EventArgs e) { base.OnMouseCaptureChanged(e); if (!Capture) Finish(); }
        private void Finish()
        {
            pressed = false;
            if (dragging) { dragging = false; Application.RemoveMessageFilter(this); }
            Invalidate();
        }
        bool IMessageFilter.PreFilterMessage(ref Message m)
        {
            if (!dragging || m.Msg != 0x0100 || (int)m.WParam != (int)Keys.Escape) return false;
            Finish(); MoveTo(before); Chosen = chosenBefore; return true;
        }
        protected override void OnMouseEnter(EventArgs e) { base.OnMouseEnter(e); hovering = true; Invalidate(); }
        protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); hovering = false; Invalidate(); }
        protected override void OnGotFocus(EventArgs e) { base.OnGotFocus(e); Invalidate(); }
        protected override void OnLostFocus(EventArgs e) { base.OnLostFocus(e); Invalidate(); }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            int step = e.KeyData == Keys.Left || e.KeyData == Keys.Up ? -1 : e.KeyData == Keys.Right || e.KeyData == Keys.Down ? 1 : 0;
            if (step == 0 || IsSplitterFixed) { base.OnKeyDown(e); return; }
            MoveTo(SplitterDistance + step * DpiMetrics.Px(this, 10)); e.Handled = true;
        }
        protected override void OnKeyUp(KeyEventArgs e) { }
        protected override void OnPaint(PaintEventArgs e)
        {
            if (!LineShown) return;
            Rectangle gap = SplitterRectangle; int width = DpiMetrics.Px(this, dragging ? 3 : 2), inset = DpiMetrics.Px(this, 6);
            var line = new Rectangle(gap.Left + (gap.Width - width) / 2, gap.Top + inset, width, Math.Max(1, gap.Height - 2 * inset));
            Glyphs.FillRounded(e.Graphics, dragging ? Palette.Accent : Palette.Muted, line, width / 2F);
        }
        protected override void Dispose(bool disposing) { if (disposing) Finish(); base.Dispose(disposing); }
    }
}
