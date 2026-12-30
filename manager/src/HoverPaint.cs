using System;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: Windows' own controls (a check box, a dropdown, a text field) ask for a repaint whenever the mouse comes and goes, also
    // where nothing looks different, and that shows as a flicker. Between Before and After such a request is taken back; one that
    // was due already stays, and so does one for a look that did change.
    internal static class HoverPaint
    {
        [DllImport("user32.dll")] private static extern bool GetUpdateRect(IntPtr window, IntPtr rect, bool erase);
        [DllImport("user32.dll")] private static extern bool ValidateRect(IntPtr window, IntPtr rect);
        internal static bool Before(Control c) { return !c.IsHandleCreated || SystemInformation.HighContrast || GetUpdateRect(c.Handle, IntPtr.Zero, false); }
        internal static void After(Control c, bool keep) { if (!keep && c.IsHandleCreated) ValidateRect(c.Handle, IntPtr.Zero); }
        // The mouse moving with no button down, or leaving
        internal static bool Idle(Message m) { return (m.Msg == 0x200 && (m.WParam.ToInt64() & 0x73) == 0) || m.Msg == 0x2A3; }
    }
}
