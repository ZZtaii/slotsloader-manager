using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8 (the user: "do we have these issues when changing tabs too"): a tab or page change hides, shows, fills and lays out many
    // controls, and each step reached the screen: an empty Settings page for a moment. The host keeps its old picture until the
    // change is complete, then everything is drawn once. Not for a host the change itself hides or shows.
    internal static class OneRepaint
    {
        [DllImport("user32.dll")] private static extern IntPtr SendMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);
        [DllImport("user32.dll")] private static extern bool RedrawWindow(IntPtr window, IntPtr rect, IntPtr region, int flags);
        private static readonly HashSet<Control> held = new HashSet<Control>();
        internal static void Do(Control host, Action change)
        {
            bool hold = host != null && host.IsHandleCreated && host.Visible && !(host is Form) && !held.Contains(host);
            if (!hold) { change(); return; }
            held.Add(host); SendMessage(host.Handle, 0x000B, IntPtr.Zero, IntPtr.Zero);   // WM_SETREDRAW
            try { change(); }
            finally
            {
                held.Remove(host);
                if (!host.IsDisposed && host.IsHandleCreated) { SendMessage(host.Handle, 0x000B, (IntPtr)1, IntPtr.Zero); RedrawWindow(host.Handle, IntPtr.Zero, IntPtr.Zero, 0x0185); }   // invalidate, erase, all children, now
            }
        }
    }
}
