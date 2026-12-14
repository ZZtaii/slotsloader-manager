using System;
using System.Drawing;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 9 Dec 2026 (the user: with options changed, Reset options covered Merged files): the Options / Merged files row lays
    // itself out instead of docking fixed widths, so its buttons never overlap. Every button is as wide as its label.
    // When the row is too narrow, in this order: the "N selected" count goes, Reset options and Add-on mode take short
    // labels (Reset, Add-on), then the two tabs shrink to their labels.
    internal sealed partial class MainForm
    {
        private Panel choiceTabs;
        private bool layingOutChoiceTabs, choiceTabsShort, resetOptionsShown;
        internal bool ChoiceTabsShort { get { return choiceTabsShort; } }

        private void WireChoiceTabs(Panel row)
        {
            choiceTabs = row;
            foreach (Control child in row.Controls) { child.Dock = DockStyle.None; child.Anchor = AnchorStyles.Top | AnchorStyles.Left; }
            row.Layout += delegate { LayoutChoiceTabs(); };
            selectedLabel.TextChanged += delegate { RelayoutChoiceTabs(); };
        }
        private void RelayoutChoiceTabs() { if (choiceTabs != null && !layingOutChoiceTabs) choiceTabs.PerformLayout(); }

        private static int LabelWidth(Control c, string text) { return TextRenderer.MeasureText(text, c.Font, Size.Empty, TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix).Width; }
        // A button as wide as its label plus its side padding (logical px each side), or the designed width when wider.
        private int ButtonWidth(FlatButton b, string text, int side, int least) { return Math.Max(DpiMetrics.Px(choiceTabs, least), LabelWidth(b, text) + 2 * DpiMetrics.Px(choiceTabs, side) + DpiMetrics.Px(choiceTabs, 8)); }
        private static string ResetText(bool compact) { return compact ? "Reset" : "Reset options"; }
        private string AddonText(bool compact) { return (addonMode ? "✓ " : "") + (compact ? "Add-on" : "Add-on mode"); }

        private void LayoutChoiceTabs()
        {
            if (layingOutChoiceTabs || choiceTabs == null || componentTab == null || filesTab == null) return;
            layingOutChoiceTabs = true;
            try
            {
                Panel row = choiceTabs;
                int width = row.ClientSize.Width, height = row.ClientSize.Height, gap = DpiMetrics.Px(row, Rhythm.Related);
                // Visible reads false while the page is hidden, so the row goes by what it was told to show.
                bool reset = resetOptionsButton != null && resetOptionsShown, addon = addonModeButton != null;
                // Steps, the first that fits wins: 0 as designed; 1 short right labels; 2 tabs at their label; 3 less padding.
                int step = 0, side = 8, optionsWidth = 0, filesWidth = 0, resetWidth = 0, addonWidth = 0;
                for (; step <= 3; step++)
                {
                    bool compact = step >= 1; side = step >= 3 ? 4 : 8;
                    int least = step >= 2 ? 0 : 1;
                    optionsWidth = ButtonWidth(componentTab, componentTab.Text, side, least * 102); filesWidth = ButtonWidth(filesTab, filesTab.Text, side, least * 116);
                    resetWidth = reset ? ButtonWidth(resetOptionsButton, ResetText(compact), side, 0) : 0;
                    addonWidth = addon ? ButtonWidth(addonModeButton, AddonText(compact), side, 0) : 0;
                    if (optionsWidth + gap + filesWidth + resetWidth + addonWidth <= width) break;
                }
                step = Math.Min(step, 3);
                choiceTabsShort = step >= 1;
                Padding padding = new Padding(DpiMetrics.Px(row, side), 0, DpiMetrics.Px(row, side), 0);
                foreach (FlatButton b in new[] { componentTab, filesTab, resetOptionsButton, addonModeButton }) if (b != null && b.Padding != padding) b.Padding = padding;
                if (resetOptionsButton != null && resetOptionsButton.Text != ResetText(choiceTabsShort)) resetOptionsButton.Text = ResetText(choiceTabsShort);
                if (addonModeButton != null && addonModeButton.Text != AddonText(choiceTabsShort)) addonModeButton.Text = AddonText(choiceTabsShort);

                componentTab.SetBounds(0, 0, optionsWidth, height);
                filesTab.SetBounds(optionsWidth + gap, 0, filesWidth, height);
                int x = width;
                if (addon) { x -= addonWidth; addonModeButton.SetBounds(x, 0, addonWidth, height); }
                if (reset) { x -= resetWidth; resetOptionsButton.SetBounds(x, 0, resetWidth, height); }
                // The count takes what is left between the tabs and the right buttons, and only when it fits whole.
                int left = optionsWidth + gap + filesWidth, room = x - left;
                bool count = selectedLabel.Text.Length > 0 && room >= LabelWidth(selectedLabel, selectedLabel.Text) + selectedLabel.Padding.Horizontal + gap;
                selectedLabel.SetBounds(left, 0, count ? room : 0, height);
            }
            finally { layingOutChoiceTabs = false; }
        }
    }
}
