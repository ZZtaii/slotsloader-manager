using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.5 (19 Dec 2026): Clean up game files (ReplaceCleanup.cs, MainFormCleanup.cs).
    internal static class CleanupChecks
    {
        private static void Require(bool condition, string message) { ReplaceChecks.Require(condition, message); }
        private static string G(ReplaceChecks.Fixture f, string rel) { return Path.Combine(f.Game, rel.Replace('/', '\\')); }
        private static void Put(ReplaceChecks.Fixture f, string rel, string text) { ReplaceChecks.Put(f.Game, rel, Encoding.UTF8.GetBytes(text)); }
        private static string FluffyRoot(string root, string name, string ini)
        {
            string r = Path.Combine(root, name, "Games", "SF6"); Directory.CreateDirectory(r);
            File.WriteAllText(Path.Combine(r, "installed.ini"), ini); return r;
        }
        // The game snapshot without natives and the patch PAKs (what the cleanup takes) and the Manager's list.
        private static Dictionary<string, string> Kept(Dictionary<string, string> snapshot)
        {
            return snapshot.Where(kv => !kv.Key.StartsWith("natives\\", StringComparison.OrdinalIgnoreCase) && !kv.Key.StartsWith("re_chunk_000.pak.patch_", StringComparison.OrdinalIgnoreCase)
                && !kv.Key.StartsWith("reframework\\data\\", StringComparison.OrdinalIgnoreCase)).ToDictionary(kv => kv.Key, kv => kv.Value, StringComparer.OrdinalIgnoreCase);
        }
        private static void WriteHash(string pak, ulong hash, int row, bool zero)
        {
            PakIndex p = PakIndex.Open(pak, false);
            PakWriter.WriteHashes(pak, p.Length, p.Header, new List<PakHashWrite> { new PakHashWrite { Index = row, Expected = zero ? BitConverter.GetBytes(hash) : new byte[8], Value = zero ? new byte[8] : BitConverter.GetBytes(hash) } });
            GamePaks.Forget(pak);
        }

        // A stand-in Recycle Bin that can refuse (Unavailable) and records what it took.
        private sealed class StubBin : IRecycleBin
        {
            internal string Folder, Refuse; internal readonly List<string> Recycled = new List<string>();
            public string Unavailable(string path, bool folder, long bytes) { return Refuse; }
            public void Recycle(string path, bool folder)
            {
                string name = Path.GetFileName(path.TrimEnd('\\'));
                Recycled.Add(name); Directory.CreateDirectory(Folder);
                string target = Path.Combine(Folder, Recycled.Count + " " + name);
                if (folder) Directory.Move(path, target); else File.Move(path, target);
            }
            public void DeletePermanently(string path, bool folder) { if (folder) Directory.Delete(path, true); else File.Delete(path); }
        }

        internal const string Leftover = "natives/stm/leftover/left.user.2";

        // Refusals change nothing (SF6 or the external manager running, its list unreadable or listing a mod, an entry
        // nothing proves, a Recycle Bin that can't take the files). The plan and its text. The cleanup: the mod turned
        // off into the Turn outfit mods off record, the proven orphan put back, the patch PAK, its stale .undo and natives
        // to the Recycle Bin, the game's PAKs byte for byte as before any mod, dlc, pdlc, REFramework, costume_mods and
        // the exe kept; nothing left to clean. Turn mods back on redeploys the mod and invalidates its entries again. With
        // mods already off and no Recycle Bin: refused without consent, deleted for good with it, the record kept.
        internal static void Engine(string root, FakeProcessProbe probe)
        {
            ReplaceChecks.Fixture f = ReplaceChecks.Create(Path.Combine(root, "game"), true, ReplaceMethods.Pak);
            string basePak = G(f, "re_chunk_000.pak"), dlcPak = G(f, "dlc/re_dlc_stm_1.pak"), patch = G(f, "re_chunk_000.pak.patch_001.pak");
            Put(f, "pdlc/re_pdlc_stm_1.pak", "pdlc"); Put(f, "reframework/costume_mods/Cammy/x/outfit.txt", "an extra outfit");
            byte[] vanillaBase = File.ReadAllBytes(basePak), vanillaDlc = File.ReadAllBytes(dlcPak);
            string empty = FluffyRoot(root, "ManagerA", "");
            string listing = FluffyRoot(root, "ManagerB", "[Loose B]\r\nModName=Loose B\r\ninstalltype=normal\r\nfile=natives/stm/listed_b.user.2\r\n");
            f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] { empty }); };

            // An entry another tool invalidated before the Manager kept a backup: nothing proves it, so no cleanup.
            ulong v6 = PakHash.PathHash(ReplaceChecks.V6);
            int v6Row = PakIndex.Open(basePak, false).Find(v6).Single();
            WriteHash(basePak, v6, v6Row, true);
            CleanupPlan unproven = f.Engine.PlanCleanup();
            Require(unproven.Blocker == "1 game entry is invalidated and nothing proves its value, so a file in natives may stand in for it: verify SF6's files in Steam first.", "unproven entry: " + unproven.Blocker);
            WriteHash(basePak, v6, v6Row, false);
            Require(File.ReadAllBytes(basePak).SequenceEqual(vanillaBase), "fixture: the entry did not go back");
            Dictionary<string, string> vanilla = ReplaceChecks.Snapshot(f.Game);   // before any mod: what the cleanup must leave

            ReplaceMod mod = ReplaceChecks.Install(f, "modB", "Cammy Alt");
            int zeroedInstalled = PakIndex.Open(basePak, false).CountZeroed();
            Require(zeroedInstalled > 0 && f.Engine.LoadState().Deployed.Any(d => d.Path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase)), "fixture: the PAK method invalidated nothing or deployed nothing in natives");
            Put(f, Leftover, "a leftover"); Put(f, "re_chunk_000.pak.patch_001.pak.undo", "a stale loader undo");
            WriteHash(basePak, v6, v6Row, true);   // now the Manager's backup proves it
            Dictionary<string, string> before = ReplaceChecks.Snapshot(f.Game);

            // Refusals: nothing changes, the mod stays on.
            Action refusedNothingChanged = delegate
            {
                ReplaceChecks.SameSnapshot(before, ReplaceChecks.Snapshot(f.Game), "after a refused cleanup");
                ReplaceState s = f.Engine.LoadState();
                Require(s.ModsOff == null && s.Mods.Single(m => m.Id == mod.Id).Enabled, "a refused cleanup turned the mod off");
            };
            probe.Game = true;
            Require(f.Engine.PlanCleanup().Blocker == "Close SF6 to clean up the game files.", "plan with SF6 running: " + f.Engine.PlanCleanup().Blocker);
            ReplaceChecks.Refused(delegate { f.Engine.CleanupGameFiles(DriftChoice.Ask, true); }, "Close SF6 to clean up the game files.");
            probe.Game = false; probe.Fluffy = true;
            ReplaceChecks.Refused(delegate { f.Engine.CleanupGameFiles(DriftChoice.Ask, true); }, "Close the external mod manager to clean up the game files.");
            probe.Fluffy = false;
            f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] { empty, listing }); };
            ReplaceChecks.Refused(delegate { f.Engine.CleanupGameFiles(DriftChoice.Ask, true); }, "Uninstall the mod your external mod manager lists first (Loose B)");
            using (new FileStream(Path.Combine(listing, "installed.ini"), FileMode.Open, FileAccess.Read, FileShare.None))
                ReplaceChecks.Refused(delegate { f.Engine.CleanupGameFiles(DriftChoice.Ask, true); }, "The external mod manager's list can't be read");
            f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] { empty }); };
            refusedNothingChanged();
            // 1.5 review: not while a migration from another mod manager waits for the files that manager put back.
            File.WriteAllText(ModMigration.Pending(f.Engine), "{}");
            try { ReplaceChecks.Refused(delegate { f.Engine.CleanupGameFiles(DriftChoice.Ask, true); }, "A migration from another mod manager is in progress"); }
            finally { File.Delete(ModMigration.Pending(f.Engine)); }
            refusedNothingChanged();

            IRecycleBin saved = RecycleBin.Current;
            var bin = new StubBin { Folder = Path.Combine(root, "bin"), Refuse = "this drive has no Recycle Bin" };
            RecycleBin.Current = bin;
            try
            {
                // The plan, and a Recycle Bin that can't take the files: asked, so refused without consent.
                CleanupPlan plan = f.Engine.PlanCleanup();
                string text = ReplaceEngine.CleanupPlanText(plan);
                Require(plan.Blocker == null && !plan.Nothing && plan.TurnOff == 1 && plan.Repair == 1 && plan.Paks.Count == 1 && String.Equals(plan.Paks[0], patch, StringComparison.OrdinalIgnoreCase)
                    && plan.NativesExists && plan.NativesFiles == 1 && plan.NativesBytes == Encoding.UTF8.GetByteCount("a leftover") && plan.BinUnavailable == "this drive has no Recycle Bin", "plan: " + text.Replace("\n", " | "));
                Require(text == "• 1 mod is turned off first, as Turn outfit mods off does. Turn mods back on brings it back.\n• 1 game entry another tool invalidated is put back.\n• 1 patch PAK goes (" + Utilities.FriendlyBytes(new FileInfo(patch).Length) + "). Slotsloader builds its own again when SF6 starts with your mods on.\n"
                    + "• The natives folder goes, with 1 file that is not this Manager's (" + Utilities.FriendlyBytes(plan.NativesBytes) + ").\nThe Recycle Bin can't take them (this drive has no Recycle Bin), so they are deleted for good. The game's re_chunk_000.pak and its DLC stay, and so do REFramework, your extra outfits and your library.", "plan text: " + text.Replace("\n", " | "));
                ReplaceChecks.Refused(delegate { f.Engine.CleanupGameFiles(DriftChoice.Ask, false); }, "The Recycle Bin can't take the files (this drive has no Recycle Bin), so nothing was changed.");
                refusedNothingChanged();

                // The cleanup.
                bin.Refuse = null;
                Require(ReplaceEngine.CleanupPlanText(f.Engine.PlanCleanup()).Contains("\nThey go to the Recycle Bin. "), "plan text with a Recycle Bin");
                long patchBytes = new FileInfo(patch).Length;
                string message = f.Engine.CleanupGameFiles(DriftChoice.Ask, false);
                Require(message == "Turned 1 mod off (Turn mods back on brings it back). Put back 1 game entry another tool invalidated. Moved 1 patch PAK (" + Utilities.FriendlyBytes(patchBytes) + ") and the natives folder (1 file, "
                    + Utilities.FriendlyBytes(Encoding.UTF8.GetByteCount("a leftover")) + ") to the Recycle Bin. The game files are clean.", "cleanup: " + message);
                Require(!File.Exists(patch) && !File.Exists(patch + ".undo") && !Directory.Exists(G(f, "natives")), "left after the cleanup: " + String.Join(", ", Directory.GetFileSystemEntries(f.Game).Select(Path.GetFileName)));
                Require(bin.Recycled.SequenceEqual(new[] { "re_chunk_000.pak.patch_001.pak", "natives" }), "recycled: " + String.Join(", ", bin.Recycled));
                Require(File.ReadAllBytes(basePak).SequenceEqual(vanillaBase) && File.ReadAllBytes(dlcPak).SequenceEqual(vanillaDlc), "the game's PAKs are not as they were before any mod (zeroed now: " + PakIndex.Open(basePak, false).CountZeroed() + ")");
                ReplaceChecks.SameSnapshot(Kept(vanilla), Kept(ReplaceChecks.Snapshot(f.Game)), "the game folder after the cleanup against the one before any mod");
                ReplaceState off = f.Engine.LoadState();
                Require(off.ModsOff != null && off.ModsOff.ReplacementIds.SequenceEqual(new[] { mod.Id }) && !off.Mods.Single(m => m.Id == mod.Id).Enabled
                    && !off.Deployed.Any(d => ReplaceEngine.UnderNativesOrPatchPak(d.Path)), "state after the cleanup: off " + (off.ModsOff == null ? "none" : String.Join(", ", off.ModsOff.ReplacementIds)));
                Require(f.Engine.PlanCleanup().Nothing, "a cleaned-up game still has something to clean up");

                // Turn mods back on: the mod's files and invalidated entries are back.
                string on = f.Engine.SetModsOff(false);
                ReplaceState back = f.Engine.LoadState();
                Require(back.ModsOff == null && back.Mods.Single(m => m.Id == mod.Id).Enabled && back.Deployed.Any(d => d.Path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase))
                    && back.Deployed.All(d => File.Exists(G(f, d.Path))) && PakIndex.Open(basePak, false).CountZeroed() == zeroedInstalled, "turned back on: " + on);

                // Mods already off, no Recycle Bin: refused without consent, deleted for good with it; the record stays.
                f.Engine.SetModsOff(true);
                Put(f, Leftover, "another leftover");
                bin.Refuse = "it is on a removable drive";
                Dictionary<string, string> offSnapshot = ReplaceChecks.Snapshot(f.Game);
                ReplaceChecks.Refused(delegate { f.Engine.CleanupGameFiles(DriftChoice.Ask, false); }, "so nothing was changed");
                ReplaceChecks.SameSnapshot(offSnapshot, ReplaceChecks.Snapshot(f.Game), "after the refusal with mods off");
                message = f.Engine.CleanupGameFiles(DriftChoice.Ask, true);
                Require(message == "Deleted the natives folder (1 file, " + Utilities.FriendlyBytes(Encoding.UTF8.GetByteCount("another leftover")) + "). The game files are clean.", "cleanup with mods off: " + message);
                Require(!Directory.Exists(G(f, "natives")) && bin.Recycled.Count == 2 && f.Engine.LoadState().ModsOff != null && f.Engine.LoadState().ModsOff.ReplacementIds.SequenceEqual(new[] { mod.Id }), "deleted for good / the record");
                f.Engine.SetModsOff(false);
                Require(f.Engine.LoadState().Mods.Single(m => m.Id == mod.Id).Enabled, "the mod did not come back on");

                // 1.5 review: a linked folder inside natives (Physics Lab's natives\stm\physlab) stays, with what it points to;
                // the files around it go, the folders leading to it stay.
                string target = Path.Combine(root, "linked-target"); Directory.CreateDirectory(target); File.WriteAllText(Path.Combine(target, "chain.txt"), "kept");
                string link = G(f, "natives/stm/physlab"); Directory.CreateDirectory(Path.GetDirectoryName(link));
                if (LibraryDeleteChecks.Junction(link, target))
                {
                    Put(f, Leftover, "a third leftover");
                    bin.Refuse = null;
                    CleanupPlan linked = f.Engine.PlanCleanup();
                    string linkedText = ReplaceEngine.CleanupPlanText(linked);
                    Require(linked.Links.SequenceEqual(new[] { "natives/stm/physlab" }) && linked.NativesExists && linked.NativesFiles == 1
                        && linkedText.Contains("\n• The linked folder natives/stm/physlab stays, and what it points to is not touched.\n"), "plan with a link: " + linkedText);
                    message = f.Engine.CleanupGameFiles(DriftChoice.Ask, false);
                    Require(message.EndsWith(" The linked folder natives/stm/physlab stays. The game files are clean, apart from the linked folders."), "cleanup with a link: " + message);
                    Require(Directory.Exists(link) && (File.GetAttributes(link) & FileAttributes.ReparsePoint) != 0 && File.ReadAllText(Path.Combine(target, "chain.txt")) == "kept"
                        && File.ReadAllText(Path.Combine(link, "chain.txt")) == "kept", "the link or what it points to changed");
                    Require(Directory.GetFileSystemEntries(G(f, "natives")).Length == 1 && Directory.GetFileSystemEntries(G(f, "natives/stm")).Length == 1 && !File.Exists(G(f, Leftover)),
                        "around the link: " + String.Join(", ", Directory.GetFileSystemEntries(G(f, "natives/stm")).Select(Path.GetFileName)));
                    Require(f.Engine.PlanCleanup().Nothing, "only the link is left, yet there is something to clean up");
                    f.Engine.SetModsOff(false);
                    Directory.Delete(link);   // the junction only
                    Require(File.Exists(Path.Combine(target, "chain.txt")), "removing the junction lost its target");
                }
                else Console.WriteLine("junctions unavailable (mklink /J failed): the linked-folder pass is skipped");
            }
            finally { RecycleBin.Current = saved; }
        }
    }
    internal static partial class ReplaceUiChecks
    {
        // gear → Restore → Clean up game files: the item sits between Remove this Manager's mods and Restore game to vanilla.
        // While the external manager lists a mod: refused inline, no question. With its list empty: one question (title,
        // buttons, Cancel default, the plan's text); Cancel changes nothing; Clean up with SF6 started meanwhile is refused
        // by the engine inline (the whole chain runs: plan, question, change), and nothing changes.
        internal static void CleanupFlow(MainForm form, ReplaceChecks.Fixture f, string fluffy, FakeProcessProbe probe)
        {
            string ini = Path.Combine(fluffy, "installed.ini"), savedIni = File.ReadAllText(ini);
            System.Windows.Forms.ContextMenuStrip menu = Get<FlatButton>(form, "navSettings").ContextMenuStrip;
            ToolStripMenuItem restore = menu.Items.OfType<ToolStripMenuItem>().Single(i => i.Text == "Restore");
            List<string> items = restore.DropDownItems.Cast<ToolStripItem>().Select(i => i.Text).ToList();
            Require(items.SequenceEqual(new[] { "Remove this Manager's mods", MainForm.CleanupLabel, "Restore game to vanilla" }), "Restore menu: " + String.Join(" | ", items));
            ToolStripItem item = restore.DropDownItems.Cast<ToolStripItem>().Single(i => i.Text == MainForm.CleanupLabel);
            Func<ThemedMessageForm, DialogResult> savedResponder = ThemedMessageBox.TestResponder;
            Dictionary<string, string> before = ReplaceChecks.Snapshot(f.Game);
            ReplaceEngine engine = (ReplaceEngine)Call(form, "Engine");   // the window's own Data, not the fixture's
            ReplaceState stateBefore = engine.LoadState();
            Action unchanged = delegate
            {
                ReplaceChecks.SameSnapshot(before, ReplaceChecks.Snapshot(f.Game), "Clean up game files in the window");
                ReplaceState s = engine.LoadState();
                Require(s.ModsOff == null && s.Mods.Count(m => m.Enabled) == stateBefore.Mods.Count(m => m.Enabled), "the window's cleanup turned mods off");
            };
            int asked = 0; string seen = null;
            try
            {
                File.WriteAllText(ini, savedIni + "[Cleanup Loose]\r\nModName=Cleanup Loose\r\ninstalltype=normal\r\nfile=natives/stm/cleanup_ui.user.2\r\n");
                ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box) { asked++; return DialogResult.Cancel; };
                item.PerformClick(); WaitIdle(form);
                string status = Get<Label>(form, "statusText").Text;
                Require(asked == 0 && status.StartsWith("Uninstall ") && status.Contains("your external mod manager lists first"), "with a listed mod: asked " + asked + ", status " + status);
                unchanged();

                File.WriteAllText(ini, "");
                string expected = "Clean up the game files?\n\n" + ReplaceEngine.CleanupPlanText(engine.PlanCleanup());
                string want = MainForm.CleanupLabel + " | " + MainForm.CleanupButton + ", Cancel | default Cancel | " + expected;
                ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box)
                {
                    asked++;
                    seen = box.Caption + " | " + String.Join(", ", box.DialogButtons.Select(b => b.Text)) + " | default " + (box.AcceptButton is Button ? ((Button)box.AcceptButton).Text : "none") + " | " + box.MessageText.Replace("\r\n", "\n");
                    return DialogResult.Cancel;
                };
                item.PerformClick(); WaitIdle(form);
                Require(asked == 1 && seen == want, "the question (asked " + asked + "):\n" + seen + "\nwanted:\n" + want);
                unchanged();

                ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box) { asked++; probe.Game = true; return box.DialogButtons[0].DialogResult; };
                item.PerformClick(); WaitIdle(form);
                status = Get<Label>(form, "statusText").Text;
                Require(asked == 2 && status == "Close SF6 to clean up the game files.", "Clean up with SF6 started meanwhile: " + status);
                unchanged();
            }
            finally
            {
                ThemedMessageBox.TestResponder = savedResponder; probe.Game = false; Call(form, "PollGame");
                File.WriteAllText(ini, savedIni);
            }
        }
    }
}
