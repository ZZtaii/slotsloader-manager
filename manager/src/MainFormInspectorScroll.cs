using System;
using System.Drawing;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.0.8 (the user): the Mod library inspector in an OverlayScroller (OverlayScroll.cs). It opens compact: the option
    // description in the lines there is room for (1.8; one line until then) and each REPLACES note as its headline, cut to fit above INSTALL AS (so INSTALL AS and the
    // footer never leave the view), with "Scroll for details" when something is left out. Scrolling down over the
    // inspector shows everything (inspectorDetailsOpen); the content then grows and scrolls. Opening another mod makes it
    // compact again. The content is as tall as the column, or as tall as it needs with the preview at InspectorPreviewMin.
    internal sealed partial class MainForm
    {
        internal const int InspectorPreviewMin = 100;
        private OverlayScroller inspectorScroller;
        private int replacesWidth = -1;
        private bool inspectorDetailsOpen;
        private Label expandHint;   // "Scroll to expand" in the REPLACES heading row (MainFormReplace.BuildReplacesPanel)
        internal bool ExpandHintShown { get { return expandHint != null && OverlayScroller.OwnVisible(expandHint); } }
        internal OverlayScroller InspectorScroller { get { return inspectorScroller; } }
        internal bool InspectorDetailsOpen { get { return inspectorDetailsOpen; } }

        // Title, byline and description under the preview; compact, the one line of description that is always there.
        private int InspectorTextHeight()
        {
            return InspectorHeadHeight() + (inspectorDetailsOpen ? packageDescription.Height : Px(24));
        }
        private int InspectorHeadHeight() { return componentTitle.Height + (OverlayScroller.OwnVisible(packageMeta) ? packageMeta.Height : 0); }
        // The height the inspector needs at a width: its rows at the bottom (INSTALL AS, REPLACES, Install all variants,
        // character and outfit name), the preview minimum and the text.
        private int InspectorNaturalHeight(int width)
        {
            Control inspector = inspectorScroller == null ? null : inspectorScroller.Content;
            if (inspector == null) return 0;
            int height = inspector.Padding.Vertical;
            foreach (Control row in inspector.Controls) if (row.Dock == DockStyle.Bottom && OverlayScroller.OwnVisible(row)) height += row.Height;
            return height + Px(InspectorPreviewMin) + InspectorTextHeight();
        }
        private const TextFormatFlags DescriptionFlags = TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl;
        private int DescriptionTextHeight(int width)
        {
            return String.IsNullOrEmpty(packageDescription.Text) ? 0 : TextRenderer.MeasureText(packageDescription.Text, packageDescription.Font, new Size(width, Int32.MaxValue), DescriptionFlags).Height;
        }
        // One more line of it, measured as the text is (Font.Height is the main screen's scale, not this window's)
        private int DescriptionLine()
        {
            Func<string, int> height = t => TextRenderer.MeasureText(t, packageDescription.Font, new Size(Int32.MaxValue, Int32.MaxValue), DescriptionFlags).Height;
            return Math.Max(1, height(String.Join("\n", "Ag", "Ag")) - height("Ag"));
        }
        // 1.8 (the user: "hopefully the extra space makes it easier to read longer mod descriptions"): the picture is as tall
        // as its shape asks for at this width, no taller (no bars above and below it), and the description gets the rest. A
        // description that needs more takes it from the picture, down to PictureShare of the height; what is left out then
        // ends in an ellipsis until the user scrolls down over the column (its full length then).
        // Room left over by a short description (the user: "for mods with small descriptions ... return to older layout"): the
        // picture's box takes it as in 1.7, the picture in its middle, so the text stands right above the rows below it. Those
        // never move. Less than SpareLines of it stays under the text: no thin bars around the picture.
        private const int SpareLines = 2;
        private const int PictureShare = 45;
        private void ShareInspectorHeight(Panel info, Panel visual)
        {
            int width = packageDescription.ClientSize.Width, space = info.ClientSize.Height - InspectorHeadHeight(), line = DescriptionLine();
            if (width <= 0) return;
            int least = Px(InspectorPreviewMin), full = Math.Max(Px(24), DescriptionTextHeight(width) + Px(4)), picture = Math.Max(least, PictureHeight(visual.ClientSize.Width));
            picture += LeftOutHeight(visual);
            int text = full;
            if (!inspectorDetailsOpen)
            {
                int room = space - Math.Max(least, Math.Min(picture, space * PictureShare / 100));
                if (text > room) text = Math.Max(Px(24), (room - Px(4)) / line * line + Px(4));   // whole lines
            }
            if (packageDescription.Height != text) packageDescription.Height = text;
            int height = Math.Max(least, text >= full && space - text - picture > SpareLines * line ? space - text : Math.Min(picture, space - text));
            if (visual.Height != height) visual.Height = height;
        }
        // The height the picture has at this width: 16:9 without one (and for wider ones), at most 5:4 upright.
        private int PictureHeight(int width)
        {
            Image image = previewImage; double shape = image == null || image.Width <= 0 ? 0 : image.Height / (double)image.Width;
            return (int)Math.Round(width * Math.Max(9 / 16.0, Math.Min(1.25, shape)));
        }
        // "May not work without ..." under the picture, in the same box (MainFormNeeds.cs)
        private static int LeftOutHeight(Panel visual)
        {
            int height = 0; foreach (Control c in visual.Controls) if (c.Dock == DockStyle.Bottom && OverlayScroller.OwnVisible(c)) height += c.Height;
            return height;
        }

        // Scrolling down over a compact inspector that leaves something out: show it all (OverlayScroller.Expand).
        private bool ExpandInspectorDetails()
        {
            if (inspectorDetailsOpen) return false;
            int width = packageDescription.ClientSize.Width;
            bool more = (width > 0 && DescriptionTextHeight(width) > packageDescription.Height) || (OverlayScroller.OwnVisible(replacesPanel) && conflictView.HidesDetails(Math.Max(Px(100), replacesPanel.ClientSize.Width)));
            if (!more) return false;
            inspectorDetailsOpen = true;
            SizeReplacesPanel();   // every line of every note
            if (layoutInspectorInfo != null) layoutInspectorInfo();
            inspectorScroller.Relayout();
            return true;
        }
        // Another mod opened: compact again, at the top.
        private void CollapseInspectorDetails()
        {
            conflictPlaceId = null;
            if (inspectorScroller != null) inspectorScroller.ScrollTo(0, false);
            if (!inspectorDetailsOpen) return;
            inspectorDetailsOpen = false;
            SizeReplacesPanel();
            if (layoutInspectorInfo != null) layoutInspectorInfo();
            if (inspectorScroller != null) inspectorScroller.Relayout();
        }
    }
}
