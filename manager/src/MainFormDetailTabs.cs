using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 3 Dec 2026 (the user, on the Installed details of a twelve-variant outfit: the LAST SLOTSLOADER RUN card was one
    // line tall and could not be read, "i also dont like how small the area is to read the variants name"; from three
    // mockups: "try A but with another row of buttons. plus rename slotsloader run to Last run"). One selected outfit
    // shows its lists as tabs under the actions, and the open tab takes all the height that is left: Variants (the copies
    // of a whole archive), Added parts (Add to outfit), Last run (what Slotsloader made of it at the last start) and Source
    // (where it came from, what Uninstall does; first named About, the user: "Rename to Source"). The tab picked last opens again for the next outfit that has it. An
    // outfit with only Source keeps the one caption. Other selections (several rows, a slots group, replacements, stages)
    // keep their caption and card.
    internal sealed partial class MainForm
    {
        internal enum DetailTab { Variants, Parts, Run, Source }
        private static readonly DetailTab[] DetailTabOrder = { DetailTab.Variants, DetailTab.Parts, DetailTab.Run, DetailTab.Source };
        private Panel detailTabsRow, detailHelpCard;
        private FlatButton variantsTabButton, partsTabButton, runTabButton, sourceTabButton;
        private readonly List<DetailTab> detailTabs = new List<DetailTab>();
        private DetailTab detailTabPick = DetailTab.Variants;   // the user's last pick
        private string detailRunText = "", detailSourceText = "";
        private bool detailTabsShown;
        internal DetailTab OpenDetailTabForTest { get { return OpenDetailTab; } }
        internal bool DetailTabsShownForTest { get { return detailTabsShown; } }

        private Panel BuildDetailTabs()
        {
            detailTabsRow = new Panel { Dock = DockStyle.Top, Height = 46, Padding = new Padding(0, 12, 0, 4), Visible = false, Name = "detailTabsRow" };
            variantsTabButton = DetailTabButton("Variants", DetailTab.Variants, "variantsTabButton");
            partsTabButton = DetailTabButton("Added parts", DetailTab.Parts, "partsTabButton");
            runTabButton = DetailTabButton("Last run", DetailTab.Run, "runTabButton");
            sourceTabButton = DetailTabButton("Source", DetailTab.Source, "sourceTabButton");
            foreach (FlatButton b in new[] { variantsTabButton, partsTabButton, runTabButton, sourceTabButton }) detailTabsRow.Controls.Add(b);
            detailTabsRow.Resize += delegate { LayoutDetailTabs(); }; dpiLayouts.Add(LayoutDetailTabs);
            return detailTabsRow;
        }
        private FlatButton DetailTabButton(string text, DetailTab tab, string name)
        {
            FlatButton b = Button(text, false, 100, delegate { PickDetailTab(tab); });
            b.Name = name; b.Navigation = true; b.Font = Palette.Small; b.Margin = Padding.Empty; b.Visible = false;
            return b;
        }
        private FlatButton TabButton(DetailTab tab)
        {
            switch (tab) { case DetailTab.Variants: return variantsTabButton; case DetailTab.Parts: return partsTabButton; case DetailTab.Run: return runTabButton; default: return sourceTabButton; }
        }
        private DetailTab OpenDetailTab { get { return !detailTabsShown ? DetailTab.Source : detailTabs.Contains(detailTabPick) ? detailTabPick : detailTabs[0]; } }

        // The shown tabs share the row, each at most 150 wide (Control.Visible reads false while the page is hidden, so
        // the list of tabs decides).
        private void LayoutDetailTabs()
        {
            if (detailTabsRow == null) return;
            List<DetailTab> shown = DetailTabOrder.Where(detailTabs.Contains).ToList();
            int gap = Px(6), top = detailTabsRow.Padding.Top, height = Math.Max(Px(24), detailTabsRow.ClientSize.Height - top - detailTabsRow.Padding.Bottom);
            int width = shown.Count == 0 ? 0 : Math.Min(Px(150), (detailTabsRow.ClientSize.Width - gap * (shown.Count - 1)) / shown.Count);
            foreach (DetailTab tab in DetailTabOrder)
            {
                FlatButton b = TabButton(tab); int at = shown.IndexOf(tab);
                b.Visible = at >= 0;
                if (at >= 0) b.Bounds = new Rectangle(at * (width + gap), top, Math.Max(Px(40), width), height);
            }
        }

        // One outfit's details: the tabs it has (Variants and Added parts from their lists), `runText` null when there is
        // no Slotsloader result to show.
        private void ShowDetailTabs(string runText, string sourceText)
        {
            detailRunText = runText ?? ""; detailSourceText = sourceText ?? "";
            detailTabs.Clear();
            if (variantsOutfit != null) detailTabs.Add(DetailTab.Variants);
            if (addedPartsOutfit != null) detailTabs.Add(DetailTab.Parts);
            if (runText != null) detailTabs.Add(DetailTab.Run);
            detailTabs.Add(DetailTab.Source);
            detailTabsShown = detailTabs.Count > 1;
            UpdateDetailTabLabels();
            ApplyDetailTab();
        }
        // Every other selection: the caption and card, no lists.
        private void EndDetailTabs()
        {
            detailTabs.Clear(); detailTabsShown = false;
            ApplyDetailTab();
        }
        private void PickDetailTab(DetailTab tab)
        {
            if (!detailTabsShown || !detailTabs.Contains(tab)) return;
            detailTabPick = tab; ApplyDetailTab();
        }
        internal void PickDetailTabForTest(DetailTab tab) { PickDetailTab(tab); }

        private void ApplyDetailTab()
        {
            if (detailTabsRow == null) return;
            DetailTab open = OpenDetailTab;
            detailTabsRow.Visible = detailTabsShown;
            installedSectionCaption.Visible = !detailTabsShown;
            if (variantsPanel != null) variantsPanel.Visible = detailTabsShown && open == DetailTab.Variants;
            if (addedPartsPanel != null) addedPartsPanel.Visible = detailTabsShown && open == DetailTab.Parts;
            detailHelpCard.Visible = !detailTabsShown || open == DetailTab.Run || open == DetailTab.Source;
            if (detailTabsShown && (open == DetailTab.Run || open == DetailTab.Source))
            {
                installedHelp.Text = (open == DetailTab.Run ? detailRunText : detailSourceText).Replace("\r\n", "\n").Replace("\n", Environment.NewLine);
                installedHelp.Select(0, 0);
            }
            foreach (DetailTab tab in DetailTabOrder) TabButton(tab).SetActive(detailTabsShown && tab == open);
            LayoutDetailTabs();
        }
        // "Variants 11/12", "Added parts 2/3": how many are on; the accessible name says it in words.
        private void UpdateDetailTabLabels()
        {
            if (variantsTabButton == null) return;
            int on = variantStates.Count(v => v.On), all = variantStates.Count;
            variantsTabButton.Text = all == 0 ? "Variants" : "Variants " + on + "/" + all;
            variantsTabButton.AccessibleName = all == 0 ? "Variants" : "Variants, " + on + " of " + all + " on";
            int partsOn = addedPartRows.Count(r => r.Value), parts = addedPartRows.Count;
            partsTabButton.Text = parts == 0 ? "Added parts" : "Added parts " + partsOn + "/" + parts;
            partsTabButton.AccessibleName = parts == 0 ? "Added parts" : "Added parts, " + partsOn + " of " + parts + " on";
        }

        // The Last run tab: when Slotsloader ran (when its report says), then one block per slot it made ("Outfit VI ·
        // esf032" and the source), or "No mapping in the last Slotsloader run."
        internal static string LastRunText(string generated, string details)
        {
            return (String.IsNullOrEmpty(generated) ? "" : "Slotsloader ran " + generated + ".\r\n\r\n") + FormatLoaderDetails(details);
        }

        // 3 Dec 2026: the slot chip of an Install all variants copy listed every slot ("Outfit VI, Outfit VII, ... O...")
        // and took a row of its own. Three or more slots in a row read "Outfits VI–XVII", others "Outfit VI + 11 more";
        // each variant's slot is in the Variants and Last run tabs.
        internal static string ShortSlots(string names)
        {
            List<string> list = (names ?? "").Split(new[] { ", " }, StringSplitOptions.RemoveEmptyEntries).Select(s => s.Trim()).Where(s => s.Length > 0).ToList();
            if (list.Count < 3) return String.Join(", ", list);
            List<int> numbers = list.Select(n => { Match m = Regex.Match(n, @"^Outfit ([IVXLC]+)$"); return m.Success ? Roman(m.Groups[1].Value) : 0; }).ToList();
            if (numbers.All(n => n > 0) && numbers.Distinct().Count() == numbers.Count && numbers.Max() - numbers.Min() == numbers.Count - 1)
                return "Outfits " + list[numbers.IndexOf(numbers.Min())].Substring(7) + "–" + list[numbers.IndexOf(numbers.Max())].Substring(7);
            return list[0] + " + " + (list.Count - 1) + " more";
        }
        private static int Roman(string text)
        {
            int total = 0, previous = 0;
            for (int i = text.Length - 1; i >= 0; i--)
            {
                int v = "IVXLC".IndexOf(text[i]); v = v < 0 ? 0 : new[] { 1, 5, 10, 50, 100 }[v];
                if (v < previous) total -= v; else { total += v; previous = v; }
            }
            return total;
        }
    }
}
