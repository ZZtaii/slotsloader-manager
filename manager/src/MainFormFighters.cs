using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: Extra outfit for a mod with options for several fighters (FighterSplit.cs). CHARACTER then has "All 9 fighters" on top,
    // picked by itself: Install puts one outfit in for each. Picking one fighter installs that one's files. When the ticks are for one
    // fighter only, that one is picked by itself.
    internal sealed partial class MainForm
    {
        private sealed class EveryFighter
        {
            internal List<string> Codes;
            public override string ToString() { return Lang.T(String.Format("All {0} fighters", Codes.Count)); }
        }
        private bool targetChosen, settingTarget;   // the user picked the fighter for this mod
        private CompositionPlan ownPlan, ownPlanOf; private string ownPlanFighter;

        private string TargetCharacter() { return targetCharacter.SelectedItem as string ?? ""; }   // "" for All fighters
        internal bool ForEveryFighter { get { return !IsReplaceMode && !StageMode && targetCharacter != null && targetCharacter.SelectedItem is EveryFighter; } }
        private void TargetPicked() { if (!settingTarget) targetChosen = !(targetCharacter.SelectedItem is EveryFighter); }

        private void SetTarget(Action change) { bool was = settingTarget; settingTarget = true; try { change(); } finally { settingTarget = was; } }
        // A mod opens: its own fighter (null: none found), chosen = an installed outfit's options are being edited.
        private void OpenTarget(string character, bool chosen)
        {
            targetChosen = chosen;
            SetTarget(delegate { DropEveryFighter(); targetCharacter.SelectedIndex = String.IsNullOrEmpty(character) ? -1 : targetCharacter.Items.IndexOf(character); });
        }
        private void DropEveryFighter()
        {
            if (targetCharacter.Items.Count == 0 || !(targetCharacter.Items[0] is EveryFighter)) return;
            if (targetCharacter.SelectedIndex == 0) targetCharacter.SelectedIndex = -1;
            targetCharacter.Items.RemoveAt(0);
        }
        // The ticks were read (ApplyReview): the fighters they are for decide what CHARACTER offers.
        private void UpdateTargetFighters()
        {
            if (package == null || plan == null || IsReplaceMode || StageMode || outfitNameLocked) return;
            List<string> codes = FighterSplit.Codes(plan);
            SetTarget(delegate
            {
                EveryFighter every = targetCharacter.Items.Count == 0 ? null : targetCharacter.Items[0] as EveryFighter;
                if (codes.Count < 2)
                {
                    DropEveryFighter();
                    if (codes.Count == 1 && !targetChosen) targetCharacter.SelectedItem = Characters.ByCode[codes[0]];
                    return;
                }
                if (targetChosen && !codes.Contains(FighterSplit.CodeOf(TargetCharacter()) ?? "")) targetChosen = false;   // that fighter's options are no longer ticked
                if (every == null || !every.Codes.SequenceEqual(codes)) { DropEveryFighter(); targetCharacter.Items.Insert(0, new EveryFighter { Codes = codes }); }
                if (!targetChosen) targetCharacter.SelectedIndex = 0;
            });
        }

        // What Install would put in for the fighter picked: of a mod for several, that one's files.
        private CompositionPlan TargetPlan()
        {
            string code = plan == null || IsReplaceMode ? null : FighterSplit.CodeOf(TargetCharacter());
            if (code == null) return plan;
            if (!Object.ReferenceEquals(ownPlanOf, plan) || ownPlanFighter != code) { ownPlan = FighterSplit.For(plan, code); ownPlanOf = plan; ownPlanFighter = code; }
            return ownPlan;
        }
        // Of these ticks, those that go in for the fighter picked.
        private IEnumerable<string> TargetTicks(IEnumerable<string> ids)
        {
            string code = package == null || IsReplaceMode ? null : FighterSplit.CodeOf(TargetCharacter());
            List<ModComponent> layers = code == null ? null : ids.Select(id => package.Find(id)).Where(c => c != null).ToList();
            if (layers == null || FighterSplit.Others(layers, code) == null) return ids;
            var own = new HashSet<string>(FighterSplit.Layers(layers, code).Select(c => c.Id), StringComparer.OrdinalIgnoreCase);
            return ids.Where(own.Contains).ToList();
        }

        // The outfit each ticked fighter gets: the one with the same options is updated, else a new one under this name.
        private Dictionary<string, FighterTarget> FighterTargets()
        {
            var targets = new Dictionary<string, FighterTarget>(StringComparer.OrdinalIgnoreCase);
            AddonSplit split = package.MergedFrom == null ? null : LibraryAddons.Split(package, selectedOrder, false);
            foreach (string code in FighterSplit.Codes(plan))
            {
                string character = Characters.ByCode[code]; CompositionPlan own = FighterSplit.For(plan, code);
                var ids = new HashSet<string>(own.Layers.Select(c => c.Id), StringComparer.OrdinalIgnoreCase);
                InstalledOutfit same = ModSlots(character).FirstOrDefault(o => o.Enabled && o.SelectedIds != null && Composer.MatchesSavedSelection(SourcePackage, ids, o.SelectedIds, true));
                var target = new FighterTarget { Name = same != null ? same.Name : Untaken(outfitName.Text.Trim(), character), Replace = same != null };
                if (split != null)
                {
                    target.DropPartSources = split.Parts.Select(p => p.Key.SourcePath).ToList();
                    foreach (var part in split.Ticked)
                    {
                        List<ModComponent> layers = part.Value.Select(id => part.Key.Package.Find(id)).Where(c => c != null).ToList();
                        List<string> mine = FighterSplit.Others(layers, code) == null ? part.Value : FighterSplit.Layers(layers, code).Select(c => c.Id).ToList();
                        CompositionPlan files = Installer.SelectionFiles(part.Key.Package, mine);
                        HashSet<string> whose = Installer.FighterCodes(files);
                        if (files.Files.Count > 0 && (whose.Count == 0 || whose.Contains(code))) target.AddParts.Add(files);
                    }
                }
                targets[character] = target;
            }
            return targets;
        }
        private void InstallEveryFighter()
        {
            if (busy || ReviewPending || missingRestoredOptions.Count > 0 || plan == null || !plan.CanInstall || String.IsNullOrWhiteSpace(outfitName.Text)) return;
            CompositionPlan current = plan; string root = config.CostumeRoot, sevenZip = config.SevenZipPath;
            Dictionary<string, FighterTarget> targets = FighterTargets();
            FlashNeedsAtInstall();
            Work("Installing extra outfits…", delegate { return FighterInstall.Install(current, root, c => targets[c], sevenZip); }, delegate(FightersResult result)
            {
                string text = result.Text() + " · " + ReplacePlanner.N(result.FileCount, "file") + ". Restart SF6 to see changes.";
                RefreshInstalled((result.Failed.Count == 0 && !result.Cancelled ? "✓ " : "") + text);
            });
        }
        // The footer while All fighters is picked: "9 fighters · 634 MB", and how many of them have this outfit already.
        private string EveryFighterText()
        {
            List<FighterTarget> targets = FighterTargets().Values.ToList(); int updated = targets.Count(t => t.Replace);
            return Utilities.FriendlyBytes(plan.TotalBytes) + (updated == 0 ? "" : updated == targets.Count ? " · Already installed; Install updates them" : " · " + String.Format("{0} already installed; Install updates them", updated));
        }
    }
}
