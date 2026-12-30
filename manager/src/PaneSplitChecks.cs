using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: the panes the user can resize (PaneSplit, MainFormDetailSplit.cs) in `layout`, and the folder picker
    // (FolderPicker.cs, MainFormFolders.cs) in `ui-polish`. Explorer's dialog itself is not opened here.
    internal static class PaneSplitChecks
    {
        private const BindingFlags Flags = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
        [DllImport("user32.dll")] private static extern IntPtr SendMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);
        [DllImport("user32.dll")] private static extern int GetWindowLong(IntPtr window, int index);

        internal static void Panes(MainForm form, Control host, string context, List<string> report)
        {
            var split = Get<PaneSplit>(form, "detailSplit"); var library = Get<PaneSplit>(form, "librarySplit");
            Func<int, int> px = delegate(int logical) { return DpiMetrics.Px(form, logical); };
            Func<int> details = delegate { return split.Panel2.Width; }, options = delegate { return split.Panel1.Width; };
            Func<int> automatic = delegate { int w = split.Parent.Width; return px(w >= px(1050) ? 460 : w >= px(900) ? 390 : 340); };
            Action same = delegate { Require(split.Chosen == 0 && details() == automatic() && split.SplitterWidth == px(14), context + ": the untouched details are " + details() + " px, not " + automatic()); };
            same();
            int least = library.Panel1.Width;

            // The pane follows the pointer during the drag; a click that doesn't move chooses nothing.
            Point grip = Grip(split);
            Mouse(split, 0x201, grip); Mouse(split, 0x202, grip); same();
            int before = details();
            Mouse(split, 0x201, grip); Mouse(split, 0x200, new Point(grip.X + px(20), grip.Y));
            Require(split.Dragging && split.LineShown && details() == before - px(20), context + ": the details didn't follow the drag: " + before + " to " + details());
            Mouse(split, 0x202, new Point(grip.X + px(20), grip.Y));
            Require(!split.Dragging && details() == before - px(20) && split.Chosen > 0, context + ": the dragged width wasn't kept");

            Drag(split, px(-3000)); Require(options() == px(MainForm.OptionsLeast), context + ": widest details leave the options " + options() + " px");
            Inside(form, host, context + ", widest details");
            Drag(split, px(3000)); Require(details() == px(MainForm.DetailsLeast), context + ": narrowest details are " + details() + " px");
            Inside(form, host, context + ", narrowest details");
            foreach (Label caption in Labels(Get<Control>(form, "targetPanel"))) foreach (string text in new[] { caption.Text, caption.Text == "CHARACTER" ? "PERSONNAGE" : "NOM DE LA TENUE" })
                Require(TextRenderer.MeasureText(text, caption.Font, Size.Empty, TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine | TextFormatFlags.NoPadding).Width <= caption.Width, context + ": '" + text + "' is cut in the narrowest details (" + caption.Width + " px)");
            // Install all variants and Add to outfit keep their whole labels: in halves, by need, or one above the other.
            Control row = Get<Control>(form, "allVariantsRow"); FlatButton all = Get<FlatButton>(form, "allVariantsButton"), addTo = Get<FlatButton>(form, "addPartsButton"); string label = all.Text, addLabel = addTo.Text;
            object showAll = Get<object>(form, "showAllVariants"), showAdd = Get<object>(form, "showAddParts"); FieldInfo a = typeof(MainForm).GetField("showAllVariants", Flags), b = typeof(MainForm).GetField("showAddParts", Flags);
            a.SetValue(form, true); b.SetValue(form, true);
            foreach (string[] texts in new[] { new[] { label, addLabel }, new[] { "Installer toutes les variantes", "Ajouter à la tenue" } })
            {
                all.Text = texts[0]; addTo.Text = texts[1]; Invoke(form, "LayoutVariantRow"); Application.DoEvents();
                foreach (FlatButton button in new[] { all, addTo })
                    Require(TextRenderer.MeasureText(button.Text, button.Font, Size.Empty, TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine).Width <= button.Width && button.Right <= row.ClientSize.Width && button.Bottom <= row.ClientSize.Height, context + ": '" + button.Text + "' is cut in the narrowest details " + button.Bounds);
                Require(!all.Bounds.IntersectsWith(addTo.Bounds), context + ": Add to outfit overlaps Install all variants");
            }
            all.Text = label; addTo.Text = addLabel; a.SetValue(form, showAll); b.SetValue(form, showAdd); Invoke(form, "LayoutVariantRow");

            // Filters take the options' place and follow the drag; their pictures are only stretched until it ends.
            Invoke(form, "ShowFilters", true, false); Application.DoEvents();
            var filters = Get<FilterPanel>(form, "filterPanel"); grip = Grip(split);
            Mouse(split, 0x201, grip); Mouse(split, 0x200, new Point(grip.X - px(40), grip.Y)); Require(split.Dragging, context + ": the drag didn't start for Filters");
            Mouse(split, 0x202, grip); Application.DoEvents();
            Require(!split.Dragging && filters.Visible && filters.Width == options(), context + ": Filters didn't follow the drag");
            Invoke(form, "ShowFilters", false, false); Application.DoEvents();

            // A wide library clamps the details without losing their width, and Esc puts a pane back.
            split.Chosen = 3000; Invoke(form, "LayoutDetails"); int wide = details();
            Drag(library, px(3000));
            Require(library.Panel2.Width >= px(MainForm.LeastDetailPanel) && options() >= px(MainForm.OptionsLeast) && details() >= px(MainForm.DetailsLeast) && split.Chosen == 3000, context + ": a wide library left " + options() + " + " + details() + " px");
            Inside(form, host, context + ", widest library");
            Drag(library, px(-3000)); Require((GetWindowLong(Get<Control>(form, "modList").Handle, -16) & 0x00100000) == 0, context + ": the narrowest library shows a horizontal scroll bar");
            Drag(library, least - library.Panel1.Width); Require(Math.Abs(details() - wide) <= 2, context + ": the details didn't come back: " + details() + " of " + wide);
            split.Chosen = 0; Invoke(form, "LayoutDetails"); grip = Grip(split);
            Mouse(split, 0x201, grip); Mouse(split, 0x200, new Point(grip.X + px(20), grip.Y));
            var esc = Message.Create(split.Handle, 0x100, (IntPtr)(int)Keys.Escape, IntPtr.Zero); Require(((IMessageFilter)split).PreFilterMessage(ref esc), context + ": Esc is ignored in a drag"); same();

            // Saved and restored; 0 = automatic; older files have no DetailsWidth.
            Drag(split, px(24)); Drag(library, px(30)); int kept = split.Chosen, keptLibrary = library.Chosen, at = details(), libraryAt = library.Panel1.Width;
            string file = Path.Combine(AppConfig.DataDir, "pane-check.json");
            ((ViewPreferences)Invoke(form, "CaptureView")).Save(file);
            Mouse(split, 0x203, Grip(split)); Mouse(split, 0x202, Grip(split)); same();
            Mouse(library, 0x203, Grip(library)); Mouse(library, 0x202, Grip(library));
            Require(library.Chosen == 0 && library.Panel1.Width == px((int)Invoke(form, "DefaultLibraryFor")), context + ": a double-click left the library at " + library.Panel1.Width); same();
            FieldInfo saved = typeof(MainForm).GetField("viewPreferences", Flags); object old = saved.GetValue(form);
            ViewPreferences view = ViewPreferences.Load(file); File.Delete(file);
            Require(view.DetailsWidth == kept && view.LibraryWidth == keptLibrary && new ViewPreferences().DetailsWidth == 0, context + ": saved " + view.DetailsWidth + " / " + view.LibraryWidth);
            saved.SetValue(form, view); Invoke(form, "RestoreSplitters");
            Require(split.Chosen == kept && Math.Abs(details() - at) <= 2 && Math.Abs(library.Panel1.Width - libraryAt) <= 2, context + ": restored " + details() + " of " + at);
            saved.SetValue(form, old); split.Chosen = library.Chosen = 0; Invoke(form, "ApplyDpiMetrics"); same();
            report.Add("PASS: " + context + ": details pane drags live between 280 and what leaves the options 340, Filters follow, a wide library only clamps it, Esc and double-click, saved and restored; untouched " + automatic() + " px.");
        }

        internal static void Folders(MainForm form, string root, List<string> report)
        {
            string a = Path.Combine(root, "Mods A"), b = Path.Combine(root, "Mods B"); Directory.CreateDirectory(a); Directory.CreateDirectory(b);
            Require(FolderPicker.Clean("  \"" + a + "\\\" ") == a && FolderPicker.Clean(a.Replace('\\', '/')) == a, "quotes, spaces or slashes stay in a path");
            Require(FolderPicker.Clean("c:") == "c:\\" && FolderPicker.Clean("C:\\") == "C:\\" && FolderPicker.Clean("\\\\nas\\mods\\sf6\\") == "\\\\nas\\mods\\sf6", "a drive or share is cleaned wrongly");
            foreach (string bad in new[] { null, "", "Mods", "C:Mods", "http://a.b/c", "\"\"", "C:\\a|b", "\\mods" }) Require(FolderPicker.Clean(bad) == "", "not a full path, but taken: " + bad);
            string deep = "C:\\" + String.Join("\\", Enumerable.Repeat("a long folder name", 20)); Require(FolderPicker.Clean(deep + "\\") == deep, "a long path is refused");
            Require(FolderPicker.NotListed(new[] { a + "\\" }, new[] { a.ToUpperInvariant(), b, b + "\\", "" }).SequenceEqual(new[] { b }), "listed folders are not skipped");
            Require(FolderPicker.StartFolder(a, b) == a && FolderPicker.StartFolder(Path.Combine(a, "gone", "deeper"), b) == a && FolderPicker.StartFolder("", b) == b && FolderPicker.StartFolder("", b + "-gone") == null && FolderPicker.StartFolder(null, null) == null, "the start folder rule");
            report.Add("PASS: folder paths: quotes, spaces, slashes, drives, shares and long paths; listed folders skipped whatever their case or trailing backslash; the dialog starts in the folder, its nearest parent, or the last library.");

            var config = Get<AppConfig>(form, "config"); var rows = Get<ListBox>(form, "settingsLibraries"); List<string> before = config.Libraries;
            string settings = Path.Combine(AppConfig.DataDir, "settings.json"); byte[] file = File.Exists(settings) ? File.ReadAllBytes(settings) : null;
            string askedTitle = null, askedStart = null; string[] answer = null; bool several = false;
            FolderPicker.Answer = delegate(string title, string start, bool many) { askedTitle = title; askedStart = start; several = many; return answer; };
            try
            {
                Invoke(form, "ShowPage", Get<Panel>(form, "settingsPage")); Invoke(form, "LoadSettingsFields"); Invoke(form, "ShowSettingsTab", false); rows.Items.Clear(); Application.DoEvents();
                var add = (FlatButton)Get<Panel>(form, "settingsPage").Controls.Find("addLibraryButton", true).Single();
                answer = null; add.PerformClick(); Require(rows.Items.Count == 0 && several && askedTitle.Length > 0, "Cancel added a library, or only one folder can be chosen");
                answer = new[] { a, b, a + "\\" }; add.PerformClick();
                Require(rows.Items.Cast<string>().SequenceEqual(new[] { a, b }) && rows.SelectedIndex == 1 && config.Libraries == before, "Add didn't list both folders until Save settings");
                answer = new[] { a.ToLowerInvariant() }; add.PerformClick(); Require(rows.Items.Count == 2 && rows.SelectedIndex == 0 && askedStart == b, "a listed folder was added again, or the dialog didn't start in the last library: " + askedStart);
                rows.Items.Clear(); form.PasteLibraries(new DataObject(DataFormats.UnicodeText, "\"" + a + "\"\r\n" + b)); Require(rows.Items.Count == 2, "pasted paths were not added");
                rows.Items.Clear(); form.PasteLibraries(new DataObject(DataFormats.FileDrop, new[] { b })); Require(rows.Items.Count == 1, "a pasted folder was not added");
                form.PasteLibraries(new DataObject(DataFormats.UnicodeText, a + "-gone")); Require(rows.Items.Count == 1 && Get<Label>(form, "settingsStatus").ForeColor == Palette.Red, "a pasted path that doesn't exist says nothing");

                // Dropped folders become rows; a dropped archive still opens (CheckDrop).
                rows.Items.Clear(); var overlay = Get<DropOverlay>(form, "dropOverlay"); var package = Get<ModPackage>(form, "package");
                var drop = new DragEventArgs(new DataObject(DataFormats.FileDrop, new[] { a, b }), 0, 10, 10, DragDropEffects.Copy | DragDropEffects.Link, DragDropEffects.None);
                typeof(Control).GetMethod("OnDragEnter", Flags).Invoke(form, new object[] { drop });
                Require(drop.Effect == DragDropEffects.Copy && overlay.Visible && overlay.Accepting, "folders over the library list are refused");
                typeof(Control).GetMethod("OnDragDrop", Flags).Invoke(form, new object[] { drop });
                Require(!overlay.Visible && rows.Items.Count == 2 && Get<ModPackage>(form, "package") == package && config.Libraries == before, "dropped folders were not added to the list");

                // AddLibraryFolders: used and saved at once.
                config.Libraries = new List<string> { a }; answer = null; Require(!form.AddLibraryFolders() && config.Libraries.Count == 1, "Cancel changed the libraries");
                answer = new[] { a + "\\", b }; Require(form.AddLibraryFolders() && config.Libraries.SequenceEqual(new[] { a, b }) && Json.Read<AppConfig>(settings).Libraries.SequenceEqual(new[] { a, b }), "the picked library wasn't saved");
                DateTime end = DateTime.UtcNow.AddSeconds(20); while (form.Working && DateTime.UtcNow < end) { Application.DoEvents(); System.Threading.Thread.Sleep(10); }
                Require(!form.Working, "the library wasn't read again"); 
                report.Add("PASS: Add takes several folders, skips listed ones and waits for Save settings; paste and drop onto the list do the same; AddLibraryFolders saves and reads the library at once; Cancel changes nothing.");
            }
            finally
            {
                FolderPicker.Answer = null; config.Libraries = before; rows.Items.Clear();
                if (file == null) File.Delete(settings); else File.WriteAllBytes(settings, file);
            }
        }

        // Every part of the details is inside the pane, whole.
        private static void Inside(MainForm form, Control host, string context)
        {
            Control pane = Get<PaneSplit>(form, "detailSplit").Panel2; Rectangle room = pane.RectangleToScreen(pane.ClientRectangle);
            foreach (string name in new[] { "targetCharacter", "outfitName", "modeToggle", "preview", "componentTitle" })
            {
                Control part = Get<Control>(form, name); Rectangle at = part.RectangleToScreen(part.ClientRectangle);
                Require(at.Left >= room.Left && at.Right <= room.Right && at.Width > 0, context + ": " + name + " leaves the pane");
            }
            foreach (string name in new[] { "installButton", "previewButton", "libraryUninstallButton", "componentTab", "filesTab" })
            {
                Control part = Get<Control>(form, name);
                Require(part.Left >= 0 && part.Right <= part.Parent.ClientSize.Width, context + ": " + name + " is cut");
            }
        }
        private static IEnumerable<Label> Labels(Control panel) { return panel.Controls.OfType<Label>().ToList(); }
        private static Point Grip(PaneSplit split) { Rectangle r = split.SplitterRectangle; return new Point(r.Left + r.Width / 2, r.Height / 2); }
        private static void Mouse(PaneSplit split, int message, Point at)
        {
            SendMessage(split.Handle, message, (IntPtr)(message == 0x202 ? 0 : 1), (IntPtr)((at.Y << 16) | (at.X & 0xFFFF)));
        }
        private static void Drag(PaneSplit split, int by)
        {
            Point from = Grip(split), to = new Point(Math.Max(-30000, Math.Min(30000, from.X + by)), from.Y);
            Mouse(split, 0x201, from); Mouse(split, 0x200, to); Mouse(split, 0x202, to); Application.DoEvents();
        }
        private static T Get<T>(object o, string name) { return (T)o.GetType().GetField(name, Flags).GetValue(o); }
        private static object Invoke(object o, string name, params object[] args) { return o.GetType().GetMethods(Flags).First(m => m.Name == name && m.GetParameters().Length == args.Length).Invoke(o, args); }
        private static void Require(bool yes, string reason) { if (!yes) throw new InvalidOperationException(reason); }
    }
}
