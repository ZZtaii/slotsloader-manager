using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 3 Dec 2026: "Name in game" (InGameNames.cs, GameNameMap.cs) on the Installed page (its button, or F2) and in Load
    // order (its button, or F2; OutfitOrderForm.Rename). The user: a button, not a right-click action. Names are written
    // at once; Undo gives the ones before back.
    internal sealed partial class MainForm
    {
        private FlatButton gameNameButton;
        private string namesChangedStatus;   // names saved from Load order, refreshed when it closes (ShowOutfitOrder)

        private void WireGameNames()
        {
            installedList.KeyDown += delegate(object sender, KeyEventArgs e)
            {
                if (e.KeyCode != Keys.F2 || e.Modifiers != Keys.None || busy) return;
                InstalledOutfit o = GetInstalledSelection(); if (o == null) return;
                e.Handled = e.SuppressKeyPress = true;
                RenameInGame(o);
            };
        }

        // The names an outfit's window lists: its own name (an outfit the Manager installed, InGameNames) first, then what
        // Slotsloader built for it at the last SF6 start (GameNameMap). Empty when there is nothing to name; `why` says why.
        private List<NameRow> GameNameRows(InstalledOutfit o, out string why)
        {
            why = null; var rows = new List<NameRow>();
            if (o == null) { why = "Select an extra outfit."; return rows; }
            if (InGameNames.WhyNot(o) == null) rows.Add(new NameRow { Kind = NameRow.Outfit, Key = o.Name, Own = o.Name, Given = String.IsNullOrWhiteSpace(o.GameName) ? null : o.GameName });
            try { rows.AddRange(GameNameMap.Rows(config.GameRoot, GameNameMap.SourceOf(config.CostumeRoot, o.Folder))); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            if (rows.Count == 0) why = o.WholeArchive ? "Start SF6 once: Slotsloader lists this outfit's copies then, and they can be named here." : InGameNames.WhyNot(o);
            return rows;
        }

        // Opens the names window and writes what changed; true when something did (Undo puts it back)
        internal bool RenameInGame(InstalledOutfit o, IWin32Window owner = null, bool refreshNow = true)
        {
            if (busy || o == null) return false;
            string why; List<NameRow> before = GameNameRows(o, out why);
            if (why != null) { SetPageStatus(installedPage, why, Palette.Muted); return false; }
            List<NameRow> after;
            using (var form = new GameNamesForm(o, before))
            {
                if (Program.Headless || form.ShowDialog(owner ?? this) != DialogResult.OK) return false;
                after = form.Rows;
            }
            if (!after.Where((r, i) => r.Given != before[i].Given).Any()) return false;
            string done = "Names in game for " + o.Character + " · " + o.Name;
            if (!WriteGameNames(o, after, "The names could not be saved: ")) return false;
            string folder = o.Folder;
            OfferUndo(done + " changed", delegate
            {
                InstalledOutfit now = (installed ?? new List<InstalledOutfit>()).FirstOrDefault(i => String.Equals(i.Folder, folder, StringComparison.OrdinalIgnoreCase)) ?? o;
                if (WriteGameNames(now, before, "The names could not be put back: ")) RefreshInstalled("✓ Undone: " + done + ".");
            });
            NameRow own = after.FirstOrDefault(r => r.Kind == NameRow.Outfit);
            string saved = "✓ " + done + " saved" + (own != null && own.Given != null ? " (\"" + own.Given + "\")" : "") + ". They show from the next SF6 start.";
            // From Load order the refresh waits until its window closes: a refresh running under it made Save order do
            // nothing (Work refuses while busy; release review, 3 Dec 2026)
            if (refreshNow) RefreshInstalled(saved); else namesChangedStatus = saved;
            return true;
        }
        private bool WriteGameNames(InstalledOutfit o, List<NameRow> rows, string failure)
        {
            try
            {
                NameRow own = rows.FirstOrDefault(r => r.Kind == NameRow.Outfit);
                if (own != null && own.Given != (String.IsNullOrWhiteSpace(o.GameName) ? null : o.GameName)) InGameNames.Set(config.CostumeRoot, o, own.Given ?? "");
                if (rows.Any(r => r.Kind != NameRow.Outfit))
                    using (Installer.AcquireMutation(config.CostumeRoot))
                        GameNameMap.Save(config.GameRoot, config.CostumeRoot, GameNameMap.SourceOf(config.CostumeRoot, o.Folder), rows.Where(r => r.Kind != NameRow.Outfit));
                return true;
            }
            catch (Exception ex)
            {
                if (ex is OutOfMemoryException) throw;
                Program.Log(ex); SetPageStatus(installedPage, failure + ex.Message, Palette.Red); return false;
            }
        }

        // 3 Dec 2026 (the user: the names picked by default should be short too): the short names (ShortNames) for what
        // the loader listed at the last SF6 start, written with the Installed page's refresh (on the worker thread). A
        // name typed in the window always wins. Only a loader that reads manager_names.json shows them.
        private static void SyncGameNameDefaults(string gameRoot, string costumeRoot, string sevenZip)
        {
            if (GameReadOnly) return;   // a check's window on the real game (MainFormReplace.cs)
            try { if (GameNameMap.SyncDefaults(gameRoot, costumeRoot, sevenZip)) Program.LogLine("Names in game: the short names were written to " + GameNameMap.FileName + "."); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.LogLine("Names in game: the short names were not written (" + ex.Message + ")."); }
        }

        // Load order rows name their outfit by its path below costume_mods (OutfitSlot.Source); its Installed entry, if any
        private InstalledOutfit InstalledOfSlot(OutfitSlot slot)
        {
            string source = slot == null ? "" : (slot.Source ?? "").Replace('\\', '/').Trim('/');
            return (installed ?? new List<InstalledOutfit>()).FirstOrDefault(o => !String.IsNullOrEmpty(o.Folder) && String.Equals(source, GameNameMap.SourceOf(config.CostumeRoot, o.Folder), StringComparison.OrdinalIgnoreCase));
        }
        // What a Load order row shows after its outfit's names changed: the outfit's name, or its copy's (by the slot it
        // holds); "" when the mod's own again
        private string ShownForSlot(OutfitSlot slot)
        {
            InstalledOutfit o = InstalledOfSlot(slot); if (o == null) return null;
            if (InGameNames.WhyNot(o) == null) return String.IsNullOrWhiteSpace(o.GameName) ? "" : o.GameName;
            NameRow copy = GameNameMap.Rows(config.GameRoot, GameNameMap.SourceOf(config.CostumeRoot, o.Folder)).FirstOrDefault(r => r.Kind == NameRow.Variant && String.Equals(r.Where, slot.Name, StringComparison.OrdinalIgnoreCase));
            return copy == null ? null : copy.Given ?? "";
        }
    }
}
