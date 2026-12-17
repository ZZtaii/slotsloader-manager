using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.3: Gear → Language. Automatic follows the Windows display language (Lang.FromWindows); a choice is kept in
    // Data\language.txt. The interface is built once, so a new language shows after a restart.
    internal sealed partial class MainForm
    {
        private ToolStripMenuItem BuildLanguageMenu()
        {
            // In another language the item also says "Language", so anyone can find the way back to English.
            var item = new ToolStripMenuItem(Lang.IsEnglish ? "Language" : Lang.T("Language") + " (Language)");
            var menu = (ToolStripDropDownMenu)item.DropDown;
            menu.ShowImageMargin = false; menu.ShowCheckMargin = true; menu.BackColor = Palette.Surface; menu.ForeColor = Palette.Text; menu.Font = Palette.Normal;
            menu.Renderer = new ToolStripProfessionalRenderer(new DarkMenuColors());
            item.DropDownOpening += delegate
            {
                item.DropDownItems.Clear();
                string saved = Lang.SavedChoice();
                var auto = new System.Windows.Forms.ToolStripMenuItem(Lang.T("Automatic, like Windows ({0})", Lang.Find(Lang.FromWindows()).Name)) { Checked = saved.Length == 0, Tag = Lang.Available[0] };
                auto.Click += delegate { ChooseLanguage(""); };
                item.DropDownItems.Add(auto);
                item.DropDownItems.Add(new ToolStripSeparator());
                foreach (Lang.Language language in Lang.Available)
                {
                    Lang.Language l = language;
                    // Each language in its own words (WinForms' own item: never translated, Tag tells Lang.TranslateItems);
                    // a translator's file says so after the name.
                    string label = l.FilePath == null ? l.Name : l.Name + " · " + (String.IsNullOrEmpty(l.Credits) ? Lang.T("translation file") : l.Credits);
                    var entry = new System.Windows.Forms.ToolStripMenuItem(label) { Checked = saved == l.Id, Tag = l };
                    entry.Click += delegate { ChooseLanguage(l.Id); };
                    item.DropDownItems.Add(entry);
                }
                // A translation kit (tools/lang/kit.py): a translator's draft or a community translation (LangKit.cs).
                item.DropDownItems.Add(new ToolStripSeparator());
                item.DropDownItems.Add(new ToolStripMenuItem("Add a translation file…", null, delegate { AddTranslationFile(); }) { Enabled = !busy });
                if (Lang.Available.Any(l => l.FilePath != null))
                    item.DropDownItems.Add(new ToolStripMenuItem("Remove translation files", null, delegate { RemoveTranslationFiles(); }) { Enabled = !busy });
            };
            item.DropDownItems.Add("…");   // a placeholder so the arrow shows; filled when it opens
            RoomyMenu(menu);
            return item;
        }

        // Choosing is the consent (like Update): the Manager restarts in the new language without asking. While it is
        // working, the choice is saved and shows at the next start. No popups (PolishChecks.PopupAllowList).
        private void ChooseLanguage(string choice, bool reload = false)
        {
            if (choice == Lang.SavedChoice() && !reload) return;
            try { Lang.SaveChoice(choice); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Error(ex); return; }
            string next = choice.Length == 0 ? Lang.FromWindows() : choice;
            if (next == Lang.Current && !reload) return;   // automatic and the same language as now: nothing to restart for
            if (busy || NoRelaunch) { SetPageStatus(currentPage, Lang.T("The Manager shows {0} the next time it starts.", Lang.Find(next).Name), Palette.Green); return; }
            try
            {
                if (LinuxPlatform.IsLinux) { LinuxPlatform.RequestRelaunch(); Close(); return; }
                string exe = Application.ExecutablePath;
                Process.Start(new ProcessStartInfo(exe) { UseShellExecute = false, WorkingDirectory = Path.GetDirectoryName(exe) });
                Close();
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Error(new IOException(Lang.T("Couldn't restart: {0} Start Slotsloader Manager again.", ex.Message))); }
        }

        // A translation kit (.xlsx) or catalogue (.txt): kept in Data\lang and chosen, then the restart. Rows naming a
        // {n} the English lacks are listed in the status line instead, so the translator can fix them first.
        private void AddTranslationFile()
        {
            string path;
            using (var pick = new OpenFileDialog { Title = Lang.T("Add a translation file"), Filter = Lang.T("Translation files") + " (*.xlsx; *.txt)|*.xlsx;*.txt", CheckFileExists = true })
            {
                if (pick.ShowDialog(this) != DialogResult.OK) return;
                path = pick.FileName;
            }
            Lang.Language language;
            LangKit.Kit kit;
            try
            {
                kit = LangKit.Read(path);
                if (!Lang.Drawable(kit.Code)) throw new InvalidOperationException("Japanese, Korean and Chinese can't be shown in the Linux version yet.");
                language = LangKit.Install(kit, Path.GetFileName(path));
            }
            catch (Exception ex)
            {
                if (ex is OutOfMemoryException) throw;
                if (ex is IOException && !(ex is FileNotFoundException))
                    ex = new IOException(Lang.T("Couldn't read the file: {0} If it is open in Excel, save it and try again.", ex.Message));
                Error(ex);
                return;
            }
            if (language == null) return;
            if (kit.MismatchedRows.Count > 0)
            {
                try { Lang.SaveChoice(language.Id); }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Error(ex); return; }
                string rows = String.Join(", ", kit.MismatchedRows.Take(12)) + (kit.MismatchedRows.Count > 12 ? ", …" : "");
                SetPageStatus(currentPage, Lang.T("{0}: {1} texts translated.", language.Name, kit.Pairs.Count) + " "
                    + Lang.T(kit.IsText ? "These lines show English because they name a number in braces the English doesn't have: {0}." : "These rows show English because they name a number in braces the English doesn't have: {0}.", rows)
                    + " " + Lang.T("The Manager shows {0} the next time it starts.", language.Name), Palette.Accent);
                return;
            }
            ChooseLanguage(language.Id, true);
        }

        private void RemoveTranslationFiles()
        {
            string active = Lang.Current;
            bool inUse = active.StartsWith(Lang.FilePrefix, StringComparison.Ordinal);
            int removed;
            try { removed = LangKit.RemoveAll(); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Error(ex); return; }
            if (!inUse) { SetPageStatus(currentPage, removed == 1 ? Lang.T("Removed 1 translation file.") : Lang.T("Removed {0} translation files.", removed), Palette.Green); return; }
            string builtIn = active.Substring(Lang.FilePrefix.Length);
            ChooseLanguage(Lang.Known(builtIn) ? builtIn : "", true);   // the built-in text of the same language, or Automatic
        }
    }
}
