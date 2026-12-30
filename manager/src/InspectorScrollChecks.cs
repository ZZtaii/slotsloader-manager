using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.0.8 (the user): the Mod library inspector scrolls when its details don't fit (OverlayScroll.cs,
    // MainFormInspectorScroll.cs). Part of --filter-check (same hidden library window).
    internal static partial class FilterChecks
    {
        // 1.8 (the user: "can 2nd pane scroll bar be hidden when not in use").
        private static void CheckOptionsBar(string root)
        {
            // The options list: no bar while nothing moves, a thin one while it scrolls, and no option ticked beside it.
            using (var host = new Form { FormBorderStyle = FormBorderStyle.None, ShowInTaskbar = false, StartPosition = FormStartPosition.Manual, Location = new Point(-32000, -32000), ClientSize = new Size(300, 200) })
            using (var tree = new OptionTree { Dock = DockStyle.Fill })
            {
                host.Controls.Add(tree); host.Show();
                tree.Nodes.Add(new OptionNode("One")); Application.DoEvents(); Require(!tree.ThumbShown && tree.MaxOffset == 0 && tree.ClientSize.Width == host.ClientSize.Width, "a list that fits shows a bar: " + tree.ThumbShown + ", " + tree.MaxOffset + ", list " + tree.ClientSize + ", window " + host.ClientSize);
                tree.BeginUpdate(); for (int i = 0; i < 30; i++) tree.Nodes.Add(new OptionNode("Option " + i) { Tag = new ModComponent { Id = "o" + i, Name = "Option " + i } }); tree.EndUpdate();
                Require(tree.ThumbShown && tree.ClientSize.Width == host.ClientSize.Width && tree.ThumbBounds.Right <= tree.ClientSize.Width, "a long list doesn't show its bar when it opens: " + tree.ThumbBounds);
                Action rest = delegate { DateTime until = DateTime.UtcNow.AddMilliseconds(OverlayScroller.HideDelayMs + 400); while (DateTime.UtcNow < until) { Application.DoEvents(); Thread.Sleep(20); } };
                rest(); Require(!tree.ThumbShown, "the bar stays while the list is not in use");
                MethodInfo wheel = typeof(OptionTree).GetMethod("OnMouseWheel", PrivateInstance), down = typeof(OptionTree).GetMethod("OnMouseDown", PrivateInstance), move = typeof(OptionTree).GetMethod("OnMouseMove", PrivateInstance);
                wheel.Invoke(tree, new object[] { new MouseEventArgs(MouseButtons.None, 0, 50, 50, -120) }); int once = tree.Offset, top = tree.ThumbBounds.Top;
                Require(once > 0 && tree.ThumbShown && tree.AutoScrollPosition.Y == -once, "wheel: " + once); Application.DoEvents(); SaveShot(host, tree, Path.Combine(root, "options-bar.png"));
                down.Invoke(tree, new object[] { new MouseEventArgs(MouseButtons.Left, 1, tree.ClientSize.Width - 3, tree.ThumbBounds.Bottom + 10, 0) });
                Require(tree.Offset > once && tree.ThumbBounds.Top > top && !tree.VisibleNodes.Any(n => n.Checked), "a press beside the bar: offset " + tree.Offset + ", ticked " + tree.VisibleNodes.Count(n => n.Checked));
                tree.ScrollTo(Int32.MaxValue, true); Require(tree.Offset == tree.MaxOffset && tree.ThumbBounds.Bottom <= tree.ClientSize.Height, "the end: " + tree.Offset + " / " + tree.MaxOffset);
                Require(tree.OffsetForThumbTravel(0, tree.ClientSize.Height) >= tree.MaxOffset && tree.OffsetForThumbTravel(50, 0) == 50, "dragging");
                rest(); move.Invoke(tree, new object[] { new MouseEventArgs(MouseButtons.None, 0, 100, 50, 0) }); Require(!tree.ThumbShown, "the bar shows for a pointer over the options");
                move.Invoke(tree, new object[] { new MouseEventArgs(MouseButtons.None, 0, tree.ClientSize.Width - 3, 50, 0) }); Require(tree.ThumbShown, "no bar at the right edge");
                down.Invoke(tree, new object[] { new MouseEventArgs(MouseButtons.Left, 1, 100, 50, 0) }); Require(tree.VisibleNodes.Count(n => n.Checked) == 1, "a press on an option");
                tree.BeginUpdate(); while (tree.Nodes.Count > 2) tree.Nodes.RemoveAt(2); tree.EndUpdate(); Require(!tree.ThumbShown && tree.Offset == 0, "a list that became short: offset " + tree.Offset);
            }
        }

        private static void CheckInspectorScroll(string root, List<string> report)
        {
            using (Window w = Open(root, null, new Size(1110, 610), SearchFixture()))
            {
                MainForm form = w.Form;
                StartChecks.OpenMod(form); form.ShowFilters(false, false); Settle(w.Host);
                OverlayScroller scroller = form.InspectorScroller;
                Control inspector = scroller.Content;
                Label description = Get<Label>(form, "packageDescription");
                Panel mode = Get<Panel>(form, "modePanel"), replaces = Get<Panel>(form, "replacesPanel");
                ConflictView conflicts = Get<ConflictView>(form, "conflictView");
                Func<Control, Rectangle> inView = delegate(Control c) { return scroller.RectangleToClient(c.RectangleToScreen(c.ClientRectangle)); };
                // Short details: nothing to scroll, no thumb, the wheel is left to the controls.
                description.Text = "Hover an option to preview it."; Settle(w.Host);
                Require(!scroller.CanScroll && scroller.Offset == 0 && !scroller.ThumbShown && inspector.Height == scroller.ClientSize.Height && !scroller.Wheel(-120), "short inspector scrolls: content " + inspector.Height + " / " + scroller.ClientSize.Height);
                Require(inView(mode).Bottom <= scroller.ClientSize.Height, "INSTALL AS below the column without scrolling");
                // A long description gets the lines there is room for while compact (1.8), the picture keeps its share and INSTALL AS
                // stays in view (the user)...
                string longText = String.Join(" ", Enumerable.Repeat("This option replaces the jacket with a cropped version, keeps the original boots and adds three colour variants that follow the outfit's CMD.", 9));
                description.Text = longText; Settle(w.Host); int shownLines = description.Height;
                int needed = TextRenderer.MeasureText(longText, description.Font, new Size(description.ClientSize.Width, Int32.MaxValue), TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl).Height;
                Require(!form.InspectorDetailsOpen && description.Height >= DpiMetrics.Px(form, 24) && description.Height < needed && Get<PictureBox>(form, "preview").Parent.Height >= DpiMetrics.Px(form, MainForm.InspectorPreviewMin) && !scroller.CanScroll && inView(mode).Bottom <= scroller.ClientSize.Height, "compact long description: label " + description.Height + ", can scroll " + scroller.CanScroll);
                // ...until the user scrolls down over the inspector: it wraps in full, the column scrolls (the preview keeps its
                // minimum), the wheel step is applied and the thumb (thin, at the right edge, in the theme) shows.
                Control preview = Get<PictureBox>(form, "preview").Parent;
                Require(scroller.Wheel(-120) && form.InspectorDetailsOpen && description.Height >= needed && scroller.CanScroll && inspector.Height > scroller.ClientSize.Height && preview.Height >= DpiMetrics.Px(form, MainForm.InspectorPreviewMin), "expanded description: label " + description.Height + " / text " + needed + ", content " + inspector.Height + " / " + scroller.ClientSize.Height + ", preview " + preview.Height);
                Require(scroller.Offset == DpiMetrics.Px(form, OverlayScroller.WheelStep) && inspector.Top == -scroller.Offset && scroller.ThumbShown, "wheel: offset " + scroller.Offset);
                Rectangle thumb = scroller.ThumbBounds;
                Require(thumb.Width == DpiMetrics.Px(form, OverlayScroller.ThumbWidth) && thumb.Right == scroller.ClientSize.Width - DpiMetrics.Px(form, 2) && thumb.Height < scroller.ClientSize.Height && thumb.Top > 0, "thumb " + thumb);
                SaveShot(w.Host, scroller, Path.Combine(root, "inspector-scroll.png"));
                Require(scroller.ScrollTo(Int32.MaxValue, true) && scroller.Offset == scroller.MaxOffset && inView(mode).Bottom <= scroller.ClientSize.Height + 1 && inView(mode).Bottom >= scroller.ClientSize.Height - DpiMetrics.Px(form, 20), "scrolled to the end: INSTALL AS at " + inView(mode));
                int topBefore = thumb.Top; Require(scroller.ThumbBounds.Top > topBefore, "thumb did not follow the offset");
                DateTime until = DateTime.UtcNow.AddMilliseconds(OverlayScroller.HideDelayMs + 400);
                while (DateTime.UtcNow < until) { Application.DoEvents(); Thread.Sleep(20); }
                Require(!scroller.ThumbShown, "thumb still shown after scrolling stopped");
                // Focus moving to a control out of view brings it into view.
                scroller.ScrollTo(scroller.MaxOffset, false);
                scroller.ScrollIntoView(Get<Label>(form, "componentTitle"));
                Require(inView(Get<Label>(form, "componentTitle")).Top >= 0, "scroll into view: title at " + inView(Get<Label>(form, "componentTitle")));
                // Another mod: compact again, at the top. REPLACES notes show their headlines and "Scroll for details".
                typeof(MainForm).GetMethod("CollapseInspectorDetails", PrivateInstance).Invoke(form, null);
                Require(!form.InspectorDetailsOpen && scroller.Offset == 0, "another mod did not make the inspector compact");
                description.Text = "Enable first"; Settle(w.Host);
                typeof(MainForm).GetMethod("ShowModeNotice", PrivateInstance).Invoke(form, new object[] { null, null, null, false });   // as in Replace original, where REPLACES shows
                replaces.Visible = true;
                string note = "natives/stm/product/charparam/esf files (+5) already has 'Bundle Sakura as Ryu (WT) - C2 · Combined Hair + Barefoot' (enabled, installed 19 Oct 18:03, 151 files) · this install overrides 16 of its 151 files; 135 stay active";
                var slot = new ReplaceConflict { Kind = "slot", ModName = "Bundle Sakura as Ryu (WT) - C2 · Combined Hair + Barefoot", Enabled = true, NewWins = true, TheirFiles = 151, Shared = 16, InstalledUtc = new DateTime(2026, 10, 19, 17, 3, 0, DateTimeKind.Utc).ToString("o"), Areas = new List<string> { "Ryu Outfit 1 (esf001/001)" } };
                var stack = new ReplaceConflict { Kind = "stack", ModName = "Stage Lighting Overhaul", Enabled = true, Areas = new List<string> { "natives/stm/product/gui/data" } };
                string[] p1 = ReplacePlanner.ConflictParagraphs(slot), p2 = ReplacePlanner.ConflictParagraphs(stack);
                Require(p1[0].EndsWith("already has 'Bundle Sakura as Ryu (WT) - C2 · Combined Hair + Barefoot'.") && p1[1].StartsWith("Enabled · installed ") && p1[1].Contains(" · 151 files. This install overrides 16 of them; the other 135 stay active") && p2[1] == "Enabled · no shared files, so both stay installed.", "paragraphs: " + String.Join(" / ", p1.Concat(p2)));
                conflicts.SetEntries(new[] { new ConflictView.Entry { Text = p1[0], Detail = p1[1], Color = Palette.Accent, Link = "Uninstall 'Bundle Sakura as Ryu (WT) - C2'" }, new ConflictView.Entry { Text = p2[0], Detail = p2[1], Color = Palette.Text }, new ConflictView.Entry { Text = note, Color = Palette.Muted } });
                typeof(MainForm).GetMethod("SizeReplacesPanel", PrivateInstance).Invoke(form, null); Settle(w.Host);
                Require(conflicts.Compact && conflicts.HidesDetails(conflicts.ClientSize.Width) && form.ExpandHintShown && inView(mode).Bottom <= scroller.ClientSize.Height && !scroller.CanScroll, "compact notes: INSTALL AS at " + inView(mode) + ", can scroll " + scroller.CanScroll + ", hint " + form.ExpandHintShown);
                SaveShot(w.Host, replaces, Path.Combine(root, "inspector-replaces-compact.png"));
                Require(scroller.Wheel(-120) && form.InspectorDetailsOpen && !conflicts.Compact && !form.ExpandHintShown, "a wheel turn did not open the notes (or the hint stayed)");
                Settle(w.Host);
                int full = conflicts.PreferredHeightFor(conflicts.ClientSize.Width);
                Require(conflicts.Entries.All(e => e.MaxLines >= 50) && conflicts.ClientSize.Height >= full && full > 4 * TextRenderer.MeasureText("Ag", conflicts.Font).Height, "notes cut: view " + conflicts.ClientSize.Height + " / needed " + full);
                Require(scroller.MaxOffset >= 0 && inspector.Height >= scroller.ClientSize.Height, "content shorter than the column");
                scroller.ScrollIntoView(replaces); SaveShot(w.Host, replaces, Path.Combine(root, "inspector-replaces-notes.png"));
                // 1.8 (the user): a mod against nine others: compact, two and "Show all"; opened, all nine, and the last one can be scrolled to.
                MethodInfo size = typeof(MainForm).GetMethod("SizeReplacesPanel", PrivateInstance), collapse = typeof(MainForm).GetMethod("CollapseInspectorDetails", PrivateInstance), all = typeof(MainForm).GetMethod("ShowAllConflicts", PrivateInstance);
                collapse.Invoke(form, null); int asked = 0;
                var nine = Enumerable.Range(1, 9).Select(i => new ConflictView.Entry { Text = "Fighter " + i + " Outfit 5 already has 'Mod " + i + "'.", Detail = p1[1], Color = Palette.Accent, Link = "Uninstall 'Mod " + i + "'", In = i > 2 ? ConflictView.Part.Full : ConflictView.Part.Both }).ToList();
                nine.Add(new ConflictView.Entry { Text = "7 more mods change this too.", Color = Palette.Accent, Link = "Show all", MaxLines = 1, In = ConflictView.Part.Compact, OnLink = delegate { asked++; all.Invoke(form, null); } });
                conflicts.SetEntries(nine); size.Invoke(form, null); Settle(w.Host);
                Require(conflicts.Compact && conflicts.ShownEntries.Count() == 3 && conflicts.ShownEntries.Last().Link == "Show all" && !conflicts.AccessibleDescription.Contains("Show all"), "nine, compact: " + conflicts.ShownEntries.Count());
                Require(conflicts.Activate(9) && asked == 1 && form.InspectorDetailsOpen, "Show all did not open the list"); Settle(w.Host);
                Require(conflicts.ShownEntries.Count() == 9 && conflicts.ShownEntries.All(e => e.Link.StartsWith("Uninstall")) && conflicts.ClientSize.Height >= conflicts.PreferredHeightFor(conflicts.ClientSize.Width), "nine, opened: " + conflicts.ShownEntries.Count() + " in " + conflicts.ClientSize.Height);
                Require(scroller.CanScroll && scroller.Offset > 0 && inView(replaces).Top >= 0, "Show all: the list is not in view: " + inView(replaces));
                for (int i = 0; i < 200 && scroller.Wheel(-120) && scroller.Offset < scroller.MaxOffset; i++) { }
                Require(scroller.Offset == scroller.MaxOffset && inView(conflicts).Bottom <= scroller.ClientSize.Height, "the last of nine can't be reached: " + inView(conflicts));
                report.Add("  1110x610 @ " + form.DeviceDpi + " DPI: column " + scroller.ClientSize.Height + " px, long description content " + needed + " px text, thumb " + thumb.Width + "x" + thumb.Height);
            }
            // 1.8: with more room a short description leaves the rest to the picture's box, as in 1.7; a long one takes it, and the
            // picture is no taller than its shape asks for. INSTALL AS and the rows above it stay where they are.
            using (Window w = Open(root, null, new Size(1460, 920), SearchFixture()))
            {
                MainForm form = w.Form; StartChecks.OpenMod(form); form.ShowFilters(false, false); Settle(w.Host);
                typeof(MainForm).GetMethod("ShowModeNotice", PrivateInstance).Invoke(form, new object[] { null, null, null, false }); Settle(w.Host);
                Label description = Get<Label>(form, "packageDescription"), title = Get<Label>(form, "packageTitle"); Control picture = Get<PictureBox>(form, "preview").Parent;
                Panel mode = Get<Panel>(form, "modePanel"), target = Get<Panel>(form, "targetPanel"); Func<Control, Rectangle> at = c => w.Host.RectangleToClient(c.RectangleToScreen(c.ClientRectangle));
                description.Text = "C1 costume with 10 colours."; Settle(w.Host); Rectangle modeShort = at(mode), targetShort = at(target);
                Require(picture.Height > picture.Width * 9 / 16 + DpiMetrics.Px(form, 32) && Math.Abs(at(description).Bottom - targetShort.Top) <= DpiMetrics.Px(form, 2) && !form.InspectorScroller.CanScroll, "a short description: picture " + at(picture) + ", text " + at(description) + ", rows from " + targetShort);
                SaveShot(w.Host, form.InspectorScroller, Path.Combine(root, "inspector-short.png"));
                string longer = String.Join(" ", Enumerable.Repeat("Replaces the jacket with a cropped version and keeps the original boots.", 7)); int steps = 0;   // by less than a line each time, up to the text that just fits
                do { description.Text = longer; Settle(w.Host); longer += " Keeps the original boots."; } while (picture.Height > picture.Width * 9 / 16 + 2 && ++steps < 200);
                int needed = TextRenderer.MeasureText(description.Text, description.Font, new Size(description.ClientSize.Width, Int32.MaxValue), TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl).Height;
                Require(description.Height >= needed && !form.InspectorDetailsOpen && !form.InspectorScroller.CanScroll, "a description with room: " + description.Height + " of " + needed);
                Require(Math.Abs(picture.Height - picture.Width * 9 / 16) <= 2, "the picture's box without a picture: " + picture.Size);
                // Too long for the room: cut after a whole line, whatever this window's scale is
                int one = TextRenderer.MeasureText("Ag", description.Font, new Size(9999, 9999), TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl).Height;
                description.Text = longer + " " + longer + " " + longer; Settle(w.Host);
                Require((description.Height - DpiMetrics.Px(form, 4)) % one == 0 && description.Height > 5 * one && !form.InspectorScroller.CanScroll, "cut inside a line: " + description.Height + " px, a line has " + one);
                Require(at(mode) == modeShort && at(target) == targetShort, "INSTALL AS moved with the description: " + modeShort + " to " + at(mode));
                Rectangle name = w.Host.RectangleToClient(title.RectangleToScreen(title.ClientRectangle)), box = w.Host.RectangleToClient(picture.RectangleToScreen(picture.ClientRectangle));
                Require(name.Right <= box.Left && Math.Abs(name.Top - box.Top) <= DpiMetrics.Px(form, 2) && title.AutoEllipsis, "the name is not beside the picture: " + name + " / " + box);
            }
        }
        private static void SaveShot(Control host, Control part, string file)
        {
            // The part itself (a form's DrawToBitmap includes its frame, so a crop by client coordinates was off).
            using (var bmp = new Bitmap(Math.Max(1, part.Width), Math.Max(1, part.Height))) { part.DrawToBitmap(bmp, new Rectangle(0, 0, bmp.Width, bmp.Height)); bmp.Save(file, ImageFormat.Png); }
        }
    }
}
