using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 19 Dec 2026: leftover files (ReplaceLeftoverFiles.cs), loose natives files no mod manager lists, on generated game
    // folders. Nothing here touches the real game.
    internal static class LeftoverFileChecks
    {
        private static void Require(bool condition, string message) { ReplaceChecks.Require(condition, message); }
        private static string G(ReplaceChecks.Fixture f, string rel) { return Path.Combine(f.Game, rel.Replace('/', '\\')); }
        private static void Put(ReplaceChecks.Fixture f, string rel, string text) { ReplaceChecks.Put(f.Game, rel, Encoding.UTF8.GetBytes(text)); }
        private static string Paths(LeftoverFileSet set) { return String.Join(", ", set.Files.Select(x => x.Path).OrderBy(p => p, StringComparer.Ordinal)); }
        private static string FluffyRoot(string root, string name, string ini)
        {
            string r = Path.Combine(root, name, "Games", "SF6"); Directory.CreateDirectory(r);
            File.WriteAllText(Path.Combine(r, "installed.ini"), ini); return r;
        }
        // Without the game's own dirs the store's copies are made of (a removal or Undo adds and deletes them).
        private static Dictionary<string, string> Without(Dictionary<string, string> snapshot, params string[] keys)
        {
            var copy = new Dictionary<string, string>(snapshot, StringComparer.OrdinalIgnoreCase);
            foreach (string k in keys) copy.Remove(k);
            return copy;
        }

        // A stand-in Recycle Bin that takes folders too (the copy goes as one "SF6 leftover files" folder).
        private sealed class StubBin : IRecycleBin
        {
            internal string Folder; internal readonly List<string> Recycled = new List<string>();
            public string Unavailable(string path, bool folder, long bytes) { return null; }
            public void Recycle(string path, bool folder)
            {
                string name = Path.GetFileName(path.TrimEnd('\\'));
                Recycled.Add(name); Directory.CreateDirectory(Folder);
                string target = Path.Combine(Folder, Recycled.Count + " " + name);
                if (folder) Directory.Move(path, target); else File.Move(path, target);
            }
            public void DeletePermanently(string path, bool folder) { if (folder) Directory.Delete(path, true); else File.Delete(path); }
        }

        internal const string One = "natives/stm/leftover/one.user.2", Two = "natives/stm/leftover/deep/two.tex.1";
        internal const string ListedA = "natives/stm/listed_a.user.2", ListedB = "natives/stm/listed_b.user.2", Temp = "natives/stm/title.user.2.slotsinstaller-1a2b3c";

        // Detection: a leftover vs the Manager's deployed files and records (Deployed, mod Files, Released, ForeignCopies) vs
        // files either installed.ini lists vs a change's temporary file vs a file behind a junction; no external manager or
        // an unreadable installed.ini means none; nothing while a journal is pending; replace-status says so. Refusals
        // while SF6 or the external manager runs change nothing. Removal moves every leftover into Data\leftover-files with
        // its record and deletes the emptied folders (never natives); Undo restores byte for byte; a file whose place is
        // taken stays out and its copy is recycled; DiscardLeftoverCopiesExcept keeps the live Undo's copy; DeleteRemoved
        // discards. WaitsForRepair only while an orphaned row exists and for a path no PAK finds.
        internal static void Engine(string root, FakeProcessProbe probe)
        {
            ReplaceChecks.Fixture f = ReplaceChecks.Create(Path.Combine(root, "game"), false, ReplaceMethods.Pak);
            ReplaceMod owned = ReplaceChecks.Install(f, "modB", "Cammy Alt");
            ReplaceState state = f.Engine.LoadState();
            Require(state.Deployed.Count > 0 && state.Deployed.All(d => File.Exists(G(f, d.Path))) && owned.Files.Count > 0, "fixture: the Manager deployed no loose files");
            string a = FluffyRoot(root, "ManagerA", "[Loose A]\r\nModName=Loose A\r\ninstalltype=normal\r\nfile=" + ListedA + "\r\n");
            string b = FluffyRoot(root, "ManagerB", "[Loose B]\r\nModName=Loose B\r\ninstalltype=normal\r\nfile=" + ListedB.ToUpperInvariant().Replace('/', '\\') + "\r\n");
            Put(f, One, "leftover one"); Put(f, Two, "leftover two, deeper"); Put(f, ListedA, "listed by A"); Put(f, ListedB, "listed by B"); Put(f, Temp, "a change's temporary file");
            // A junction below natives: its files are never walked (nor removed).
            string outside = Path.Combine(root, "outside"); Directory.CreateDirectory(outside); File.WriteAllText(Path.Combine(outside, "behind.user.2"), "behind a junction");
            string link = G(f, "natives/stm/linked");
            Require(LibraryDeleteChecks.Junction(link, outside), "fixture: could not make a junction");
            // The default fixture provider: no external mod manager found, so nothing is a leftover.
            Require(f.Engine.FindLeftoverFiles().Files.Count == 0, "no external mod manager found must mean no leftover files: " + Paths(f.Engine.FindLeftoverFiles()));
            f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] { a, b }); };
            LeftoverFileSet set = f.Engine.FindLeftoverFiles();
            Require(Paths(set) == Two + ", " + One && set.Waiting == 0 && set.Removable.Count == 2 && set.Bytes == Encoding.UTF8.GetByteCount("leftover one") + Encoding.UTF8.GetByteCount("leftover two, deeper"), "detected: " + Paths(set) + " (waiting " + set.Waiting + ", " + set.Bytes + " bytes)");
            Require(ReplaceEngine.LeftoverFilesStatusText(set) == "2 loose files in natives no mod manager lists (" + Utilities.FriendlyBytes(set.Bytes) + "): natives/stm/leftover, natives/stm/leftover/deep", "status text: " + ReplaceEngine.LeftoverFilesStatusText(set));
            Directory.Delete(link);   // the junction only
            Require(File.Exists(Path.Combine(outside, "behind.user.2")), "deleting the junction lost its target");
            // Released and kept-aside (ForeignCopies) paths are the Manager's too.
            ReplaceState withRecords = f.Engine.LoadState();
            withRecords.Released.Add(new ReleasedFile { Path = One }); withRecords.ForeignCopies.Add(new ForeignCopy { Path = Two.ToUpperInvariant() });
            Require(ReplaceEngine.LeftoverFiles(f.Game, withRecords, f.Engine.Fluffy()).Files.Count == 0, "Released / ForeignCopies paths counted as leftovers");
            // Without the Manager's records its own deployed files would be leftovers (the check above means something).
            LeftoverFileSet stateless = ReplaceEngine.LeftoverFiles(f.Game, new ReplaceState(), f.Engine.Fluffy());
            Require(state.Deployed.All(d => stateless.Files.Any(x => String.Equals(x.Path, d.Path, StringComparison.OrdinalIgnoreCase))), "fixture: deployed files are not under natives: " + Paths(stateless));
            // An unreadable installed.ini means none.
            using (new FileStream(Path.Combine(b, "installed.ini"), FileMode.Open, FileAccess.Read, FileShare.None))
                Require(f.Engine.FindLeftoverFiles().Files.Count == 0, "an unreadable installed.ini must mean no leftover files");
            Require(ReplaceEngine.LeftoverFiles(f.Game, state, FluffyInstalls.Load(new string[0])).Files.Count == 0 && ReplaceEngine.LeftoverFiles(f.Game, state, null).Files.Count == 0, "no external mod manager must mean no leftover files");
            // Nothing while a change's journal is pending.
            File.WriteAllText(f.Engine.JournalPath, "{}");
            try { Require(f.Engine.JournalPending && f.Engine.FindLeftoverFiles().Files.Count == 0, "leftover files found while a journal is pending"); }
            finally { File.Delete(f.Engine.JournalPath); }
            // 1.5 review: the external manager's backup of a file one of its mods replaced (<stem>_FMMBACKUP<ext> beside it)
            // is its own while that file is listed; a backup of a file nobody lists is a leftover.
            Require(ReplaceEngine.FmmBackupOf("natives/stm/a/b.mesh_FMMBACKUP.2109") == "natives/stm/a/b.mesh.2109" && ReplaceEngine.FmmBackupOf("natives/stm/_FMMBACKUP.pak") == null
                && ReplaceEngine.FmmBackupOf("natives/stm/a/b.mesh.2109") == null, "FmmBackupOf");
            string backupA = ListedA.Substring(0, ListedA.Length - Path.GetFileName(ListedA).Length) + Path.GetFileNameWithoutExtension(ListedA) + "_FMMBACKUP" + Path.GetExtension(ListedA);
            const string LoneBackup = "natives/stm/nolist/lone_FMMBACKUP.user.2";
            Put(f, backupA, "the game's own file, kept by the external manager"); Put(f, LoneBackup, "a backup of a file nobody lists");
            try
            {
                string found = Paths(f.Engine.FindLeftoverFiles());
                Require(!found.Contains("_FMMBACKUP.") || found.Contains("lone_FMMBACKUP"), "a listed file's backup counted as a leftover: " + found);
                Require(found.Contains("lone_FMMBACKUP") && !found.Contains(Path.GetFileName(backupA)), "backups: " + found);
            }
            finally { File.Delete(G(f, backupA)); File.Delete(G(f, LoneBackup)); Directory.Delete(G(f, "natives/stm/nolist")); }
            // 1.5 review: nothing while a migration from another mod manager waits (it expects the files that manager put back).
            File.WriteAllText(ModMigration.Pending(f.Engine), "{}");
            try
            {
                Require(f.Engine.FindLeftoverFiles().Files.Count == 0, "leftover files found while a migration is pending");
                ReplaceChecks.Refused(delegate { string x; f.Engine.RemoveLeftoverFiles(out x); }, "A migration from another mod manager is in progress");
            }
            finally { File.Delete(ModMigration.Pending(f.Engine)); }
            // replace-status names them (the CLI reads the app's own Data, so only the line is checked here).
            var replaceSettings = ReplaceSettings.Load(); List<string> savedRoots = replaceSettings.FluffyRoots;
            replaceSettings.FluffyRoots = new List<string> { a, b }; replaceSettings.Save();
            string cli;
            try { cli = ReplaceChecks.Cli("replace-status", "--game", f.Game); }
            finally { replaceSettings.FluffyRoots = savedRoots; replaceSettings.Save(); }
            Require(cli.Contains("loose files in natives no mod manager lists (") && cli.Contains("natives/stm/leftover") && cli.Contains("(remove: select Leftover files on the Installed page, then Remove files)."), "replace-status: " + cli);

            // Refused while SF6 or the external manager runs: nothing changes.
            var before = ReplaceChecks.Snapshot(f.Game); string folder;
            probe.Game = true; ReplaceChecks.Refused(delegate { f.Engine.RemoveLeftoverFiles(out folder); }, "Close SF6 to remove leftover files"); probe.Game = false;
            probe.Fluffy = true; ReplaceChecks.Refused(delegate { f.Engine.RemoveLeftoverFiles(out folder); }, "Close the external mod manager to remove leftover files"); probe.Fluffy = false;
            ReplaceChecks.SameSnapshot(before, ReplaceChecks.Snapshot(f.Game), "after the refusals");
            Require(!Directory.Exists(f.Engine.LeftoverFilesCopyDir) || Directory.GetDirectories(f.Engine.LeftoverFilesCopyDir).Length == 0, "a refused removal kept a copy");

            // Removal: both files move to the copy with the record; the emptied folders go, natives and natives\stm stay.
            byte[] one = File.ReadAllBytes(G(f, One)), two = File.ReadAllBytes(G(f, Two));
            string message = f.Engine.RemoveLeftoverFiles(out folder);
            string store = Path.Combine(folder, ReplaceEngine.LeftoverFilesCopyName);
            Require(message == "" && !File.Exists(G(f, One)) && !File.Exists(G(f, Two)) && folder.StartsWith(f.Engine.LeftoverFilesCopyDir + "\\", StringComparison.OrdinalIgnoreCase), "removal: '" + message + "' in " + folder);
            Require(File.ReadAllBytes(Path.Combine(store, One.Replace('/', '\\'))).SequenceEqual(one) && File.ReadAllBytes(Path.Combine(store, Two.Replace('/', '\\'))).SequenceEqual(two), "the copies differ from the removed files");
            LeftoverFilesRecord record = Json.Read<LeftoverFilesRecord>(Path.Combine(folder, "record.json"));
            Require(record != null && record.Format == "sf6-leftover-files-v1" && record.Files.Select(e => e.Path).OrderBy(p => p, StringComparer.Ordinal).SequenceEqual(new[] { Two, One }) && record.Files.Single(e => e.Path == One).Length == one.Length
                && record.Folders.OrderBy(p => p, StringComparer.Ordinal).SequenceEqual(new[] { "natives/stm/leftover", "natives/stm/leftover/deep" }) && String.Equals(record.GameRoot, f.Engine.GameRoot, StringComparison.OrdinalIgnoreCase),
                "record: " + (record == null ? "none" : String.Join(", ", record.Files.Select(e => e.Path)) + " / folders " + String.Join(", ", record.Folders)));
            Require(!Directory.Exists(G(f, "natives/stm/leftover")) && Directory.Exists(G(f, "natives/stm")) && File.Exists(G(f, Temp)) && File.Exists(G(f, ListedA)) && File.Exists(G(f, ListedB)), "emptied folders / other files after the removal");
            ReplaceChecks.SameSnapshot(Without(before, One.Replace('/', '\\'), Two.Replace('/', '\\'), "natives\\stm\\leftover\\", "natives\\stm\\leftover\\deep\\"), ReplaceChecks.Snapshot(f.Game), "other files after the removal");
            Require(f.Engine.FindLeftoverFiles().Files.Count == 0, "leftovers after the removal: " + Paths(f.Engine.FindLeftoverFiles()));
            ReplaceChecks.Refused(delegate { string x; f.Engine.RemoveLeftoverFiles(out x); }, "There are no leftover files any more");
            // Undo: refused while either runs, then byte for byte with its folders; the copy is gone.
            probe.Game = true; ReplaceChecks.Refused(delegate { f.Engine.RestoreLeftoverFiles(folder); }, "Close SF6 to put the leftover files back"); probe.Game = false;
            probe.Fluffy = true; ReplaceChecks.Refused(delegate { f.Engine.RestoreLeftoverFiles(folder); }, "Close the external mod manager to put the leftover files back"); probe.Fluffy = false;
            Require(!File.Exists(G(f, One)) && Directory.Exists(folder), "a refused Undo changed something");
            message = f.Engine.RestoreLeftoverFiles(folder);
            Require(message == "2 leftover files are back in the game folder." && !Directory.Exists(folder), "Undo: '" + message + "'");
            ReplaceChecks.SameSnapshot(before, ReplaceChecks.Snapshot(f.Game), "after the Undo");

            // A file took one's place meanwhile: it stays, the other comes back, and the left-out copy goes to the Recycle Bin.
            Require(RecycleBin.Current is CheckRecycleBin, "the checks must run with the stand-in Recycle Bin");
            var checkBin = (CheckRecycleBin)RecycleBin.Current; int recycledBefore;
            lock (checkBin.Recycled) recycledBefore = checkBin.Recycled.Count;
            f.Engine.RemoveLeftoverFiles(out folder);
            Put(f, One, "a newer file at one's place");
            byte[] newer = File.ReadAllBytes(G(f, One));
            message = f.Engine.RestoreLeftoverFiles(folder);
            Require(message == "1 leftover file is back in the game folder. 1 stayed out: another file is at its place now, so its copy went to the Recycle Bin." && File.ReadAllBytes(G(f, One)).SequenceEqual(newer) && File.ReadAllBytes(G(f, Two)).SequenceEqual(two) && !Directory.Exists(folder), "Undo with a taken place: '" + message + "'");
            string recycled;
            lock (checkBin.Recycled) { Require(checkBin.Recycled.Count == recycledBefore + 1, "the left-out copy did not go to the Recycle Bin"); recycled = checkBin.Recycled.Last(); }
            Require(recycled.TrimEnd('\\').EndsWith("\\" + ReplaceEngine.LeftoverFilesCopyName, StringComparison.OrdinalIgnoreCase) && Directory.GetFiles(checkBin.Folder, "one.user.2", SearchOption.AllDirectories).Any(p => File.ReadAllBytes(p).SequenceEqual(one)), "recycled: " + recycled);

            // DiscardLeftoverCopiesExcept: the live Undo's copy stays, another goes to the Recycle Bin as one folder.
            string first; f.Engine.RemoveLeftoverFiles(out first);   // the newer one and two
            Put(f, "natives/stm/leftover/three.bin", "leftover three");
            string second; f.Engine.RemoveLeftoverFiles(out second);
            Require(Directory.Exists(first) && Directory.Exists(second) && first != second, "two copies expected");
            var bin = new StubBin { Folder = Path.Combine(root, "bin") };
            Require(f.Engine.DiscardLeftoverCopiesExcept(new[] { second }, bin) == 1 && !Directory.Exists(first) && Directory.Exists(second) && bin.Recycled.SequenceEqual(new[] { ReplaceEngine.LeftoverFilesCopyName }), "discard: " + String.Join(", ", bin.Recycled));
            string binned = Directory.GetDirectories(bin.Folder).Single();
            Require(File.ReadAllBytes(Path.Combine(binned, One.Replace('/', '\\'))).SequenceEqual(newer) && File.ReadAllBytes(Path.Combine(binned, Two.Replace('/', '\\'))).SequenceEqual(two), "the recycled folder lacks the copies");
            Require(f.Engine.DiscardLeftoverCopiesExcept(new[] { second }, bin) == 0 && Directory.Exists(second), "a kept copy was discarded");
            // The window's Undo end goes through DeleteRemoved.
            f.Engine.DeleteRemoved(second);
            Require(!Directory.Exists(second) && !File.Exists(G(f, "natives/stm/leftover/three.bin")), "DeleteRemoved did not discard the leftover files copy");

            // A file right in natives: natives itself stays when it empties.
            ReplaceChecks.Fixture g = ReplaceChecks.Create(Path.Combine(root, "game2"), false, ReplaceMethods.Pak);
            string empty = FluffyRoot(root, "ManagerC", "");
            g.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] { empty }); };
            Put(g, "natives/solo.bin", "solo");
            Require(Paths(g.Engine.FindLeftoverFiles()) == "natives/solo.bin", "solo: " + Paths(g.Engine.FindLeftoverFiles()));
            string soloCopy; g.Engine.RemoveLeftoverFiles(out soloCopy);
            Require(!File.Exists(G(g, "natives/solo.bin")) && Directory.Exists(G(g, "natives")) && !Directory.EnumerateFileSystemEntries(G(g, "natives")).Any(), "natives must stay (empty)");
            Require(Json.Read<LeftoverFilesRecord>(Path.Combine(soloCopy, "record.json")).Folders.Count == 0, "natives recorded as an emptied folder");
            g.Engine.RestoreLeftoverFiles(soloCopy);
            Require(File.ReadAllText(G(g, "natives/solo.bin")) == "solo", "solo Undo");

            // WaitsForRepair: none without an orphaned row; with one, only files the PAKs still find are removable.
            var extra = new Dictionary<string, byte[]> { { FluffyPakChecks.AkiMdf, FluffyPakChecks.Mdf("aki") } };
            ReplaceChecks.Fixture h = FluffyPakChecks.SortedGame(Path.Combine(root, "game3"), extra, 40);
            string hRoot = FluffyRoot(root, "ManagerD", "");
            h.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] { hRoot }); };
            const string NewOnly = "natives/stm/new_only.bin";
            Put(h, ReplaceChecks.V6, "loose title"); Put(h, FluffyPakChecks.AkiMdf, "loose aki mdf"); Put(h, NewOnly, "in no pak");
            List<string> where;
            LeftoverFileSet clean = h.Engine.FindLeftoverFiles();
            Require(h.Engine.OrphanedRows(out where) == 0 && clean.Files.Count == 3 && clean.Waiting == 0, "without an orphaned row: " + Paths(clean) + " waiting " + clean.Waiting);
            FluffyPakChecks.Zero(h, FluffyPakChecks.AkiMdf);
            Require(h.Engine.OrphanedRows(out where) == 1, "fixture: the zeroed row is not orphaned: " + String.Join(", ", where));
            LeftoverFileSet waiting = h.Engine.FindLeftoverFiles();
            Require(waiting.Files.Count == 3 && waiting.Waiting == 2 && waiting.Removable.Single().Path == ReplaceChecks.V6 && waiting.Files.Where(x => x.WaitsForRepair).Select(x => x.Path).OrderBy(p => p, StringComparer.Ordinal).SequenceEqual(new[] { FluffyPakChecks.AkiMdf, NewOnly }.OrderBy(p => p, StringComparer.Ordinal)),
                "with an orphaned row: removable " + String.Join(", ", waiting.Removable.Select(x => x.Path)) + ", waiting " + waiting.Waiting);
            string hCopy;
            message = h.Engine.RemoveLeftoverFiles(out hCopy);
            Require(message == "2 files stay: they may stand in for game files another tool turned off. Repair those game entries, then remove them." && !File.Exists(G(h, ReplaceChecks.V6)) && File.Exists(G(h, FluffyPakChecks.AkiMdf)) && File.Exists(G(h, NewOnly)), "removal with waiting files: '" + message + "'");
            var hBefore = ReplaceChecks.Snapshot(h.Game);
            ReplaceChecks.Refused(delegate { string x; h.Engine.RemoveLeftoverFiles(out x); }, "Repair those game entries first");
            ReplaceChecks.SameSnapshot(hBefore, ReplaceChecks.Snapshot(h.Game), "after the refused removal of waiting files");
            h.Engine.DeleteRemoved(hCopy);
        }
    }

    // 19 Dec 2026: the Installed page's Leftover files row in the window.
    internal static partial class ReplaceUiChecks
    {
        internal static void LeftoverFilesRow(MainForm form, ReplaceChecks.Fixture f, string fluffy, FakeProcessProbe probe, Dictionary<string, string> clean)
        {
            string copies = Path.Combine(AppConfig.DataDir, "leftover-files"), ini = Path.Combine(fluffy, "installed.ini"), savedIni = File.ReadAllText(ini);
            string natives = Path.Combine(f.Game, "natives"), stm = Path.Combine(natives, "stm");
            bool hadNatives = Directory.Exists(natives), hadStm = Directory.Exists(stm);
            const string A = "natives/stm/leftover_ui/a.user.2", B = "natives/stm/leftover_ui/sub/b.tex.1", Listed = "natives/stm/fluffy_ui/listed.user.2";
            Func<string, string> game = delegate(string rel) { return Path.Combine(f.Game, rel.Replace('/', '\\')); };
            ReplaceChecks.Put(f.Game, A, Encoding.UTF8.GetBytes("ui leftover a")); ReplaceChecks.Put(f.Game, B, Encoding.UTF8.GetBytes("ui leftover b, in a subfolder")); ReplaceChecks.Put(f.Game, Listed, Encoding.UTF8.GetBytes("listed by the external manager"));
            byte[] aBytes = File.ReadAllBytes(game(A)), bBytes = File.ReadAllBytes(game(B));
            File.WriteAllText(ini, savedIni + "[Fluffy Loose]\r\nModName=Fluffy Loose\r\ninstalltype=normal\r\nfile=" + Listed + "\r\n");
            int asked = 0;
            ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box) { asked++; return DialogResult.Cancel; };
            Func<int> copyCount = delegate { return Directory.Exists(copies) ? Directory.GetDirectories(copies).Length : 0; };
            Action refresh = delegate { Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); WaitIdle(form); };
            var list = Get<ListView>(form, "installedList");
            InstalledSortKey savedSort = form.InstalledSort; bool savedAscending = form.InstalledSortAscending;
            // The leftover rows come first in the list (the leftover PAK and this one), with other rows after them.
            Action<string, bool> pinned = delegate(string context, bool othersShown)
            {
                List<object> tags = list.Items.Cast<ListViewItem>().Select(i => i.Tag).ToList();
                Func<object, bool> leftover = delegate(object t) { GameModRow r = t as GameModRow; return r != null && r.IsLeftover; };
                int n = tags.Count(leftover);
                Require(n == 2 && tags.Take(n).All(leftover) && tags.Take(n).Any(t => ((GameModRow)t).Files != null) && (!othersShown || tags.Count > n),
                    context + ": " + String.Join(", ", list.Items.Cast<ListViewItem>().Select(i => i.Text)));
            };
            try
            {
                refresh();
                GameModRow row = SelectGameRow(form, r => r.Files != null);
                Require(row != null && row.Kind == "LeftoverFiles" && row.Name == "Leftover files" && row.Files.Files.Count == 2 && row.Files.Files.All(x => x.Path == A || x.Path == B), "leftover files row: " + (row == null ? "none" : row.Name + " / " + Paths(row.Files)));
                string sub = (string)typeof(MainForm).GetMethod("LeftoverFilesRowText", BindingFlags.NonPublic | BindingFlags.Static).Invoke(null, new object[] { row });
                Require(sub == "2 loose files no mod manager lists   ·   " + Utilities.FriendlyBytes(aBytes.Length + bBytes.Length) + "   ·   natives/stm/leftover_ui, natives/stm/leftover_ui/sub", "sub-line: " + sub);
                FlatButton remove = Get<FlatButton>(form, "removeInstalledButton");
                Require(remove.Visible && remove.Enabled && remove.Text == "Remove files" && remove.AccessibleDescription == "" && Get<Label>(form, "installedTitle").Text == "Leftover files" && Get<TextBox>(form, "installedHelp").Text.Contains("2 files in the game's natives folder are listed by neither") && !Get<FlatButton>(form, "toggleInstalledButton").Visible, "leftover files actions: " + remove.Text + " visible " + remove.Visible + " enabled " + remove.Enabled);
                // Pinned first under every filter and both directions of the Installed sort.
                pinned("All", true);
                Kind(form, "Extra"); pinned("Extra filter", false);
                Kind(form, "Installed"); pinned("Installed filter", true);
                Kind(form, "All");
                form.SetInstalledSort(InstalledSortKey.Installed, true); Application.DoEvents(); pinned("Installed ↑", true);
                form.SetInstalledSort(InstalledSortKey.Installed, false); Application.DoEvents(); pinned("Installed ↓", true);
                form.SetInstalledSort(savedSort, savedAscending); Application.DoEvents();
                // SF6 running: refused inline, nothing changes.
                probe.Game = true; Call(form, "PollGame");
                SelectGameRow(form, r => r.Files != null);
                Require(remove.Enabled && remove.AccessibleDescription == "Close SF6 to remove leftover files.", "while SF6 runs the button says why: " + remove.AccessibleDescription);
                remove.PerformClick(); WaitIdle(form);
                Require(File.Exists(game(A)) && File.Exists(game(B)) && Get<Label>(form, "statusText").Text == "Close SF6 to remove leftover files." && !form.UndoAvailable && copyCount() == 0, "while SF6 runs: " + Get<Label>(form, "statusText").Text);
                probe.Game = false; Call(form, "PollGame");
                // Remove files: no popup, the copy kept for Undo, the row and the emptied folders gone, the listed file stays.
                SelectGameRow(form, r => r.Files != null); remove.PerformClick(); WaitIdle(form); refresh();
                Require(!File.Exists(game(A)) && !File.Exists(game(B)) && !Directory.Exists(game("natives/stm/leftover_ui")) && File.Exists(game(Listed)) && asked == 0 && form.UndoAvailable && form.UndoLabel == "Removed 2 leftover files" && copyCount() == 1 && !Get<List<GameModRow>>(form, "gameRows").Any(r => r.Files != null),
                    "Remove files: a " + File.Exists(game(A)) + ", undo '" + form.UndoLabel + "', copies " + copyCount() + ", status " + Get<Label>(form, "statusText").Text);
                // Undo puts them back byte for byte.
                form.PerformUndo(); WaitIdle(form); refresh();
                Require(File.Exists(game(A)) && File.ReadAllBytes(game(A)).SequenceEqual(aBytes) && File.ReadAllBytes(game(B)).SequenceEqual(bBytes) && copyCount() == 0 && Get<List<GameModRow>>(form, "gameRows").Any(r => r.Files != null) && asked == 0, "Undo: a " + File.Exists(game(A)) + ", copies " + copyCount() + ", status " + Get<Label>(form, "statusText").Text);
                // An Undo that ends unused: the copy goes to the Recycle Bin (the check run's stand-in).
                Require(RecycleBin.Current is CheckRecycleBin, "the checks must run with the stand-in Recycle Bin");
                SelectGameRow(form, r => r.Files != null); remove.PerformClick(); WaitIdle(form);
                Require(!File.Exists(game(A)) && copyCount() == 1, "second removal");
                Call(form, "ClearUndo", true);
                DateTime deadline = DateTime.UtcNow.AddSeconds(10);
                while (copyCount() > 0 && DateTime.UtcNow < deadline) { Application.DoEvents(); System.Threading.Thread.Sleep(20); }
                Require(copyCount() == 0 && !form.UndoAvailable, "the ended Undo kept its copy");
            }
            finally
            {
                ThemedMessageBox.TestResponder = null; probe.Game = false; Call(form, "PollGame");
                File.WriteAllText(ini, savedIni);
                foreach (string dir in new[] { game("natives/stm/leftover_ui"), game("natives/stm/fluffy_ui") }) if (Directory.Exists(dir)) Directory.Delete(dir, true);
                if (!hadStm && Directory.Exists(stm) && !Directory.EnumerateFileSystemEntries(stm).Any()) Directory.Delete(stm);
                if (!hadNatives && Directory.Exists(natives) && !Directory.EnumerateFileSystemEntries(natives).Any()) Directory.Delete(natives);
                form.SetInstalledSort(savedSort, savedAscending); Kind(form, "All");
                refresh();
            }
            ReplaceChecks.SameSnapshot(clean, ReplaceChecks.Snapshot(f.Game), "after the leftover files checks");
        }

        // SortInstalledRows: a leftover PAK row and the leftover files row first under Installed ↓, Installed ↑ and Character,
        // ahead of a dated outfit and an external manager's row.
        internal static void LeftoverRowsSortFirst(MainForm form)
        {
            var outfit = new InstalledOutfit { Name = "Dated", Character = "Cammy", Folder = "", SourcePath = "", InstalledUtc = DateTime.UtcNow.AddDays(-1) };
            var external = new GameModRow { Kind = "Fluffy", Fluffy = new FluffyMod { Section = "Ext", Name = "Ext", Root = "" } };
            var files = new GameModRow { Kind = "LeftoverFiles", Files = new LeftoverFileSet() };
            var pak = new GameModRow { Kind = "Leftover", Leftover = new PatchPak { Number = 9, Path = "re_chunk_000.pak.patch_009.pak" } };
            InstalledSortKey savedSort = form.InstalledSort; bool savedAscending = form.InstalledSortAscending;
            try
            {
                foreach (var order in new[] { new KeyValuePair<InstalledSortKey, bool>(InstalledSortKey.Installed, false), new KeyValuePair<InstalledSortKey, bool>(InstalledSortKey.Installed, true), new KeyValuePair<InstalledSortKey, bool>(InstalledSortKey.Character, true), new KeyValuePair<InstalledSortKey, bool>(InstalledSortKey.Character, false) })
                {
                    Set(form, "installedSort", order.Key); Set(form, "installedSortAscending", order.Value);
                    var rows = (List<object>)Call(form, "SortInstalledRows", new List<object> { outfit }, new List<GameModRow> { external, files, pak });
                    Require(rows.Count == 4 && rows[0] == files && rows[1] == pak && rows.Contains(outfit) && rows.Contains(external), order.Key + (order.Value ? " ↑" : " ↓") + ": " + String.Join(", ", rows.Select(r => r is GameModRow ? ((GameModRow)r).Kind : "outfit")));
                }
                // Without a leftover row nothing moves (the date order stays: the dated outfit first under Installed ↓).
                Set(form, "installedSort", InstalledSortKey.Installed); Set(form, "installedSortAscending", false);
                var plain = (List<object>)Call(form, "SortInstalledRows", new List<object> { outfit }, new List<GameModRow> { external });
                Require(plain.Count == 2 && plain[0] == outfit && plain[1] == external, "without leftovers: " + String.Join(", ", plain.Select(r => r is GameModRow ? ((GameModRow)r).Kind : "outfit")));
            }
            finally { Set(form, "installedSort", savedSort); Set(form, "installedSortAscending", savedAscending); }
        }
        private static string Paths(LeftoverFileSet set) { return String.Join(", ", set.Files.Select(x => x.Path).OrderBy(p => p, StringComparer.Ordinal)); }
    }
}
