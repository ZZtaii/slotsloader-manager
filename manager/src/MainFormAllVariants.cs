using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 2.5.4: Install all variants (Extra outfit mode, an archive with several options): the archive is copied unchanged
    // into costume_mods\<character>\ like a manual drop, and SlotsLoader builds every variant (ArchiveInstalls.cs).
    // It is linked to its library mod: ✓ Full, the footer's Uninstall / Ctrl and Undo remove it.
    // 1.0.18: a ZIP mod shown with its addon archives is copied with their options added (ArchiveCombine.cs).
    internal sealed partial class MainForm
    {
        private Panel allVariantsRow;
        private FlatButton allVariantsButton;
        internal int AllVariantsInstalls;   // tests: copies that finished

        // 1.0.6: the row holds Install all variants and Add to outfit (MainFormAddParts.cs) side by side; one alone fills it.
        private Panel BuildAllVariantsRow()
        {
            allVariantsRow = new Panel { Dock = DockStyle.Bottom, Height = 42, Padding = new Padding(0, 6, 0, 2), Visible = false };
            // 3 Dec 2026: a split button; the main part does the way picked last in its arrow's menu (MainFormAddonMode.cs)
            allVariantsButton = Button("Install all variants", false, 200, delegate { if (OneOutfitNow) InstallOneOutfit(); else InstallAllVariants(); });
            allVariantsButton.Font = Palette.Small; allVariantsButton.Margin = Padding.Empty; allVariantsButton.JoinRight = true;
            allVariantsButton.AccessibleDescription = "Copies the whole archive into costume_mods, like dropping it there";
            allVariantsRow.Controls.Add(allVariantsButton); allVariantsRow.Controls.Add(BuildAllVariantsMore()); allVariantsRow.Controls.Add(BuildAddPartsButton());   // 3 Dec 2026: the arrow: Install as one outfit
            allVariantsRow.Resize += delegate { LayoutVariantRow(); }; dpiLayouts.Add(LayoutVariantRow);
            return allVariantsRow;
        }
        // What each button wants (Control.Visible reads false while the row itself is hidden).
        private bool showAllVariants, showAddParts;
        private int VariantButtonWidth(FlatButton b) { return TextRenderer.MeasureText(b.Text, b.Font, Size.Empty, TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix).Width + b.Padding.Horizontal + Px(8); }
        private void LayoutVariantRow()
        {
            if (allVariantsRow == null) return;
            // Their own setting (Visible reads false while the row is hidden): the first mod with one option showed this button over Add to outfit
            if (OverlayScroller.OwnVisible(allVariantsButton) != showAllVariants) allVariantsButton.Visible = showAllVariants;
            if (allVariantsMore != null && OverlayScroller.OwnVisible(allVariantsMore) != showAllVariants) allVariantsMore.Visible = showAllVariants;
            if (addPartsButton != null && OverlayScroller.OwnVisible(addPartsButton) != showAddParts) addPartsButton.Visible = showAddParts;
            var shown = new List<FlatButton>(); if (showAllVariants) shown.Add(allVariantsButton); if (showAddParts && addPartsButton != null) shown.Add(addPartsButton);
            bool any = shown.Count > 0;
            if (OverlayScroller.OwnVisible(allVariantsRow) != any) allVariantsRow.Visible = any;
            Rectangle area = allVariantsRow.DisplayRectangle; int gap = Px(8);
            // 1.8 (the details can be narrow): halves; when a label doesn't fit its half, each what it needs; when both don't fit, two rows.
            int middle = (area.Width + gap) / 2; bool stacked = false;
            if (shown.Count == 2)
            {
                int first = VariantButtonWidth(allVariantsButton) + Px(36), second = VariantButtonWidth(addPartsButton);
                stacked = first + gap + second > area.Width;
                middle = Math.Max(first + gap, Math.Min(middle, area.Width - second));
            }
            int line = Px(34), tall = allVariantsRow.Padding.Vertical + (stacked ? 2 * line + Px(6) : line);
            if (allVariantsRow.Height != tall) { allVariantsRow.Height = tall; area = allVariantsRow.DisplayRectangle; }
            for (int i = 0; i < shown.Count; i++)
            {
                int left = area.Left + (i == 1 && !stacked ? middle : 0), right = shown.Count == 2 && i == 0 && !stacked ? area.Left + middle - gap : area.Right;
                area = new Rectangle(area.Left, allVariantsRow.DisplayRectangle.Top + (i == 1 && stacked ? line + Px(6) : 0), area.Width, line);
                // 3 Dec 2026: one split button, the same width as before: its right end is the arrow (MainFormAddonMode.cs)
                if (shown[i] == allVariantsButton && allVariantsMore != null)
                {
                    int arrow = Px(36);
                    shown[i].SetBounds(left, area.Top, Math.Max(1, right - left - arrow), area.Height);
                    allVariantsMore.SetBounds(right - arrow, area.Top, arrow, area.Height);
                }
                else shown[i].SetBounds(left, area.Top, Math.Max(1, right - left), area.Height);
            }
        }

        // 1.0.16: the archive's own options; 1.0.18: with the addons shown inside it when they go into the copy (a ZIP mod)
        private int VariantOptionCount { get { return package == null ? 0 : (CombinesAddons ? package : SourcePackage).Components.Count(c => !c.IsDummy && c.Assets.Count > 0); } }
        private bool CombinesAddons { get { return package != null && package.AddonParts != null && package.AddonParts.Count > 0 && ArchiveCombine.IsZip(package.SourcePath); } }
        private List<string> ShownAddonSources() { return package == null || package.AddonParts == null ? new List<string>() : package.AddonParts.Select(p => p.SourcePath).ToList(); }

        private void UpdateAllVariants()
        {
            if (allVariantsRow == null) return;
            bool show = !IsReplaceMode && !StageMode && package != null && VariantOptionCount > 1 && ArchiveInstalls.IsArchive(package.SourcePath);
            if (showAllVariants != show) { showAllVariants = show; LayoutVariantRow(); }
            if (!show) return;
            bool installedAll = LinkedOutfits(package.SourcePath).Any(o => o.WholeArchive);
            bool one = OneOutfitNow;
            string text = one ? "Install as one outfit" : installedAll ? "Reinstall all variants" : "Install all variants";
            if (allVariantsButton.Text != text) { allVariantsButton.Text = text; LayoutVariantRow(); }
            IconHint(allVariantsButton, one ? "" : AllVariantsHint);
            string described = one ? "Installs every option as one outfit; you pick the options in the game's costume options" : CombinesAddons ? "Copies the archive with its add-ons (" + String.Join(", ", ShownAddonSources().Select(Path.GetFileName)) + ") into costume_mods, so every variant is built" : "Copies the whole archive into costume_mods, like dropping it there";
            if (allVariantsButton.AccessibleDescription != described) allVariantsButton.AccessibleDescription = described;
            allVariantsButton.Enabled = !busy && !ExtraBlocked && TargetCharacter().Length > 0; if (allVariantsMore != null) allVariantsMore.Enabled = allVariantsButton.Enabled;
        }

        private void InstallAllVariants()
        {
            if (busy || ExtraBlocked || package == null || IsReplaceMode || StageMode || TargetCharacter().Length == 0) return;
            WithFreshPackage(InstallAllVariantsFresh);
        }
        private void InstallAllVariantsFresh()
        {
            string source = package.SourcePath, name = package.Name, character = TargetCharacter(), root = config.CostumeRoot, sevenZip = config.SevenZipPath;
            List<string> addons = ShownAddonSources();   // 1.0.18: combined into the copy (a RAR/7Z main says why they were left out)
            Work("Installing every variant of " + name + "…", delegate { return ArchiveInstalls.Install(source, root, character, name, null, addons, sevenZip); }, delegate(InstallResult result)
            {
                AllVariantsInstalls++;
                RefreshInstalled("✓ " + result.Message);
            });
        }
    }
}
