using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: a line of the preset windows' lists: a heading, or a mod with a short note on the right.
    internal sealed class PresetRow { internal bool Header, Ticked; internal string Text = "", Note = ""; internal Color? Mark; internal object Tag; }

    // The list of the preset windows (contents, the switch, add mods). Removable: a × per row; Ticks: a box per row.
    internal static class PresetRows
    {
        internal const int RowHeight = 28;
        private const TextFormatFlags One = TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine;
        internal static BufferedModList Create(string name, bool ticks, Func<bool> removable)
        {
            var images = new ImageList { ImageSize = new Size(1, RowHeight), ColorDepth = ColorDepth.Depth32Bit }; images.Images.Add(new Bitmap(1, RowHeight));
            var list = new BufferedModList { Dock = DockStyle.Fill, LogicalRowHeight = RowHeight, RepaintAfterScroll = true, BackColor = Palette.Surface, ForeColor = Palette.Text, Font = Palette.Small, BorderStyle = BorderStyle.None, View = View.Details, HeaderStyle = ColumnHeaderStyle.None,
                FullRowSelect = true, HideSelection = false, MultiSelect = !ticks, OwnerDraw = true, SmallImageList = images, Margin = Padding.Empty, AccessibleName = name };
            list.Columns.Add(Lang.T(name), 300);
            list.DrawItem += delegate(object s, DrawListViewItemEventArgs e) { if (list.View != View.Details) e.DrawDefault = true; };
            list.DrawSubItem += delegate(object s, DrawListViewSubItemEventArgs e) { Draw(list, e, ticks, removable != null && removable()); };
            list.Resize += delegate { Fit(list); };
            list.Disposed += delegate { images.Dispose(); };
            return list;
        }
        internal static void Fit(BufferedModList list)
        {
            if (list.SmallImageList == null || list.IsDisposed) return;
            var size = new Size(DpiMetrics.Px(list, 1), DpiMetrics.Px(list, RowHeight));
            if (list.SmallImageList.ImageSize != size) list.SmallImageList.ImageSize = size;
            list.FitSingleColumn(true);
        }
        internal static void Fill(BufferedModList list, IEnumerable<PresetRow> rows)
        {
            int top = list.IsHandleCreated && list.TopItem != null ? list.TopItem.Index : 0;
            list.BeginUpdate();
            try { list.Items.Clear(); list.Items.AddRange(rows.Select(r => new ListViewItem(r.Text) { Tag = r }).ToArray()); }
            finally { list.EndUpdate(); }
            Fit(list);
            if (top > 0 && list.Items.Count > 0) { list.EnsureVisible(list.Items.Count - 1); list.EnsureVisible(Math.Min(top, list.Items.Count - 1)); }
        }
        internal static PresetRow Of(ListViewItem item) { return item == null ? null : item.Tag as PresetRow; }
        internal static List<PresetRow> Selected(ListView list) { return list.SelectedItems.Cast<ListViewItem>().Select(Of).Where(r => r != null && !r.Header).ToList(); }
        internal static Rectangle CrossBounds(ListView list, Rectangle row) { int w = DpiMetrics.Px(list, 30); return new Rectangle(row.Right - w, row.Top, w, row.Height); }
        private static void Draw(BufferedModList list, DrawListViewSubItemEventArgs e, bool ticks, bool removable)
        {
            PresetRow row = Of(e.Item); if (row == null) return;
            Graphics g = e.Graphics; Rectangle b = e.Bounds; Func<int, int> px = v => DpiMetrics.Px(list, v);
            using (var fill = new SolidBrush(e.Item.Selected && !row.Header ? Palette.Selected : Palette.Surface)) g.FillRectangle(fill, b);
            int left = b.Left + px(10), right = b.Right - px(10);
            if (row.Header)
            {
                TextRenderer.DrawText(g, row.Text, Palette.Small, new Rectangle(left, b.Top, Math.Max(1, right - left), b.Height), row.Mark ?? Palette.Muted, One);
                using (var line = new Pen(Palette.Border)) g.DrawLine(line, left, b.Bottom - 1, right, b.Bottom - 1);
                return;
            }
            if (ticks)
            {
                // The recipe list's tick box.
                var box = new RectangleF(left, b.Top + (b.Height - px(15)) / 2F, px(15), px(15)); float w = Math.Max(1, px(1)); SmoothingMode smoothing = g.SmoothingMode; g.SmoothingMode = SmoothingMode.AntiAlias;
                Glyphs.FillRounded(g, row.Ticked ? Palette.Accent : Palette.Muted, box, px(3));
                if (!row.Ticked) Glyphs.FillRounded(g, e.Item.Selected ? Palette.Selected : Palette.Surface, RectangleF.Inflate(box, -w, -w), px(2));
                else using (var tick = new Pen(Palette.Background, Math.Max(1.5F, px(2))) { StartCap = LineCap.Round, EndCap = LineCap.Round, LineJoin = LineJoin.Round })
                    g.DrawLines(tick, new[] { new PointF(box.Left + box.Width * .24F, box.Top + box.Height * .52F), new PointF(box.Left + box.Width * .43F, box.Top + box.Height * .7F), new PointF(box.Left + box.Width * .77F, box.Top + box.Height * .3F) });
                g.SmoothingMode = smoothing;
                left = (int)box.Right + px(10);
            }
            else left += px(8);
            if (removable) { TextRenderer.DrawText(g, "×", Palette.Normal, CrossBounds(list, b), e.Item.Selected ? Palette.Text : Palette.Muted, One | TextFormatFlags.HorizontalCenter); right = CrossBounds(list, b).Left; }
            if (row.Note.Length > 0)
            {
                string note = row.Note; int most = Math.Max(1, (right - left) / 2);
                int width = Math.Min(most, TextRenderer.MeasureText(g, note, Palette.Small, new Size(Int32.MaxValue, b.Height), One).Width);
                TextRenderer.DrawText(g, note, Palette.Small, new Rectangle(right - width, b.Top, width, b.Height), Palette.Muted, One | TextFormatFlags.Right);
                right -= width + px(10);
            }
            TextRenderer.DrawText(g, row.Text, Palette.Small, new Rectangle(left, b.Top, Math.Max(1, right - left), b.Height), Palette.Text, One);
        }
        // As wide as its label needs (translations are longer), never under `least` logical pixels.
        internal static void FitButton(FlatButton b, int least)
        {
            using (Graphics g = b.CreateGraphics()) b.Width = Math.Max(DpiMetrics.Px(b, least), TextRenderer.MeasureText(g, b.Text, b.Font, new Size(Int32.MaxValue, Int32.MaxValue), TextFormatFlags.SingleLine | TextFormatFlags.NoPrefix).Width + DpiMetrics.Px(b, 24));
        }
        internal static void Frame(Form form, string name, string title, Size client)
        {
            form.AutoScaleDimensions = new SizeF(96F, 96F); form.AutoScaleMode = AutoScaleMode.Dpi;
            form.Name = name; form.Text = title; form.ClientSize = client; form.StartPosition = FormStartPosition.CenterParent; form.ShowInTaskbar = false; form.MinimizeBox = false;
            form.BackColor = Palette.Background; form.ForeColor = Palette.Text; form.Font = Palette.Normal; form.Padding = new Padding(18, 14, 18, 14);
            AppBranding.Apply(form);
        }
        internal static void Least(Form form, int width, int height)
        {
            Size frame = form.Size - form.ClientSize; Rectangle area = Screen.FromControl(form).WorkingArea;
            form.MinimumSize = new Size(Math.Min(DpiMetrics.Px(form, width) + frame.Width, area.Width), Math.Min(DpiMetrics.Px(form, height) + frame.Height, area.Height));
        }
        // OK and Cancel at the bottom right, `left` in the space beside them.
        internal static FlatButton Footer(Form form, string ok, Control left)
        {
            var footer = new Panel { Dock = DockStyle.Bottom, Height = 46, Padding = new Padding(0, 14, 0, 0) };
            var apply = new FlatButton(ok, true) { Dock = DockStyle.Right, Width = 100, Font = Palette.Small, AccessibleName = ok };
            var cancel = new FlatButton("Cancel", false) { Dock = DockStyle.Right, Width = 90, Font = Palette.Small };
            apply.Click += delegate { form.DialogResult = DialogResult.OK; form.Close(); }; cancel.Click += delegate { form.DialogResult = DialogResult.Cancel; form.Close(); };
            footer.Controls.Add(left ?? new Panel { Dock = DockStyle.Fill }); footer.Controls.Add(cancel); footer.Controls.Add(new Panel { Dock = DockStyle.Right, Width = 8 }); footer.Controls.Add(apply);
            form.CancelButton = cancel; form.Controls.Add(footer);
            form.Shown += delegate { FitButton(apply, 100); FitButton(cancel, 90); };
            return apply;
        }
    }

    // 1.8: what a switch will do, before it does it. The tick turns tool mods the preset lacks off as well.
    internal sealed class PresetSwitchForm : Form
    {
        private readonly PresetSwitchPlan plan;
        private readonly BufferedModList list;
        private readonly CheckBox tools;
        private readonly FlatButton apply;
        internal bool ToolsOff { get { return tools.Checked; } set { tools.Checked = value; } }
        internal BufferedModList ListForTest { get { return list; } }
        internal bool CanApply { get { return apply.Enabled; } }

        internal PresetSwitchForm(PresetSwitchPlan plan)
        {
            this.plan = plan; SuspendLayout();
            PresetRows.Frame(this, "presetSwitchForm", String.Format("Switch to “{0}”", plan.Name), new Size(520, 400));
            list = PresetRows.Create("What changes", false, null);
            tools = new CheckBox { Dock = DockStyle.Bottom, Height = 30, ForeColor = Palette.Text, Font = Palette.Small, Padding = new Padding(2, 6, 0, 0), Visible = plan.ToolsOn.Count > 0, AutoEllipsis = true,
                Text = plan.ToolsOn.Count == 1 ? "Also turn off 1 tool mod that isn't in it" : String.Format("Also turn off {0} tool mods that aren't in it", plan.ToolsOn.Count) };
            tools.CheckedChanged += delegate { FillRows(); };
            Controls.Add(list);
            Controls.Add(tools);
            apply = PresetRows.Footer(this, "Switch", null);
            DarkTheme.Apply(this); ResumeLayout(true); PerformAutoScale(); RememberedSize.Attach(this, new Size(400, 300));
            FillRows(); Shown += delegate { PresetRows.Fit(list); ActiveControl = apply; };
        }
        private void FillRows()
        {
            var rows = new List<PresetRow>(); bool off = tools.Checked;
            Action<string, IEnumerable<SwitchLine>, bool> group = delegate(string title, IEnumerable<SwitchLine> lines, bool warn)
            {
                List<SwitchLine> all = lines.ToList(); if (all.Count == 0) return;
                rows.Add(new PresetRow { Header = true, Text = String.Format(title, all.Count), Mark = warn ? Palette.Accent : (Color?)null });
                rows.AddRange(all.Select(l => new PresetRow { Text = l.Name, Note = l.Why }));
            };
            group("Not available ({0})", plan.Missing, true);
            group("Turns on ({0})", plan.TurnsOn, false);
            group("Installs ({0})", plan.Installs, false);
            group("Turns off ({0})", off ? plan.TurnsOff.Concat(plan.ToolsOn.Select(t => new SwitchLine { Name = t.Name })) : plan.TurnsOff, false);
            group("Stays on ({0})", off ? plan.StaysOn : plan.StaysOn.Concat(plan.ToolsOn), false);
            if (plan.Reorders) rows.Add(new PresetRow { Header = true, Text = "The load order becomes the preset's." });
            PresetRows.Fill(list, rows);
            apply.Enabled = plan.Changes || (off && plan.ToolsOn.Count > 0);
        }
    }

    // 1.8: installed mods, on or off, that a preset doesn't have yet.
    internal sealed class PresetAddForm : Form
    {
        private readonly List<PresetRow> outfits, mods;
        private readonly BufferedModList list;
        private readonly PaddedTextField search;
        private readonly FlatButton add;
        internal BufferedModList ListForTest { get { return list; } }
        internal PaddedTextField SearchForTest { get { return search; } }
        internal List<InstalledOutfit> Outfits { get { return outfits.Where(r => r.Ticked).Select(r => (InstalledOutfit)r.Tag).ToList(); } }
        internal List<string> Mods { get { return mods.Where(r => r.Ticked).Select(r => ((ReplaceMod)r.Tag).Id).ToList(); } }

        internal PresetAddForm(string preset, List<InstalledOutfit> outfits, List<ReplaceMod> mods)
        {
            Func<bool, string, string> note = (on, text) => on ? text : text.Length == 0 ? "Disabled" : text + " · " + Lang.T("Disabled");
            this.outfits = outfits.Select(o => new PresetRow { Text = o.Name, Note = note(o.Enabled, o.Character), Tag = o }).ToList();
            this.mods = mods.Select(m => new PresetRow { Text = m.Name, Note = note(m.Enabled, ""), Tag = m }).ToList();
            SuspendLayout();
            PresetRows.Frame(this, "presetAddForm", String.Format("Add mods to “{0}”", preset), new Size(520, 520));
            list = PresetRows.Create("Installed mods", true, null);
            var top = new Panel { Dock = DockStyle.Top, Height = 42, Padding = new Padding(0, 0, 0, 10) };
            search = new PaddedTextField { Dock = DockStyle.Fill, PlaceholderText = "Search installed mods", AccessibleName = "Search installed mods" };
            top.Controls.Add(search); SearchClear.Attach(search, null);
            Controls.Add(list); Controls.Add(top);
            add = PresetRows.Footer(this, "Add", null);
            search.TextChanged += delegate { FillRows(); };
            list.MouseDown += delegate(object s, MouseEventArgs e) { if (e.Button == MouseButtons.Left) Toggle(list.GetItemAt(e.X, e.Y)); };
            list.KeyDown += delegate(object s, KeyEventArgs e) { if (e.KeyCode == Keys.Space) { e.Handled = e.SuppressKeyPress = true; Toggle(list.FocusedItem); } };
            DarkTheme.Apply(this); ResumeLayout(true); PerformAutoScale(); RememberedSize.Attach(this, new Size(400, 320));
            FillRows(); Shown += delegate { search.LayoutEditor(); PresetRows.Fit(list); list.Focus(); };
        }
        internal void Toggle(ListViewItem item)
        {
            PresetRow row = PresetRows.Of(item); if (row == null || row.Header) return;
            row.Ticked = !row.Ticked; list.Invalidate(); UpdateAdd();
        }
        private void UpdateAdd() { add.Enabled = outfits.Concat(mods).Any(r => r.Ticked); }
        private void FillRows()
        {
            string[] words = search.Text.Trim().Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries); var rows = new List<PresetRow>();
            Func<PresetRow, bool> fits = r => r.Ticked || words.All(w => (r.Text + " " + r.Note).IndexOf(w, StringComparison.CurrentCultureIgnoreCase) >= 0);
            Action<string, List<PresetRow>> group = delegate(string title, List<PresetRow> all) { List<PresetRow> found = all.Where(fits).ToList(); if (found.Count > 0) { rows.Add(new PresetRow { Header = true, Text = title }); rows.AddRange(found); } };
            group("Extra outfits", outfits); group("Replacements and tool mods", mods);
            if (rows.Count == 0) rows.Add(new PresetRow { Header = true, Text = "Nothing matches your search." });
            PresetRows.Fill(list, rows); UpdateAdd();
        }
    }

    // 1.8: the name of a new preset made from selected mods.
    internal sealed class PresetNameForm : Form
    {
        internal readonly PaddedTextField Field;
        internal PresetNameForm()
        {
            SuspendLayout();
            PresetRows.Frame(this, "presetNameForm", "New preset", new Size(420, 108)); MaximizeBox = false; FormBorderStyle = FormBorderStyle.FixedDialog;
            var top = new Panel { Dock = DockStyle.Top, Height = 32 };
            Field = new PaddedTextField { Dock = DockStyle.Fill, PlaceholderText = "Preset name", AccessibleName = "Preset name" }; top.Controls.Add(Field);
            Controls.Add(top); FlatButton save = PresetRows.Footer(this, "Save", null); save.Enabled = false;
            Field.TextChanged += delegate { save.Enabled = !String.IsNullOrWhiteSpace(Field.Text); }; AcceptButton = save;
            DarkTheme.Apply(this); ResumeLayout(true); PerformAutoScale();
            Shown += delegate { Field.LayoutEditor(); Field.Focus(); };
        }
    }
}
