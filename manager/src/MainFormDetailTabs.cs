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
    // (where it came from, what Uninstall does; first named About, the user: "Rename to Source").
    // 4 Dec 2026 (the user, on a replacement mod: "also need to redesign this appropriately"): one replacement or tool
    // mod shows Shared files (when it shares files or an outfit with another mod), Files and Source the same way.
    // The tab picked last opens again for the next selection that has it. One with only Source keeps the one caption.
    // Other selections (several rows, a slots group, an external mod manager's mod, stages) keep their caption and card.
    internal sealed partial class MainForm
    {
        internal enum DetailTab { Variants, Parts, Shared, Run, Files, Source }
        private static readonly DetailTab[] DetailTabOrder = { DetailTab.Variants, DetailTab.Parts, DetailTab.Shared, DetailTab.Run, DetailTab.Files, DetailTab.Source };
        private static readonly string[] DetailTabNames = { "Variants", "Added parts", "Shared files", "Last run", "Files", "Source" };
        // A tab of text: its label ("Shared files 2"; null: the tab's name) and the text the card shows.
        internal sealed class DetailPage
        {
            internal DetailTab Tab; internal string Label, Text;
            internal DetailPage(DetailTab tab, string label, string text) { Tab = tab; Label = label; Text = text ?? ""; }
        }
        private Panel detailTabsRow, detailHelpCard;
        private FlatButton variantsTabButton, partsTabButton, sharedTabButton, runTabButton, filesTabButton, sourceTabButton;
        private readonly List<DetailTab> detailTabs = new List<DetailTab>();
        private readonly Dictionary<DetailTab, DetailPage> detailPages = new Dictionary<DetailTab, DetailPage>();
        private DetailTab detailTabPick = DetailTab.Variants;   // the user's last pick
        private bool detailTabsShown;
        internal DetailTab OpenDetailTabForTest { get { return OpenDetailTab; } }
        internal bool DetailTabsShownForTest { get { return detailTabsShown; } }

        private Panel BuildDetailTabs()
        {
            detailTabsRow = new Panel { Dock = DockStyle.Top, Height = 46, Padding = new Padding(0, 12, 0, 4), Visible = false, Name = "detailTabsRow" };
            variantsTabButton = DetailTabButton(DetailTab.Variants, "variantsTabButton");
            partsTabButton = DetailTabButton(DetailTab.Parts, "partsTabButton");
            sharedTabButton = DetailTabButton(DetailTab.Shared, "sharedTabButton");
            runTabButton = DetailTabButton(DetailTab.Run, "runTabButton");
            filesTabButton = DetailTabButton(DetailTab.Files, "filesTabButton");
            sourceTabButton = DetailTabButton(DetailTab.Source, "sourceTabButton");
            foreach (DetailTab tab in DetailTabOrder) detailTabsRow.Controls.Add(TabButton(tab));
            detailTabsRow.Resize += delegate { LayoutDetailTabs(); }; dpiLayouts.Add(LayoutDetailTabs);
            return detailTabsRow;
        }
        private FlatButton DetailTabButton(DetailTab tab, string name)
        {
            FlatButton b = Button(DetailTabNames[(int)tab], false, 100, delegate { PickDetailTab(tab); });
            b.Name = name; b.Navigation = true; b.Font = Palette.Small; b.Margin = Padding.Empty; b.Visible = false;
            return b;
        }
        private FlatButton TabButton(DetailTab tab)
        {
            switch (tab)
            {
                case DetailTab.Variants: return variantsTabButton; case DetailTab.Parts: return partsTabButton; case DetailTab.Shared: return sharedTabButton;
                case DetailTab.Run: return runTabButton; case DetailTab.Files: return filesTabButton; default: return sourceTabButton;
            }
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

        // One outfit's or replacement's details: the text tabs it has (null pages are skipped) and, from their lists,
        // Variants and Added parts.
        private void ShowDetailTabs(params DetailPage[] pages)
        {
            detailTabs.Clear(); detailPages.Clear();
            foreach (DetailPage page in (pages ?? new DetailPage[0]).Where(p => p != null)) detailPages[page.Tab] = page;
            if (variantsOutfit != null) detailTabs.Add(DetailTab.Variants);
            if (addedPartsOutfit != null) detailTabs.Add(DetailTab.Parts);
            detailTabs.AddRange(DetailTabOrder.Where(detailPages.ContainsKey));
            detailTabs.Sort((a, b) => ((int)a).CompareTo((int)b));
            detailTabsShown = detailTabs.Count > 1;
            if (!detailTabsShown && detailTabs.Count == 1 && detailPages.ContainsKey(detailTabs[0])) SetHelpText(detailPages[detailTabs[0]].Text);
            if (!detailTabsShown && detailTabs.Count == 1 && detailTabs[0] == DetailTab.Run) installedSectionCaption.Text = "LAST RUN";   // 4 Dec 2026: Source is inside it
            UpdateDetailTabLabels();
            ApplyDetailTab();
        }
        // Every other selection: the caption and card, no lists.
        private void EndDetailTabs()
        {
            detailTabs.Clear(); detailPages.Clear(); detailTabsShown = false;
            ApplyDetailTab();
        }
        private void PickDetailTab(DetailTab tab)
        {
            if (!detailTabsShown || !detailTabs.Contains(tab)) return;
            detailTabPick = tab; ApplyDetailTab();
        }
        internal void PickDetailTabForTest(DetailTab tab) { PickDetailTab(tab); }
        private bool HasDetailTab(DetailTab tab) { return detailTabsShown && detailTabs.Contains(tab); }

        private void ApplyDetailTab()
        {
            if (detailTabsRow == null) return;
            DetailTab open = OpenDetailTab;
            detailTabsRow.Visible = detailTabsShown;
            installedSectionCaption.Visible = !detailTabsShown;
            if (variantsPanel != null) variantsPanel.Visible = detailTabsShown && open == DetailTab.Variants;
            if (addedPartsPanel != null) addedPartsPanel.Visible = detailTabsShown && open == DetailTab.Parts;
            detailHelpCard.Visible = !detailTabsShown || detailPages.ContainsKey(open);
            DetailPage page;
            if (detailTabsShown && detailPages.TryGetValue(open, out page)) SetHelpText(page.Text);
            foreach (DetailTab tab in DetailTabOrder) TabButton(tab).SetActive(detailTabsShown && tab == open);
            LayoutDetailTabs();
        }
        private void SetHelpText(string text)
        {
            installedHelp.Text = (text ?? "").Replace("\r\n", "\n").Replace("\n", Environment.NewLine);
            installedHelp.Select(0, 0);
        }
        // "Variants 11/12", "Added parts 2/3": how many are on; the accessible name says it in words. Text tabs take the
        // label their page gives.
        private void UpdateDetailTabLabels()
        {
            if (variantsTabButton == null) return;
            int on = variantStates.Count(v => v.On), all = variantStates.Count;
            variantsTabButton.Text = all == 0 ? "Variants" : "Variants " + on + "/" + all;
            variantsTabButton.AccessibleName = all == 0 ? "Variants" : "Variants, " + on + " of " + all + " on";
            int partsOn = addedPartRows.Count(r => r.Value), parts = addedPartRows.Count;
            partsTabButton.Text = parts == 0 ? "Added parts" : "Added parts " + partsOn + "/" + parts;
            partsTabButton.AccessibleName = parts == 0 ? "Added parts" : "Added parts, " + partsOn + " of " + parts + " on";
            foreach (DetailTab tab in new[] { DetailTab.Shared, DetailTab.Run, DetailTab.Files, DetailTab.Source })
            {
                DetailPage page; string label = detailPages.TryGetValue(tab, out page) && !String.IsNullOrEmpty(page.Label) ? page.Label : DetailTabNames[(int)tab];
                TabButton(tab).Text = label; TabButton(tab).AccessibleName = label;
            }
        }

        // The Last run tab: when Slotsloader ran (when its report says), then one block per slot it made ("Outfit VI ·
        // esf032" and the source), or "No mapping in the last Slotsloader run."
        internal static string LastRunText(string generated, string details)
        {
            return (String.IsNullOrEmpty(generated) ? "" : "Slotsloader ran " + generated + ".\r\n\r\n") + FormatLoaderDetails(details);
        }
        // 4 Dec 2026: an outfit's Source text as the last block of its Last run tab, under its own small heading.
        internal static string SourceBlock(string source)
        {
            return String.IsNullOrWhiteSpace(source) ? "" : "SOURCE\r\n" + source.Trim();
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
        // 4 Dec 2026: the places of several selected replacements on their stepper chip ("#5, #8", "#5 + 3 more").
        private static string MovePlaces(List<GameModRow> rows)
        {
            List<int> places = rows.Select(r => r.Priority).OrderBy(p => p).ToList();
            return places.Count <= 3 ? "#" + String.Join(", #", places) : "#" + places[0] + " + " + (places.Count - 1) + " more";
        }
        // 4 Dec 2026: "C. Viper Outfit 1 (esf030/001)" reads "C. Viper Outfit 1" on the Replaces chip.
        internal static string AffectsShort(string affects)
        {
            return Regex.Replace(affects ?? "", @"\s*\(esf\d{3}(/\d{3})?\)", "").Trim();
        }
    }
}
