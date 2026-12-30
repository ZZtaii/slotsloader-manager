using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 4 Dec 2026 (the user: "why the health section once you open is different in the library and it's different in the
    // install tab. Ideally, there should be consistency"). There were two windows: "Outfit health" for an extra outfit
    // (fixed size, a full-width Close) and "Health check" for a replacement (sized to its content, Close and Re-check),
    // and each wrote its own headings, for a mod in the Mod library and again for an installed one. Now all four are one
    // window, "Report · <mod>" (the user, same day: "name it Report instead"; the buttons that open it say Report and
    // show a clipboard with a tick): the same title, size rule and buttons, and the same order of parts:
    //   the state in one coloured line (Ready to install / Cannot install yet, Healthy / Healthy, with warnings /
    //   Problems found), one or two lines of facts, then Problems, Shared with other mods, Warnings, Fixed automatically,
    //   Notes and Details. A part with nothing in it is left out; long lists fold away behind "Show N more".
    internal sealed partial class MainForm
    {
        internal const string HealthProblems = "Problems", HealthShared = "Shared with other mods", HealthWarnings = "Warnings",
            HealthFixed = "Fixed automatically", HealthNotes = "Notes", HealthDetails = "Details";

        // Writes one report into the window's column.
        internal sealed class HealthWriter
        {
            private readonly FlowLayoutPanel body; private readonly Form report;
            internal const int Shown = 8;   // rows of a part before the rest fold away
            internal HealthWriter(Form report, FlowLayoutPanel body) { this.report = report; this.body = body; }
            internal void Line(string text, Color color, bool heading)
            {
                body.Controls.Add(new Label { UseMnemonic = false, Text = text ?? "", ForeColor = color, Font = heading ? Palette.Strong : Palette.Normal, AutoSize = true, MaximumSize = new Size(740, 0), Margin = new Padding(0, heading ? 12 : 2, 0, 4) });
            }
            // The coloured state line at the top.
            internal void State(string text, Color color) { Line(text, color, true); body.Controls[body.Controls.Count - 1].Margin = new Padding(0, 0, 0, 4); }
            internal void Fact(string text, bool first = false) { if (!String.IsNullOrWhiteSpace(text)) Line(text, first ? Palette.Text : Palette.Muted, false); }
            internal void Heading(string title, Color color) { Line(title, color, true); }
            // A part: its heading, then its rows (the first few, the rest folded).
            internal void Section(string title, Color heading, IEnumerable<string> rows, Color rowColor)
            {
                List<string> list = Clean(rows);
                if (list.Count == 0) return;
                Heading(title, heading); Rows(list, rowColor);
            }
            internal void Rows(IEnumerable<string> rows, Color color)
            {
                List<string> list = Clean(rows);
                int show = list.Count <= Shown + 1 ? list.Count : Shown;
                foreach (string row in list.Take(show)) Line(row, color, false);
                if (list.Count > show) Fold("Show " + (list.Count - show) + " more", list.Skip(show));
            }
            // A ▸ caption that opens its rows (one muted block).
            internal void Fold(string caption, IEnumerable<string> rows)
            {
                List<string> list = Clean(rows);
                if (list.Count == 0) return;
                Label contents = null; FlatButton toggle = null;
                toggle = Button("▸  " + caption, false, 680, delegate
                {
                    contents.Visible = !contents.Visible;
                    toggle.Text = (contents.Visible ? "▾  " : "▸  ") + caption;
                    toggle.AccessibleDescription = contents.Visible ? "Expanded" : "Collapsed";
                });
                toggle.TextAlign = ContentAlignment.MiddleLeft; toggle.AccessibleName = caption; toggle.AccessibleDescription = "Collapsed";
                toggle.Margin = new Padding(0, 2, 0, 4); toggle.Font = Palette.Small;
                body.Controls.Add(toggle);
                Line(String.Join(Environment.NewLine, list), Palette.Muted, false);
                contents = (Label)body.Controls[body.Controls.Count - 1]; contents.Visible = false; contents.Tag = Folded;
            }
            internal const string Folded = "folded";
            // A row that closes the report and shows the place to fix it.
            internal void Jump(string text, Action action)
            {
                FlatButton jump = Button(text + "  →", false, 680, delegate { report.Close(); action(); });
                jump.TextAlign = ContentAlignment.MiddleLeft; jump.Margin = new Padding(0, 2, 0, 4); jump.Font = Palette.Small;
                body.Controls.Add(jump);
            }
            private static List<string> Clean(IEnumerable<string> rows) { return (rows ?? new string[0]).Where(r => !String.IsNullOrWhiteSpace(r)).ToList(); }
        }

        // The window: sized to its content (long reports scroll), dark title bar, Close and Re-check.
        private Form CreateHealthWindow(string modName, Action<HealthWriter> render, Action recheck)
        {
            Form report = new Form();
            report.SuspendLayout();
            report.AutoScaleDimensions = new SizeF(96F, 96F); report.AutoScaleMode = AutoScaleMode.Dpi;
            report.Text = String.IsNullOrWhiteSpace(modName) ? "Report" : "Report · " + modName; report.ClientSize = new Size(820, 640); report.MinimumSize = new Size(600, 300); report.StartPosition = FormStartPosition.CenterParent;
            report.BackColor = Palette.Surface; report.ForeColor = Palette.Text; report.ShowInTaskbar = false; report.Padding = new Padding(20, 14, 20, 14);
            report.MinimizeBox = false; report.KeyPreview = true;
            report.KeyDown += delegate(object s, KeyEventArgs e) { if (e.KeyCode == Keys.Escape) report.Close(); };
            AppBranding.Apply(report);
            var body = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoScroll = true, FlowDirection = FlowDirection.TopDown, WrapContents = false };
            render(new HealthWriter(report, body));
            Action fit = delegate
            {
                int w = Math.Max(DpiMetrics.Px(report, 100), body.ClientSize.Width - DpiMetrics.Px(report, 28));
                foreach (Control c in body.Controls)
                {
                    if (c is FlatButton) { c.MaximumSize = Size.Empty; c.Width = w; c.Height = DpiMetrics.Px(report, 32); }
                    else c.MaximumSize = new Size(w, 0);
                }
            };
            body.Resize += delegate { fit(); };
            var actions = new FlowLayoutPanel { Dock = DockStyle.Bottom, Height = 46, FlowDirection = FlowDirection.RightToLeft, WrapContents = false, Padding = new Padding(0, 8, 0, 0) };
            FlatButton close = Button("Close", false, 110, delegate { report.Close(); });
            var buttons = new List<FlatButton> { close };
            // The check starts once this window has closed (a modal window closes after the click returns; a report that
            // opens at once would otherwise open over this one).
            if (recheck != null) buttons.Add(Button("Re-check", false, 110, delegate { report.Close(); BeginInvoke((MethodInvoker)delegate { recheck(); }); }));
            foreach (FlatButton b in buttons) { b.Height = 36; b.Margin = new Padding(8, 0, 0, 0); actions.Controls.Add(b); }
            report.CancelButton = close;
            report.Controls.Add(body); report.Controls.Add(actions); DarkTheme.Apply(report); report.ResumeLayout(true); report.PerformAutoScale();
            // Size to the content: no large empty area for short reports; long ones scroll.
            report.PerformLayout(); fit(); body.PerformLayout();
            int content = body.Controls.Cast<Control>().Where(c => !Equals(c.Tag, HealthWriter.Folded)).Select(c => c.Bottom + c.Margin.Bottom).DefaultIfEmpty(0).Max() - body.AutoScrollPosition.Y;   // folded rows start closed
            Rectangle area = Screen.FromControl(this).WorkingArea;
            int chrome = report.Height - report.ClientSize.Height;
            int wanted = report.Padding.Vertical + content + actions.Height + DpiMetrics.Px(report, 8);
            int height = Math.Max(DpiMetrics.Px(report, 260), Math.Min(wanted, area.Height * 85 / 100 - chrome));
            report.ClientSize = new Size(report.ClientSize.Width, height);
            report.Tag = wanted <= height ? "fits" : "scrolls";
            return report;
        }

        private static Color StateColor(int errors, int warnings) { return errors > 0 ? Palette.Red : warnings > 0 ? Palette.Accent : Palette.Green; }
        private static string StateText(int errors, int warnings) { return errors > 0 ? "Problems found" : warnings > 0 ? "Healthy, with warnings" : "Healthy"; }

        // ---- A replacement in the Mod library (before it is installed): ReplacePlanner.Check's result.
        private static void DrawReplacementPreview(ReplacePlan health, HealthWriter w)
        {
            w.State(health.CanInstall ? "Ready to install" : "Cannot install yet", health.CanInstall ? Palette.Green : Palette.Red);
            w.Fact("Replaces: " + (health.Affects.Count == 0 ? health.AffectsText : String.Join(", ", health.Affects)), true);
            // 1.8: only what is there, no counts of zero; and how it goes in (it was under INSTALL AS)
            w.Fact(String.Join(" · ", new[] { ReplacePlanner.N(health.Files.Count, "file"), Utilities.FriendlyBytes(health.Bytes),
                health.VanillaReplaced == 0 ? null : health.VanillaReplaced == 1 ? "1 replaces a game file" : String.Format("{0} replace game files", health.VanillaReplaced),
                health.NewFiles == 0 ? null : String.Format("{0} new", health.NewFiles), health.RootFiles == 0 ? null : String.Format("{0} in the game folder", health.RootFiles), health.Fixed == 0 ? null : String.Format("{0} auto-fixed", health.Fixed) }.Where(x => x != null)));
            if (health.Files.Count > health.RootFiles) w.Fact(ReplaceMethods.Label(health.Method));
            var conflictTexts = new HashSet<string>(health.ConflictList.Select(c => c.Text));
            w.Section(HealthProblems, Palette.Red, health.Items.Where(i => i.Level == "error").Select(i => i.Text), Palette.Red);
            List<ReplaceConflict> sharing = health.ConflictList.Where(c => c.Kind != "stack").ToList();   // 1.8: a mod without a shared file is no news
            if (sharing.Count > 0 || health.UnknownLoose.Count > 0)
            {
                w.Heading(HealthShared, Palette.Accent);
                foreach (ReplaceConflict c in sharing)
                {
                    w.Line(c.Text, Palette.Accent, false);
                    w.Fold(ReplacePlanner.N(c.SharedPaths.Count, "shared file"), c.SharedPaths.Select(path => path + "  →  " + (!c.Enabled ? "'" + c.ModName + "' is disabled" : c.NewWins ? "this install wins" : "'" + c.ModName + "' wins")));
                }
                if (health.ConflictList.Any(c => c.Shared > 0)) w.Line("A new install goes to the top of the list and wins shared files. Reorder with the arrows by its place on the Installed page, or uninstall the other mod with the inspector link.", Palette.Muted, false);
                if (health.UnknownLoose.Count > 0)
                {
                    w.Line(ReplacePlanner.N(health.UnknownLoose.Count, "file") + " already in the game folder, not installed by the Manager (backed up now, put back on uninstall):", Palette.Text, false);
                    w.Rows(health.UnknownLoose.Select(path => "   " + path), Palette.Muted);
                }
            }
            Func<string, bool, IEnumerable<string>> items = delegate(string level, bool skipLoose)
            {
                return health.Items.Where(i => i.Level == level && !conflictTexts.Contains(i.Text) && !(skipLoose && health.UnknownLoose.Count > 0 && i.Text.Contains("not installed by the Manager"))).Select(i => i.Text);
            };
            w.Section(HealthWarnings, Palette.Accent, items("warn", false), Palette.Accent);
            w.Section(HealthFixed, Palette.Green, items("fix", false), Palette.Green);
            w.Section(HealthNotes, Palette.Text, items("info", true), Palette.Muted);
            var fixedFiles = health.Files.Where(f => f.Fixes.Count > 0).ToList();
            bool pak = health.Method == ReplaceMethods.Pak && health.InvalidationPreview.Count > 0;
            if (fixedFiles.Count > 0 || pak)
            {
                w.Heading(HealthDetails, Palette.Text);
                // Files with the same fix share one block: the fix once, then the files by folder.
                if (fixedFiles.Count > 0)
                    w.Fold("Per-file fixes · " + ReplacePlanner.N(fixedFiles.Count, "file"), fixedFiles.Take(200).GroupBy(f => String.Join("; ", f.Fixes.Select(x => x.Message))).Select(same =>
                        same.Key + Environment.NewLine + String.Join(Environment.NewLine, same.GroupBy(f => f.Path.Substring(0, f.Path.LastIndexOf('/') + 1)).Select(dir => "   " + dir.Key + String.Join(", ", dir.Select(f => f.Path.Substring(dir.Key.Length)))))));
                if (pak) w.Fold("PAK entries to invalidate · " + health.InvalidationPreview.Count, health.InvalidationPreview.Take(200));
            }
        }

        // ---- An installed replacement or tool mod: ReplaceEngine.CheckInstalledFiles' rows.
        private Form CreateInstalledReplacementHealth(GameModRow row, List<HealthItem> items)
        {
            return CreateHealthWindow(row.Name, w => DrawInstalledReplacement(row, items, w), delegate { InspectOrToggleInstalled(); });
        }
        private static void DrawInstalledReplacement(GameModRow row, List<HealthItem> items, HealthWriter w)
        {
            HealthItem head = items.FirstOrDefault(i => i.Level == "good" || i.Level == "heading");
            List<HealthItem> rest = items.Where(i => i != head).ToList();
            Func<Func<HealthItem, bool>, IEnumerable<string>> texts = delegate(Func<HealthItem, bool> which) { return rest.Where(which).Select(i => i.Text); };
            int errors = rest.Count(i => i.Level == "error"), warnings = rest.Count(i => i.Level == "warn");
            w.State(StateText(errors, warnings), StateColor(errors, warnings));
            ReplaceMod m = row.Mod;
            if (m != null && !String.IsNullOrEmpty(m.Affects) && row.Kind != "Tool") w.Fact("Replaces: " + m.Affects, true);
            if (head != null) w.Fact(head.Text);
            w.Section(HealthProblems, Palette.Red, texts(i => i.Level == "error"), Palette.Red);
            w.Section(HealthShared, Palette.Accent, texts(i => i.Level == "info" && i.Text.StartsWith("Supplied by ", StringComparison.Ordinal)), Palette.Muted);
            w.Section(HealthWarnings, Palette.Accent, texts(i => i.Level == "warn"), Palette.Accent);
            w.Section(HealthFixed, Palette.Green, texts(i => i.Level == "fix" || (i.Level == "info" && i.Text.StartsWith("Patched at install", StringComparison.Ordinal))), Palette.Green);
            w.Section(HealthNotes, Palette.Text, texts(i => i.Level != "error" && i.Level != "warn" && i.Level != "fix" && !i.Text.StartsWith("Supplied by ", StringComparison.Ordinal) && !i.Text.StartsWith("Patched at install", StringComparison.Ordinal)), Palette.Muted);
        }

        // ---- An extra outfit in the Mod library: the selection's plan and, once it can install, OutfitPatchReport.Preview.
        private Form CreateOutfitHealthReport(OutfitPatchReport health)
        {
            CompositionPlan shown = plan;
            return CreateHealthWindow(shown.Package == null ? "" : shown.Package.Name, w => DrawOutfitPreview(shown, health, w), delegate { ShowCompositionReport(); });
        }
        private void DrawOutfitPreview(CompositionPlan selection, OutfitPatchReport health, HealthWriter w)
        {
            bool incomplete = health != null && health.Errors.Count > 0;
            // Nothing ticked (no errors, no files) still says what to do, as the old report did.
            if (!selection.CanInstall && selection.Errors.Count == 0) w.State("Complete your selection", Palette.Accent);
            else w.State(!selection.CanInstall ? "Cannot install yet" : incomplete ? "Compatibility check incomplete" : "Ready to install", !selection.CanInstall ? Palette.Red : incomplete ? Palette.Accent : Palette.Green);
            w.Fact(ReplacePlanner.N(selection.Files.Count, "file") + " · " + Utilities.FriendlyBytes(selection.TotalBytes) + (selection.Overrides.Count == 0 ? "" : " · " + ReplacePlanner.N(selection.Overrides.Count, "override")), true);
            string counts = health == null ? "" : String.Join(" · ", new[] { PatchCounts(health, false), health.Warnings.Count == 0 ? "" : ReplacePlanner.N(health.Warnings.Count, "warning"), health.Errors.Count == 0 ? "" : ReplacePlanner.N(health.Errors.Count, "error") }.Where(x => x.Length > 0));   // 1.8: no counts of zero
            if (counts.Length > 0) w.Fact(counts);
            if (selection.Errors.Count > 0 || incomplete)
            {
                w.Heading(HealthProblems, Palette.Red);
                foreach (string error in selection.Errors)
                {
                    string issue = error;
                    w.Jump(issue, delegate
                    {
                        OptionNode node = componentNodes.Values.FirstOrDefault(n => issue.IndexOf(((ModComponent)n.Tag).Name, StringComparison.OrdinalIgnoreCase) >= 0);
                        ShowDetailTab(false); if (node != null) { node.Expand(); node.EnsureVisible(); componentTree.SelectedNode = node; componentTree.Focus(); }
                    });
                }
                if (health != null) w.Rows(health.Errors, Palette.Red);
            }
            w.Section(HealthWarnings, Palette.Accent, selection.Unfit.Concat(health == null ? new List<string>() : health.Warnings).ToList(), Palette.Accent);
            if (health != null) PatchFolds(health, false, w);
            w.Section(HealthNotes, Palette.Text, selection.Warnings, Palette.Muted);
            bool named = selection.Layers.Count == 1 && (selection.Package == null || !String.Equals(selection.Layers[0].Name, selection.Package.Name, StringComparison.OrdinalIgnoreCase));   // 1.8: not the mod's own name again
            bool details = named || selection.Layers.Count > 1 || (health != null && (health.Unchanged.Count > 0 || health.Other.Count > 0));
            if (!details) return;
            w.Heading(HealthDetails, Palette.Text);
            if (named) w.Line("Selected option · " + selection.Layers[0].Name, Palette.Muted, false);
            if (selection.Layers.Count > 1) w.Fold("Option order · " + ReplacePlanner.N(selection.Layers.Count, "option"), selection.Layers.Select((layer, i) => (i + 1) + ".  " + layer.Name));
            if (selection.Overrides.Count > 0) w.Fold(ReplacePlanner.N(selection.Overrides.Count, "override") + " · later option wins", selection.Overrides.Select(o => o.Path + " · " + o.Previous + " → " + o.Winner));
            if (health != null) FileFolds(health, w);
        }

        // ---- An installed extra outfit: Installer.CheckInstalledHealth (the files against the install record).
        private Form CreateInstalledOutfitHealth(InstalledOutfit installed, OutfitPatchReport health)
        {
            return CreateHealthWindow(installed.Name, w => DrawInstalledOutfit(installed, health, w), delegate { InspectOrToggleInstalled(); });
        }
        private static void DrawInstalledOutfit(InstalledOutfit installed, OutfitPatchReport health, HealthWriter w)
        {
            w.State(StateText(health.Errors.Count, health.Warnings.Count), StateColor(health.Errors.Count, health.Warnings.Count));
            w.Fact(health.Integrity, true);
            if (!String.IsNullOrEmpty(installed.LoaderStatus))
                w.Fact("Slotsloader · " + installed.LoaderStatus + (String.IsNullOrEmpty(installed.LoaderOutfitName) ? "" : " · " + ShortSlots(installed.LoaderOutfitName)) + (String.IsNullOrEmpty(installed.LoaderGenerated) ? "" : " (" + installed.LoaderGenerated + ")"));
            string patched = String.Join(" · ", new[] { PatchCounts(health, true), health.Applied.Count > 0 ? String.Format("{0} already patched", health.Applied.Count) : "" }.Where(x => x.Length > 0));
            if (patched.Length > 0) w.Fact(patched);
            w.Section(HealthProblems, Palette.Red, health.Errors, Palette.Red);
            w.Section(HealthWarnings, Palette.Accent, health.Warnings, Palette.Accent);
            PatchFolds(health, true, w);
            if (health.Unchanged.Count > 0 || health.Other.Count > 0) { w.Heading(HealthDetails, Palette.Text); FileFolds(health, w); }
        }

        // "3 files to patch" (Mod library) or "3 files patched by Slotsloader · 1 file fixed by Reinstall" (installed: the
        // loader applies them when it builds the slot; only swatches and, 7 Dec 2026, materials wait for a reinstall).
        internal static bool ManagerPatch(string kind) { return kind == "swatch" || kind == "material"; }   // repaired by the Manager's install (FixSwatches, FixMaterials), not by the loader
        internal static string PatchCounts(OutfitPatchReport health, bool installed)
        {
            int files = health.Patches.Select(p => p.Path).Distinct(StringComparer.OrdinalIgnoreCase).Count();
            int onReinstall = health.Patches.Where(p => ManagerPatch(p.Kind)).Select(p => p.Path).Distinct(StringComparer.OrdinalIgnoreCase).Count();
            if (files == 0) return "";   // 1.8
            return !installed ? ReplacePlanner.N(files, "file") + " to patch"
                : (files > onReinstall ? ReplacePlanner.N(files - onReinstall, "file") + " patched by Slotsloader" : "") + (onReinstall > 0 ? (files > onReinstall ? " · " : "") + ReplacePlanner.N(onReinstall, "file") + " fixed by Reinstall" : "");
        }
        // Fixed automatically: one fold per kind of patch, and the swatch files a reinstall already rebuilt.
        private static void PatchFolds(OutfitPatchReport health, bool installed, HealthWriter w)
        {
            if (health.Patches.Count == 0 && health.Applied.Count == 0) return;
            w.Heading(HealthFixed, Palette.Green);
            foreach (var group in health.Patches.GroupBy(p => p.Kind).OrderByDescending(g => g.Count()).ThenBy(g => g.Key, StringComparer.Ordinal))
            {
                int count = group.Select(p => p.Path).Distinct(StringComparer.OrdinalIgnoreCase).Count();
                string caption;
                switch (group.Key)
                {
                    case "crc": caption = ReplacePlanner.N(count, "colour file") + " · " + ReplacePlanner.N(group.Sum(p => p.Count), "outdated signature"); break;
                    case "layout": caption = "2023 colour layout · " + ReplacePlanner.N(count, "file"); break;
                    case "swatch": caption = "Select-screen swatches · " + ReplacePlanner.N(count, "file"); break;
                    case "mip": caption = "Texture pitch repair · " + ReplacePlanner.N(count, "file"); break;
                    case "suffix": caption = "Texture filename update · " + ReplacePlanner.N(count, "file"); break;
                    case "swap-scene": caption = "Character-swap scenes · " + ReplacePlanner.N(count, "file"); break;
                    case "swap-user": caption = "Character-swap resources · " + ReplacePlanner.N(count, "file"); break;
                    case "material": caption = "Material layout · " + ReplacePlanner.N(count, "file"); break;   // 7 Dec 2026 (MaterialUpdate.cs)
                    default: caption = "Compatibility repair · " + ReplacePlanner.N(count, "file"); break;
                }
                caption += ManagerPatch(group.Key) ? (installed ? " · on reinstall" : " · on install") : " · on slot build";
                w.Fold(caption, group.OrderBy(p => p.Path, StringComparer.OrdinalIgnoreCase).Select(p => p.Path + " · " + p.Description));
            }
            // 7 Dec 2026: Applied also lists repaired materials (Installer.CheckInstalledHealth)
            if (health.Applied.Count > 0) w.Fold("Installed patches · " + ReplacePlanner.N(health.Applied.Count, health.Applied.All(a => a.EndsWith("select-screen colours.", StringComparison.Ordinal)) ? "rebuilt swatch file" : "rebuilt file"), health.Applied);
        }
        private static void FileFolds(OutfitPatchReport health, HealthWriter w)
        {
            if (health.Unchanged.Count > 0) w.Fold("No patch identified · " + ReplacePlanner.N(health.Unchanged.Count, "file"), health.Unchanged.OrderBy(p => p, StringComparer.OrdinalIgnoreCase));
            if (health.Other.Count > 0) w.Fold("Outside compatibility checks · " + ReplacePlanner.N(health.Other.Count, "file"), health.Other.OrderBy(p => p, StringComparer.OrdinalIgnoreCase));
        }
    }
}
