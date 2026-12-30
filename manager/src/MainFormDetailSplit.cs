using System;
using System.Drawing;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8 (the user: "make the 2nd pane resizable too"): in the Mod library the gap between the options (or Filters) and the
    // details can be dragged like the library's. Until it is, the details follow the window as before: 460, 390 or 340.
    internal sealed partial class MainForm
    {
        internal const int DetailsLeast = 280, OptionsLeast = 340, DetailsGap = 14;
        // The least the library pane leaves the rest: both panes at their least and the panel's padding (12 each side).
        internal const int LeastDetailPanel = OptionsLeast + DetailsGap + DetailsLeast + 24;

        private PaneSplit BuildDetailSplit()
        {
            return detailSplit = new PaneSplit { Size = new Size(1000, 600), Dock = DockStyle.Fill, Margin = Padding.Empty, BackColor = Palette.Surface, FixedPanel = FixedPanel.Panel2, Panel1MinSize = 0, Panel2MinSize = 0, SplitterWidth = DetailsGap, LeastFirst = OptionsLeast, LeastSecond = DetailsLeast, AccessibleName = "Details width" };
        }
        // A width kept from a wider window is only clamped here, so it comes back with the room for it.
        private void LayoutDetails()
        {
            if (detailSplit == null || detailSplit.Parent == null || detailSplit.Width < Px(100)) return;
            if (detailSplit.SplitterWidth != Px(DetailsGap)) detailSplit.SplitterWidth = Px(DetailsGap);
            int panel = detailSplit.Parent.Width;
            detailSplit.Place(panel >= Px(1050) ? 460 : panel >= Px(900) ? 390 : 340);
        }
    }
}
