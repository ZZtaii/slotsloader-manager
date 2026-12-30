using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.0.6 (the user): the row under the library search. "Deep search" lets name words match a bundle's option
    // folders and option names; Name · File switches the list between each mod's own name (modinfo.ini) and its
    // file name (Ctrl+Shift+N). Both are remembered in view-settings.json. Filter and search changes scroll the
    // list back to the top.
    internal sealed partial class MainForm
    {
        internal static readonly string[] LibraryNameModes = { "Name", "File" };
        private bool libraryFileNames = true;
        private SegmentedChoice libraryNameChoice;
        private DeepSearchCheckBox deepSearch;
        private bool libraryToTop;
        private int quietFilters;   // > 0 while the app itself changes the Filters panel (refresh, restore): no scroll

        internal bool LibraryFileNames { get { return libraryFileNames; } }
        internal bool DeepSearchOn { get { return deepSearch != null && deepSearch.Checked; } }

        private Panel BuildSearchOptions(Panel page)
        {
            var row = new Panel { Dock = DockStyle.Fill, Margin = new Padding(0, 0, 0, Rhythm.Related), Padding = Padding.Empty, Name = "searchOptions" };
            deepSearch = new DeepSearchCheckBox { Text = "Deep search", Dock = DockStyle.Left, AutoSize = true, ForeColor = Palette.Muted, Font = Palette.Small, Name = "deepSearch", AccessibleName = "Deep search: also match option folders and option names", Padding = Padding.Empty, Margin = Padding.Empty };
            deepSearch.CheckedChanged += delegate { libraryToTop = true; searchTimer.Stop(); ApplyFilters(); QueueViewSave(); };
            libraryNameChoice = new SegmentedChoice(LibraryNameModes) { Dock = DockStyle.Right, Width = 112, Name = "libraryNames", AccessibleName = "Show mod names or file names", CheckMark = false };
            libraryNameChoice.Descriptions[0] = "The name in the mod's modinfo.ini (the file name when it has none)";
            libraryNameChoice.Descriptions[1] = "The archive or folder name. Shortcut: " + Shortcuts.Display(ShortcutAction.ToggleNames);
            libraryNameChoice.SelectedIndex = libraryFileNames ? 1 : 0;
            libraryNameChoice.SelectionChanged += delegate { SetLibraryFileNames(libraryNameChoice.SelectedIndex == 1, true); };
            row.Controls.Add(deepSearch); row.Controls.Add(libraryNameChoice);
            // A narrow list gives the switch what the check box leaves (never under it).
            Action fit = delegate
            {
                int room = row.ClientSize.Width - deepSearch.PreferredSize.Width - Px(6);
                // 1.3: as wide as the translated words need ("Nombre", "Archivo"), still never under the check box.
                int full = Lang.IsEnglish ? Px(112) : Math.Max(Px(112), LibraryNameModes.Max(m => TextRenderer.MeasureText(m, libraryNameChoice.Font).Width + Px(18)) * LibraryNameModes.Length);
                int width = Math.Max(Px(72), Math.Min(full, room)); if (libraryNameChoice.Width != width) libraryNameChoice.Width = width;
            };
            row.Resize += delegate { fit(); }; dpiLayouts.Add(fit);
            return row;
        }

        // Name shown for a library row (and used for its type-ahead and A–Z ties).
        internal string LibraryRowName(LibraryEntry entry) { return entry == null ? "" : entry.Recipe != null ? entry.Recipe.Name : entry.ShownName(libraryFileNames); }   // a recipe has no file name

        internal void SetLibraryFileNames(bool fileNames, bool save)
        {
            if (libraryNameChoice != null && libraryNameChoice.SelectedIndex != (fileNames ? 1 : 0)) libraryNameChoice.SelectedIndex = fileNames ? 1 : 0;
            if (libraryFileNames == fileNames) return;
            libraryFileNames = fileNames;
            if (modList != null)
            {
                bool previous = selectingMod; selectingMod = true;
                modList.BeginUpdate();
                try { foreach (ListViewItem item in modList.Items) { string name = LibraryRowName(item.Tag as LibraryEntry); if (item.Text != name) item.Text = name; } }
                finally { modList.EndUpdate(); selectingMod = previous; }
                searchTimer.Stop(); ApplyFilters();   // ties sort by the shown name
                modList.Invalidate();
            }
            if (save) QueueViewSave();
        }

        private void RestoreLibraryView(ViewPreferences saved)
        {
            SetLibraryFileNames(!String.Equals(saved == null ? null : saved.LibraryNames, "name", StringComparison.OrdinalIgnoreCase), false);
            if (deepSearch != null) deepSearch.Checked = saved != null && saved.DeepSearch;
            SetHideAddons(saved == null || saved.HideAddons, false);   // on by default
            SetAddonMode(saved != null && saved.AddonMode, false);   // 3 Dec 2026: off by default
            oneOutfitWay = saved != null && saved.InstallWay == "one"; UpdateAllVariants();   // 3 Dec 2026: the split button's last way
        }

        // 26 Nov 2026 (the user: "hide the addons from view via a settings ... we can already open as folder the addons
        // anyway"): Settings > Mod libraries > Hide add-ons. Takes effect at once and is kept in view-settings.json.
        private bool hideAddonRows = true;   // on by default (the user); RestoreLibraryView applies the saved choice
        private int hiddenAddonCount;
        private CheckBox settingsHideAddons;
        internal bool HideAddonsOn { get { return hideAddonRows; } }
        internal void SetHideAddons(bool hide, bool save)
        {
            if (settingsHideAddons != null && settingsHideAddons.Checked != hide) settingsHideAddons.Checked = hide;
            if (hideAddonRows == hide) return;
            hideAddonRows = hide;
            if (!hide) hiddenAddonCount = 0;
            if (modList != null) { searchTimer.Stop(); ApplyFilters(); }
            if (save) QueueViewSave();
        }

        // The search box's query with the Deep search choice.
        private LibrarySearch.Query LibraryQuery() { return LibrarySearch.Parse(search.Text, SearchCharacterTerm, DeepSearchOn); }

        // Called by ApplyFilters after the rows are in place: a search or filter change shows the first match.
        private void ScrollLibraryToTopIfAsked()
        {
            if (!libraryToTop) return;
            libraryToTop = false;
            if (modList != null && modList.Items.Count > 0) { modList.EnsureVisible(0); try { modList.TopItem = modList.Items[0]; } catch (NullReferenceException) { } }
        }
    }
    internal sealed class DeepSearchCheckBox : CheckBox
    {
        internal DeepSearchCheckBox()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
        }

        // It looks the same under the mouse, but a check box asks for a repaint when the mouse comes and goes.
        protected override void OnMouseEnter(EventArgs e) { bool due = HoverPaint.Before(this); base.OnMouseEnter(e); HoverPaint.After(this, due); }
        protected override void OnMouseLeave(EventArgs e) { bool due = HoverPaint.Before(this); base.OnMouseLeave(e); HoverPaint.After(this, due); }
        protected override void OnPaint(PaintEventArgs e)
        {
            if (SystemInformation.HighContrast) { base.OnPaint(e); return; }
            // ButtonBase can skip the background pass when the checkbox paints itself.
            e.Graphics.Clear(Parent == null ? BackColor : Parent.BackColor);
            int size = DpiMetrics.Px(this, 13), gap = DpiMetrics.Px(this, 4), y = (Height - size) / 2;
            var box = new RectangleF(0.5f, y + 0.5f, size - 1, size - 1);
            Glyphs.FillRounded(e.Graphics, Checked ? Palette.Selected : BackColor, box, DpiMetrics.Px(this, 2));
            Glyphs.DrawRounded(e.Graphics, Enabled ? Palette.Muted : Palette.Border, DpiMetrics.Px(this, 1), box, DpiMetrics.Px(this, 2));
            if (Checked)
            {
                var smoothing = e.Graphics.SmoothingMode;
                e.Graphics.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
                using (var pen = new Pen(Enabled ? Palette.Text : Palette.Muted, 1.4f * size / 13f))
                    e.Graphics.DrawLines(pen, new[] { new PointF(size * .23f, y + size * .51f),
                        new PointF(size * .44f, y + size * .71f), new PointF(size * .79f, y + size * .29f) });
                e.Graphics.SmoothingMode = smoothing;
            }
            var label = new Rectangle(size + gap, 0, Math.Max(0, Width - size - gap), Height);
            TextRenderer.DrawText(e.Graphics, Text, Font, label, Enabled ? ForeColor : SystemColors.GrayText,
                TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);
            if (Focused && ShowFocusCues) ControlPaint.DrawFocusRectangle(e.Graphics, label, ForeColor, BackColor);
        }
    }
}
