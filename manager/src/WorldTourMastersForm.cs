using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: "World Tour masters" (the Installed page's toolbar, beside Random list; WorldTourMasters.cs): a row per fighter
    // of World Tour, and a list of outfits to dress the master in: the game's own, then the extra ones. Save writes the choices and offers Undo; the loader uses them at
    // SF6's next start.
    internal sealed partial class MainForm
    {
        private FlatButton worldTourButton;   // MainFormHistory.cs AttachHistoryButton
        // A fighter's portrait as the filter panel has it at this moment (it replaces and disposes them): asked for at each paint
        private Bitmap PortraitNow(string code) { FighterCard card = filterPanel.Grid.Cards.FirstOrDefault(c => c.Code == code); return card == null ? null : card.Portrait; }
        internal void ShowWorldTourMasters()
        {
            if (busy || String.IsNullOrWhiteSpace(config.GameRoot)) return;
            string game = config.GameRoot, costumes = config.CostumeRoot;
            portraitsRequested = true; EnsurePortraits(false);   // they show as they arrive
            List<MasterChoice> before = WorldTourMasters.Read(game), after;
            if (!WorldTourMastersForm.Choose(this, game, costumes, GridFighters(), PortraitNow, ReplacedOutfits(), out after)) return;
            Work("Saving the World Tour masters…", delegate { return WorldTourMasters.Write(game, costumes, after); }, delegate(bool changed)
            {
                if (!changed) { SetPageStatus(installedPage, "The World Tour masters are unchanged.", Palette.Muted); return; }
                const string done = "World Tour masters saved";
                OfferUndo(done, delegate
                {
                    Work("Putting the World Tour masters back…", delegate { return WorldTourMasters.Write(game, costumes, before); },
                        delegate(bool ok) { RefreshInstalled("✓ Undone: " + done + "."); });
                });
                RefreshInstalled(OutfitEffects.LoaderHas(game, WorldTourMasters.LoaderMark) == true ? "✓ " + done + ". They change at the next SF6 start." : "✓ " + done + ". They need a newer Slotsloader.");
            });
        }
    }

    // One fighter: the portrait, the name, and what the master wears
    internal sealed class MasterRow : Panel
    {
        internal const int RowPixels = 48;
        internal readonly string FighterDir;
        internal readonly DarkCombo Choice;
        private readonly string name; private readonly Func<string, Bitmap> portrait;   // the filter panel's own of this moment, never kept or disposed
        private Bitmap painted;
        internal MasterRow(string fighterDir, string name, Func<string, Bitmap> portrait, List<MasterOutfit> outfits, MasterChoice chosen, string costumeRoot = null, string outfit1 = null)
        {
            FighterDir = fighterDir; this.name = name; this.portrait = portrait;
            Dock = DockStyle.Top; Height = RowPixels; BackColor = Palette.Surface; Name = "masterRow" + fighterDir;
            SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
            Choice = new DarkCombo { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, BackColor = Palette.Raised, ForeColor = Palette.Text, Font = Palette.Normal, AccessibleName = name, MaxDropDownItems = 16 };
            Choice.Items.Add(new MasterOutfit { Shown = outfit1 ?? "Outfit 1" });
            Choice.Items.AddRange(outfits.Cast<object>().ToArray());
            int at = MasterOutfit.Find(outfits, chosen);
            if (chosen != null && at < 0)
            {
                // Its mod is gone (or SF6 has not started with it yet): the choice stays until another is made
                string label = chosen.Label.Substring(chosen.Label.LastIndexOf('/') + 1);
                Choice.Items.Add(chosen.Costume > 0 ? new MasterOutfit { Costume = chosen.Costume, Shown = WorldTourMasters.OfficialName(chosen.Costume) }
                    : new MasterOutfit { Source = chosen.Source, Label = chosen.Label, Missing = true, Shown = WorldTourMasters.SourceThere(costumeRoot, chosen.Source) ? label + " (not in the game now)" : label + " (not installed)" });
                at = Choice.Items.Count - 2;
            }
            Choice.SelectedIndex = at + 1;
            // The wheel scrolls the list of fighters; it never changes a choice in passing
            Choice.MouseWheel += delegate(object s, MouseEventArgs e)
            {
                var handled = e as HandledMouseEventArgs; if (handled == null || Choice.DroppedDown) return;
                handled.Handled = true; var host = Parent as ScrollableControl; if (host == null) return;
                host.AutoScrollPosition = new Point(0, -host.AutoScrollPosition.Y - Math.Sign(e.Delta) * Height * 2);
            };
            Controls.Add(Choice);
        }
        private int Px(int v) { return DpiMetrics.Px(this, v); }
        internal MasterChoice Chosen
        {
            get { var o = Choice.SelectedItem as MasterOutfit; return o == null || o.Source.Length == 0 && o.Costume == 0 ? null : new MasterChoice { FighterDir = FighterDir, Source = o.Source, Label = o.Label, Costume = o.Costume }; }
        }
        private int NamesLeft { get { return Px(54); } }
        private Bitmap Portrait { get { return portrait == null ? null : portrait(FighterDir.Substring(3)); } }
        internal void LookAgain() { if (!ReferenceEquals(Portrait, painted)) Invalidate(); }   // a portrait came or changed
        protected override void OnLayout(LayoutEventArgs e)
        {
            base.OnLayout(e);
            if (Choice == null) return;
            int left = NamesLeft + Px(142); Choice.SetBounds(left, (Height - Choice.Height) / 2, Math.Max(Px(120), ClientSize.Width - left - Px(8)), Choice.Height);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            Graphics g = e.Graphics; int side = Px(36); var box = new Rectangle(Px(8), (Height - side) / 2, side, side);
            Bitmap picture = painted = Portrait;
            if (picture != null)
            {
                g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                int cut = Math.Min(picture.Width, picture.Height);   // the top square: the face
                g.DrawImage(picture, box, new Rectangle((picture.Width - cut) / 2, 0, cut, cut), GraphicsUnit.Pixel);
                g.PixelOffsetMode = PixelOffsetMode.Default;
            }
            else
            {
                using (var fill = new SolidBrush(Palette.Raised)) g.FillRectangle(fill, box);
                TextRenderer.DrawText(g, name.Substring(0, Math.Min(1, name.Length)), Palette.Normal, box, Palette.Muted, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
            }
            TextRenderer.DrawText(g, name, Palette.Normal, new Rectangle(NamesLeft, 0, Px(138), Height), Palette.Text, TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
        }
    }

    internal sealed class WorldTourMastersForm : Form
    {
        private readonly List<MasterRow> rows = new List<MasterRow>();
        private readonly FlatButton save;
        internal List<MasterRow> Rows { get { return rows; } }
        internal string NoteText { get; private set; }
        internal List<MasterChoice> Choices { get { return rows.Select(r => r.Chosen).Where(c => c != null).ToList(); } }

        internal static bool Choose(IWin32Window owner, string game, string costumeRoot, IEnumerable<KeyValuePair<string, string>> fighters, Func<string, Bitmap> portraits, Dictionary<string, Dictionary<int, string>> replaced, out List<MasterChoice> choices)
        {
            choices = null; if (Program.Headless) return false;
            using (var form = new WorldTourMastersForm(game, costumeRoot, fighters, portraits, replaced))
            {
                if (form.ShowDialog(owner) != DialogResult.OK) return false;
                choices = form.Choices; return true;
            }
        }

        internal WorldTourMastersForm(string game, string costumeRoot, IEnumerable<KeyValuePair<string, string>> fighters, Func<string, Bitmap> portraits, Dictionary<string, Dictionary<int, string>> replaced = null)
        {
            SuspendLayout();
            AutoScaleDimensions = new SizeF(96F, 96F); AutoScaleMode = AutoScaleMode.Dpi;
            Text = "World Tour masters"; StartPosition = FormStartPosition.CenterParent; Name = "worldTourMastersForm";
            BackColor = Palette.Surface; ForeColor = Palette.Text; ShowInTaskbar = false; Padding = new Padding(18, 14, 18, 14); MinimizeBox = false;
            AppBranding.Apply(this);
            Dictionary<string, List<MasterOutfit>> outfits = WorldTourMasters.Outfits(game, costumeRoot);
            List<MasterChoice> chosen = WorldTourMasters.Read(game); GameReference tables = GameReference.Tables(game);
            foreach (var f in fighters ?? new KeyValuePair<string, string>[0])
            {
                string dir = "esf" + f.Key; List<MasterOutfit> list; MasterChoice now = chosen.FirstOrDefault(c => c.FighterDir == dir);
                if (!WorldTourMasters.InWorldTour(dir)) continue;
                Dictionary<int, string> by = null; if (replaced != null) replaced.TryGetValue(dir, out by);
                List<MasterOutfit> all = WorldTourMasters.Official(tables, dir, by);
                if (outfits.TryGetValue(dir, out list)) all.AddRange(list);
                rows.Add(new MasterRow(dir, f.Value, portraits, all, now, costumeRoot, WorldTourMasters.OfficialName(0, by)));
            }
            bool? reads = OutfitEffects.LoaderHas(game, WorldTourMasters.LoaderMark);
            NoteText = reads == null ? "Slotsloader isn't installed." : reads == false ? "Needs a newer Slotsloader than yours."
                : "What each master wears in World Tour. Outfit 1 stays the same everywhere else.";
            var note = new Label { UseMnemonic = false, Dock = DockStyle.Top, Height = 28, ForeColor = Palette.Muted, Font = Palette.Small, Padding = new Padding(0, 2, 0, 8), Text = NoteText };
            note.SizeChanged += delegate { RememberedSize.FitNote(note); };
            var host = new Panel { Dock = DockStyle.Fill, AutoScroll = true, BackColor = Palette.Surface, Name = "worldTourMastersHost" };
            foreach (MasterRow row in Enumerable.Reverse(rows)) host.Controls.Add(row);   // docked last-added first
            for (int i = 0; i < rows.Count; i++) rows[i].Choice.TabIndex = rows[i].TabIndex = i;
            var footer = new Panel { Dock = DockStyle.Bottom, Height = 48, Padding = new Padding(0, 14, 0, 0) };
            save = new FlatButton("Save", true) { Width = 110, Dock = DockStyle.Right, Font = Palette.Small, Name = "worldTourMastersSave", Enabled = rows.Count > 0 };
            save.Click += delegate { DialogResult = DialogResult.OK; Close(); };
            var cancel = new FlatButton("Cancel", false) { Width = 100, Dock = DockStyle.Right, Font = Palette.Small }; cancel.Click += delegate { DialogResult = DialogResult.Cancel; Close(); };
            footer.Controls.Add(cancel); footer.Controls.Add(new Panel { Dock = DockStyle.Right, Width = 8 }); footer.Controls.Add(save);
            Controls.Add(host); Controls.Add(footer); Controls.Add(note);
            int around = Padding.Vertical + note.Height + footer.Height;
            ClientSize = new Size(640, around + MasterRow.RowPixels * Math.Max(3, Math.Min(12, rows.Count)));
            var arriving = new Timer { Interval = 300, Enabled = portraits != null }; arriving.Tick += delegate { foreach (MasterRow row in rows) row.LookAgain(); };
            Disposed += delegate { arriving.Dispose(); };
            KeyPreview = true;
            KeyDown += delegate(object s, KeyEventArgs e)
            {
                if (rows.Any(r => r.Choice.DroppedDown)) return;   // Enter and Escape are the open list's
                if (e.KeyCode == Keys.Escape) { DialogResult = DialogResult.Cancel; Close(); }
                else if (e.KeyCode == Keys.Enter && save.Enabled && !cancel.Focused) { e.Handled = true; DialogResult = DialogResult.OK; Close(); }
            };
            DarkTheme.Apply(this); ResumeLayout(true); PerformAutoScale(); RememberedSize.Attach(this, new Size(480, around + MasterRow.RowPixels * 3));
        }
    }
}
