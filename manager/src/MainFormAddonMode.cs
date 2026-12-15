using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 3 Dec 2026 (the user's requests of that day):
    //   - "Add-on mode": "once toggled, I can select multiple options, even though they are like, single select ... to
    //     be able to add them into the menu that appears in matchmaking". A switch in the Options tab's header: while it
    //     is on, a choose-one group keeps every pick (no radio buttons, ticking one leaves the others ticked). Main and
    //     required options can be unticked as always ("mistakes from our load manager can be rectified by unticking").
    //     Kept in view-settings.json, off by default.
    //   - Ticked options that ship a same file go into the game's costume options, always (InGameChoices.cs); the footer
    //     says how many rows an install gives the game's menu.
    //   - "Install as one outfit" beside Install all variants ("a drop down besides the button ... with an image preview
    //     that you get the menu in matchmaking"): the arrow opens a menu with both ways to install every option and a
    //     drawing of the game's costume options menu as this mod would have it. One outfit ticks every option and installs
    //     it as an Extra outfit, every option that is no main files switched in the game.
    internal sealed partial class MainForm
    {
        private bool addonMode;
        private FlatButton addonModeButton;
        internal bool AddonModeOn { get { return addonMode; } }

        private FlatButton BuildAddonModeButton()
        {
            addonModeButton = Button("Add-on mode", false, 112, delegate { SetAddonMode(!addonMode, true); });
            addonModeButton.Navigation = true; addonModeButton.Font = Palette.Small; addonModeButton.Margin = Padding.Empty;
            addonModeButton.Name = "addonModeButton";
            UpdateAddonModeButton();
            return addonModeButton;
        }
        private void UpdateAddonModeButton()
        {
            if (addonModeButton == null) return;
            string text = AddonText(choiceTabsShort);   // the short label in a narrow row (MainFormChoiceTabs.cs)
            if (addonModeButton.Text != Lang.T(text)) { addonModeButton.Text = text; RelayoutChoiceTabs(); }
            addonModeButton.SetActive(addonMode);
            addonModeButton.AccessibleName = addonMode ? "Add-on mode is on" : "Add-on mode is off";
            addonModeButton.AccessibleDescription = "On: several options of a choose-one group can be ticked. An Extra outfit offers the ones that share files as one choice in the game's costume options.";
        }
        internal void SetAddonMode(bool on, bool save)
        {
            if (addonMode == on) { UpdateAddonModeButton(); return; }
            addonMode = on;
            UpdateAddonModeButton();
            if (componentTree != null) componentTree.Invalidate();
            if (save)
            {
                QueueViewSave();
                if (libraryPage != null) SetPageStatus(libraryPage, on ? "Add-on mode on: tick as many options of a group as you like. An Extra outfit switches the ones that share files in the game's costume options." : "Add-on mode off: a choose-one group takes one option again.");
            }
        }

        // ---- What the game's costume options menu gets from the selection ----------------------------------------
        // True while Install as one outfit waits for its review (every option is switched in the game then).
        private string pendingOneOutfit;
        private InGameChoices.Menu FooterMenu() { return plan == null ? new InGameChoices.Menu() : InGameChoices.Of(plan, pendingOneOutfit != null); }
        // The footer's part for it ("1 choice of 5 in the game menu"), or null; tip: its rows.
        private string InGameMenuFooter(out string tip)
        {
            tip = null;
            InGameChoices.Menu menu = FooterMenu();
            if (!menu.Any) return null;
            tip = "In the game's costume options:" + Environment.NewLine + String.Join(Environment.NewLine, InGameChoices.Rows(menu, OutfitNameForMenu()).Select(r => "  " + r.Key + ": " + r.Value))
                + (menu.KeptOwn == null ? "" : Environment.NewLine + menu.KeptOwn.Name + " stays the outfit's own files (the choice's None).");
            return InGameChoices.Summary(menu);   // Costume options in the game is always on (LoaderMenu.Always)
        }
        private string OutfitNameForMenu() { string n = outfitName == null ? "" : outfitName.Text.Trim(); return n.Length > 0 ? n : package == null ? "" : package.Name; }

        // ---- Install as one outfit: the split button's arrow --------------------------------------------------------
        // 3 Dec 2026 (the user, from mockups): Install all variants is one split button, the same width as before; its
        // arrow opens a compact list of both ways (design A) and the main part does the way picked last (option 2).
        private FlatButton allVariantsMore;
        private bool oneOutfitWay;   // the way picked last is Install as one outfit (view-settings.json InstallWay)
        private FlatButton BuildAllVariantsMore()
        {
            allVariantsMore = Button("", false, 36, delegate { ShowInstallWaysMenu(); });
            allVariantsMore.Margin = Padding.Empty; allVariantsMore.Name = "allVariantsMore"; allVariantsMore.JoinLeft = true;
            allVariantsMore.AccessibleName = "More ways to install every option";
            allVariantsMore.AccessibleDescription = "Install all variants, or Install as one outfit with the options picked in the game";
            return allVariantsMore;
        }
        // What Install as one outfit gives the open mod: its game menu, or why it has none (kept per loaded package).
        private ModPackage oneOutfitPackage; private InGameChoices.Menu oneOutfitMenu; private string oneOutfitError;
        private InGameChoices.Menu OneOutfitMenu(out string error)
        {
            if (oneOutfitMenu == null || !ReferenceEquals(oneOutfitPackage, package))
            {
                oneOutfitPackage = package; oneOutfitMenu = new InGameChoices.Menu(); oneOutfitError = null;
                try
                {
                    CompositionPlan p = Composer.Plan(package, OneOutfitSelection());
                    if (p.Errors.Count > 0) oneOutfitError = p.Errors[0];
                    else oneOutfitMenu = InGameChoices.Of(p, true);
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; oneOutfitError = "Can't read the options: " + ex.Message; }
            }
            error = oneOutfitError;
            return oneOutfitMenu;
        }
        // Why the open mod can't be installed as one outfit with a game menu, or null when it can.
        private string OneOutfitProblem()
        {
            if (package == null) return "No mod is open.";
            string error; InGameChoices.Menu m = OneOutfitMenu(out error);
            if (error != null) return error;
            if (m.Any) return null;
            string character = (targetCharacter.SelectedItem as string) ?? package.Character ?? "";
            if (m.OtherOutfit) return m.Why + ". Use Add to outfit on " + (character.Length > 0 ? "a " + character + " outfit" : "an outfit") + " instead.";
            if (m.Why != null) return "No game menu: " + m.Why + ".";
            if (OneOutfitCopies().Count > 0) return null;   // one look kept from several costumes' copies: one outfit, nothing to pick
            return "Every option is worn together, so there is nothing to pick in the game.";
        }
        // The open mod's options that only repeat another costume's look (left out of both ways)
        private List<ModComponent> OneOutfitCopies()
        {
            return package == null ? new List<ModComponent>() : CostumeSwaps.Of(package.Components.Where(c => !c.IsDummy && c.HasFiles(false)));
        }
        // The way the main part does for the open mod: one outfit only when it was picked last and the mod has a menu.
        private bool OneOutfitNow { get { return oneOutfitWay && package != null && OneOutfitProblem() == null; } }
        private void SetInstallWay(bool one)
        {
            if (oneOutfitWay == one) return;
            oneOutfitWay = one; UpdateAllVariants(); QueueViewSave();
        }
        // Every option with files, the mod's own defaults last (so each choice of the game's menu starts on them).
        // 3 Dec 2026: an option that only repeats the look for another costume is left out (CostumeSwaps): in one outfit
        // each costume folder would be an outfit of its own in the game.
        internal List<string> OneOutfitSelection()
        {
            if (package == null) return new List<string>();
            List<ModComponent> options = package.Components.Where(c => !c.IsDummy && c.HasFiles(false)).ToList();
            var copies = new HashSet<ModComponent>(CostumeSwaps.Of(options));
            var all = options.Where(c => !copies.Contains(c)).Select(c => c.Id).ToList();
            List<string> defaults = Composer.DefaultSelection(package, false).Where(all.Contains).ToList();
            return all.Where(id => !defaults.Contains(id, StringComparer.OrdinalIgnoreCase)).Concat(defaults).ToList();
        }
        private void ShowInstallWaysMenu()
        {
            if (busy || package == null || allVariantsMore == null) return;
            string error; InGameChoices.Menu m = OneOutfitMenu(out error);
            var panel = new InstallWaysPanel { Name = "installWaysPanel" };
            panel.AllTitle = LinkedOutfits(package.SourcePath).Any(o => o.WholeArchive) ? "Reinstall all variants" : "Install all variants";
            panel.Problem = OneOutfitProblem();
            if (panel.Problem == null) panel.Rows = InGameChoices.Rows(m, package.Name);
            panel.Note = CostumeSwaps.Note(OneOutfitCopies());   // both ways leave them out (ArchiveInstalls, OneOutfitSelection)
            panel.Current = OneOutfitNow ? 1 : 0;
            var drop = new ToolStripDropDown { Padding = Padding.Empty, BackColor = Palette.Surface, Renderer = new ToolStripProfessionalRenderer(new DarkMenuColors()) };
            var host = new ToolStripControlHost(panel) { AutoSize = false, Margin = Padding.Empty, Padding = Padding.Empty, BackColor = Palette.Surface };
            panel.Fit(Px(380)); host.Size = panel.Size;
            drop.Items.Add(host);
            panel.Picked = delegate(int way)
            {
                drop.Close();
                SetInstallWay(way == 1);
                if (way == 1) InstallOneOutfit(); else InstallAllVariants();
            };
            drop.Closed += delegate { BeginInvoke((Action)drop.Dispose); };
            drop.Show(allVariantsMore, new Point(allVariantsMore.Width - drop.PreferredSize.Width, allVariantsMore.Height + Px(4)));
            panel.Focus();
        }
        // Ticks every option and installs it as an Extra outfit once the selection is reviewed (ContinueOneOutfit).
        internal void InstallOneOutfit()
        {
            if (busy || package == null || IsReplaceMode || StageMode || targetCharacter.SelectedIndex < 0) return;
            List<string> ids = OneOutfitSelection();
            if (ids.Count == 0) return;
            FillComponents(ids); ResetPlan();
            pendingOneOutfit = String.Join("|", selectedOrder);
            if (libraryPage != null) SetPageStatus(libraryPage, "Every option is ticked: installing it as one outfit once the check is done…");
        }
        // After a review (ApplyReview): the one outfit is installed when the reviewed selection is the one it ticked.
        private void ContinueOneOutfit()
        {
            string wanted = pendingOneOutfit;
            if (wanted == null || ReviewPending) return;
            if (!String.Equals(wanted, LastReviewSelection, StringComparison.OrdinalIgnoreCase) || !String.Equals(wanted, String.Join("|", selectedOrder), StringComparison.OrdinalIgnoreCase)) { pendingOneOutfit = null; return; }   // the ticks changed meanwhile
            if (plan == null || !plan.CanInstall) { pendingOneOutfit = null; if (libraryPage != null && plan != null) SetPageStatus(libraryPage, "Can't install as one outfit: " + String.Join(" ", plan.Errors), Palette.Red); return; }
            WithFreshPackage(delegate { InstallSlot(true); });
            pendingOneOutfit = null;
        }
    }

    // The split button's drop-down (design A, 3 Dec 2026): two rows, "Install all variants" and "Install as one outfit",
    // each with a line under its name. When the mod has a game menu the second row shows the rows the game's costume
    // options get; when it has none, that row is dimmed and one line says why. A check marks the way the main part does.
    internal sealed class InstallWaysPanel : Control
    {
        internal string AllTitle = "Install all variants", Problem, Note;
        internal List<KeyValuePair<string, string>> Rows = new List<KeyValuePair<string, string>>();
        internal int Current;              // the way the split button's main part does now: 0 all variants, 1 one outfit
        internal Action<int> Picked;
        internal int Hot = -1;             // the row under the mouse or the keyboard
        private const int MaxRows = 4;
        private readonly Rectangle[] rowRects = new Rectangle[2];
        private Rectangle previewRect, footRect;
        private static readonly Color GameBack = Color.FromArgb(24, 25, 29), GameFrame = Color.FromArgb(62, 66, 74), GameRow = Color.FromArgb(36, 38, 44), Highlight = Color.FromArgb(224, 232, 244), HighlightText = Color.FromArgb(30, 34, 40);
        internal InstallWaysPanel()
        {
            SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw | ControlStyles.Selectable, true);
            BackColor = Palette.Surface; TabStop = true; Cursor = Cursors.Hand;
            AccessibleRole = AccessibleRole.MenuPopup; AccessibleName = "Ways to install every option";
        }
        private int Px(int v) { return (int)Math.Round(v * DeviceDpi / 96.0); }
        internal bool OneAvailable { get { return Problem == null; } }
        private bool WayOn(int way) { return way == 0 || OneAvailable; }
        private string FootText { get { return OneAvailable ? Note : Problem + (String.IsNullOrEmpty(Note) ? "" : " " + Note); } }
        private int TextLeft { get { return Px(6) + Px(40); } }
        // Lays the panel out for a width and sizes it to its content.
        internal void Fit(int width)
        {
            int pad = Px(6), y = pad, rowH = Px(50), textW = width - TextLeft - Px(14);
            rowRects[0] = new Rectangle(pad, y, width - 2 * pad, rowH); y += rowH + Px(2);
            rowRects[1] = new Rectangle(pad, y, width - 2 * pad, rowH); y += rowH;
            int shown = Math.Min(Rows.Count, MaxRows) + (Rows.Count > MaxRows ? 1 : 0);
            if (OneAvailable && shown > 0) { previewRect = new Rectangle(TextLeft, y, textW, Px(8) + shown * Px(24) - Px(2)); y = previewRect.Bottom + Px(8); }
            else previewRect = Rectangle.Empty;
            if (!String.IsNullOrEmpty(FootText))
            {
                Size s = TextRenderer.MeasureText(FootText, Palette.Small, new Size(textW, Int32.MaxValue), TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix);
                footRect = new Rectangle(TextLeft, y + Px(2), textW, s.Height); y = footRect.Bottom + Px(10);
            }
            else { footRect = Rectangle.Empty; y += Px(4); }
            Size = new Size(width, y);
        }
        private int WayAt(Point p)
        {
            for (int i = 0; i < 2; i++) if (rowRects[i].Contains(p) && WayOn(i)) return i;
            if (OneAvailable && !previewRect.IsEmpty && Rectangle.Inflate(previewRect, Px(4), Px(4)).Contains(p)) return 1;   // the preview belongs to its row
            return -1;
        }
        private void SetHot(int way) { if (Hot == way) return; Hot = way; Invalidate(); }
        protected override void OnMouseMove(MouseEventArgs e) { base.OnMouseMove(e); SetHot(WayAt(e.Location)); }
        protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); SetHot(-1); }
        protected override void OnMouseUp(MouseEventArgs e)
        {
            base.OnMouseUp(e);
            int way = WayAt(e.Location);
            if (e.Button == MouseButtons.Left && way >= 0 && Picked != null) Picked(way);
        }
        protected override bool IsInputKey(Keys keyData) { Keys k = keyData & Keys.KeyCode; return k == Keys.Up || k == Keys.Down || k == Keys.Enter || k == Keys.Space || base.IsInputKey(keyData); }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            base.OnKeyDown(e);
            if (e.KeyCode == Keys.Down || e.KeyCode == Keys.Up) { int next = Hot < 0 ? Current : Hot == 0 ? 1 : 0; SetHot(WayOn(next) ? next : 0); e.Handled = true; }
            else if ((e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) && Picked != null) { int way = Hot < 0 ? Current : Hot; if (WayOn(way)) Picked(way); e.Handled = true; }
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics; g.SmoothingMode = SmoothingMode.AntiAlias;
            const TextFormatFlags line = TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis | TextFormatFlags.VerticalCenter;
            using (var b = new SolidBrush(Palette.Surface)) g.FillRectangle(b, ClientRectangle);
            using (var p = new Pen(Palette.Border)) g.DrawRectangle(p, 0, 0, Width - 1, Height - 1);
            string[] titles = { AllTitle, "Install as one outfit" };
            string[] lines = { "One outfit per combination of options", !OneAvailable ? "Not for this mod" : Rows.Count > 0 ? "Pick the options in the game" : "Every option it keeps, in one outfit" };
            for (int i = 0; i < 2; i++)
            {
                Rectangle r = rowRects[i]; bool on = WayOn(i);
                if (Hot == i && on) Glyphs.FillRounded(g, Palette.Raised, r, Px(5));
                Color icon = on ? (Hot == i ? Palette.Text : Palette.Muted) : FlatButton.DisabledText;
                DrawWayIcon(g, i, new Rectangle(r.X + Px(11), r.Y + (r.Height - Px(18)) / 2, Px(18), Px(18)), icon, Hot == i && on ? Palette.Raised : Palette.Surface);
                int textW = r.Right - TextLeft - Px(30);
                TextRenderer.DrawText(g, titles[i], Palette.Normal, new Rectangle(TextLeft, r.Y + Px(6), textW, Px(20)), on ? Palette.Text : FlatButton.DisabledText, line);
                TextRenderer.DrawText(g, lines[i], Palette.Small, new Rectangle(TextLeft, r.Y + Px(26), textW, Px(18)), on ? Palette.Muted : FlatButton.DisabledText, line);
                if (i == Current && on)   // the way the main part does
                    DrawCheck(g, new PointF(r.Right - Px(16), r.Y + r.Height / 2F), Px(5), Palette.Accent, Math.Max(1.5F, Px(2)));
            }
            if (!previewRect.IsEmpty)
            {
                Glyphs.FillRounded(g, GameBack, previewRect, Px(4));
                Glyphs.DrawRounded(g, GameFrame, 1F, new RectangleF(previewRect.X + 0.5F, previewRect.Y + 0.5F, previewRect.Width - 1, previewRect.Height - 1), Px(4));
                var shown = Rows.Take(MaxRows).ToList();
                if (Rows.Count > MaxRows) shown.Add(new KeyValuePair<string, string>("+" + (Rows.Count - MaxRows) + " more", ""));
                int y = previewRect.Y + Px(4);
                for (int i = 0; i < shown.Count; i++, y += Px(24))
                {
                    bool first = i == 0 && shown[i].Value.Length > 0;   // where the game's cursor starts
                    Rectangle row = new Rectangle(previewRect.X + Px(4), y, previewRect.Width - Px(8), Px(22));
                    Glyphs.FillRounded(g, first ? Highlight : GameRow, row, Px(3));
                    Color fore = first ? HighlightText : shown[i].Value.Length > 0 ? Palette.Text : Palette.Muted;
                    int half = row.Width / 2;
                    TextRenderer.DrawText(g, shown[i].Key, Palette.Small, new Rectangle(row.X + Px(8), row.Y, half - Px(8), row.Height), fore, line);
                    if (shown[i].Value.Length > 0)
                        TextRenderer.DrawText(g, "‹  " + shown[i].Value + "  ›", Palette.Small, new Rectangle(row.X + half, row.Y, half - Px(8), row.Height), fore, line | TextFormatFlags.Right);
                }
            }
            if (!footRect.IsEmpty)
            {
                Color mark = OneAvailable ? Palette.Muted : Palette.Accent;
                int d = Px(14); var circle = new Rectangle(rowRects[0].X + Px(13), footRect.Y + Px(2), d, d);
                using (var p = new Pen(mark, Math.Max(1.2F, Px(1) * 1.3F))) g.DrawEllipse(p, circle);
                TextRenderer.DrawText(g, "i", Palette.Tiny, circle, mark, TextFormatFlags.NoPrefix | TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPadding);
                TextRenderer.DrawText(g, FootText, Palette.Small, footRect, Palette.Muted, TextFormatFlags.NoPrefix | TextFormatFlags.WordBreak);
            }
        }
        private static void DrawCheck(Graphics g, PointF c, float half, Color color, float width)
        {
            using (var p = new Pen(color, width) { StartCap = LineCap.Round, EndCap = LineCap.Round, LineJoin = LineJoin.Round })
                g.DrawLines(p, new[] { new PointF(c.X - half, c.Y), new PointF(c.X - half * 0.3F, c.Y + half * 0.7F), new PointF(c.X + half, c.Y - half * 0.75F) });
        }
        // 0: two stacked cards (several outfits); 1: a list (one outfit, its options picked in the game)
        private void DrawWayIcon(Graphics g, int way, Rectangle box, Color color, Color face)
        {
            float w = Math.Max(1.3F, Px(1) * 1.4F);
            if (way == 0)
            {
                var back = new RectangleF(box.X + box.Width * 0.30F, box.Y + box.Height * 0.08F, box.Width * 0.66F, box.Height * 0.52F);
                var front = new RectangleF(box.X + box.Width * 0.04F, box.Y + box.Height * 0.40F, box.Width * 0.66F, box.Height * 0.52F);
                Glyphs.DrawRounded(g, color, w, back, Px(2));
                Glyphs.FillRounded(g, face, RectangleF.Inflate(front, w, w), Px(3));
                Glyphs.DrawRounded(g, color, w, front, Px(2));
            }
            else
            {
                using (var p = new Pen(color, w) { StartCap = LineCap.Round, EndCap = LineCap.Round })
                    for (int i = 0; i < 3; i++)
                    {
                        float y = box.Y + box.Height * (0.22F + 0.28F * i);
                        g.DrawLine(p, box.X + box.Width * 0.08F, y, box.X + box.Width * 0.14F, y);
                        g.DrawLine(p, box.X + box.Width * 0.34F, y, box.X + box.Width * 0.94F, y);
                    }
            }
        }
    }
}
