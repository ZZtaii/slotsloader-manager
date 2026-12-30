using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    internal static partial class ReplaceUiChecks
    {
        private static void RootChoiceUi(MainForm form, ReplaceChecks.Fixture f, string output)
        {
            InstallImprovementChecks.OptionsFixture(f.Mod("choice-levels"));
            Call(form, "SetInstallMode", InstallModes.Replace, true);
            Load(form, f, "choice-levels"); WaitReview(form);
            var p = Get<ModPackage>(form, "package");
            var nodes = Get<Dictionary<string, OptionNode>>(form, "componentNodes");
            var ids = p.Components.Where(c => !c.IsDummy).Select(c => c.Id).ToList();
            Require(p.Name == "Lighting levels" && Get<List<string>>(form, "selectedOrder").Count == 0, "root choices were preselected or renamed");
            Require(!Get<FlatButton>(form, "installButton").Enabled && Summary(form).Contains("Lighting levels"), "unresolved choice footer/install gate");
            Render(form, Path.Combine(output, "root-choice-empty.png"));
            nodes[ids[0]].Checked = true; WaitReview(form);
            Require(Get<FlatButton>(form, "installButton").Enabled && Get<CompositionPlan>(form, "plan").Files.Count == 29, "single option did not become installable");
            nodes[ids[4]].Checked = true; WaitReview(form);
            Require(!nodes[ids[0]].Checked && Get<List<string>>(form, "selectedOrder").SequenceEqual(new[] { ids[4] }), "radio change retained the old level");
            Render(form, Path.Combine(output, "root-choice-selected.png"));
            form.ResetOptions(); WaitReview(form);
            Require(Get<List<string>>(form, "selectedOrder").Count == 0 && !Get<FlatButton>(form, "installButton").Enabled, "reset guessed a choice");
            // A record made by the old all-roots default: its bytes are Off,
            // while its persisted layer list contains all five. Reading must not rewrite it.
            var engine = FormEngine(f); ReplacePlan prepared;
            var mod = ReplacePlanner.PrepareAndInstall(Composer.Plan(p, new[] { ids[4] }, true), "", engine, "Saved lighting", false, null, out prepared);
            try
            {
                var state = engine.LoadState(); state.Find(mod.Id).SelectedIds = ids.ToList(); DurableFile.WriteJson(engine.StatePath, state);
                Call(form, "RefreshInstalled", (object)null); WaitIdle(form);
                Load(form, f, "choice-levels"); WaitReview(form);
                Require(Get<List<string>>(form, "selectedOrder").SequenceEqual(new[] { ids[4] }), "saved all-five selection did not preserve Off");
                Require(Get<Label>(form, "statusText").Visible && Get<Label>(form, "statusText").Text.Contains("Saved selection resolves to 5. Off"), "saved-choice note not visible after review");
                Require(Call(form, "SameInstalledReplacement") != null, "already-installed footer lost its record");
                Require(engine.LoadState().Find(mod.Id).SelectedIds.SequenceEqual(ids), "reading rewrote the saved record");
                Render(form, Path.Combine(output, "root-choice-restored.png"));
            }
            finally { engine.Uninstall(mod.Id); Call(form, "RefreshInstalled", (object)null); WaitIdle(form); }
            // The actual queue skips an unchosen group and continues to the next mod.
            string simple = f.Mod("choice-simple"); ReplaceChecks.Put(simple, "natives/stm/choice-simple.bin", new byte[] { 4 });
            var queued = Get<List<MainForm.BatchItem>>(form, "batchItems");
            queued.Clear(); queued.Add(new MainForm.BatchItem { Entry = new LibraryEntry { SourcePath = p.SourcePath, Name = p.Name } });
            queued.Add(new MainForm.BatchItem { Entry = new LibraryEntry { SourcePath = simple, Name = "Simple" } });
            Get<SegmentedChoice>(form, "batchMode").SelectedIndex = 1;
            try
            {
                form.RunBatchInstall(); WaitIdle(form);
                Require(queued[0].State == MainForm.BatchStates.Skipped && queued[0].Detail.Contains("Choose an option") && queued[1].State == MainForm.BatchStates.Installed, "queue guessed a level or failed to continue");
                Require(!engine.LoadState().Mods.Any(m => ReplacePlanner.SameSource(m.SourcePath, p.SourcePath)), "queue installed unresolved choices");
            }
            finally
            {
                foreach (var added in engine.LoadState().Mods.Where(m => ReplacePlanner.SameSource(m.SourcePath, simple)).ToList()) engine.Uninstall(added.Id);
                queued.Clear(); Call(form, "CloseBatch"); Call(form, "RefreshInstalled", (object)null); WaitIdle(form);
            }
            InstalledNotReadAgain(form, f, engine, simple);
            InstalledPakSearchUi(form, f, output);
        }
        // 1.8 (the user: "navigating to installed tab takes a while even when theres no installs in between"): nothing changed, nothing
        // is read; a change made by hand, by another tool or by another window of the Manager is still found at the next opening
        private static void InstalledNotReadAgain(MainForm form, ReplaceChecks.Fixture f, ReplaceEngine engine, string simple)
        {
            bool measured = InstallMetrics.Enabled; InstallMetrics.Enabled = true;
            string outfits = Get<AppConfig>(form, "config").CostumeRoot, byHand = Path.Combine(outfits, "Cammy", "Put here by hand"); ReplaceMod other = null;
            Func<long> open = delegate { Call(form, "ShowPage", Get<Panel>(form, "libraryPage")); long was = InstallMetrics.Calls("installed refresh"); Call(form, "OpenInstalledPage"); WaitIdle(form); return InstallMetrics.Calls("installed refresh") - was; };
            Func<string, bool> listed = name => Get<List<InstalledOutfit>>(form, "installed").Any(o => o.Name == name);
            try
            {
                open(); open(); Require(open() == 0, "Installed was read again with nothing changed");
                Directory.CreateDirectory(Path.Combine(byHand, "natives")); File.WriteAllText(Path.Combine(byHand, "modinfo.ini"), "name=x");
                Require(open() == 1 && listed("Put here by hand"), "an outfit put in by hand is not listed"); Require(open() == 0, "read twice for one change");
                File.WriteAllText(Path.Combine(byHand, "modinfo.ini"), "name=another"); Require(open() == 1, "an edited modinfo.ini was not noticed"); open();
                Directory.Delete(byHand, true); Require(open() == 1 && !listed("Put here by hand"), "an outfit removed by hand is still listed"); open();
                const string tool = "reframework/autorun/choice-simple.lua";   // (what lies in reframework/data is the mod's own to change)
                ReplaceChecks.Put(simple, tool, new byte[] { 1, 2, 3 });
                ReplacePlan prepared; ModPackage pack = PackageReader.Load(simple, ""); other = ReplacePlanner.PrepareAndInstall(Composer.Plan(pack, Composer.DefaultSelection(pack, true), true), "", engine, "From elsewhere", false, null, out prepared);
                Require(open() == 1 && Get<List<GameModRow>>(form, "gameRows").Any(r => r.Mod != null && r.Mod.Id == other.Id), "a replacement installed elsewhere is not listed"); open(); Require(open() == 0, "read again after it");
                // The review of 30 Dec 2026: a file deep in the installed folder mod is edited: "Source changed", as before
                string deep = Path.Combine(simple, "natives", "stm", "choice-simple.bin"); DateTime was = File.GetLastWriteTimeUtc(deep); Func<bool> marked = () => Get<HashSet<string>>(form, "changedSources").Contains(simple); Require(!marked(), "the folder mod is marked already");
                File.SetLastWriteTimeUtc(deep, DateTime.UtcNow.AddMinutes(5)); Require(open() == 1 && marked(), "an edited folder mod is not marked"); Require(open() == 0, "read twice for the edit"); File.SetLastWriteTimeUtc(deep, was); Require(open() == 1 && !marked(), "the mark stays"); open();
                // One parse of the record and no hash made twice; another file of the same size is still seen, and so is anything after the refresh button
                Action refresh = delegate { Call(form, "RefreshInstalled", (object)null); WaitIdle(form); }; Func<int> changed = () => Get<GameFilesStatus>(form, "gameStatus").FilesChanged; refresh(); int hashed = ReplaceEngine.HashedFiles, parsed = ReplaceEngine.StateReads; refresh();
                Require(ReplaceEngine.HashedFiles == hashed && ReplaceEngine.StateReads - parsed <= 3, "a refresh hashed " + (ReplaceEngine.HashedFiles - hashed) + " files and parsed the record " + (ReplaceEngine.StateReads - parsed) + " times");
                string text = Path.Combine(f.Game, tool.Replace('/', '\\')); DateTime written = File.GetLastWriteTimeUtc(text); File.WriteAllBytes(text, new byte[] { 3, 2, 1 }); File.SetLastWriteTimeUtc(text, written.AddSeconds(5)); refresh(); Require(changed() == 1, "another build of the same size: " + changed());
                File.WriteAllBytes(text, new byte[] { 1, 2, 3 }); File.SetLastWriteTimeUtc(text, written.AddSeconds(5)); ReplaceEngine.ForgetHashes(); refresh(); Require(changed() == 0, "after the refresh button everything is hashed again: " + changed());
                string file = Path.Combine(f.Game, "natives", "stm", "choice-simple.bin"); byte[] bytes = File.ReadAllBytes(file); File.WriteAllBytes(file, new byte[] { 9, 9, 9 });
                Require(open() == 1 && Get<GameFilesStatus>(form, "gameStatus").FilesChanged > 0, "a changed game file was not noticed"); File.WriteAllBytes(file, bytes); Require(open() == 1 && Get<GameFilesStatus>(form, "gameStatus").FilesChanged == 0, "the file put back was not noticed"); open();
            }
            finally
            {
                InstallMetrics.Enabled = measured; if (Directory.Exists(byHand)) Directory.Delete(byHand, true);
                if (other != null) engine.Uninstall(other.Id); Call(form, "RefreshInstalled", (object)null); WaitIdle(form); Call(form, "ShowPage", Get<Panel>(form, "libraryPage"));
            }
        }
        private static void InstalledPakSearchUi(MainForm form, ReplaceChecks.Fixture f, string output)
        {
            var search = Get<PaddedTextField>(form, "installedSearch"); string text = search.Text;
            var engine = FormEngine(f);
            string source = f.Mod("installed-pak-search"); Directory.CreateDirectory(source);
            PakWriter.WriteFixture(Path.Combine(source, "search.pak"), new[] { new KeyValuePair<string, byte[]>("natives/stm/search-fixture.bin", new byte[] { 1 }) }, 0, 0);
            var package = PackageReader.Load(source, "");
            ReplacePlan plan;
            var pak = ReplacePlanner.PrepareAndInstall(Composer.Plan(package, Composer.DefaultSelection(package, true), true), "", engine, "NULSPACE search fixture", false, null, out plan);
            var library = Get<List<LibraryEntry>>(form, "library");
            var entry = new LibraryEntry { SourcePath = source, Name = "Search archive", Kind = "Folder" };
            library.Add(entry);
            try
            {
                Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Kind(form, "All");
                Call(form, "RefreshInstalled", (object)null); WaitIdle(form);
                foreach (string query in new[] { "pak", "pak mods nulspace" })
                {
                    search.Text = query; Application.DoEvents();
                    var rows = Get<ListView>(form, "installedList").Items.Cast<ListViewItem>().ToList();
                    Require(rows.Any(i => i.Tag is GameModRow && ((GameModRow)i.Tag).Mod != null && ((GameModRow)i.Tag).Mod.Id == pak.Id), "Installed PAK query: " + query);
                    if (query == "pak mods nulspace") Require(rows.Count == 1, "query matched an unrelated row");
                }
                Render(form, Path.Combine(output, "installed-pak-search.png"));
                form.RenameDisplayName(entry, "Unique search alias");
                search.Text = "unique search alias"; Application.DoEvents();
                Require(Get<ListView>(form, "installedList").Items.Count == 1, "new library alias not searchable after a cached query");
            }
            finally
            {
                library.Remove(entry);
                engine.Uninstall(pak.Id); Call(form, "RefreshInstalled", (object)null); WaitIdle(form);
                Require(!Get<ListView>(form, "installedList").Items.Cast<ListViewItem>().Select(i => i.Tag).OfType<GameModRow>().Any(r => r.Mod != null && r.Mod.Id == pak.Id), "uninstalled row survived refresh");
                search.Text = text; Call(form, "ShowPage", Get<Panel>(form, "libraryPage"));
            }
        }
    }

    internal static partial class FilterChecks
    {
        private static void CheckPortraitPriorityUi(string root)
        {
            var single = new LibraryEntry { Name = "E. Honda Outfit", SourcePath = Path.Combine(root, "honda"), Detection = "Native", Character = "E. Honda", CharacterCodes = new List<string> { "020" }, CostumeKeys = new List<string> { "020/001" } };
            var multi = new LibraryEntry { Name = "All fighters lighting", SourcePath = Path.Combine(root, "lighting"), Detection = "Ambiguous", CharacterCodes = new List<string> { "020", "001" }, CostumeKeys = new List<string> { "020/001", "001/001" }, AddedUtc = DateTime.UtcNow };
            var pending = new LibraryEntry { Name = "A pending E. Honda mod", SourcePath = Path.Combine(root, "pending"), Detection = "Pending", Character = "E. Honda", FilenameCharacter = "E. Honda", Pending = true };
            using (Window w = Open(root, null, new Size(1232, 640), new List<LibraryEntry> { multi, pending, single }))
            {
                var form = w.Form; var panel = Get<FilterPanel>(form, "filterPanel");
                var list = Get<ListView>(form, "modList");
                form.ShowFilters(true, false); Toggle(panel.Grid, "020"); Settle(w.Host);
                foreach (LibrarySortKey key in Enum.GetValues(typeof(LibrarySortKey))) foreach (bool ascending in new[] { false, true })
                {
                    form.SetLibrarySort(key, ascending);
                    Require(list.Items.Count == 3 && list.Items[0].Tag == single, "portrait specificity lost to sort " + key);
                }
                form.SetLibrarySort(LibrarySortKey.Added, false);
                F("selectingMod").SetValue(form, true);
                list.Items.Cast<ListViewItem>().Single(i => i.Tag == multi).Selected = true;
                F("selectingMod").SetValue(form, false);
                pending.Pending = false; pending.Detection = "Native"; pending.CharacterCodes.Add("020");
                Apply(form); Settle(w.Host);
                Require(list.Items.Count == 3 && list.Items[0].Tag == pending && list.Items[1].Tag == single && list.SelectedItems.Count == 1 && list.SelectedItems[0].Tag == multi, "identity completion changed inclusion/selection");
                Get<PaddedTextField>(form, "search").Text = "c1"; Apply(form);
                Require(list.Items[0].Tag == single, "text relevance outranked the portrait");
                Get<PaddedTextField>(form, "search").Text = ""; Apply(form); Settle(w.Host);
                using (var bitmap = new Bitmap(w.Host.Width, w.Host.Height))
                {
                    w.Host.DrawToBitmap(bitmap, new Rectangle(0, 0, bitmap.Width, bitmap.Height));
                    bitmap.Save(Path.Combine(root, "honda-specific-first.png"), ImageFormat.Png);
                }
            }
        }
    }
}
