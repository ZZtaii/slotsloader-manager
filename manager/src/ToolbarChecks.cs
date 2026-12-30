using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: the closed dropdown is painted by the app alone, the signs in texts are drawn, the Installed page's toolbar has names and
    // one Filters button.
    internal static class ToolbarChecks
    {
        [DllImport("user32.dll")] private static extern IntPtr SendMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);
        private static void Require(bool ok, string what) { if (!ok) throw new InvalidOperationException(what); }

        internal static void Controls(List<string> report)
        {
            using (var host = new Form { ShowInTaskbar = false, Opacity = 0, StartPosition = FormStartPosition.Manual, Location = new Point(-32000, -32000), ClientSize = new Size(1000, 200) })
            {
                var combo = (DarkCombo)MainForm.Combo(); combo.Items.AddRange(new object[] { "Automatic", "PAK method" }); combo.SelectedIndex = 0; host.Controls.Add(combo); combo.SetBounds(10, 10, DpiMetrics.Px(host, 300), DpiMetrics.Px(host, 30));
                host.Show(); Application.DoEvents(); int drawn = 0; combo.DrawItem += delegate { drawn++; };
                for (int i = 0; i < 20; i++) { SendMessage(combo.Handle, 0x200, IntPtr.Zero, new IntPtr(5 | 5 << 16)); combo.Invalidate(); combo.Update(); }
                Require(combo.WindowsPaints == 0 && drawn == 0, "Windows still draws the closed dropdown under ours: " + combo.WindowsPaints + " / " + drawn);
                using (var a = new Bitmap(combo.Width, combo.Height)) using (var b = new Bitmap(combo.Width, combo.Height))
                {
                    combo.DrawToBitmap(a, new Rectangle(Point.Empty, a.Size)); combo.SelectedIndex = 1; Application.DoEvents(); combo.DrawToBitmap(b, new Rectangle(Point.Empty, b.Size)); int differ = 0, light = 0;
                    for (int x = 0; x < a.Width; x++) for (int y = 0; y < a.Height; y++) { Color p = a.GetPixel(x, y); if (p != b.GetPixel(x, y)) differ++; if (x > a.Width / 2 && x < a.Width * 3 / 4 && y > a.Height / 6 && y < a.Height * 5 / 6 && p.GetBrightness() > 0.5) light++; }
                    Require(differ > 20 && light == 0, "the dropdown does not show its choice on the dark face: " + differ + " / " + light);
                }
                host.Close();
            }
            // Signs: found where they stand alone, left in paths and numbers, and as wide as they are drawn.
            foreach (string sign in new[] { "Installed ↓", "✕", "▸  More", "+ New filter", "✓ Installed 2 of 2 mods", "Extra · ◐ Partial", "● Game running", "Next →" }) Require(TypedMarks.Has(sign), "not drawn: " + sign);
            foreach (string plain in new[] { "Settings → Restore", "3×", "0× = never", "Ingrid + 1", "Ctrl+F", "" }) Require(!TypedMarks.Has(plain), "taken for a sign: " + plain);
            using (var bitmap = new Bitmap(300, 40)) using (Graphics g = Graphics.FromImage(bitmap))
            {
                g.Clear(Color.Black); TypedMarks.DrawText(g, "Installed ↓", Palette.Small, new Rectangle(0, 0, 300, 40), Color.White, TextFormatFlags.NoPadding | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);
                int last = 0; for (int x = 0; x < 300; x++) for (int y = 0; y < 40; y++) if (bitmap.GetPixel(x, y).GetBrightness() > 0.3) last = x;
                int width = TypedMarks.Width("Installed ↓", Palette.Small); Require(last <= width && last > width - 10, "drawn to " + last + ", measured " + width);
            }
            report.Add("PASS: a closed dropdown is painted once, by the app alone (no flicker on hover), and shows its choice; ticks, crosses and arrows in texts are drawn, paths and numbers stay text (1.8).");
        }

        // form: the Installed page is open, with extra outfits (one of Juri's) in it.
        internal static void Installed(MainForm form, List<string> report)
        {
            Func<string, FlatButton> tool = delegate(string name) { return (FlatButton)form.Controls.Find(name, true).Single(); };
            string[] named = { "recipesIconButton", "worldTourButton", "randomListButton", "presetsButton" };
            FlatButton history = tool("historyButton"); Control heading = history.Parent.Parent, picker = form.Controls.Find("installedCharacterButton", true).Single();
            Action<string> fits = delegate(string state)
            {
                foreach (string name in named.Concat(new[] { "historyButton" }))
                {
                    FlatButton b = tool(name); Rectangle r = heading.RectangleToClient(b.RectangleToScreen(b.ClientRectangle)), p = heading.RectangleToClient(picker.RectangleToScreen(picker.ClientRectangle));
                    Require(r.Right <= heading.ClientSize.Width && r.Left >= p.Right, state + ": " + name + " " + r + " meets the filters " + p);
                    Require(b.Text.Length == 0 || b.Width >= FlatButton.NamedIconWidth(b, b.Text, b.Font) - 1, state + ": the name of " + name + " is cut: " + b.Width);
                }
            };
            Require(named.All(n => tool(n).Text.Length > 0) && history.Text == "" && named.Select(n => tool(n).Glyph).SequenceEqual(new[] { ButtonGlyph.Recipes, ButtonGlyph.Masters, ButtonGlyph.Dice, ButtonGlyph.Presets }), "names: " + String.Join(" | ", named.Select(n => tool(n).Text)) + " | " + history.Text); fits("as it is");
            int[] lefts = named.Concat(new[] { "historyButton" }).Select(n => tool(n).Parent.Left).ToArray(); Require(lefts.SequenceEqual(lefts.OrderBy(x => x)), "order: " + String.Join(" ", lefts));
            var tip = (ToolTip)typeof(MainForm).GetField("supportTip", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Instance).GetValue(form); Require(tip.GetToolTip(tool("recipesIconButton")) == "Mini-presets", "Recipes hover: " + tip.GetToolTip(tool("recipesIconButton")));
            form.LayoutInstalledTools(heading, DpiMetrics.Px(form, 780)); Require(tool("recipesIconButton").Text == "", "Recipes keeps its name in 780: " + String.Join(" | ", named.Select(n => tool(n).Text)));
            form.LayoutInstalledTools(heading, DpiMetrics.Px(form, 560)); Require(named.All(n => tool(n).Text == ""), "names in 560");
            form.LayoutInstalledTools(heading); Require(named.All(n => tool(n).Text.Length > 0), "the names did not come back");
            // Hover texts (the user: "Add all"): each names what a click does, and none stays on a button that means something else.
            Func<string, string> hint = delegate(string field) { return tip.GetToolTip((Control)typeof(MainForm).GetField(field, System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Instance).GetValue(form)); };
            var texts = new Dictionary<string, string> { { "navSettings", "Settings, help and language" }, { "refreshLibraryButton", "Refresh (F5)" }, { "filterButton", "Ctrl+Shift+F" }, { "openArchiveButton", "Ctrl+O" }, { "openFolderButton", "Ctrl+Shift+O" },
                { "deepSearch", "Also searches the options inside bundles" }, { "addPartsButton", "Adds the ticked options to an extra outfit you already have" }, { "loadOrderButton", "The order of this fighter's extra outfits in the game" }, { "moveUpButton", MainForm.OrderHint }, { "moveDownButton", MainForm.OrderHint },
                { "settingsReapplyButton", "Puts your replacements back, for example after a game update" }, { "settingsHideAddons", "Add-ons then only show inside their main mod" }, { "uninstallToolsButton", "Removes Slotsloader and Native Core. REFramework and your mods stay" }, { "modsOffButton", MainForm.ModsOffHint },
                { "batchUninstallButton", "Your mod files stay in the library" }, { "batchDeleteButton", "Moves the mod files to the Recycle Bin" } };
            foreach (var t in texts) Require(hint(t.Key) == t.Value, "hover of " + t.Key + ": " + hint(t.Key));
            var chips = (ChipStrip)typeof(MainForm).GetField("installedChips", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Instance).GetValue(form); var kept = chips.Chips.ToList();
            chips.SetChips(new[] { ChipStrip.Stepper("#1 of 4"), ChipStrip.Good("Enabled") }); Rectangle place = chips.ChipBoundsForTest(0), other = chips.ChipBoundsForTest(1); Func<Rectangle, Point> middle = delegate(Rectangle r) { return new Point(r.Left + r.Width / 2, r.Top + r.Height / 2); };
            Require(chips.OverStepper(middle(place)) && !chips.OverStepper(middle(other)), "the place's hover reaches " + place + " / " + other); chips.SetChips(kept);
            report.Add("PASS: " + (texts.Count + 1) + " hover texts say what a click does (1.8).");
            report.Add("PASS: the Installed toolbar shows Recipes, World Tour, Random and Presets with icon and name and History as its icon; a narrow window drops names before anything overlaps (1.8).");
        }
    }
}
