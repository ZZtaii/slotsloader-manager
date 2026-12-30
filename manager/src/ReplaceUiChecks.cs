using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // Replace-original UI in a hidden native window, against a generated game folder
    // with synthetic PAKs, a fixture Fluffy installed.ini and a mock launcher/probe.
    internal static partial class ReplaceUiChecks
    {
        private const BindingFlags PrivateInstance = BindingFlags.Instance | BindingFlags.NonPublic;

        private sealed class RecordingLauncher : IGameLauncher { internal int Count; public void Launch(string gameRoot) { Count++; } }

        internal static int Run(string fixtureRoot)
        {
            string root = Path.Combine(Path.GetFullPath(fixtureRoot), "replace-ui-" + Guid.NewGuid().ToString("N").Substring(0, 8));
            Directory.CreateDirectory(root);
            var report = new List<string>();
            bool previousHeadless = Program.Headless; Program.Headless = true;
            IProcessProbe previousProbe = GameProcesses.Probe; IGameLauncher previousLauncher = GameProcesses.Launcher;
            var probe = new FakeProcessProbe(); var launcher = new RecordingLauncher();
            GameProcesses.Probe = probe; GameProcesses.Launcher = launcher;
            SynchronizationContext previous = SynchronizationContext.Current;
            bool previousAutoInstall = WindowsFormsSynchronizationContext.AutoInstall;
            WindowsFormsSynchronizationContext.AutoInstall = false;
            ReplaceSettings savedSettings = ReplaceSettings.Load();
            int failures = 0;
            bool previousAutoRefresh = MainForm.FluffyAutoRefresh; MainForm.FluffyAutoRefresh = false;   // checks edit installed.ini themselves; FluffyLink turns it on
            // 1.0.21: short review delays here (about a minute of waiting on the real ones); AutoCheck, Supersede and
            // Browse test the delays and run with the real values (RealReviewDelays).
            int previousReviewDelay = MainForm.ReviewDelay, previousBrowseDelay = MainForm.BrowseReviewDelay;
            MainForm.ReviewDelay = TestReviewDelay; MainForm.BrowseReviewDelay = TestBrowseReviewDelay;
            try
            {
                var settings = new ReplaceSettings { Method = ReplaceMethods.Pak }; settings.Save();
                using (var ui = new WindowsFormsSynchronizationContext())
                {
                    SynchronizationContext.SetSynchronizationContext(ui);
                    ReplaceChecks.Fixture f = ReplaceChecks.Create(Path.Combine(root, "fixture"), false, ReplaceMethods.Pak);
                    string fluffy = Path.Combine(root, "Fluffy", "Games", "SF6");
                    Directory.CreateDirectory(Path.Combine(fluffy, "Mods"));
                    // 1.0.1: empty (with a mod in it only Extra outfit, Slotsloader and REFramework install: the lockout); the checks
                    // about the external manager add their mods and put this back.
                    File.WriteAllText(Path.Combine(fluffy, "installed.ini"), "");
                    var config = new AppConfig { GameRoot = f.Game, Libraries = new List<string> { f.Mods, Path.Combine(fluffy, "Mods") }, SevenZipPath = "" };
                    var clean = ReplaceChecks.Snapshot(f.Game);
                    using (var form = new MainForm(config))
                    {
                        // 2.5.5: before this window's ShowInTaskbar/Opacity changes recreate its handle (which hid the 2.5.2 bug).
                        bool ctrlTapAtStart = form.CtrlTapRegistered && form.IsHandleCreated;
                        form.PortraitCacheDirectory = Path.Combine(root, "portraits-" + Guid.NewGuid().ToString("N").Substring(0, 6));   // the fixture game's portraits stay out of the shared Data
                        Set(form, "firstLoad", false); form.ShowInTaskbar = false; form.Opacity = 0; form.MinimumSize = Size.Empty; form.Show(); Application.DoEvents();
                        form.ClientSize = new Size(DpiMetrics.Px(form, 1232), DpiMetrics.Px(form, 640)); Application.DoEvents();
                        Action<string, Action> check = delegate(string name, Action action)
                        {
                            try { action(); report.Add("PASS " + name); }
                            catch (Exception ex) { failures++; report.Add("FAIL " + name + ": " + ex); }
                        };
                        // 1.0.21: the lean run keeps the core install, uninstall and Undo flows in this order (they share the
                        // window and the fixture); test.ps1 -Full runs every check.
                        Action<string, Action> full = delegate(string name, Action action) { if (TestTier.Full) check(name, action); };
                        Action<string, Action> fullRealDelays = delegate(string name, Action action) { full(name, delegate { RealReviewDelays(action); }); };
                        full("Migration wizard previews, pauses, resumes and completes a fixture handoff", delegate { MigrationWizard(Path.Combine(root,"migration")); });
                        check("Ctrl tap listener (2.5.5): registered as soon as the window is built, not on a later handle creation that the real app never has", delegate { Require(ctrlTapAtStart, "the Ctrl tap filter was not registered when the constructor returned"); });
                        full("install-mode toggle: Extra outfit by default, switches the inspector and footer, remembers the last mode", delegate { Toggle(form, f); });
                        full("INSTALL AS (2.3.0): one joined toggle, the selected half accent-filled with a check, radio-group accessibility, Left/Right keys, the choice remembered across a restart (no '· remembered' hint since 2.3.1), a tool mod forces Replace ('· locked for this mod', reason shown, remembered choice kept) and the next costume returns to it; no Default install mode in Settings", delegate { ModeToggle(form, f, root); });
                        if (!TestTier.Full) check("lean setup: Replace original, as the skipped toggle checks leave it", delegate { Call(form, "SetInstallMode", InstallModes.Replace, true); Application.DoEvents(); });
                check("health check on a fixture mod: replaced outfit, fixes and Ready to install", delegate { Health(form, f); });
                        check("no popups for recoverable actions (2.4.1): Disable, Move and Restore original game files run without a dialog; Undo restores records, order and enabled state; SF6 running refuses inline; the footer's one-click Uninstall of every record of a mod runs without a dialog and keeps no copy, so no Undo (1.0.1); a new change ends the previous Undo", delegate { UndoFlows(form, f, probe); });
                        full("Space installs (2.4.1): from the mod list and the options tree like a click on Install; Enter toggles an option; Space types in the search and outfit name, selects in Filters, presses a focused button, does nothing while Install is disabled; auto-repeat installs once; the footer reads Install [Space] / Report; 2.5.2/2.5.3: a lone Ctrl tap uninstalls in the library and on Installed (not Ctrl+key/click or in the searches), also a replacement in Extra outfit mode; W/S move on Installed", delegate { SpaceInstall(form, f); });
                        full("footer and inspector fit without overlap in both modes at 1232x640 and 1110x610", delegate { Layout(form, root); });
                        check("install a replacement; Installed page lists it with priority and a read-only external manager row; the Extra / Installed type filter (1.0.1)", delegate { InstallAndList(form, f, fluffy); });
                        check("game-file change banner appears and Reapply clears it", delegate { Banner(form, f); });
                        check("Keep changes (1.0.22): shown on the banner and the notice only when a changed file may be kept; one click keeps it with no dialog and clears the notice, the file is untouched; Undo reports it again", delegate { KeepChangesUi(form, f); });
                        full("Reapply notice (1.0.10): the game-file change is a toast on the other pages (not on Installed, where the banner is) with Reapply, Show details and ✕ (back when the notice changes or at Launch); Launch SF6 says so first and starts on a second click; Reapply from the toast clears it and Launch starts at once", delegate { ReapplyNotice(form, f, launcher); });
                        full("Launch SF6 uses the launcher; the running indicator disables replacement changes", delegate { Launch(form, probe, launcher); });
                        check("Uninstall from the Installed page restores the clean game folder", delegate { Uninstall(form, f, clean); });
                        full("leftover PAK row (1.0.11): the fixture's unlisted patch PAK is a 'Leftover PAK' row ('not listed by any mod manager · size · name') with Remove PAK; SF6 running refuses inline; Remove PAK takes it out with no popup and offers Undo; Undo puts it back byte for byte; an Undo that ends unused sends its copy to the Recycle Bin", delegate { LeftoverPakRow(form, f, probe, clean); });
                        full("leftover files row (19 Dec 2026): unlisted loose natives files are one 'Leftover files' row ('N loose files no mod manager lists · size · folders') with Remove files, pinned first under All, Extra and Installed and both Installed sorts; SF6 running refuses inline; Remove files takes them out with no popup (emptied folders go, a listed file stays) and offers Undo; Undo puts them back byte for byte; an ended Undo recycles the copy; SortInstalledRows puts a leftover PAK row and the leftover files row first under every sort", delegate { LeftoverFilesRow(form, f, fluffy, probe, clean); LeftoverRowsSortFirst(form); });
                        full("clean up game files (1.5): gear → Restore lists it between Remove this Manager's mods and Restore game to vanilla; refused inline while the external manager lists a mod; one question with the plan, Cancel the default, Cancel changes nothing; Clean up with SF6 started meanwhile is refused inline and changes nothing", delegate { CleanupFlow(form, f, fluffy, probe); });
                        check("Extra stage (25 Nov 2026): a stage mod opens with INSTALL AS 'Extra stage', no character or outfit name, no Health; several options start unticked, alternatives can both be ticked, Install puts them in stage_mods and the library shows Uninstall; reopened, its installed options are ticked; Replace original keeps the label; a one-option mod starts ticked; the Installed page has an Extra stage row (not under Installed) whose Uninstall deletes only its folder", delegate { ExtraStageUi(form, f, root); });
                        full("library uninstall (2.0.3): right-click and footer offer Uninstall replacement for a source installed as a replacement, disabled with the reason while Fluffy runs, uninstall for good (no copy kept, 1.0.1); extra-outfit entries unchanged", delegate { LibraryReplacementUninstall(form, f, probe, clean); });
                        full("Settings: Game files & replacements tab shows method, store, Fluffy and tool status without hiding General", delegate { SettingsTab(form, root); });
                        full("Extra outfit mode warns when Slotsloader is missing (1.0.8: after REFramework, which comes first)", delegate { SlotsLoaderNotice(form, f); });
                        full("REFramework (1.0.8): build date, commit and upscaler mark read from dinput8.dll; Extra outfit notice for missing, not started and out-of-date builds (an upscaler build is never old; an unknown date is fine); one click downloads the pinned nightly, verified, opened in Replace original; Install puts dinput8.dll in the game, a newer pin updates that record in place, uninstall puts the earlier dinput8.dll back", delegate { ReFrameworkFlow(form, f); });
                        full("Slotsloader offer (2.3.1, no questions in 2.4.1): only the pinned build: a library copy found by SHA-256 (a renamed SF6_SlotsLoader_v9.9.zip beside it is ignored), else a download (the click is the consent, no dialog) verified into Data\\downloads and opened in Replace original, then the cached copy; a 404 shows the reason and the release page", delegate { LoaderOffer(form, f); });
                        fullRealDelays("automatic health check (2.0.1): Ready without clicking; Install enables automatically; the button reads Report (1.0.12: nothing in the footer until the result, the check waits for browsing to settle, one static Checking… only for a slow check)", delegate { AutoCheck(form, f, root); });
                        fullRealDelays("debounce and supersede (2.0.1): rapid changes start one run; a stale run is discarded and the last selection's result applies", delegate { Supersede(form, f); });
                        if (!TestTier.Full) check("lean setup: the mod with an Extra option open, as the skipped Supersede leaves it", delegate { WriteMulti(f); Load(form, f, "modMulti"); WaitReview(form); });
                        check("Install waits for a fresh result after a change; Report opens the current result (waits while checking)", delegate { InstallWaits(form, f); });
                        full("report dialog (2.0.1): dark title bar attributes, sized to its content, Re-check, conflicts section", delegate { ReportDialog(form, root); });
                        check("conflicts (2.0.1): footer and inspector name the installed mod with counts; inline Uninstall link (disabled while Fluffy runs) uninstalls without a dialog, for good (no copy, no Undo line; 1.0.1); reinstalling from the library restores byte for byte", delegate { ConflictLink(form, f, probe, root); });
                        check("installs never remove other mods; opening another mod changes nothing; no dialog opens", delegate { NoAutomaticRemoval(form, f, probe, launcher); });
                        full("Installed page (2.0.1): shared-files chip opens the details naming who wins; same-outfit stacking on rows (the Has conflicts filter was removed in 1.0.1)", delegate { InstalledConflicts(form, root); });
                        full("external mods (1.0.1 lockout): the footer gives the reason (1.0.11: 'Replace original is off' and a short line; Extra outfit mode names it above the toggle)", delegate { FluffyFooter(form, f, fluffy); });
                        full("Fluffy link (2.2.0): a Fluffy install shows on the Installed page by itself within 2 s (watcher); its Uninstall (and the library right-click item for its Mods entry) is disabled with the reason while Fluffy runs, enabled when closed, and removes its file and installed.ini entry; a PAK install says to use Fluffy", delegate { FluffyLink(form, f, fluffy, probe); });
                        full("other tools' files (2.2.0): the banner names the Fluffy mod that replaced a tool-mod file; Uninstall asks Restore original / Keep current file / Cancel; Cancel changes nothing; Keep current file uninstalls and keeps the file with the original restorable", delegate { DriftDialog(form, f, fluffy, probe); });
                        full("Extra outfit mode reviews automatically and notes a duplicate install (same source and options)", delegate { DuplicateExtra(form, f); });
                        full("root alternatives: empty initial choice, radio switching, Reset and saved all-five winner without a record rewrite; renders", delegate { RootChoiceUi(form, f, root); });
                        fullRealDelays("browsing (1.0.12): opening a mod shows no progress bar or status text and keeps the list and options usable; the newest pick wins and stops the read in flight; the shown mod picked again keeps its ticks; the mod being read picked again after another pick still opens; Ctrl/Shift selection changes during a read decide what opens (one row, or the queue); read archives are kept until they change; the footer shows only the result; the health check waits for browsing to settle and StartReviewNow starts it; the next 7Z row is read ahead and opens from it", delegate { Browse(form, f, root); });
                        full("7Z bundle layout (1.0.16): saved in the Data folder, the open mod shows it at once although the archive and its stamp are unchanged; Edit options with a layout group ticks the same options", delegate { StoredLayoutOpen(form, f, root); });
                        full("changed on disk (2.4.1): editing the open zip reloads it on F5, on window activation and before Install (selection kept by option id, else by name; mode and Install kept; status says so); a deleted source clears the inspector; the library index re-reads the edited archive; an installed copy shows Source changed and Reinstall applies the edit in place; no \"changed on disk\" problem reaches the user", delegate { SourceReload(form, f); });
                        full("saved options missing (2.4.2): a click on the footer reviews without them and clears the flag in Replace original and Extra outfit, like Health / Review files", delegate { FooterMissingOptions(form, f); });
                        full("removed copies (2.4.2): Settings → Game files & replacements says how many (the copies Restore original game files keeps for its Undo), their size and the keep rule (1.0.1: only while their Undo is available) under the store (no '(freed on uninstall)'), fits at 1232x640 and 1110x610; render at the device DPI; a new change ends the Undo and the copy is deleted", delegate { SettingsStoreLine(form, f, root); });
                        full("copy not saved (2.4.2): Restore original game files (1.0.1: uninstall keeps no copy) with a store file open in another program says the copy wasn't saved (never 'kept'); the refresh retries and keeps it; Undo puts it back", delegate { TrashWarningInline(form, f); });
                        full("Undo position (2.4.2): after another program installs a mod over the same files, the window's Undo of Restore original game files puts the removed mods back below it", delegate { UndoBelowNewer(form, f); });
                        full("addon archives (1.0.16): opened from the library, the main mod shows its addon's Barefoot inside Outfit next to Full (choose one, its preview from the addon; the addon alone unchanged; bundle layouts never merged); Install in Replace original makes two records, the addon directly above the main one, the main record valid alone with Full as the fill-in; reopening restores Barefoot ticked and Full unticked; unticking Barefoot removes the addon's record; the footer's Uninstall removes both; Extra outfit adds Barefoot as a part of the outfit and unticking takes it out", delegate { AddonArchives(form, f, Path.Combine(root, "addon-library")); });
                        check("addon archives, PR #22 review fixes (1.0.16): an addon record installed first or disabled is shown ticked (a disabled one stays disabled) and only a record shown ticked is uninstalled; a changed addon archive stops the install before the main record, a late failure is named in the status, the addon goes directly above the main record without a Move; addon ticks count in \"already installed\" in both modes; the main record is named after the addon option, not the fill-in; in Extra outfit a part that can't be added leaves the outfit as it was", delegate { AddonReviewFixes(form, f, Path.Combine(root, "addon-review")); });
                        full("addon all variants (1.0.18): Install all variants of a ZIP mod shown with its addon writes one ZIP, the main ZIP's bytes unchanged up to its directory plus the addon's option folders (its menu and loose files left out, a top-level option in a folder named after the addon), Barefoot inside Outfit when read back; a clash is refused with no file left; a RAR/7Z main, a gone addon and a mod that is no addon are named and left out", delegate { AddonCombine(Path.Combine(root, "addon-combine")); });
                        full("addon all variants in the window (1.0.18): the button names the addon; the copy has Barefoot and Full, is linked to the main mod with the addon recorded, the addon's library row counts as installed, a reinstall keeps one copy; a preset saves the addon and copies the outfit once the addon is gone; Barefoot's description names the addon file and the options' menu opens the addon (or the main mod) in Explorer", delegate { AddonAllVariants(form, Path.Combine(root, "addon-variants")); });
                        string realAddons = "";
                        full("addon archives (1.0.16), the user's real zips when tests.local.json names addonMain and addonPart (read only)", delegate { realAddons = RealAddonArchives(); });
                        report.Add("    " + realAddons);
                        check("Options on the Installed page for a replacement (4 Dec 2026, the user: \"we can't do that for the replacement mods. It just takes you to the library instead\"): Save reinstalls the record with the ticked options at the top of the list; Undo puts the earlier options back in the earlier place", delegate { OptionsOnInstalled(form, f); });
                        check("cleanup: Restore original game files leaves no replacement installed (the next suites share Data)", delegate { var e = new ReplaceEngine(f.Game, AppConfig.DataDir, ReplaceSettings.Load()); e.RestoreAll(); Require(e.LoadState().Mods.Count == 0 && !Directory.Exists(Path.Combine(f.Game, "natives")), "cleanup"); });
                        check("a swap mod without its texture pack (28 Dec 2026): Replace original uses the game's own files and says so; with the pack installed its links stay; without it again the installed check says to install the mod again; an extra outfit names the textures only for an older Slotsloader", delegate { SwapWithoutPack(form, f); });
                        check("parts that don't fit together (28 Dec 2026): the footer and the Report say so in both install modes, and Install stays available", delegate { FitNote(form, f); });
                        check("Uninstall dependencies (22 Dec 2026): Settings → Game files & replacements shows it only while the Manager's Slotsloader or Native Core is installed, inside the row at 1110 wide, without the greyed Install button; one click takes both out with no dialog, REFramework stays and Install dependencies is back; the command line lists first and needs --yes", delegate { UninstallDependencies(form, f); });
                        full("multi-select Uninstall in Mod library and Installed removes both replacements and keeps both sources", delegate { UninstallSelections(form, f, root); });
                        full("game entries left invalidated and Fluffy PAK installs (2.4.2): the banner says \"2 game entries left invalidated by another tool.\" with Repair (compact row, rendered at the device DPI); SF6 or Fluffy running refuses inline; Repair restores both (the Fluffy-owned entry stays) with the result inline and no popup; both Fluffy instances are watched, also with an unreadable Manager record; an invalidate install uninstalls from the Installed page (entry restored) and Undo zeroes it again", delegate { FluffyPakUiChecks.Run(root, probe); });
                        full("replacement method (2.4.1): Automatic installs with the Fluffy PAK method while the loose file loader is off (entries zeroed) and loose when it is on, with no question; an explicit loose setting is respected and the banner converts it (Use PAK method; refused while SF6 runs); another variant of an installed mod is a switch (one record, no warning, priority kept), duplicates collapse with no copy kept (1.0.1), a different mod still warns; Fluffy open does not block loose or tool installs", delegate { AutomaticMethod(root, probe); });
                        form.Close();
                    }
                }
            }
            catch (Exception ex) { failures++; report.Add("FAIL setup: " + ex); }
            finally
            {
                SynchronizationContext.SetSynchronizationContext(previous); WindowsFormsSynchronizationContext.AutoInstall = previousAutoInstall;
                Program.Headless = previousHeadless; GameProcesses.Probe = previousProbe; GameProcesses.Launcher = previousLauncher; MainForm.FluffyAutoRefresh = previousAutoRefresh;
                MainForm.ReviewDelay = previousReviewDelay; MainForm.BrowseReviewDelay = previousBrowseDelay;
                try { savedSettings.Save(); } catch { }
            }
            report.Add(failures == 0 ? "ALL PASS" : failures + " FAILED");
            File.WriteAllLines(Path.Combine(root, "replace-ui-checks.txt"), report);
            try { File.WriteAllLines(Path.Combine(AppConfig.DataDir, "replace-ui-checks.txt"), report); } catch { }
            Console.WriteLine(String.Join(Environment.NewLine, report));
            return failures == 0 ? 0 : 1;
        }

        private static T Get<T>(object o, string name) { FieldInfo field = o.GetType().GetField(name, PrivateInstance); if (field == null) throw new MissingFieldException(name); return (T)field.GetValue(o); }
        private static void Set(object o, string name, object value) { o.GetType().GetField(name, PrivateInstance).SetValue(o, value); }
        // 1.0.1: the Installed page's type filter is a segmented All / Extra / Installed toggle (was a dropdown).
        internal static void Kind(MainForm form, string option)
        {
            SegmentedChoice kind = Get<SegmentedChoice>(form, "installedKind");
            int index = Array.IndexOf(MainForm.InstalledKinds, option);
            if (index < 0) throw new InvalidOperationException("no '" + option + "' type filter: " + String.Join(", ", kind.Options));
            kind.Choose(index); Application.DoEvents();
            if (kind.SelectedIndex != index) throw new InvalidOperationException("the type filter did not switch to " + option);
        }
        private static object Call(object o, string name, params object[] args)
        {
            MethodInfo m = o.GetType().GetMethods(PrivateInstance | BindingFlags.Public).First(x => x.Name == name && x.GetParameters().Length == args.Length);
            return m.Invoke(o, args);
        }
        private static void Require(bool condition, string message) { if (!condition) throw new InvalidOperationException(message); }
        private static void WaitIdle(MainForm form)
        {
            DateTime deadline = DateTime.UtcNow.AddSeconds(60);
            do { Application.DoEvents(); Thread.Sleep(10); if (!form.Working) { Application.DoEvents(); if (!form.Working) return; } } while (DateTime.UtcNow < deadline);
            throw new InvalidOperationException("Background work did not finish.");
        }
        private static Rectangle BoundsIn(Control control, Control ancestor)
        {
            Point location = Point.Empty; Control current = control;
            while (current != null && current != ancestor) { location.Offset(current.Left, current.Top); current = current.Parent; }
            return new Rectangle(location, control.Size);
        }
        private static IEnumerable<Control> AllControls(Control root) { foreach (Control child in root.Controls) { yield return child; foreach (Control d in AllControls(child)) yield return d; } }
        private static void MigrationWizard(string root)
        {
            var f = ReplaceChecks.Create(root,false,ReplaceMethods.Pak);
            string setup = Path.Combine(root,"Games","SF6"), lib = Path.Combine(setup,"Mods");
            string file = "reframework/autorun/example.lua", ini = Path.Combine(setup,"installed.ini");
            ReplaceChecks.Put(lib,"Example/modinfo.ini",Encoding.UTF8.GetBytes("name=Example"));
            ReplaceChecks.Put(lib,"Example/"+file,Encoding.UTF8.GetBytes("-- example"));
            ReplaceChecks.Put(f.Game,file,Encoding.UTF8.GetBytes("-- example"));
            File.WriteAllText(ini,"[Example]\nfile="+file);
            f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {setup}); };
            var entries = Library.Scan(new[] {lib},null);
            Action<Func<bool>> wait = delegate(Func<bool> ready) {
                var deadline = DateTime.UtcNow.AddSeconds(20);
                do { Application.DoEvents(); if (ready()) return; Thread.Sleep(15); } while (DateTime.UtcNow < deadline);
                throw new InvalidOperationException("Migration wizard did not reach the expected state.");
            };
            using (var dialog = new MigrationForm(f.Engine,entries,null))
            {
                dialog.Opacity = 0; dialog.Show();
                var start = Get<FlatButton>(dialog,"action");
                wait(delegate { return Get<ListBox>(dialog,"rows").Items.Count == 1 && start.Enabled; });
                if (TestTier.Render)
                using (var image = new Bitmap(dialog.Width,dialog.Height))
                {
                    dialog.DrawToBitmap(image,new Rectangle(0,0,image.Width,image.Height));
                    image.Save(Path.Combine(root,"migration-preview.png"));
                }
                Require(Get<MigrationSteps>(dialog,"steps").Step == 0 && !Get<FlatButton>(dialog,"forget").Visible,"step 1 shows Review without Forget plan");
                start.PerformClick();
                wait(delegate { return start.Text == "Check now" && start.Enabled; });
                Require(Get<MigrationSteps>(dialog,"steps").Step == 1 && Get<Label>(dialog,"title").Text == "Your setup is saved","saved plan moves to step 2");
                dialog.Close();
            }
            using (var dialog = new MigrationForm(f.Engine,entries,null))
            {
                dialog.Opacity = 0; dialog.Show();
                var next = Get<FlatButton>(dialog,"action");
                wait(delegate { return next.Enabled && next.Text == "Check now"; });
                var forget = Get<FlatButton>(dialog,"forget"); var close = Get<FlatButton>(dialog,"close");
                forget.PerformClick(); Require(next.Text == "Forget plan" && next.Danger && close.Text == "Keep plan" && !forget.Visible,"forget needs a deliberate confirmation");
                close.PerformClick(); Require(next.Text == "Check now" && next.Primary && close.Text == "Close","Keep plan returns to waiting");
                File.Delete(ini); File.Delete(f.Engine.GamePath(file));
                wait(delegate { return next.Enabled && dialog.Completed; });
                Require(next.Text == "View installed mods" && f.Engine.LoadState().Mods.Count == 1 && Get<MigrationSteps>(dialog,"steps").Step == 3,"missing completed migration");
                dialog.Close();
            }
            // A damaged saved plan is never a dead end: Forget plan deletes it without reading it.
            File.WriteAllText(ModMigration.Pending(f.Engine),"{ damaged");
            using (var dialog = new MigrationForm(f.Engine,entries,null))
            {
                dialog.Opacity = 0; dialog.Show();
                var next = Get<FlatButton>(dialog,"action"); var forget = Get<FlatButton>(dialog,"forget");
                wait(delegate { return next.Enabled && forget.Visible; });
                Require(Get<Label>(dialog,"title").Text == "Can't read the saved migration plan","damaged plan title: " + Get<Label>(dialog,"title").Text);
                forget.PerformClick(); next.PerformClick();
                wait(delegate { return !File.Exists(ModMigration.Pending(f.Engine)); });
                dialog.Close();
            }
            // 18 Dec 2026 (user request): mods that need attention are listed first and can be skipped so the rest migrate.
            var s = ReplaceChecks.Create(Path.Combine(root,"skip"),false,ReplaceMethods.Pak);
            string skipSetup = Path.Combine(s.Root,"Games","SF6"), skipLib = Path.Combine(skipSetup,"Mods");
            ReplaceChecks.Put(skipLib,"Example/modinfo.ini",Encoding.UTF8.GetBytes("name=Example"));
            ReplaceChecks.Put(skipLib,"Example/"+file,Encoding.UTF8.GetBytes("-- example"));
            ReplaceChecks.Put(s.Game,file,Encoding.UTF8.GetBytes("-- example"));
            ReplaceChecks.Put(s.Game,"reframework/autorun/missing.lua",Encoding.UTF8.GetBytes("-- missing"));
            File.WriteAllText(Path.Combine(skipSetup,"installed.ini"),"[Example]\nfile="+file+"\n[Missing]\nfile=reframework/autorun/missing.lua\n");
            s.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {skipSetup}); };
            // A mod Start migration's checks refuse (its file in the game changed) is marked and moves to the top.
            ReplaceChecks.Put(s.Game,file,Encoding.UTF8.GetBytes("-- changed"));
            using (var dialog = new MigrationForm(s.Engine,Library.Scan(new[] {skipLib},null),null))
            {
                dialog.Opacity = 0; dialog.Show();
                var list = Get<ListBox>(dialog,"rows"); var start = Get<FlatButton>(dialog,"action"); var skip = Get<FlatButton>(dialog,"skip");
                wait(delegate { return list.Items.Count == 2 && skip.Visible; });
                skip.PerformClick(); start.PerformClick();
                wait(delegate { return Get<Label>(dialog,"title").Text == "Not ready to migrate yet" && skip.Enabled; });
                Require(((string)list.Items[0]).StartsWith("1. Example") && ((string)list.Items[0]).EndsWith("Needs attention") && list.SelectedIndex == 0 &&
                    !start.Enabled && skip.Visible && skip.Text == "Skip this mod" && Get<Label>(dialog,"status").Text.Contains("1 mod needs attention after checking"),
                    "a mod refused at Start is not marked first: " + String.Join(" | ",list.Items.Cast<string>()) + "; " + Get<Label>(dialog,"status").Text);
                dialog.Close();
            }
            ReplaceChecks.Put(s.Game,file,Encoding.UTF8.GetBytes("-- example"));
            using (var dialog = new MigrationForm(s.Engine,Library.Scan(new[] {skipLib},null),null))
            {
                dialog.Opacity = 0; dialog.Show();
                var list = Get<ListBox>(dialog,"rows"); var start = Get<FlatButton>(dialog,"action"); var skip = Get<FlatButton>(dialog,"skip");
                wait(delegate { return list.Items.Count == 2 && !start.Text.StartsWith("Scan"); });
                Require(((string)list.Items[0]).StartsWith("2. Missing") && list.SelectedIndex == 0 && !start.Enabled && skip.Visible && skip.Text == "Skip this mod",
                    "the mod that needs attention is not first: " + String.Join(" | ",list.Items.Cast<string>()) + "; start " + start.Enabled + ", skip " + skip.Visible);
                skip.PerformClick();
                Require(start.Enabled && skip.Text == "Don't skip" && ((string)list.Items[0]).StartsWith("2. Missing") && ((string)list.Items[0]).EndsWith("Skipped") &&
                    Get<Label>(dialog,"status").Text.Contains("1 skipped"),"skipping did not free Start migration: " + String.Join(" | ",list.Items.Cast<string>()));
                skip.PerformClick();
                Require(!start.Enabled && skip.Text == "Skip this mod","Don't skip did not take the mod back");
                skip.PerformClick();
                start.PerformClick();
                wait(delegate { return start.Text == "Check now" && start.Enabled; });
                var saved = ReplaceEngine.ReadJsonShared<ModMigration>(ModMigration.Pending(s.Engine));
                Require(saved.Rows.Count == 2 && saved.Rows[1].Skipped && !skip.Visible,"the saved plan lost the skipped mod");
                dialog.Close();
            }
            // 18 Dec 2026 (user request): Skip all with problems in one click; Shift/Ctrl selects several to skip or take back together.
            var m = ReplaceChecks.Create(Path.Combine(root,"skip-many"),false,ReplaceMethods.Pak);
            string manySetup = Path.Combine(m.Root,"Games","SF6"), manyLib = Path.Combine(manySetup,"Mods");
            ReplaceChecks.Put(manyLib,"Example/modinfo.ini",Encoding.UTF8.GetBytes("name=Example"));
            ReplaceChecks.Put(manyLib,"Example/"+file,Encoding.UTF8.GetBytes("-- example"));
            ReplaceChecks.Put(m.Game,file,Encoding.UTF8.GetBytes("-- example"));
            File.WriteAllText(Path.Combine(manySetup,"installed.ini"),"[Example]\nfile="+file+"\n[Missing One]\nfile=reframework/autorun/one.lua\n[Missing Two]\nfile=reframework/autorun/two.lua\n");
            m.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {manySetup}); };
            using (var dialog = new MigrationForm(m.Engine,Library.Scan(new[] {manyLib},null),null))
            {
                dialog.Opacity = 0; dialog.Show();
                var list = Get<ListBox>(dialog,"rows"); var start = Get<FlatButton>(dialog,"action"); var skip = Get<FlatButton>(dialog,"skip");
                var skipAll = Get<FlatButton>(dialog,"skipAll"); var skipAllHost = Get<Panel>(dialog,"skipAllHost");
                wait(delegate { return list.Items.Count == 3 && skip.Visible; });
                Require(list.SelectionMode == SelectionMode.MultiExtended && skipAllHost.Visible && !start.Enabled,"skip all is not offered, or the list selects one only");
                if (TestTier.Render)
                using (var image = new Bitmap(dialog.Width,dialog.Height))
                {
                    dialog.DrawToBitmap(image,new Rectangle(0,0,image.Width,image.Height));
                    image.Save(Path.Combine(root,"migration-skip-all.png"));
                }
                skipAll.PerformClick();
                Func<string> rowsText = delegate { return String.Join(" | ",list.Items.Cast<string>()); };
                Require(start.Enabled && !skipAllHost.Visible && list.Items.Cast<string>().Count(t => t.EndsWith("Skipped")) == 2,"Skip all with problems: " + rowsText());
                list.ClearSelected(); list.SetSelected(0,true); list.SetSelected(1,true);
                Require(skip.Visible && skip.Text == "Don't skip (2)" && !Get<FlatButton>(dialog,"locate").Visible,"two skipped selected: " + skip.Text);
                skip.PerformClick();
                Require(!start.Enabled && skipAllHost.Visible && list.SelectedIndices.Count == 2 && list.Items.Cast<string>().Count(t => t.EndsWith("Needs attention")) == 2,
                    "Don't skip (2) did not take both back: " + rowsText());
                list.SetSelected(2,true);   // the ready mod too: Skip leaves it alone
                Require(skip.Text == "Skip selected (2)","three selected, two with problems: " + skip.Text);
                skip.PerformClick();
                Require(start.Enabled && list.Items.Cast<string>().Count(t => t.EndsWith("Skipped")) == 2 && list.Items.Cast<string>().Count(t => t.EndsWith("Ready")) == 1,
                    "Skip selected changed the wrong mods: " + rowsText());
                dialog.Close();
            }
        }

        private static void Render(MainForm form, string file)
        {
            if (!TestTier.Render) return;   // 1.0.21: review pictures only with -Full or SLOTSLOADER_RENDER=1
            using (var bitmap = new Bitmap(form.ClientSize.Width, form.ClientSize.Height)) { form.DrawToBitmap(bitmap, new Rectangle(0, 0, bitmap.Width, bitmap.Height)); bitmap.Save(file, ImageFormat.Png); }
        }

        private static void Toggle(MainForm form, ReplaceChecks.Fixture f)
        {
            Require(!form.IsReplaceMode, "Extra outfit must be the default mode.");
            Call(form, "LoadPackage", new LibraryEntry { SourcePath = f.Mod("modB"), Name = "modB" }); WaitIdle(form);   // 1.8: INSTALL AS shows with a mod open
            var toggle = Get<SegmentedToggle>(form, "modeToggle");
            Require(toggle.SelectedIndex == 0 && !toggle.Locked && Get<Panel>(form, "targetPanel").Visible && !Get<Panel>(form, "replacesPanel").Visible, "slot-mode inspector state");
            typeof(Control).GetMethod("OnMouseDown", BindingFlags.NonPublic | BindingFlags.Instance).Invoke(toggle, new object[] { new MouseEventArgs(MouseButtons.Left, 1, toggle.Width * 3 / 4, toggle.Height / 2, 0) }); Application.DoEvents();
            Require(form.IsReplaceMode && toggle.SelectedIndex == 1 && !Get<Panel>(form, "targetPanel").Visible && Get<Panel>(form, "replacesPanel").Visible, "replace-mode inspector state");
            Require(Get<FlatButton>(form, "installButton").Text == "Install" && Get<FlatButton>(form, "installButton").KeyHint == "Space" && Get<FlatButton>(form, "previewButton").Text == "Report" && !Get<FlatButton>(form, "libraryUninstallButton").Visible, "replace-mode footer labels");
            Require(ReplaceSettings.Load().LastMode == InstallModes.Replace, "last mode not remembered");
        }

        private static void ModeToggle(MainForm form, ReplaceChecks.Fixture f, string root)
        {
            var toggle = Get<SegmentedToggle>(form, "modeToggle");
            Func<int, AccessibleObject> option = delegate(int i) { return toggle.AccessibilityObject.GetChild(i); };
            Action<string> shot = delegate(string name)
            {
                Control panel = Get<Panel>(form, "modePanel"); form.PerformLayout(); Application.DoEvents();
                if (TestTier.Render)
                using (var b = new Bitmap(panel.Width, panel.Height)) { panel.DrawToBitmap(b, new Rectangle(0, 0, panel.Width, panel.Height)); b.Save(Path.Combine(root, "install-as-" + name + ".png"), ImageFormat.Png); }
            };
            Require(toggle.AccessibleName == "Install as" && toggle.AccessibilityObject.Role == AccessibleRole.Grouping && toggle.AccessibilityObject.GetChildCount() == 2 && option(0).Role == AccessibleRole.RadioButton, "toggle accessibility");
            // Pixels: the selected half is the accent colour, the other is not.
            Func<int, Color> half = delegate(int i) { using (var b = new Bitmap(toggle.Width, toggle.Height)) { toggle.DrawToBitmap(b, new Rectangle(0, 0, b.Width, b.Height)); Rectangle r = toggle.SegmentBounds(i); return b.GetPixel(r.Left + r.Width / 8, r.Top + r.Height / 2); } };
            Require(form.IsReplaceMode && toggle.SelectedIndex == 1 && (option(1).State & AccessibleStates.Checked) != 0 && (option(0).State & AccessibleStates.Checked) == 0 && half(1).ToArgb() == Palette.Accent.ToArgb() && half(0).ToArgb() != Palette.Accent.ToArgb(), "Replace state: " + half(0) + " / " + half(1));
            shot("replace");
            typeof(Control).GetMethod("OnKeyDown", BindingFlags.NonPublic | BindingFlags.Instance).Invoke(toggle, new object[] { new KeyEventArgs(Keys.Left) }); Application.DoEvents();
            Require(!form.IsReplaceMode && toggle.SelectedIndex == 0 && (option(0).State & AccessibleStates.Checked) != 0 && half(0).ToArgb() == Palette.Accent.ToArgb() && ReplaceSettings.Load().LastMode == InstallModes.Slot, "Left did not choose Extra outfit");
            shot("extra-outfit");
            typeof(Control).GetMethod("OnKeyDown", BindingFlags.NonPublic | BindingFlags.Instance).Invoke(toggle, new object[] { new KeyEventArgs(Keys.Right) }); Application.DoEvents();
            Require(form.IsReplaceMode && ReplaceSettings.Load().LastMode == InstallModes.Replace, "Right did not choose Replace original");
            // Remembered across a restart: a new window starts in the last choice.
            using (MainForm second = new MainForm(new AppConfig { GameRoot = f.Game, Libraries = new List<string>(), SevenZipPath = "" }))
            {
                second.PortraitCacheDirectory = Path.Combine(f.Root, "portraits-" + Guid.NewGuid().ToString("N").Substring(0, 6));   // the fixture game's portraits stay out of the shared Data
                typeof(MainForm).GetField("firstLoad", BindingFlags.NonPublic | BindingFlags.Instance).SetValue(second, false);
                second.ShowInTaskbar = false; second.Opacity = 0; second.Show(); Application.DoEvents();
                Require(second.IsReplaceMode && Get<SegmentedToggle>(second, "modeToggle").SelectedIndex == 1, "Replace not remembered across a restart");
                second.Close();
            }
            Call(form, "SetInstallMode", InstallModes.Slot, true); Application.DoEvents();
            using (MainForm second = new MainForm(new AppConfig { GameRoot = f.Game, Libraries = new List<string>(), SevenZipPath = "" }))
            {
                second.PortraitCacheDirectory = Path.Combine(f.Root, "portraits-" + Guid.NewGuid().ToString("N").Substring(0, 6));   // the fixture game's portraits stay out of the shared Data
                typeof(MainForm).GetField("firstLoad", BindingFlags.NonPublic | BindingFlags.Instance).SetValue(second, false);
                second.ShowInTaskbar = false; second.Opacity = 0; second.Show(); Application.DoEvents();
                Require(!second.IsReplaceMode, "Extra outfit not remembered across a restart");
                second.Close();
            }
            // A tool mod forces Replace (locked, reason in the notice) and keeps the remembered choice.
            Call(form, "LoadPackage", new LibraryEntry { SourcePath = f.Mod("tool"), Name = "tool" }); WaitIdle(form);
            Require(form.IsReplaceMode && toggle.Locked && toggle.SelectedIndex == 1 && StartChecks.SetupRow(form) == "" && Get<Label>(form, "modeLockHint").Text == "· the only way for a tool mod" && ReplaceSettings.Load().LastMode == InstallModes.Slot, "forced Replace: " + StartChecks.SetupRow(form) + " / " + Get<Label>(form, "modeLockHint").Text);
            { Control r = Get<Label>(form, "modeLockHint"); form.PerformLayout(); Application.DoEvents(); Require(r.Visible && r.Width >= TextRenderer.MeasureText(r.Text, r.Font).Width && r.Parent.ClientRectangle.Contains(r.Bounds), "lock hint clipped"); }
            Require((option(0).State & AccessibleStates.Unavailable) != 0, "locked half not reported unavailable");
            shot("locked");
            typeof(Control).GetMethod("OnKeyDown", BindingFlags.NonPublic | BindingFlags.Instance).Invoke(toggle, new object[] { new KeyEventArgs(Keys.Left) }); Application.DoEvents();
            Require(form.IsReplaceMode && ReplaceSettings.Load().LastMode == InstallModes.Slot, "a locked toggle changed the mode");
            // The next costume returns to the remembered Extra outfit.
            Call(form, "LoadPackage", new LibraryEntry { SourcePath = f.Mod("modB"), Name = "modB" }); WaitIdle(form);
            Require(!form.IsReplaceMode && !toggle.Locked && toggle.SelectedIndex == 0 && Get<Label>(form, "modeLockHint").Text == "", "the remembered mode did not come back after the tool mod (or a hint is still shown)");
            // 19 Dec 2026: a mod with no outfit (a game file outside outfit folders) opens in Replace original, unlocked,
            // with the reason by INSTALL AS; the remembered choice stays, Extra outfit can still be picked, and the next
            // costume returns to the remembered mode.
            Call(form, "LoadPackage", new LibraryEntry { SourcePath = f.Mod("modPatch"), Name = "modPatch" }); WaitIdle(form);
            Require(form.IsReplaceMode && !toggle.Locked && toggle.SelectedIndex == 1 && Get<Label>(form, "modeLockHint").Text == "· no outfit in this mod" && ReplaceSettings.Load().LastMode == InstallModes.Slot && (string)Call(form, "BatchStartMode") == InstallModes.Slot, "no outfit: " + Get<Label>(form, "modeLockHint").Text + " / " + ReplaceSettings.Load().LastMode);
            typeof(Control).GetMethod("OnKeyDown", BindingFlags.NonPublic | BindingFlags.Instance).Invoke(toggle, new object[] { new KeyEventArgs(Keys.Left) }); Application.DoEvents();
            Require(!form.IsReplaceMode && Get<Label>(form, "modeLockHint").Text == "" && ReplaceSettings.Load().LastMode == InstallModes.Slot, "Extra outfit could not be picked for a mod with no outfit");
            Call(form, "LoadPackage", new LibraryEntry { SourcePath = f.Mod("modB"), Name = "modB" }); WaitIdle(form);
            Require(!form.IsReplaceMode && Get<Label>(form, "modeLockHint").Text == "", "the remembered mode did not come back after a mod with no outfit");
            Require(typeof(MainForm).GetField("settingsDefaultMode", BindingFlags.NonPublic | BindingFlags.Instance) == null, "Settings still has Default install mode");
            // Leave Replace selected for the following checks (as the earlier toggle check did).
            Call(form, "SetInstallMode", InstallModes.Replace, true); Application.DoEvents();
        }

        private static void Health(MainForm form, ReplaceChecks.Fixture f)
        {
            Call(form, "LoadPackage", new LibraryEntry { SourcePath = f.Mod("modA"), Name = "modA" }); WaitIdle(form);
            Require(Get<ModPackage>(form, "package") != null, "package not loaded");
            Call(form, "BuildPlan", false); WaitIdle(form);
            ReplacePlan plan = Get<ReplacePlan>(form, "replacePlan");
            Require(plan != null && plan.CanInstall, "health check result: " + (plan == null ? "none" : ReplacePlanner.Report(plan)));
            Require(Get<Label>(form, "planSummary").Text.StartsWith("Ready to install") && Get<Label>(form, "replacesLabel").Text.Contains("Cammy Outfit 2"), "footer/inspector: " + Get<Label>(form, "planSummary").Text + " / " + Get<Label>(form, "replacesLabel").Text);
            Require(Get<Label>(form, "planDetails").Text.Contains("auto-fixed"), "fix count missing in the footer");
            Require(Get<FlatButton>(form, "installButton").Enabled, "install not enabled");
            using (Form report = (Form)Call(form, "CreateHealthReport", plan))
            {
                report.Opacity = 0; report.Show(); Application.DoEvents();
                var texts = AllControls(report).OfType<Label>().Select(l => l.Text).ToList();
                Require(texts.Any(t => t == "Fixed automatically") && texts.Any(t => t.Contains("outdated type signature")) && texts.Any(t => t.Contains("streaming copy")), "health report contents");
                report.Close();
            }
        }

        // 2.4.1: no popups for recoverable actions; the status strip offers Undo, which restores records, order and enabled state.
        private static void UndoFlows(MainForm form, ReplaceChecks.Fixture f, FakeProcessProbe probe)
        {
            ReplaceEngine engine = FormEngine(f);
            int asked = 0;
            ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box) { asked++; return DialogResult.Cancel; };
            try
            {
                Func<string, ReplaceMod> install = delegate(string mod)
                {
                    Load(form, f, mod); WaitReview(form);
                    Call(form, "InstallCurrent"); WaitIdle(form);
                    return engine.LoadState().Mods.FirstOrDefault(m => m.SourcePath == f.Mod(mod));
                };
                Func<string> order = delegate { return String.Join(",", engine.LoadState().Mods.Select(m => m.SourcePath + (m.Enabled ? "+" : "-"))); };
                Func<string, GameModRow> row = delegate(string mod) { return Get<List<GameModRow>>(form, "gameRows").First(r => r.Mod != null && r.Mod.SourcePath == f.Mod(mod)); };
                Action refresh = delegate { Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); WaitIdle(form); };
                Action undo = delegate { Require(form.UndoAvailable, "no Undo offered"); form.PerformUndo(); WaitIdle(form); refresh(); };
                install("tool"); install("modA");
                Require(engine.LoadState().Mods.Count == 2, "fixture installs: " + order());
                refresh(); string start = order();
                // Disable, then Undo.
                Call(form, "ToggleGameRow", row("modA")); WaitIdle(form); refresh();
                Require(!engine.LoadState().Mods.First(m => m.SourcePath == f.Mod("modA")).Enabled && form.UndoAvailable && form.UndoLabel.StartsWith("Disabled"), "disable: " + order());
                undo(); Require(order() == start, "Undo of Disable: " + order() + " (was " + start + ")");
                // Move down, then Undo.
                ListView list = Get<ListView>(form, "installedList");
                foreach (ListViewItem item in list.Items) item.Selected = item.Tag is GameModRow && ((GameModRow)item.Tag).Mod != null && ((GameModRow)item.Tag).Mod.SourcePath == f.Mod("modA");
                Application.DoEvents(); Call(form, "MoveGameRow", 1); WaitIdle(form); refresh();
                Require(order() != start && form.UndoLabel.Contains("moved"), "move: " + order());
                undo(); Require(order() == start, "Undo of Move: " + order() + " (was " + start + ")");
                // 1.0.24 (the user): a row dragged in the Installed list to another place saves that order, with Undo; dropped
                // on its own place, nothing changes. The drop place follows the rows under the pointer.
                foreach (ListViewItem item in list.Items) item.Selected = item.Tag is GameModRow && ((GameModRow)item.Tag).Mod != null && ((GameModRow)item.Tag).Mod.SourcePath == f.Mod("modA");
                Application.DoEvents(); int dragFrom = row("modA").Priority - 1;
                ListViewItem firstRow = list.Items.Cast<ListViewItem>().First(i => i.Tag is GameModRow && ((GameModRow)i.Tag).Mod != null);
                Require((int)Call(form, "InstalledDropPlace", firstRow.Bounds.Top + 2) == 0 && (int)Call(form, "InstalledDropPlace", firstRow.Bounds.Bottom - 2) == 1, "drop places over the first row");
                form.MoveGameRowsTo(dragFrom); form.MoveGameRowsTo(dragFrom + 1); WaitIdle(form);
                Require(order() == start && !form.Working, "dropped on its own place: " + order());
                form.MoveGameRowsTo(dragFrom == 0 ? 2 : 0); WaitIdle(form); refresh();
                Require(order() != start && form.UndoLabel.Contains("moved"), "drag: " + order());
                undo(); Require(order() == start, "Undo of a drag: " + order() + " (was " + start + ")");
                // PR #52 review: the list takes drops only during its own drag (a ZIP from Explorer goes on to the window), and that
                // drag dropped off the list shows no "Can't open this" over the page
                Require(!list.AllowDrop, "the Installed list takes drops outside its own drag");
                var archiveDrop = new DataObject(DataFormats.FileDrop, new[] { Path.Combine(f.Game, "some.zip") });
                Set(form, "installedDragging", true);
                try
                {
                    Require((DragDropEffects)Call(form, "PresentDrop", (object)archiveDrop) == DragDropEffects.None && !Get<Control>(form, "dropOverlay").Visible, "a row drag showed the drop overlay");
                }
                finally { Set(form, "installedDragging", false); Call(form, "HideDropOverlay"); }
                // 26 Nov 2026: Copy path on a replacement row copies the path the row shows (it used to do nothing).
                foreach (ListViewItem item in list.Items) item.Selected = item.Tag is GameModRow && ((GameModRow)item.Tag).Mod != null && ((GameModRow)item.Tag).Mod.SourcePath == f.Mod("modA");
                Application.DoEvents();
                // The real clipboard is left alone (another program on the PC may hold it): MainForm.CopyText records the text.
                Action<string> realCopy = MainForm.CopyText; string copied = null;
                MainForm.CopyText = delegate(string text) { copied = text; };
                try
                {
                    Get<FlatButton>(form, "copyPathButton").PerformClick(); Application.DoEvents();
                    Require(copied == f.Mod("modA"), "Copy path on a replacement row: '" + copied + "', expected " + f.Mod("modA") + " / status " + Get<Label>(form, "statusText").Text);
                }
                finally { MainForm.CopyText = realCopy; }
                // 27 Nov 2026: Open folder on a replacement shows its library archive (it opened the game folder);
                // a gone archive falls back to its folder, then the game folder.
                GameModRow openRow = row("modA");
                string opens = (string)Call(form, "GameRowFolder", openRow);
                Require(opens == f.Mod("modA"), "Open folder on a replacement opens '" + opens + "', expected " + f.Mod("modA"));
                string realSource = openRow.Mod.SourcePath;
                try
                {
                    openRow.Mod.SourcePath = Path.Combine(Path.GetDirectoryName(realSource), "gone-away.zip");
                    opens = (string)Call(form, "GameRowFolder", openRow);
                    Require(opens == Path.GetDirectoryName(realSource), "Open folder on a moved archive opens '" + opens + "'");
                    openRow.Mod.SourcePath = Path.Combine(f.Game, "no-such-dir", "gone.zip");
                    opens = (string)Call(form, "GameRowFolder", openRow);
                    Require(opens == Get<AppConfig>(form, "config").GameRoot, "Open folder with no archive folder opens '" + opens + "'");
                }
                finally { openRow.Mod.SourcePath = realSource; }
                // Extra outfits: the library archive too; a manual drop (no source) opens its installed copy.
                string installedCopy = Path.Combine(f.Game, "installed-copy");
                var managedOutfit = new InstalledOutfit { Name = "x", Folder = installedCopy, Managed = true, SourcePath = f.Mod("modA") };
                opens = (string)Call(form, "OutfitFolder", managedOutfit);
                Require(opens == f.Mod("modA"), "Open folder on an extra outfit opens '" + opens + "', expected its archive " + f.Mod("modA"));
                var manualOutfit = new InstalledOutfit { Name = "y", Folder = installedCopy, Managed = false, SourcePath = "" };
                opens = (string)Call(form, "OutfitFolder", manualOutfit);
                Require(opens == installedCopy, "Open folder on a manual outfit opens '" + opens + "', expected " + installedCopy);
                // 1.0.18: the row moves at once (the list follows the priority) and clicks before the save are one save:
                // down and back up again saves nothing new and offers no Undo.
                foreach (ListViewItem item in list.Items) item.Selected = item.Tag is GameModRow && ((GameModRow)item.Tag).Mod != null && ((GameModRow)item.Tag).Mod.SourcePath == f.Mod("modA");
                Application.DoEvents(); int priorityBefore = row("modA").Priority;
                Call(form, "MoveGameRow", priorityBefore == 1 ? 1 : -1);
                List<int> shown = list.Items.Cast<ListViewItem>().Select(i => i.Tag as GameModRow).Where(g => g != null && g.Mod != null).Select(g => g.Priority).ToList();
                Require(row("modA").Priority != priorityBefore && shown.SequenceEqual(shown.OrderBy(p => p)) && form.Working && order() == start && Get<FlatButton>(form, priorityBefore == 1 ? "moveUpButton" : "moveDownButton").Enabled,
                    "move shown before the save: #" + row("modA").Priority + ", list " + String.Join(",", shown) + ", state " + order());
                Call(form, "MoveGameRow", priorityBefore == 1 ? -1 : 1); WaitIdle(form); refresh();
                Require(order() == start && row("modA").Priority == priorityBefore && !form.UndoAvailable, "two clicks: " + order() + " (was " + start + "), Undo " + form.UndoLabel);
                // A second record of modA (2.4.0 could leave duplicates), the newest one disabled.
                Load(form, f, "modA"); WaitReview(form);
                CompositionPlan comp = Get<CompositionPlan>(form, "plan");
                ReplacePlan dup = ReplacePlanner.Prepare(comp, "", engine, Path.Combine(engine.StoreRoot(engine.LoadState()), ".staging-undo-" + Guid.NewGuid().ToString("N")), null, null);
                engine.Install(dup, "modA second", false, null); engine.SetEnabled(engine.LoadState().Mods[0].Id, false);
                refresh(); string withDuplicate = order();
                // Restore original game files: no popup, Undo brings every record back in order with its enabled state.
                string framework = Path.Combine(f.Game, "reframework"); bool hadFramework = Directory.Exists(framework);
                Call(form, "RestoreOriginalGameFiles"); WaitIdle(form); string restoredStatus = Get<Label>(form, "statusText").Text; refresh();
                Require(engine.LoadState().Mods.Count == 0 && asked == 0 && engine.ListRemoved().Count == 3, "restore all: " + order() + ", kept copies " + engine.ListRemoved().Count);
                // 1.0.16: the enabled replacements were saved as a preset first (the Undo's copies go with the next change).
                string costumes = Get<AppConfig>(form, "config").CostumeRoot;
                List<OutfitSetInfo> before = OutfitSetStore.List(costumes).Entries.Where(e => e.Kind == OutfitSetKind.Preset && e.Name.StartsWith(MainForm.BeforeRestorePreset, StringComparison.Ordinal)).ToList();
                Require(before.Count == 1 && before[0].Scope == PresetScope.Replacements && before[0].ReplacementCount > 0 && restoredStatus.Contains("saved first as the preset “" + before[0].Name + "”"),
                    "preset before restore: " + before.Count + " presets (" + String.Join("; ", before.Select(e => e.Name + " " + e.Scope + " " + e.ReplacementCount)) + "), status " + restoredStatus);
                // Later checks compare the game folder with the clean fixture: the preset and the folders it made go.
                OutfitSetStore.Delete(costumes, before[0]);
                foreach (string made in new[] { ".slotsloader-installer-presets", ".slotsloader-installer-set-staging" })
                    if (Directory.Exists(Path.Combine(framework, made)) && !Directory.EnumerateFileSystemEntries(Path.Combine(framework, made)).Any()) Directory.Delete(Path.Combine(framework, made));
                if (!hadFramework && Directory.Exists(framework) && !Directory.EnumerateFileSystemEntries(framework).Any()) Directory.Delete(framework);
                undo(); Require(order() == withDuplicate, "Undo of Restore original game files: " + order() + " (was " + withDuplicate + ")");
                // SF6 running: refused inline, nothing changes, no dialog.
                probe.Game = true; Call(form, "PollGame");
                Call(form, "UninstallAllReplacements", f.Mod("modA")); WaitIdle(form);
                Require(order() == withDuplicate && asked == 0, "uninstall ran while SF6 was running");
                probe.Game = false; Call(form, "PollGame");
                // The Mod library footer: one click, every record of this source, no menu, no dialog. 1.0.1: uninstall
                // means uninstall: no copy is kept (the library's source reinstalls it), so no Undo is offered.
                Call(form, "ShowPage", Get<Panel>(form, "libraryPage")); Load(form, f, "modA"); WaitReview(form);
                Call(form, "UninstallLibraryOutfit"); WaitIdle(form);
                string uninstallStatus = Get<Label>(form, "statusText").Text; refresh();
                Require(engine.LoadState().Mods.All(m => m.SourcePath != f.Mod("modA")) && engine.LoadState().Mods.Count == 1 && asked == 0 && uninstallStatus.Contains("Uninstalled") && uninstallStatus.Contains("(2)") && !form.UndoAvailable && engine.ListRemoved().Count == 0,
                    "footer uninstall: " + order() + ", asked " + asked + ", status " + uninstallStatus + ", undo '" + form.UndoLabel + "', kept copies " + engine.ListRemoved().Count);
                // A new change ends the previous Undo.
                Call(form, "ToggleGameRow", row("tool")); WaitIdle(form); refresh();
                Require(form.UndoAvailable, "no Undo after Disable");
                Call(form, "ToggleGameRow", row("tool")); WaitIdle(form); refresh();
                Require(form.UndoLabel.StartsWith("Enabled"), "the Undo did not follow the latest change: " + form.UndoLabel);
            }
            finally { ThemedMessageBox.TestResponder = null; probe.Game = false; Call(form, "PollGame"); engine.RestoreAll(); Call(form, "RefreshInstalled", (string)null); WaitIdle(form); Call(form, "ShowPage", Get<Panel>(form, "libraryPage")); Application.DoEvents(); }
        }

        // Space as the window receives it: WM_KEYDOWN through ProcessCmdKey; bit 30 of lParam marks an auto-repeat.
        private static bool PressSpace(MainForm form, Control focused, bool repeat)
        {
            form.FocusOverride = focused;
            try
            {
                Message msg = Message.Create(form.Handle, 0x0100, (IntPtr)(int)Keys.Space, (IntPtr)(repeat ? 0x40390001 : 0x00390001));
                object[] args = { msg, Keys.Space };
                return (bool)typeof(MainForm).GetMethod("ProcessCmdKey", PrivateInstance).Invoke(form, args);
            }
            finally { form.FocusOverride = null; }
        }
        private static void SpaceInstall(MainForm form, ReplaceChecks.Fixture f)
        {
            var engine = new ReplaceEngine(f.Game, AppConfig.DataDir, ReplaceSettings.Load());
            FlatButton install = Get<FlatButton>(form, "installButton"), health = Get<FlatButton>(form, "previewButton");
            Require(install.Text == "Install" && install.KeyHint == "Space" && install.AccessibleDescription == "Shortcut: Space" && health.Text == "Report", "footer labels: " + install.Text + " / " + health.Text);
            Control modList = Get<Control>(form, "modList"), tree = Get<Control>(form, "componentTree");
            Control searchEditor = Get<PaddedTextField>(form, "search").Editor, nameEditor = Get<PaddedTextField>(form, "outfitName").Editor;
            Action ready = delegate
            {
                Call(form, "LoadPackage", new LibraryEntry { SourcePath = f.Mod("modA"), Name = "modA" }); WaitIdle(form);
                Call(form, "BuildPlan", false); WaitIdle(form);
                Require(install.Enabled, "Install not ready: " + Summary(form));
            };
            Action undo = delegate { foreach (ReplaceMod m in engine.LoadState().Mods.ToList()) engine.Uninstall(m.Id); Call(form, "RefreshInstalled", (string)null); WaitIdle(form); };
            ready();
            int before = form.SpaceInstalls;
            // Where Space is not Install: the key goes on to the control (types a space, selects, presses).
            Require(!PressSpace(form, searchEditor, false) && !PressSpace(form, nameEditor, false) && !PressSpace(form, health, false) && form.SpaceInstalls == before, "Space was taken in a text field or on a button");
            form.ShowFilters(true, false); Application.DoEvents();
            Require(!PressSpace(form, Get<FilterPanel>(form, "filterPanel").Grid, false) && form.SpaceInstalls == before, "Space must select in the Filters panel");
            form.ShowFilters(false, false); Application.DoEvents();
            // Disabled Install: nothing happens (a click on a disabled button does nothing either); the key is still taken.
            install.Enabled = false;
            Require(PressSpace(form, modList, false) && form.SpaceInstalls == before && engine.LoadState().Mods.Count == 0, "Space with Install disabled");
            Call(form, "UpdateFooter"); Application.DoEvents(); Require(install.Enabled, "Install not re-enabled");
            // Auto-repeat alone installs nothing; the first key-down installs once.
            Require(PressSpace(form, modList, true) && form.SpaceInstalls == before, "an auto-repeat installed");
            Require(PressSpace(form, modList, false), "Space in the mod list was not taken"); WaitIdle(form);
            Require(PressSpace(form, modList, true), "repeat not taken"); WaitIdle(form);
            Require(form.SpaceInstalls == before + 1 && engine.LoadState().Mods.Count == 1, "Space from the mod list: " + (form.SpaceInstalls - before) + " presses, " + engine.LoadState().Mods.Count + " installed");
            undo(); ready();
            // From the options tree (the user's flow: click options, then Space).
            Require(PressSpace(form, tree, false), "Space in the options tree was not taken"); WaitIdle(form);
            Require(form.SpaceInstalls == before + 2 && engine.LoadState().Mods.Count == 1, "Space from the options tree installed " + engine.LoadState().Mods.Count);
            undo(); ready();
            // Enter toggles the focused option in the tree.
            OptionTree options = (OptionTree)tree;
            OptionNode node = AllNodes(options.Nodes).First(n => n.Tag is ModComponent && !((ModComponent)n.Tag).IsDummy);
            options.SelectedNode = node; bool was = node.Checked;
            typeof(Control).GetMethod("OnKeyDown", PrivateInstance).Invoke(options, new object[] { new KeyEventArgs(Keys.Enter) }); Application.DoEvents();
            Require(node.Checked == !was, "Enter did not toggle the option");
            typeof(Control).GetMethod("OnKeyDown", PrivateInstance).Invoke(options, new object[] { new KeyEventArgs(Keys.Enter) }); Application.DoEvents();
            Require(node.Checked == was && options.AccessibleDescription.Contains("Enter") && options.AccessibleDescription.Contains("Space installs"), "Enter did not toggle back / accessible description: " + options.AccessibleDescription);
            WaitIdle(form);
            // Installed: Ctrl uninstalls there; Space is not taken (below).
            Require(engine.LoadState().Mods.Count == 0, "Space test left an install");
            ready();
            UninstallKeys(form, engine, modList, ready);
        }
        [System.Runtime.InteropServices.DllImport("user32.dll")] private static extern bool PostMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);
        // A plain tap is posted as real WM_KEYDOWN / auto-repeat / WM_KEYUP messages, so it goes through the message loop
        // and the registered filter (2.5.5: 2.5.2–2.5.4 passed a direct call while the filter was never registered).
        // A key or click in between is fed to the handler directly (posting them would type or click in the control).
        private static void TapCtrl(MainForm form, Control focused, params int[] between)
        {
            form.FocusOverride = focused;
            try
            {
                if (between.Length == 0 && focused != null)
                {
                    PostMessage(focused.Handle, 0x0100, (IntPtr)0x11, (IntPtr)0x001D0001);
                    PostMessage(focused.Handle, 0x0100, (IntPtr)0x11, (IntPtr)0x401D0001);
                    PostMessage(focused.Handle, 0x0101, (IntPtr)0x11, unchecked((IntPtr)(int)0xC01D0001));
                    for (int i = 0; i < 5; i++) Application.DoEvents();
                    return;
                }
                form.CtrlTapMessage(0x0100, 0x11, false); form.CtrlTapMessage(0x0100, 0x11, true);
                foreach (int m in between) form.CtrlTapMessage(m, m == 0x0100 ? (int)Keys.C : 0, false);
                form.CtrlTapMessage(0x0101, 0x11, false);
            }
            finally { form.FocusOverride = null; }
        }
        // Ctrl tapped alone uninstalls in the Mod library (2.5.2) and on the Installed page (2.5.3; Space is not taken
        // there); W/S move in the Installed list. 2.5.3: the library's Uninstall removes a replacement also while
        // INSTALL AS shows Extra outfit (before, the button was enabled and did nothing).
        private static void UninstallKeys(MainForm form, ReplaceEngine engine, Control modList, Action ready)
        {
            FlatButton uninstall = Get<FlatButton>(form, "libraryUninstallButton");
            Control searchEditor = Get<PaddedTextField>(form, "search").Editor;
            Require(PressSpace(form, modList, false), "Space did not install"); WaitIdle(form);
            Require(engine.LoadState().Mods.Count == 1 && uninstall.Visible && uninstall.Enabled && uninstall.KeyHint == "Ctrl", "library Uninstall not ready: " + uninstall.Visible + "/" + uninstall.Enabled + "/" + uninstall.KeyHint);
            int ctrl = form.CtrlUninstalls;
            TapCtrl(form, modList, 0x0100); TapCtrl(form, modList, 0x0201); TapCtrl(form, searchEditor);
            Require(form.CtrlUninstalls == ctrl && engine.LoadState().Mods.Count == 1, "Ctrl+key, Ctrl+click or Ctrl in the search uninstalled");
            TapCtrl(form, modList); WaitIdle(form);
            Require(form.CtrlUninstalls == ctrl + 1 && engine.LoadState().Mods.Count == 0 && !form.UndoAvailable, "Ctrl tap did not uninstall (1.0.1: for good, no Undo): " + engine.LoadState().Mods.Count + ", undo '" + form.UndoLabel + "'");
            // The user's case: installed as a replacement, then INSTALL AS switched to Extra outfit.
            ready();
            Require(PressSpace(form, modList, false), "Space did not install"); WaitIdle(form);
            Call(form, "SetInstallMode", InstallModes.Slot, false); WaitIdle(form); Call(form, "UpdateLibraryUninstall");
            Require(uninstall.Visible && uninstall.Enabled && uninstall.Text == "Uninstall", "Extra outfit mode, replacement installed: " + uninstall.Visible + "/" + uninstall.Enabled + "/" + uninstall.Text);
            TapCtrl(form, modList); WaitIdle(form);
            Require(form.CtrlUninstalls == ctrl + 2 && engine.LoadState().Mods.Count == 0, "Uninstall in Extra outfit mode left the replacement: " + engine.LoadState().Mods.Count);
            Call(form, "SetInstallMode", InstallModes.Replace, false); WaitIdle(form);
            ready();
            Require(PressSpace(form, modList, false), "Space did not install again"); WaitIdle(form);
            Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Application.DoEvents();
            Kind(form, "All"); Get<PaddedTextField>(form, "installedSearch").Text = ""; Application.DoEvents();
            ListView list = Get<ListView>(form, "installedList"); FlatButton remove = Get<FlatButton>(form, "removeInstalledButton");
            Control installedSearch = Get<PaddedTextField>(form, "installedSearch").Editor;
            foreach (ListViewItem item in list.SelectedItems.Cast<ListViewItem>().ToList()) item.Selected = false;
            Application.DoEvents();
            Require(list.Items.Count >= 1 && remove.KeyHint == "Ctrl", "installed rows " + list.Items.Count + " / hint " + remove.KeyHint);
            // W/S: next/previous row, one selected, nothing past the ends.
            Action<Keys> key = delegate(Keys k) { typeof(Control).GetMethod("OnKeyDown", PrivateInstance).Invoke(list, new object[] { new KeyEventArgs(k) }); Application.DoEvents(); };
            list.Items[0].Selected = true; list.Items[0].Focused = true; Application.DoEvents();
            if (list.Items.Count >= 2)
            {
                list.Items[1].Selected = true; Application.DoEvents();
                key(Keys.S); Require(list.SelectedIndices.Count == 1 && list.SelectedIndices[0] == 1, "S did not move to row 2");
                key(Keys.W);
            }
            key(Keys.W); Require(list.SelectedIndices.Count == 1 && list.SelectedIndices[0] == 0, "W did not move to row 1");
            key(Keys.S | Keys.Control); Require(list.SelectedIndices[0] == 0, "Ctrl+S moved");
            int row = list.Items.Cast<ListViewItem>().ToList().FindIndex(i => i.Tag is GameModRow && ((GameModRow)i.Tag).Mod != null);
            Require(row >= 0, "no replacement row");
            foreach (ListViewItem item in list.SelectedItems.Cast<ListViewItem>().ToList()) item.Selected = false;
            list.Items[row].Selected = true; list.Items[row].Focused = true; Application.DoEvents(); Call(form, "ShowInstalledSelection");
            Require(remove.Visible && remove.Enabled, "Installed Uninstall not ready");
            int taps = form.InstalledCtrlUninstalls;
            Require(!PressSpace(form, list, false) && engine.LoadState().Mods.Count == 1, "Space was taken on the Installed page");
            TapCtrl(form, installedSearch); TapCtrl(form, list, 0x0100);
            Require(form.InstalledCtrlUninstalls == taps && form.CtrlUninstalls == ctrl + 2 && engine.LoadState().Mods.Count == 1, "Ctrl in the Installed search or Ctrl+key uninstalled");
            TapCtrl(form, list); WaitIdle(form);
            Require(form.InstalledCtrlUninstalls == taps + 1 && form.CtrlUninstalls == ctrl + 2 && engine.LoadState().Mods.Count == 0 && !form.UndoAvailable, "Ctrl tap on Installed did not uninstall (1.0.1: for good, no Undo): " + engine.LoadState().Mods.Count + ", undo '" + form.UndoLabel + "'");
            Call(form, "ShowPage", Get<Panel>(form, "libraryPage")); Application.DoEvents();
            ready();
        }
        private static IEnumerable<OptionNode> AllNodes(System.Collections.IEnumerable nodes) { foreach (OptionNode n in nodes) { yield return n; foreach (OptionNode c in AllNodes(n.Nodes)) yield return c; } }

        private static void Layout(MainForm form, string root)
        {
            foreach (Size logical in new[] { new Size(1232, 640), new Size(1110, 610) })
            {
                form.ClientSize = new Size(DpiMetrics.Px(form, logical.Width), DpiMetrics.Px(form, logical.Height)); form.PerformLayout(); Application.DoEvents();
                foreach (string mode in new[] { InstallModes.Slot, InstallModes.Replace })
                {
                    Call(form, "SetInstallMode", mode, false); form.PerformLayout(); Application.DoEvents();
                    var buttons = new[] { "installButton", "previewButton", "libraryUninstallButton" }.Select(n => Get<FlatButton>(form, n)).Where(b => b.Visible).ToList();
                    foreach (FlatButton b in buttons)
                    {
                        Require(b.Parent.ClientRectangle.Contains(b.Bounds), logical + " " + mode + ": footer action clipped: " + b.Text);
                        foreach (FlatButton o in buttons) if (o != b) Require(!BoundsIn(b, form).IntersectsWith(BoundsIn(o, form)), "footer actions overlap");
                    }
                    Control modePanel = Get<Panel>(form, "modePanel"), tree = Get<OptionTree>(form, "componentTree");
                    Require(form.ClientRectangle.Contains(BoundsIn(modePanel, form)) && !BoundsIn(modePanel, form).IntersectsWith(BoundsIn(tree, form)), "mode panel placement");
                    { var c = Get<SegmentedToggle>(form, "modeToggle"); Require(c.Width >= DpiMetrics.Px(form, 200) && c.Height >= DpiMetrics.Px(form, 28) && c.Parent.ClientRectangle.Contains(c.Bounds) && c.SegmentBounds(0).Right == c.SegmentBounds(1).Left && c.SegmentBounds(1).Right == c.Width, "INSTALL AS toggle clipped or split: " + c.Bounds); }
                    Require(Get<Label>(form, "modeLockHint").Text == "" && !AllControls(form).Any(x => (x.Text ?? "").Contains("remembered")), "a \"· remembered\" hint is shown (removed in 2.3.1)");
                    Require(tree.ClientSize.Height >= DpiMetrics.Px(form, logical.Width == 1110 ? 270 : 300), logical + ": options height " + tree.ClientSize.Height);
                    Render(form, Path.Combine(root, "library-" + mode + "-" + logical.Width + "x" + logical.Height + "-" + form.DeviceDpi + ".png"));
                }
            }
            form.ClientSize = new Size(DpiMetrics.Px(form, 1232), DpiMetrics.Px(form, 640)); Application.DoEvents();
        }

        private static void InstallAndList(MainForm form, ReplaceChecks.Fixture f, string fluffy)
        {
            Call(form, "SetInstallMode", InstallModes.Replace, true);
            Call(form, "BuildPlan", false); WaitIdle(form);
            Call(form, "InstallCurrent"); WaitIdle(form);
            ReplaceState state = new ReplaceEngine(f.Game, AppConfig.DataDir, ReplaceSettings.Load()).LoadState();
            Require(state.Mods.Count == 1 && File.Exists(Path.Combine(f.Game, ReplaceChecks.V1.Replace('/', '\\'))), "replacement not installed");
            string ini = Path.Combine(fluffy, "installed.ini"), saved = File.ReadAllText(ini);
            File.WriteAllText(ini, saved + "[Fluffy Tool]\r\nModName=Fluffy Tool\r\ninstalltype=pak_mods\r\nfile=reframework/autorun/fluffy_tool.lua\r\n");
            try
            {
            Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
            Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Application.DoEvents();
            var list = Get<ListView>(form, "installedList");
            var rows = list.Items.Cast<ListViewItem>().Select(i => i.Tag).OfType<GameModRow>().ToList();
            Require(rows.Any(r => r.Mod != null && r.Priority == 1) && rows.Any(r => r.Fluffy != null && r.Name == "Fluffy Tool"), "installed rows: " + String.Join(", ", rows.Select(r => r.Name)));
            // 1.0.1: the type filter is All / Extra / Installed; Installed is every game-folder row (replacements, tool
            // mods, PAK mods and the external manager's rows), Extra none of them.
            Kind(form, "Extra");
            // 19 Dec 2026: leftover rows (the fixture's unlisted patch_001) show under every filter, first; no other game-folder row.
            List<GameModRow> extraGame = list.Items.Cast<ListViewItem>().Select(i => i.Tag as GameModRow).ToList();
            int leftoverRows = extraGame.TakeWhile(r => r != null && r.IsLeftover).Count();
            Require(leftoverRows > 0 && extraGame.Skip(leftoverRows).All(r => r == null), "Extra filter: game-folder rows other than leftovers first: " + String.Join(", ", extraGame.Select(r => r == null ? "outfit" : r.Kind)));
            Kind(form, "Installed");
            var shown = list.Items.Cast<ListViewItem>().ToList();
            // 1.0.11: the fixture's unlisted patch PAK is a leftover row too.
            Require(shown.Count == 3 && shown.All(i => i.Tag is GameModRow) && shown.Any(i => ((GameModRow)i.Tag).Fluffy != null) && shown.Any(i => ((GameModRow)i.Tag).Mod != null) && shown.Any(i => ((GameModRow)i.Tag).Leftover != null), "Installed filter: " + String.Join(", ", shown.Select(i => i.Text)));
            Func<Func<GameModRow, bool>, ListViewItem> pick = delegate(Func<GameModRow, bool> match)
            {
                ListViewItem item = list.Items.Cast<ListViewItem>().First(i => i.Tag is GameModRow && match((GameModRow)i.Tag));
                foreach (ListViewItem i in list.Items) i.Selected = i == item;
                Application.DoEvents(); Call(form, "ShowInstalledSelection"); return item;
            };
            pick(r => r.Fluffy != null);
            // 1.0.1: external rows show Uninstall disabled with the reason (that manager uninstalls its own mods).
            FlatButton remove = Get<FlatButton>(form, "removeInstalledButton");
            Require(remove.Visible && !remove.Enabled && remove.AccessibleDescription == "Uninstall it in the external mod manager." && !Get<FlatButton>(form, "toggleInstalledButton").Visible, "Fluffy PAK row: Uninstall must be shown disabled with the reason");
            pick(r => r.Mod != null);
            var action = Get<FlatButton>(form, "toggleInstalledButton");
            Require(action.Text == "Report" && action.Enabled && remove.Visible && Get<FlatButton>(form, "moveUpButton").Visible && !Get<FlatButton>(form, "moveUpButton").Enabled, "replacement actions");
            Require(!Get<Panel>(form, "installedActions").Controls.Cast<Control>().Any(c => c.Text.StartsWith("Reapply")), "per-mod Reapply action");
            var engine = FormEngine(f);
            ReplaceMod mod = state.Mods.Single();
            string target = engine.GamePath(mod.Files.First().Path);
            byte[] original = File.ReadAllBytes(target);
            try
            {
                byte[] changed = (byte[])original.Clone(); changed[0] ^= 1; File.WriteAllBytes(target, changed);
                string reportText = "";
                using (var close = new System.Windows.Forms.Timer { Interval = 25 })
                {
                    close.Tick += delegate {
                        Form dialog = Application.OpenForms.Cast<Form>().FirstOrDefault(w => w.Modal && w.Owner == form);
                        if (dialog == null) return;
                        reportText = String.Join(" ", AllControls(dialog).Select(c => c.Text));
                        dialog.Close();
                    };
                    close.Start(); action.PerformClick(); WaitIdle(form);
                }
                Require(reportText.Contains("Changed · " + mod.Files.First().Path) && engine.LoadState().Find(mod.Id).Enabled && File.ReadAllBytes(target).SequenceEqual(changed), "Health must report changed bytes without changing the mod");
                File.Delete(target);
                Require(engine.CheckInstalledFiles(mod.Id).Any(i => i.Text == "Missing · " + mod.Files.First().Path), "missing file unreported");
            }
            finally { File.WriteAllBytes(target, original); }
            Require(Get<ChipStrip>(form, "installedChips").Chips.Any(c => c.Text == "#1 of 1") && Get<ChipStrip>(form, "installedChips").Chips.Any(c => c.Text == "Enabled"), "replacement chips: " + String.Join(" | ", Get<ChipStrip>(form, "installedChips").Chips.Select(c => c.Text)));
            }
            finally { File.WriteAllText(ini, saved); Kind(form, "All"); Call(form, "RefreshInstalled", (string)null); WaitIdle(form); }
            var restoredEngine = FormEngine(f);
            string id = state.Mods.Single().Id;
            restoredEngine.SetEnabled(id, false);
            try
            {
                Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                foreach (ListViewItem item in Get<ListView>(form, "installedList").Items)
                {
                    var row = item.Tag as GameModRow;
                    item.Selected = row != null && row.Mod != null && row.Mod.Id == id;
                }
                Application.DoEvents();
                var enable = Get<FlatButton>(form, "toggleInstalledButton");
                Require(enable.Enabled && enable.Text == "Enable", "disabled replacement lost its Enable action");
                enable.PerformClick(); WaitIdle(form);
                Require(restoredEngine.LoadState().Find(id).Enabled, "Enable did not restore the replacement");
                // Health took the toggle's place; Disable is its own action, with Undo.
                foreach (ListViewItem item in Get<ListView>(form, "installedList").Items)
                {
                    var row = item.Tag as GameModRow;
                    item.Selected = row != null && row.Mod != null && row.Mod.Id == id;
                }
                Application.DoEvents(); Call(form, "ShowInstalledSelection");
                var disable = Get<FlatButton>(form, "disableInstalledButton");
                Require(disable.Visible && disable.Enabled && disable.Text == "Disable" && enable.Text == "Report", "enabled replacement actions: " + disable.Text + " / " + enable.Text);
                disable.PerformClick(); WaitIdle(form);
                Require(!restoredEngine.LoadState().Find(id).Enabled && form.UndoAvailable, "Disable did not disable the replacement with Undo");
            }
            finally { if (!restoredEngine.LoadState().Find(id).Enabled) restoredEngine.SetEnabled(id, true); }
        }

        private static void Banner(MainForm form, ReplaceChecks.Fixture f)
        {
            Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Application.DoEvents();
            File.Delete(Path.Combine(f.Game, ReplaceChecks.V2.Replace('/', '\\')));
            Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
            Panel banner = Get<Panel>(form, "gameBanner");
            Require(banner.Visible && Get<Label>(form, "gameBannerText").Text.StartsWith("Game files changed") && Get<FlatButton>(form, "bannerReapply").Visible, "banner not shown");
            Get<FlatButton>(form, "bannerReapply").PerformClick(); WaitIdle(form);
            Require(!banner.Visible && File.Exists(Path.Combine(f.Game, ReplaceChecks.V2.Replace('/', '\\'))), "Reapply did not repair and clear the banner");
        }

        // 1.0.22: Keep changes on the banner and the notice (MainFormReplace.cs, KeepChangedFiles).
        private static void KeepChangesUi(MainForm form, ReplaceChecks.Fixture f)
        {
            Panel library = Get<Panel>(form, "libraryPage"), installed = Get<Panel>(form, "installedPage");
            var engine = (ReplaceEngine)Call(form, "Engine");
            const string script = "reframework/autorun/keep_ui.lua";
            ReplaceChecks.Put(f.Mods, "keepUi/Keep Tool/modinfo.ini", Encoding.UTF8.GetBytes("name=Keep Tool\r\n"));
            ReplaceChecks.Put(f.Mods, "keepUi/Keep Tool/" + script, Encoding.UTF8.GetBytes("-- shipped"));
            ModPackage package = PackageReader.Load(f.Mod("keepUi"), "");
            ReplacePlan plan;
            ReplaceMod tool = ReplacePlanner.PrepareAndInstall(Composer.Plan(package, Composer.DefaultSelection(package, true), true), "", engine, "Keep Tool", false, null, out plan);
            string full = Path.Combine(f.Game, script.Replace('/', '\\'));
            try
            {
                Call(form, "ShowPage", installed); Application.DoEvents();
                Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                FlatButton keep = Get<FlatButton>(form, "bannerKeep");
                Require(!keep.Visible, "Keep changes shown with nothing changed");
                File.WriteAllText(full, "-- edited by hand");
                Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                Require(Get<Panel>(form, "gameBanner").Visible && Get<Label>(form, "gameBannerText").Text.StartsWith("Game files changed") && keep.Visible && keep.Enabled && keep.Text == "Keep changes" && keep.AccessibleName == MainForm.KeepChangesName && Get<FlatButton>(form, "bannerReapply").Visible, "banner with Keep changes: " + Get<Label>(form, "gameBannerText").Text);
                Call(form, "ShowPage", library); Application.DoEvents();
                Panel toast = form.UpdateToast(MainForm.GameFilesToast);
                List<FlatButton> buttons = toast == null ? new List<FlatButton>() : toast.Controls.OfType<FlowLayoutPanel>().Single().Controls.OfType<FlatButton>().ToList();
                Require(buttons.Select(b => b.Text).SequenceEqual(new[] { "Reapply", "Keep changes", "Show details", "✕" }) && buttons.All(b => !String.IsNullOrEmpty(b.AccessibleName)) && buttons.Last().Right <= toast.ClientSize.Width, "notice buttons: " + String.Join(", ", buttons.Select(b => b.Text)));
                // The click keeps the file: no dialog, the notice goes, the file is untouched, Undo is offered.
                buttons[1].PerformClick(); WaitIdle(form);
                Require(form.UpdateToast(MainForm.GameFilesToast) == null && File.ReadAllText(full) == "-- edited by hand" && engine.LoadState().KeptChanged.SequenceEqual(new[] { script }) && form.UndoAvailable && form.UndoLabel == "Kept 1 changed file", "Keep changes from the notice: undo '" + form.UndoLabel + "', kept " + String.Join(", ", engine.LoadState().KeptChanged));
                Call(form, "ShowPage", installed); Application.DoEvents();
                Require(!keep.Visible && !Get<Label>(form, "gameBannerText").Text.StartsWith("Game files changed"), "the banner still reports the kept file");
                // Undo: checked again, reported again.
                form.PerformUndo(); WaitIdle(form);
                Require(engine.LoadState().KeptChanged.Count == 0 && keep.Visible && Get<Label>(form, "gameBannerText").Text.StartsWith("Game files changed"), "Undo of Keep changes");
                keep.PerformClick(); WaitIdle(form);
                Require(!keep.Visible && engine.LoadState().KeptChanged.Count == 1 && File.ReadAllText(full) == "-- edited by hand", "Keep changes from the banner");
            }
            finally
            {
                engine.Uninstall(tool.Id, DriftChoice.RestoreOriginal);
                Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                Call(form, "ShowPage", library); Application.DoEvents();
            }
            Require(!File.Exists(full) && engine.LoadState().KeptChanged.Count == 0, "uninstall left the kept file or the choice");
        }

        private static void ReapplyNotice(MainForm form, ReplaceChecks.Fixture f, RecordingLauncher launcher)
        {
            string v2 = Path.Combine(f.Game, ReplaceChecks.V2.Replace('/', '\\'));
            Panel library = Get<Panel>(form, "libraryPage"), installed = Get<Panel>(form, "installedPage");
            Func<List<FlatButton>> buttons = delegate { return form.UpdateToast(MainForm.GameFilesToast).Controls.OfType<FlowLayoutPanel>().Single().Controls.OfType<FlatButton>().ToList(); };
            try
            {
                Call(form, "ShowPage", library); Application.DoEvents();
                Require(form.UpdateToast(MainForm.GameFilesToast) == null, "a notice while the game files match");
                File.Delete(v2);
                Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                Panel toast = form.UpdateToast(MainForm.GameFilesToast);
                Require(toast != null && OverlayScroller.OwnVisible(toast.Parent) && toast.AccessibleName.StartsWith("Game files changed") && toast.AccessibleRole == AccessibleRole.Alert, "no notice on the Mod library: " + (toast == null ? "none" : toast.AccessibleName));
                Require(buttons().Select(b => b.Text).SequenceEqual(new[] { "Reapply", "Show details", "✕" }) && buttons().All(b => b.TabStop && !String.IsNullOrEmpty(b.AccessibleName)) && buttons()[0].Enabled, "notice buttons: " + String.Join(", ", buttons().Select(b => b.Text + (b.Enabled ? "" : " (off)"))));
                // Installed has the banner instead; back on the Mod library the toast returns.
                Call(form, "ShowPage", installed); Application.DoEvents();
                Require(form.UpdateToast(MainForm.GameFilesToast) == null && Get<Panel>(form, "gameBanner").Visible, "the notice must give way to the Installed banner");
                Call(form, "ShowPage", library); Application.DoEvents();
                Require(form.UpdateToast(MainForm.GameFilesToast) != null, "the notice did not come back on the Mod library");
                // ✕ hides it for the session, also across refreshes; Launch brings it back with the warning.
                buttons()[2].PerformClick(); Application.DoEvents();
                Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                Require(form.UpdateToast(MainForm.GameFilesToast) == null, "a dismissed notice came back without a change");
                int before = launcher.Count;
                Get<FlatButton>(form, "launchButton").PerformClick(); Application.DoEvents();
                string status = Get<Label>(form, "statusText").Text;
                Require(launcher.Count == before && status.Contains("click Launch SF6 again") && form.UpdateToast(MainForm.GameFilesToast) != null, "first Launch with a Reapply pending: " + launcher.Count + " / " + status);
                Get<FlatButton>(form, "launchButton").PerformClick(); Application.DoEvents();
                Require(launcher.Count == before + 1, "the second Launch did not start the game");
                // Reapply from the toast repairs, clears it, and Launch starts at once.
                buttons()[0].PerformClick(); WaitIdle(form);
                Require(File.Exists(v2) && form.UpdateToast(MainForm.GameFilesToast) == null, "Reapply from the notice did not repair and clear it");
                Get<FlatButton>(form, "launchButton").PerformClick(); Application.DoEvents();
                Require(launcher.Count == before + 2, "Launch still warned after the Reapply");
            }
            finally
            {
                if (!File.Exists(v2)) { Call(form, "ShowPage", installed); Call(form, "RefreshInstalled", (string)null); WaitIdle(form); Get<FlatButton>(form, "bannerReapply").PerformClick(); WaitIdle(form); }
                Call(form, "ShowPage", library); Application.DoEvents();
            }
        }

        private static void Launch(MainForm form, FakeProcessProbe probe, RecordingLauncher launcher)
        {
            int before = launcher.Count;
            Get<FlatButton>(form, "launchButton").PerformClick();
            Require(launcher.Count == before + 1, "launcher not called");
            // 1.8: hovering the indicator names the program found, in the themed hover box; nothing while none runs
            Func<string> hover = () => Get<ToolTip>(form, "supportTip").GetToolTip(Get<Label>(form, "gameStateLabel"));
            string self = System.Reflection.Assembly.GetExecutingAssembly().Location, read = SystemProcessProbe.PathOf(System.Diagnostics.Process.GetCurrentProcess().Id);
            Require(String.Equals(Path.GetFileName(read), Path.GetFileName(self), StringComparison.OrdinalIgnoreCase) && Path.IsPathRooted(read) && SystemProcessProbe.PathOf(-1) == null, "a program's path: " + read);
            probe.Path = @"D:\Games\Street Fighter 6\StreetFighter6.exe";
            probe.Game = true; Call(form, "PollGame"); Require(hover() == probe.Path, "the indicator's hover: " + hover());
            Require(Get<Label>(form, "gameStateLabel").Text.Contains("Game running") && !Get<FlatButton>(form, "launchButton").Enabled && !Get<FlatButton>(form, "installButton").Enabled, "running state");
            probe.Game = false; probe.Fluffy = true; Call(form, "PollGame");
            Require(Get<Label>(form, "gameStateLabel").Text.Contains("Mod manager running") && !Get<FlatButton>(form, "installButton").Enabled, "Fluffy running state");
            // 26 Nov 2026: open with no mods of its own, the banner asks to close it (this install edits the PAK).
            Require(form.IsReplaceMode && form.LibraryManagerNotice() == MainForm.ManagerOpenInstallText && Get<NoticeBanner>(form, "libraryManagerBanner").Visible,
                "library banner while the other mod manager runs with no mods: replace mode " + form.IsReplaceMode + ", '" + form.LibraryManagerNotice() + "'");
            Render(form, Path.Combine(Path.GetDirectoryName(Get<AppConfig>(form, "config").GameRoot), "library-manager-open-" + form.DeviceDpi + ".png"));
            probe.Fluffy = false; Call(form, "PollGame"); Require(String.IsNullOrEmpty(hover()), "a closed game still names a path: " + hover());
            Require(form.LibraryManagerNotice() == null && !Get<NoticeBanner>(form, "libraryManagerBanner").Visible, "the library banner stays after the other mod manager closed");
            Require(Get<Label>(form, "gameStateLabel").Text == "Game closed", "closed state");
        }

        private static void ShowLibrary(MainForm form) { Call(form, "ShowPage", Get<Panel>(form, "libraryPage")); Application.DoEvents(); }

        private static void Uninstall(MainForm form, ReplaceChecks.Fixture f, Dictionary<string, string> clean)
        {
            Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
            var list = Get<ListView>(form, "installedList");
            ListViewItem row = list.Items.Cast<ListViewItem>().First(i => i.Tag is GameModRow && ((GameModRow)i.Tag).Mod != null);
            foreach (ListViewItem i in list.Items) i.Selected = false;
            row.Selected = true; Application.DoEvents(); Call(form, "ShowInstalledSelection");
            Get<FlatButton>(form, "removeInstalledButton").PerformClick(); WaitIdle(form);
            ReplaceChecks.SameSnapshot(clean, ReplaceChecks.Snapshot(f.Game), "after uninstalling from the Installed page");
            Require(!list.Items.Cast<ListViewItem>().Any(i => i.Tag is GameModRow && ((GameModRow)i.Tag).Mod != null), "row still listed");
        }

        private static void UninstallSelections(MainForm form, ReplaceChecks.Fixture f, string root)
        {
            var engine = FormEngine(f);
            var originalEngine = f.Engine;
            f.Engine = engine;
            try
            {
                foreach (bool library in new[] { true, false })
                {
                    var clean = ReplaceChecks.Snapshot(f.Game);
                    var linkedExtras = Installer.ListInstalled(new AppConfig { GameRoot = f.Game }.CostumeRoot)
                        .Where(o => o.SourcePath == f.Mod("modA") || o.SourcePath == f.Mod("modB")).ToList();
                    if (library)
                        foreach (var outfit in linkedExtras)
                        {
                            string prefix = outfit.Folder.Substring(f.Game.Length + 1).TrimEnd('\\') + "\\";
                            foreach (string key in clean.Keys.Where(k => k.StartsWith(prefix, StringComparison.OrdinalIgnoreCase)).ToArray()) clean.Remove(key);
                        }
                    ReplaceChecks.Install(f, "modA", "Cammy Colors");
                    ReplaceChecks.Install(f, "modB", "Cammy Alternative");
                    Call(form, "ShowPage", Get<Panel>(form, library ? "libraryPage" : "installedPage"));
                    Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                    if (library)
                    {
                        var entries = new[] { "modA", "modB" }.Select(name => new LibraryEntry { SourcePath = f.Mod(name), Name = name, Kind = "Folder" }).ToList();
                        var list = Get<ListView>(form, "modList");
                        list.Items.Clear();
                        foreach (var entry in entries) list.Items.Add(new ListViewItem(entry.Name) { Tag = entry });
                        form.SelectLibraryEntries(entries);
                    }
                    else
                    {
                        Kind(form, "All");
                        var list = Get<ListView>(form, "installedList");
                        foreach (ListViewItem row in list.Items) row.Selected = row.Tag is GameModRow && ((GameModRow)row.Tag).Mod != null;
                        Call(form, "ShowInstalledSelection"); Application.DoEvents();
                        // 1.0.18 (the user): several replacements get Move up/down (first row), Disable selection, Uninstall last.
                        FlatButton up = Get<FlatButton>(form, "moveUpButton"), down = Get<FlatButton>(form, "moveDownButton"), off = Get<FlatButton>(form, "disableInstalledButton"), uninstall = Get<FlatButton>(form, "removeInstalledButton");
                        // 4 Dec 2026 (the user: "move up and down can be arrows", "2 rows of buttons at max"): Move up/down are
                        // the arrows of a place chip ("#1, #2"); Open folder, Disable selection and Uninstall share one row.
                        ChipStrip chips = Get<ChipStrip>(form, "installedChips"); FlatButton openFolder = Get<FlatButton>(form, "openInstalledButton");
                        Require(up.Visible && down.Visible && up.Parent == chips && down.Parent == chips && up.Top == down.Top && down.Left > up.Right && chips.Chips.Count == 1 && chips.Chips[0].Stepper && chips.Chips[0].Text == "#1, #2"
                            && chips.ChipBoundsForTest(0).Contains(up.Bounds) && chips.ChipBoundsForTest(0).Contains(down.Bounds)
                            && off.Visible && off.Text == "Disable selection" && off.Enabled && openFolder.Top == off.Top && off.Top == uninstall.Top && openFolder.Left < off.Left && off.Right < uninstall.Left,
                            "multi-select actions: up " + up.Visible + " in " + (up.Parent == null ? "nothing" : up.Parent.Name) + ", chips " + String.Join(" | ", chips.Chips.Select(c => c.Text)) + ", disable " + off.Visible + " '" + off.Text + "'@" + off.Top + ", uninstall @" + uninstall.Top);
                        Require(!up.Enabled && !down.Enabled, "every replacement is selected, so neither can move past an unselected one");
                        off.PerformClick(); WaitIdle(form);
                        Require(engine.LoadState().Mods.Count == 2 && engine.LoadState().Mods.All(m => !m.Enabled) && form.UndoAvailable, "Disable selection: " + String.Join(",", engine.LoadState().Mods.Select(m => m.Name + (m.Enabled ? "+" : "-"))));
                        form.PerformUndo(); WaitIdle(form);
                        Require(engine.LoadState().Mods.All(m => m.Enabled), "Undo of Disable selection");
                        Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                        foreach (ListViewItem row in list.Items) row.Selected = row.Tag is GameModRow && ((GameModRow)row.Tag).Mod != null;
                        Call(form, "ShowInstalledSelection");
                    }
                    Application.DoEvents();
                    var button = Get<FlatButton>(form, library ? "batchUninstallButton" : "removeInstalledButton");
                    Require(button.Visible && button.Enabled, "uninstall selection unavailable on " + (library ? "library" : "installed"));
                    if (library)
                    {
                        // 1.0.15: Ctrl is held to pick the queue's rows, so a lone tap never uninstalls the selection.
                        int taps = form.CtrlUninstalls;
                        TapCtrl(form, Get<ListView>(form, "modList")); WaitIdle(form);
                        Require(form.CtrlUninstalls == taps && engine.LoadState().Mods.Count == 2 && String.IsNullOrEmpty(button.KeyHint), "a Ctrl tap under the library queue uninstalled the selection");
                    }
                    Render(form, Path.Combine(root, library ? "library-uninstall.png" : "installed-uninstall.png"));
                    button.PerformClick(); WaitIdle(form);
                    Require(engine.LoadState().Mods.Count == 0 && Directory.Exists(f.Mod("modA")) && Directory.Exists(f.Mod("modB")), "selection or sources after uninstall");
                    ReplaceChecks.SameSnapshot(clean, ReplaceChecks.Snapshot(f.Game), "after uninstall selection");
                }
            }
            finally { f.Engine = originalEngine; }
        }

        private static void LibraryReplacementUninstall(MainForm form, ReplaceChecks.Fixture f, FakeProcessProbe probe, Dictionary<string, string> clean)
        {
            ReplaceEngine engine = FormEngine(f);
            Call(form, "SetInstallMode", InstallModes.Replace, true);
            Load(form, f, "modA"); WaitReview(form);
            Call(form, "InstallCurrent"); WaitReview(form);
            ReplaceMod mod = engine.LoadState().Mods.Single();
            ListView list = Get<ListView>(form, "modList"); System.Windows.Forms.ContextMenuStrip menu = list.ContextMenuStrip;
            // The uninstall items follow the menu's first separator (Open, Open in Explorer, Rename, Reorder bundle come before it).
            int uninstalls = menu.Items.IndexOf(menu.Items.OfType<ToolStripSeparator>().First()) + 1;
            var outfitItem = (System.Windows.Forms.ToolStripMenuItem)menu.Items[uninstalls]; var replacementItem = (System.Windows.Forms.ToolStripMenuItem)menu.Items[uninstalls + 1];
            FlatButton button = Get<FlatButton>(form, "libraryUninstallButton");


            LibraryEntry entry = new LibraryEntry { SourcePath = f.Mod("modA"), Name = "modA", Kind = "Folder" };
            Action open = delegate { menu.Tag = entry; menu.Show(list, new Point(4, 4)); Application.DoEvents(); };
            List<InstalledOutfit> oldInstalled = Get<List<InstalledOutfit>>(form, "installed");
            try
            {
                open();
                Require(menu.Visible && replacementItem.Visible && replacementItem.Enabled && replacementItem.Text == "Uninstall replacement" && !outfitItem.Visible
                    && replacementItem.Tag is GameModRow && ((GameModRow)replacementItem.Tag).Mod.Id == mod.Id && replacementItem.AccessibleDescription == "", "right-click on a replacement source: " + replacementItem.Text + " visible=" + replacementItem.Visible + " enabled=" + replacementItem.Enabled + " menu=" + menu.Visible + " outfit=" + outfitItem.Visible + " tag=" + replacementItem.Tag + " reason=" + replacementItem.AccessibleDescription + " name=" + mod.Name);
                menu.Close();
                Require(button.Visible && button.Enabled && button.Text == "Uninstall", "Replace-mode footer Uninstall: visible=" + button.Visible + " enabled=" + button.Enabled + " " + button.Text);
                var buttons = new[] { "installButton", "previewButton", "libraryUninstallButton" }.Select(n => Get<FlatButton>(form, n)).Where(b => b.Visible).ToList();
                foreach (FlatButton b in buttons)
                {
                    Require(b.Parent.ClientRectangle.Contains(b.Bounds), "footer action clipped with Uninstall shown: " + b.Text);
                    foreach (FlatButton o in buttons) if (o != b) Require(!BoundsIn(b, form).IntersectsWith(BoundsIn(o, form)), "footer actions overlap with Uninstall shown");
                }
                // Fluffy running: disabled with the app's reason; a direct call changes nothing.
                probe.Fluffy = true; Call(form, "PollGame");
                // 26 Nov 2026: the Installed page says it across the top while PAK-method replacements can't change.
                NoticeBanner installedBanner = Get<NoticeBanner>(form, "installedManagerBanner");
                Require(form.InstalledManagerNotice() == MainForm.ManagerOpenChangeText && installedBanner.Message.Text == MainForm.ManagerOpenChangeText, "Installed banner while the other mod manager runs: '" + form.InstalledManagerNotice() + "' / '" + installedBanner.Message.Text + "'");
                { Panel pageBefore = Get<Panel>(form, "currentPage"); Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Application.DoEvents(); Require(installedBanner.Visible, "the Installed banner is not shown on its page");
                  Render(form, Path.Combine(Path.GetDirectoryName(f.Mods), "installed-manager-open-" + form.DeviceDpi + ".png"));
                  // Why? opens Help at the part about the other manager being open.
                  ((FlatButton)installedBanner.Actions.Controls.Find("installedManagerBannerWhy", false).Single()).PerformClick(); Application.DoEvents();
                  Require(form.LastManagerHelp == MainForm.ManagerHelpTopic + "#" + MainForm.ManagerOpenHeading && Get<HelpArticleView>(form, "helpArticle").Topic.Title == MainForm.ManagerHelpTopic, "Why? opened: " + form.LastManagerHelp);
                  Render(form, Path.Combine(Path.GetDirectoryName(f.Mods), "installed-manager-open-why-" + form.DeviceDpi + ".png"));
                  Call(form, "ShowPage", pageBefore); Application.DoEvents(); }
                open();
                Require(replacementItem.Visible && !replacementItem.Enabled && replacementItem.Text == "Uninstall replacement (close the external mod manager first: same PAK)" && replacementItem.AccessibleDescription.Contains("Close the external mod manager first"), "Fluffy running: " + replacementItem.Text + " / " + replacementItem.AccessibleDescription);
                menu.Close();
                Require(!button.Enabled && button.AccessibleDescription.Contains("Close the external mod manager first"), "footer Uninstall not disabled with the reason while Fluffy runs");
                Call(form, "UninstallLibraryReplacement", Get<List<GameModRow>>(form, "gameRows").First(r => r.Mod != null)); WaitReview(form);
                Require(engine.LoadState().Find(mod.Id) != null, "uninstalled while Fluffy runs");
                probe.Fluffy = false; Call(form, "PollGame");
                Require(form.InstalledManagerNotice() == null, "the Installed banner stays after the other mod manager closed");
                // Extra outfit mode: the footer covers the replacement (2.5.3: labelled Uninstall, and a click removes it).
                Call(form, "SetInstallMode", InstallModes.Slot, true);
                Require(button.Visible && button.Text == "Uninstall" && button.Enabled, "Extra outfit footer for a replacement-only source: " + button.Text);
                // An extra-outfit entry is unchanged: Uninstall outfit, no replacement action.
                string other = f.Mod("modC");
                Set(form, "installed", new List<InstalledOutfit> { new InstalledOutfit { Managed = true, Enabled = true, Character = "Cammy", Name = "Extra C", SourcePath = other } });
                menu.Tag = new LibraryEntry { SourcePath = other, Name = "modC", Kind = "Folder" }; menu.Show(list, new Point(4, 4)); Application.DoEvents();
                Require(outfitItem.Visible && outfitItem.Enabled && outfitItem.Text == "Uninstall outfit" && outfitItem.Tag is InstalledOutfit && !replacementItem.Visible, "extra-outfit entry menu changed");
                menu.Close();
                menu.Tag = new LibraryEntry { SourcePath = f.Mod("modB"), Name = "modB", Kind = "Folder" }; menu.Show(list, new Point(4, 4)); Application.DoEvents();
                Require(outfitItem.Visible && !outfitItem.Enabled && !replacementItem.Visible, "uninstalled entry menu changed");
                menu.Close();
                Set(form, "installed", oldInstalled);
                Call(form, "SetInstallMode", InstallModes.Replace, true);
                // Uninstall from the right-click menu: the Installed page's flow (1.0.1: for good; the source reinstalls it).
                open();
                replacementItem.PerformClick(); WaitReview(form);
                Require(engine.LoadState().Find(mod.Id) == null && !engine.ListRemoved().Any(r => r.Record.Mod.Id == mod.Id) && !form.UndoAvailable, "not uninstalled for good from the library menu (a copy or an Undo was kept)");
                ReplaceChecks.SameSnapshot(clean, ReplaceChecks.Snapshot(f.Game), "after uninstalling from the library menu");
                Require(!button.Visible, "Replace-mode Uninstall still shown without a replacement");
            }
            finally
            {
                menu.Close(); probe.Fluffy = false; Call(form, "PollGame"); Set(form, "installed", oldInstalled);
                // Leave the next checks a clean game folder even if this one failed.
                if (engine.LoadState().Find(mod.Id) != null) { engine.Uninstall(mod.Id); Call(form, "RefreshInstalled", (string)null); WaitReview(form); }
            }
        }

        private static void SettingsTab(MainForm form, string root)
        {
            foreach (Size logical in new[] { new Size(1232, 640), new Size(1110, 610) })
            {
                form.ClientSize = new Size(DpiMetrics.Px(form, logical.Width), DpiMetrics.Px(form, logical.Height)); Application.DoEvents();
                Panel page = Get<Panel>(form, "settingsPage");
                Call(form, "ShowPage", page); Call(form, "LoadSettingsFields"); Call(form, "ShowSettingsTab", true); form.PerformLayout(); Application.DoEvents();
                Panel panel = Get<Panel>(form, "settingsReplacePanel");
                Require(panel.Visible && !Get<ListBox>(form, "settingsLibraries").Visible, "tab switch");
                foreach (string caption in new[] { "Replacement method", "REFramework and Slotsloader", "Game files", "Replacement store", "External mod manager" })
                {
                    Label label = AllControls(panel).OfType<Label>().FirstOrDefault(l => l.Text == caption);
                    Require(label != null && page.ClientRectangle.Contains(BoundsIn(label, page)), "caption missing or clipped: " + caption + " at " + logical);
                }
                Require(!AllControls(panel).OfType<Label>().Any(l => l.Text == "Default install mode") && !AllControls(panel).OfType<ComboBox>().Any(c => c.Items.Cast<object>().Any(i => Convert.ToString(i).Contains("Extra outfit"))), "Settings still shows Default install mode at " + logical);
                Require(!Get<FlatButton>(form,"migrateModsButton").Visible, "nothing to migrate, but Settings offers it");   // 1.8: there only while an external manager has mods
                foreach (Button b in AllControls(panel).OfType<Button>().Where(x => x.Visible)) Require(b.Parent.ClientRectangle.Contains(b.Bounds) && page.ClientRectangle.Contains(BoundsIn(b, page)), "button clipped: " + b.Text + " at " + logical);
                Require(Get<Label>(form, "settingsFluffyStatus").Text.StartsWith("0 mods installed there" + Environment.NewLine), "Fluffy summary (the fixture's external manager is empty since 1.0.1): " + Get<Label>(form, "settingsFluffyStatus").Text);
                { string method = Get<Label>(form, "settingsMethodStatus").Text; Require(Get<ComboBox>(form, "settingsMethod").SelectedIndex == 0 ? method.Contains("PAK method") : method == "" || method.StartsWith("In use: "), "method status: " + method); }
                Render(form, Path.Combine(root, "settings-replace-" + logical.Width + "x" + logical.Height + "-" + form.DeviceDpi + ".png"));
                Call(form, "ShowSettingsTab", false); Application.DoEvents();
                Require(!panel.Visible && Get<ListBox>(form, "settingsLibraries").Visible && Get<ListBox>(form, "settingsLibraries").Height >= DpiMetrics.Px(form, 100), "General tab after switching back");
            }
            form.ClientSize = new Size(DpiMetrics.Px(form, 1232), DpiMetrics.Px(form, 640)); Application.DoEvents();
        }

        // ---- 2.0.1 checks
        // 1.0.21: the review delays this suite runs with; RealReviewDelays puts the app's values back for one check.
        private const int TestReviewDelay = 30, TestBrowseReviewDelay = 50;
        private static void RealReviewDelays(Action action)
        {
            int review = MainForm.ReviewDelay, browse = MainForm.BrowseReviewDelay;
            MainForm.ReviewDelay = MainForm.DefaultReviewDelay; MainForm.BrowseReviewDelay = MainForm.DefaultBrowseReviewDelay;
            try { action(); }
            finally { MainForm.ReviewDelay = review; MainForm.BrowseReviewDelay = browse; }
        }
        private static void WaitReview(MainForm form)
        {
            DateTime deadline = DateTime.UtcNow.AddSeconds(60);
            do { Application.DoEvents(); Thread.Sleep(10); if (!form.Working) { Application.DoEvents(); if (!form.Working) return; } } while (DateTime.UtcNow < deadline);
            throw new InvalidOperationException("The automatic review did not finish.");
        }
        private static void WaitBusyOnly(MainForm form)
        {
            DateTime deadline = DateTime.UtcNow.AddSeconds(60);
            do { Application.DoEvents(); Thread.Sleep(5); } while (Get<bool>(form, "busy") && DateTime.UtcNow < deadline);
        }
        private static ReplaceEngine FormEngine(ReplaceChecks.Fixture f) { return new ReplaceEngine(f.Game, AppConfig.DataDir, ReplaceSettings.Load()); }
        private static string Summary(MainForm form) { return Get<Label>(form, "planSummary").Text; }
        private static string Details(MainForm form) { return Get<Label>(form, "planDetails").Text; }
        private static void Load(MainForm form, ReplaceChecks.Fixture f, string mod) { ShowLibrary(form); Call(form, "LoadPackage", new LibraryEntry { SourcePath = f.Mod(mod), Name = mod }); WaitBusyOnly(form); }

        private static void AutoCheck(MainForm form, ReplaceChecks.Fixture f, string root)
        {
            Call(form, "SetInstallMode", InstallModes.Replace, true);
            MainForm.ReviewTestDelay = MainForm.ReviewSlowHint + 600;   // the run stays in flight past the slow hint
            try
            {
                Load(form, f, "modA");
                Require(form.ReviewPending && Summary(form) == "" && Details(form) == "" && !Get<FlatButton>(form, "installButton").Enabled, "checking state (1.0.12: only the result is shown): " + Summary(form) + " / " + Details(form));
                Require(!Get<bool>(form, "busy") && Get<OptionTree>(form, "componentTree").Enabled, "the check set the app-wide busy state");
                Require(!form.ReviewRunning, "the health check started before browsing settled");
                DateTime until = DateTime.UtcNow.AddSeconds(5); while (!form.ReviewRunning && DateTime.UtcNow < until) { Application.DoEvents(); Thread.Sleep(5); }
                Require(form.ReviewRunning && Summary(form) == "", "a running check showed text before the slow hint: " + Summary(form));
                until = DateTime.UtcNow.AddSeconds(5); while (form.ReviewRunning && Summary(form) == "" && DateTime.UtcNow < until) { Application.DoEvents(); Thread.Sleep(5); }
                Require(Summary(form) == "Checking…" && Details(form) == "", "a slow check: one static Checking… without stage or percentage: " + Summary(form) + " / " + Details(form));
                Render(form, Path.Combine(root, "library-replace-checking-" + form.DeviceDpi + ".png"));
            }
            finally { MainForm.ReviewTestDelay = 0; }
            WaitReview(form);
            Require(Summary(form).StartsWith("Ready to install") && Get<FlatButton>(form, "installButton").Enabled, "not ready automatically: " + Summary(form) + " / " + Details(form));
            Require(Get<FlatButton>(form, "previewButton").Text == "Report" && !Get<FlatButton>(form, "previewButton").Emphasis, "Report button");
            Require(Get<ReplacePlan>(form, "replacePlan") != null && Get<Label>(form, "replacesLabel").Text.Contains("Cammy Outfit 2"), "inspector after the automatic check");
            Render(form, Path.Combine(root, "library-replace-ready-" + form.DeviceDpi + ".png"));
        }

        // 2.4.1: the user edits the zip that is open in the inspector (their own mod, while iterating on it).
        private static void WriteEditZip(string zip, string main, string extraFolder, string extraName, string extra)
        {
            string staging = zip + ".staging"; if (Directory.Exists(staging)) Directory.Delete(staging, true);
            ReplaceChecks.Put(staging, "modinfo.ini", System.Text.Encoding.UTF8.GetBytes("name=Edit Me\r\ndummymod=true\r\n"));
            ReplaceChecks.Put(staging, "Main Files/modinfo.ini", System.Text.Encoding.UTF8.GetBytes("name=Main Files\r\n"));
            ReplaceChecks.Put(staging, "Main Files/" + ReplaceChecks.V5, System.Text.Encoding.UTF8.GetBytes(main));
            ReplaceChecks.Put(staging, extraFolder + "/modinfo.ini", System.Text.Encoding.UTF8.GetBytes("name=" + extraName + "\r\n"));
            ReplaceChecks.Put(staging, extraFolder + "/natives/stm/product/model/esf/esf009/002/01/edit_extra.tex.241101895", System.Text.Encoding.UTF8.GetBytes(extra));
            if (File.Exists(zip)) File.Delete(zip);
            System.IO.Compression.ZipFile.CreateFromDirectory(staging, zip);
            Directory.Delete(staging, true);
        }
        private static void SourceReload(MainForm form, ReplaceChecks.Fixture f)
        {
            string zip = f.Mod("Edit Me.zip");
            ReplaceEngine engine = FormEngine(f);
            int asked = 0; ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box) { asked++; return DialogResult.Cancel; };
            Func<string> problems = delegate { return Summary(form) + " / " + Details(form) + " / " + Get<Label>(form, "statusText").Text; };
            Action noStale = delegate { Require(problems().IndexOf("changed on disk", StringComparison.OrdinalIgnoreCase) < 0, "a changed-on-disk problem reached the user: " + problems()); };
            Func<List<string>> picked = delegate { return Get<List<string>>(form, "selectedOrder").ToList(); };
            Action<int> settle = delegate(int reloadsBefore)
            {
                DateTime deadline = DateTime.UtcNow.AddSeconds(30);
                while (form.SourceReloads == reloadsBefore && DateTime.UtcNow < deadline) { Application.DoEvents(); Thread.Sleep(10); }
                WaitIdle(form); WaitReview(form);
            };
            try
            {
                WriteEditZip(zip, "main v1", "Extra", "Extra", "extra v1");
                Call(form, "SetInstallMode", InstallModes.Replace, true);
                Load(form, f, "Edit Me.zip"); WaitReview(form);
                ExtraNode(form).Checked = true; WaitReview(form);
                string extraId = picked().First(id => id.IndexOf("Extra", StringComparison.OrdinalIgnoreCase) >= 0);
                Require(Get<FlatButton>(form, "installButton").Enabled, "fixture: Install not enabled: " + problems());
                // 1. F5: the list is rescanned and the open mod reloads with its selection.
                WriteEditZip(zip, "main v2, longer content", "Extra", "Extra", "extra v2"); File.SetLastWriteTimeUtc(zip, DateTime.UtcNow.AddMinutes(1));
                int before = form.SourceReloads;
                // The rescan also re-checks portraits once Filters was opened; this suite's fixture game must not leave a
                // portrait cache in the shared Data (filter-real requires none).
                bool portraits = Get<bool>(form, "portraitsRequested"); Set(form, "portraitsRequested", false);
                try { Call(form, "RefreshLibrary", false); settle(before); } finally { Set(form, "portraitsRequested", portraits); }
                Require(form.SourceReloads == before + 1 && picked().Contains(extraId) && form.IsReplaceMode && Get<FlatButton>(form, "installButton").Enabled && Get<Label>(form, "statusText").Text.StartsWith("Reloaded Edit Me: the file changed."), "F5 did not reload: reloads " + (form.SourceReloads - before) + ", selection " + String.Join(",", picked()) + ", " + problems());
                noStale();
                // 2. Window activation.
                WriteEditZip(zip, "main v3", "Extra", "Extra", "extra v3 · activation"); File.SetLastWriteTimeUtc(zip, DateTime.UtcNow.AddMinutes(2));
                before = form.SourceReloads;
                Call(form, "CheckOpenPackageOnActivate"); settle(before);
                Require(form.SourceReloads == before + 1 && picked().Contains(extraId) && Get<FlatButton>(form, "installButton").Enabled, "activation did not reload: " + problems());
                noStale();
                // 3. The option ids changed in the edit (folder renamed): the selection follows the option name. Install
                //    on a stale package reloads instead of installing.
                WriteEditZip(zip, "main v4", "Extra v2", "Extra", "extra v4"); File.SetLastWriteTimeUtc(zip, DateTime.UtcNow.AddMinutes(3));
                before = form.SourceReloads; int records = engine.LoadState().Mods.Count;
                Call(form, "InstallCurrent"); settle(before);
                string renamed = picked().FirstOrDefault(id => id.IndexOf("Extra v2", StringComparison.OrdinalIgnoreCase) >= 0);
                Require(form.SourceReloads == before + 1 && renamed != null && engine.LoadState().Mods.Count == records && String.IsNullOrEmpty(form.LastReloadDropped), "renamed option: selection " + String.Join(",", picked()) + ", dropped '" + form.LastReloadDropped + "', records " + engine.LoadState().Mods.Count);
                noStale();
                // 4. The library index re-reads the edited archive (stamp = size + write time): option ids follow.
                LibraryEntry indexed = Library.Scan(new[] { f.Mods }, "").First(e => String.Equals(e.SourcePath, zip, StringComparison.OrdinalIgnoreCase));
                Require(indexed.OptionIds.Any(id => id.IndexOf("Extra v2", StringComparison.OrdinalIgnoreCase) >= 0) && !indexed.OptionIds.Any(id => id.EndsWith("Extra", StringComparison.OrdinalIgnoreCase)), "the index served the old listing: " + String.Join(",", indexed.OptionIds));
                // 5. An installed copy: the edit marks it; Reinstall applies it in place (same record, no warning).
                Call(form, "InstallCurrent"); WaitIdle(form);
                ReplaceMod mod = engine.LoadState().Mods.Single(m => String.Equals(m.SourcePath, zip, StringComparison.OrdinalIgnoreCase));
                // Just past the 2 s tolerance of SourceNewerThan, so the edit counts as made after the install; the Reinstall
                // below records its own time, and once that is past edited - 2 s the source no longer reads as changed.
                // 1.0.21: was installedAt + 5 s and a wait until 1 s past it (about 6 s); now at most 0.5 s of waiting.
                DateTime installedAt = LibraryUsage.ParseUtc(mod.InstalledUtc), edited = installedAt.AddSeconds(2.25);
                WriteEditZip(zip, "main v5, edited after install", "Extra v2", "Extra", "extra v5"); File.SetLastWriteTimeUtc(zip, edited);
                while (DateTime.UtcNow < edited.AddSeconds(-1.75)) { Application.DoEvents(); Thread.Sleep(10); }
                Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                Require(form.SourceChanged(zip), "the installed copy is not marked Source changed");
                ListView list = Get<ListView>(form, "installedList");
                foreach (ListViewItem item in list.Items) item.Selected = item.Tag is GameModRow && ((GameModRow)item.Tag).Mod != null && ((GameModRow)item.Tag).Mod.Id == mod.Id;
                Application.DoEvents(); Call(form, "ShowInstalledSelection");
                FlatButton reinstall = Get<FlatButton>(form, "reinstallButton");
                bool offered = (bool)Call(form, "InstalledActionShown", reinstall);   // Control.Visible reads false while hidden
                Require(offered && reinstall.Enabled && reinstall.Text == "Reinstall", "Reinstall not offered: shown " + offered + ", enabled " + reinstall.Enabled);
                Render(form, Path.Combine(Path.GetDirectoryName(f.Mods), "installed-source-changed-" + form.DeviceDpi + ".png"));
                string oldHash = mod.Files.First(x => x.Path.EndsWith(".mesh.230110883", StringComparison.OrdinalIgnoreCase) || x.Path.Contains(Path.GetFileName(ReplaceChecks.V5))).Sha256;
                int position = engine.LoadState().Mods.FindIndex(m => m.Id == mod.Id);
                Call(form, "ReinstallSelected"); WaitIdle(form);
                var after = engine.LoadState().Mods.Where(m => String.Equals(m.SourcePath, zip, StringComparison.OrdinalIgnoreCase)).ToList();
                Require(after.Count == 1 && engine.LoadState().Mods.FindIndex(m => m.Id == after[0].Id) == position && after[0].Files.Any(x => x.Sha256 != oldHash && x.Path.Contains(Path.GetFileName(ReplaceChecks.V5))) && !form.SourceChanged(zip) && asked == 0 && Get<Label>(form, "statusText").Text.Contains("Reinstalled"), "Reinstall: records " + after.Count + ", records " + after.Count + ", still marked " + form.SourceChanged(zip) + ", asked " + asked + ", status " + Get<Label>(form, "statusText").Text);
                // 6. The source is deleted: the inspector clears and says so; the installed copy stays.
                Call(form, "ShowPage", Get<Panel>(form, "libraryPage")); Load(form, f, "Edit Me.zip"); WaitReview(form);
                File.Delete(zip);
                Call(form, "CheckOpenPackage"); WaitReview(form);
                Require(Get<ModPackage>(form, "package") == null && Get<Label>(form, "statusText").Text.Contains("is no longer on disk") && Get<Label>(form, "packageTitle").Text == "Choose a mod" && !Get<FlatButton>(form, "installButton").Enabled, "deleted source: " + problems());
                Require(engine.LoadState().Mods.Any(m => String.Equals(m.SourcePath, zip, StringComparison.OrdinalIgnoreCase)) && asked == 0, "the installed copy went with its source, or a dialog opened");
                // The selection mapping itself: an id that changed falls back to the one option with that name.
                List<string> dropped;
                var mapped = MainForm.MapSelection(new ModPackage { Components = { new ModComponent { Id = "Main Files", Name = "Main Files" }, new ModComponent { Id = "Color/Red v2", Name = "Red" } } }, new List<KeyValuePair<string, string>> { new KeyValuePair<string, string>("Main Files", "Main Files"), new KeyValuePair<string, string>("Color/Red", "Red"), new KeyValuePair<string, string>("Color/Blue", "Blue") }, out dropped);
                Require(String.Join("|", mapped) == "Main Files|Color/Red v2" && String.Join("|", dropped) == "Blue", "MapSelection: " + String.Join("|", mapped) + " / dropped " + String.Join("|", dropped));
            }
            finally
            {
                ThemedMessageBox.TestResponder = null;
                foreach (ReplaceMod m in engine.LoadState().Mods.Where(m => String.Equals(m.SourcePath, zip, StringComparison.OrdinalIgnoreCase)).ToList()) engine.Uninstall(m.Id);
                if (File.Exists(zip)) File.Delete(zip);
                Call(form, "ShowPage", Get<Panel>(form, "libraryPage")); Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
            }
        }
        private static void OptionsOnInstalled(MainForm form, ReplaceChecks.Fixture f)
        {
            WriteMulti(f);
            ReplaceEngine engine = FormEngine(f);
            Func<ReplaceMod> record = delegate { return engine.LoadState().Mods.Single(m => m.SourcePath == f.Mod("modMulti")); };
            ModPackage multi = PackageReader.Load(f.Mod("modMulti"), "", false);
            List<string> main = multi.Components.Where(c => c.Name == "Main Files").Select(c => c.Id).ToList();
            List<string> both = multi.Components.Where(c => c.Name == "Main Files" || c.Name == "Extra").Select(c => c.Id).ToList();
            Require(main.Count == 1 && both.Count == 2, "fixture options: " + String.Join(", ", multi.Components.Select(c => c.Id)));
            foreach (ReplaceMod old in engine.LoadState().Mods.Where(m => m.SourcePath == f.Mod("modMulti")).ToList()) engine.UninstallForGood(old.Id, DriftChoice.RestoreOriginal, null);
            if (engine.LoadState().Mods.Count == 0) { Load(form, f, "tool"); WaitReview(form); Call(form, "InstallCurrent"); WaitIdle(form); }   // something to sit below
            ReplacePlan prepared;
            ReplacePlanner.PrepareAndInstall(Composer.Plan(multi, main, true), "", engine, "Multi Pack", false, null, out prepared);
            engine.Move(record().Id, 1);   // not at the top, so the switch's move shows
            Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
            ReplaceMod first = record(); List<string> before = engine.LoadState().Mods.Select(m => m.Id).ToList();
            Require(before.IndexOf(first.Id) > 0 && first.Files.Count == 1, "setup: place " + before.IndexOf(first.Id) + ", " + first.Files.Count + " files");
            try
            {
                form.SaveReplacementOptions(first.Id, first.Name, first.SourcePath, main, both); WaitIdle(form);
                ReplaceMod changed = record(); int place = engine.LoadState().Mods.FindIndex(m => m.Id == changed.Id);
                Require(changed.Files.Count == 2 && changed.SelectedIds.Count == 2 && place == 0 && engine.LoadState().Mods.Count == before.Count, "after Save: " + changed.Files.Count + " files, place " + place);
                Require(form.UndoAvailable && form.UndoLabel == "Changed the options of Multi Pack", "Undo: " + form.UndoLabel);
                form.PerformUndo(); WaitIdle(form);
                ReplaceMod back = record();
                Require(back.Files.Count == 1 && back.SelectedIds.Count == 1 && engine.LoadState().Mods.Select(m => m.Id == back.Id ? first.Id : m.Id).SequenceEqual(before), "after Undo: " + back.Files.Count + " files, order " + String.Join(",", engine.LoadState().Mods.Select(m => m.Name)));
            }
            finally { foreach (ReplaceMod left in engine.LoadState().Mods.Where(m => m.SourcePath == f.Mod("modMulti")).ToList()) engine.UninstallForGood(left.Id, DriftChoice.RestoreOriginal, null); Call(form, "RefreshInstalled", (string)null); WaitIdle(form); }
        }
        private static void WriteMulti(ReplaceChecks.Fixture f)
        {
            string dir = f.Mod("modMulti");
            if (Directory.Exists(dir)) return;
            ReplaceChecks.Put(dir, "modinfo.ini", System.Text.Encoding.UTF8.GetBytes("name=Multi Pack\r\ndummymod=true\r\n"));
            ReplaceChecks.Put(dir, "Main Files/modinfo.ini", System.Text.Encoding.UTF8.GetBytes("name=Main Files\r\n"));
            ReplaceChecks.Put(dir, "Main Files/" + ReplaceChecks.V5, System.Text.Encoding.UTF8.GetBytes("multi mesh"));
            ReplaceChecks.Put(dir, "Extra/modinfo.ini", System.Text.Encoding.UTF8.GetBytes("name=Extra\r\n"));
            ReplaceChecks.Put(dir, "Extra/natives/stm/product/model/esf/esf009/002/01/extra_a.tex.241101895", ReplaceChecks.Tex(128));
        }
        private static OptionNode ExtraNode(MainForm form)
        {
            var nodes = Get<Dictionary<string, OptionNode>>(form, "componentNodes");
            return nodes.Values.First(n => ((ModComponent)n.Tag).Name == "Extra");
        }
        private static string Selection(MainForm form) { return String.Join("|", Get<List<string>>(form, "selectedOrder")); }

        private static void Supersede(MainForm form, ReplaceChecks.Fixture f)
        {
            WriteMulti(f);
            Load(form, f, "modMulti"); WaitReview(form);
            OptionNode extra = ExtraNode(form);
            // Rapid changes inside the debounce window: one run, for the last selection.
            int runs = form.ReviewRuns, applied = form.ReviewApplied;
            for (int i = 0; i < 5; i++) extra.Checked = !extra.Checked;
            Require(form.ReviewPending && !Get<FlatButton>(form, "installButton").Enabled, "a change did not invalidate the result");
            WaitReview(form);
            Require(form.ReviewRuns == runs + 1 && form.ReviewApplied == applied + 1 && form.LastReviewSelection == Selection(form), "debounce: runs " + (form.ReviewRuns - runs) + ", applied " + (form.ReviewApplied - applied) + ", last " + form.LastReviewSelection + " vs " + Selection(form));
            // A change while a run is in flight: that run is discarded, the newest selection's result applies.
            MainForm.ReviewTestDelay = 600;
            try
            {
                int discarded = form.ReviewDiscarded; applied = form.ReviewApplied;
                extra.Checked = !extra.Checked;
                DateTime until = DateTime.UtcNow.AddSeconds(5); while (!form.ReviewRunning && DateTime.UtcNow < until) { Application.DoEvents(); Thread.Sleep(5); }
                Require(form.ReviewRunning, "the first run did not start");
                string stale = Selection(form);
                extra.Checked = !extra.Checked; extra.Checked = !extra.Checked; extra.Checked = !extra.Checked;
                string final = Selection(form);
                Require(final != stale, "fixture selections should differ");
                WaitReview(form);
                Require(form.ReviewDiscarded > discarded && form.ReviewApplied == applied + 1 && form.LastReviewSelection == final && Get<CompositionPlan>(form, "plan").Layers.Select(c => c.Id).OrderBy(x => x).SequenceEqual(Get<List<string>>(form, "selectedOrder").OrderBy(x => x)), "supersede: discarded " + (form.ReviewDiscarded - discarded) + ", applied " + (form.ReviewApplied - applied) + ", last " + form.LastReviewSelection + " vs " + final);
            }
            finally { MainForm.ReviewTestDelay = 0; }
        }

        // 2.4.1: Automatic picks the method that works now (loose only with the loader on, else PAK); Not now installs
        // with the PAK method; an explicit loose setting is respected; the banner converts loose installs to PAK;
        // a second install of the same source asks, and says clearly when No adds a second replacement.
        private static void AutomaticMethod(string root, FakeProcessProbe probe)
        {
            ReplaceChecks.Fixture f = ReplaceChecks.Create(Path.Combine(root, "auto-method"), true, ReplaceMethods.Loose);
            ReplaceSettings saved = ReplaceSettings.Load();
            new ReplaceSettings { Method = "" }.Save();
            string configPath = Path.Combine(f.Game, LooseLoader.ConfigName), original = File.ReadAllText(configPath);
            Require(LooseLoader.Read(f.Game, LooseLoader.EnabledKey) != "true", "fixture loader must start off");
            var config = new AppConfig { GameRoot = f.Game, Libraries = new List<string> { f.Mods }, SevenZipPath = "" };
            DialogResult answer = DialogResult.No;
            ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box) { return answer; };
            try
            {
                using (var form = new MainForm(config))
                {
                    form.PortraitCacheDirectory = Path.Combine(root, "portraits-" + Guid.NewGuid().ToString("N").Substring(0, 6));   // the fixture game's portraits stay out of the shared Data
                    Set(form, "firstLoad", false); form.ShowInTaskbar = false; form.Opacity = 0; form.MinimumSize = Size.Empty; form.Show(); Application.DoEvents();
                    form.ClientSize = new Size(DpiMetrics.Px(form, 1232), DpiMetrics.Px(form, 640)); Application.DoEvents();
                    Call(form, "SetInstallMode", InstallModes.Replace, true);
                    ReplaceEngine engine = FormEngine(f);
                    Func<ReplaceState, int> zeroed = delegate(ReplaceState s) { return s.Deployed.Sum(d => d.Zeroed.Count); };
                    Func<string, ReplaceMod> install = delegate(string mod)
                    {
                        Load(form, f, mod); WaitReview(form);
                        Require(Get<ReplacePlan>(form, "replacePlan") != null && Get<ReplacePlan>(form, "replacePlan").CanInstall, mod + ": not ready: " + Summary(form) + " / " + Details(form));
                        Call(form, "InstallCurrent"); WaitIdle(form);
                        return engine.LoadState().Mods.LastOrDefault(m => m.SourcePath == f.Mod(mod));
                    };
                    Action clear = delegate { engine.RestoreAll(); Require(engine.LoadState().Mods.Count == 0, "cleanup"); File.WriteAllText(configPath, original); };
                    // Automatic with the loader off: the question; Not now installs with the PAK method (entries zeroed).
                    Require(new ReplaceEngine(f.Game, AppConfig.DataDir, ReplaceSettings.Load()).DesiredMethod() == ReplaceMethods.Pak, "Automatic with the loader off must pick the PAK method");
                    answer = DialogResult.No;
                    ReplaceMod pak = install("modA");
                    ReplaceState st = engine.LoadState();
                    Require(pak != null && form.LastLooseLoaderChoice == 1 && st.Method == ReplaceMethods.Pak && zeroed(st) > 0 && File.ReadAllText(configPath) == original, "Not now under Automatic: method " + st.Method + ", zeroed " + zeroed(st) + ", choice " + form.LastLooseLoaderChoice);
                    Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                    Require(!engine.Status().LooseLoaderOff && Get<Label>(form, "statusText").Text.Contains("PAK method") || !engine.Status().LooseLoaderOff, "PAK installs must not show the loader-off banner");
                    // The same source again is a switch: one record, no warning, no question; 1.0.18: it goes to the top (what is installed last wins).
                    install("tool");   // a second record so the priority position can be seen (the tool goes on top)
                    int at = engine.LoadState().Mods.FindIndex(m => m.SourcePath == f.Mod("modA"));
                    install("modA");
                    Require(engine.LoadState().Mods.Count(m => m.SourcePath == f.Mod("modA")) == 1 && engine.LoadState().Mods.FindIndex(m => m.SourcePath == f.Mod("modA")) == 0 && at > 0, "same options: not one record at the top (was #" + (at + 1) + ")");
                    // Another option set of an installed mod (a multi-option pack) is a switch: no warning about itself,
                    // one muted "Replaces installed" line, one record, at the top (1.0.18).
                    WriteMulti(f);
                    ReplaceMod multi = install("modMulti");
                    int multiAt = engine.LoadState().Mods.FindIndex(m => m.SourcePath == f.Mod("modMulti"));
                    Load(form, f, "modMulti"); WaitReview(form);
                    OptionNode extra = ExtraNode(form); extra.Checked = !extra.Checked; WaitReview(form);
                    ReplacePlan variant = Get<ReplacePlan>(form, "replacePlan");
                    Require(!variant.Items.Any(i => i.Level == "warn" && i.Text.Contains(multi.Name)) && variant.Items.Any(i => i.Level == "info" && i.Text.StartsWith("Replaces installed: ")) && variant.ConflictList.All(c => !String.Equals(c.ModName, multi.Name, StringComparison.OrdinalIgnoreCase)), "a variant of the installed mod warned: " + String.Join(" | ", variant.Items.Select(i => i.Level + " " + i.Text)));
                    Call(form, "InstallCurrent"); WaitIdle(form);
                    Require(engine.LoadState().Mods.Count(m => m.SourcePath == f.Mod("modMulti")) == 1 && engine.LoadState().Mods.FindIndex(m => m.SourcePath == f.Mod("modMulti")) == 0 && multiAt >= 0, "variant switch: " + engine.LoadState().Mods.Count(m => m.SourcePath == f.Mod("modMulti")) + " records");
                    // Two existing duplicates (2.4.0 could leave them) collapse to one on the next install; 1.0.1: the other leaves no copy (its source is in the library).
                    {
                        Load(form, f, "modA"); WaitReview(form);
                        CompositionPlan comp = Get<CompositionPlan>(form, "plan");
                        string staging = Path.Combine(engine.StoreRoot(engine.LoadState()), ".staging-test-" + Guid.NewGuid().ToString("N"));
                        ReplacePlan second = ReplacePlanner.Prepare(comp, "", engine, staging, null, null);
                        engine.Install(second, "modA duplicate", false, null);
                        Require(engine.LoadState().Mods.Count(m => m.SourcePath == f.Mod("modA")) == 2, "fixture duplicate not created");
                        int removedBefore = engine.ListRemoved().Count;
                        Call(form, "InstallCurrent"); WaitIdle(form);
                        Require(engine.LoadState().Mods.Count(m => m.SourcePath == f.Mod("modA")) == 1 && engine.ListRemoved().Count == removedBefore, "duplicates did not collapse (1.0.1: the other goes with no copy kept): " + engine.LoadState().Mods.Count(m => m.SourcePath == f.Mod("modA")) + " records, " + (engine.ListRemoved().Count - removedBefore) + " new copies");
                    }
                    // A different mod for the same outfit still warns.
                    Load(form, f, "modB"); WaitReview(form);
                    Require(Get<ReplacePlan>(form, "replacePlan").Items.Any(i => i.Level == "warn" && i.Text.Contains("already has")), "a different mod for the same outfit must still warn");
                    clear();
                    // Automatic with the loader on: loose.
                    LooseLoader.Write(f.Game, LooseLoader.EnabledKey, "true", engine.ConfigBackupDir);
                    Require(new ReplaceEngine(f.Game, AppConfig.DataDir, ReplaceSettings.Load()).DesiredMethod() == ReplaceMethods.Loose, "Automatic with the loader on must pick loose");
                    ReplaceMod loose = install("modA");
                    Require(loose != null && engine.LoadState().Method == ReplaceMethods.Loose && zeroed(engine.LoadState()) == 0, "Automatic with the loader on: " + engine.LoadState().Method);
                    clear();
                    // 2.4.4: an explicit loose setting never installs loose files while the loader is off: the PAK method,
                    // said in the status line, and the setting is kept.
                    new ReplaceSettings { Method = ReplaceMethods.Loose, LastMode = InstallModes.Replace }.Save();
                    answer = DialogResult.No;
                    ReplaceMod explicitPak = install("modA");
                    Require(explicitPak != null && engine.LoadState().Method == ReplaceMethods.Pak && zeroed(engine.LoadState()) > 0 && Get<Label>(form, "statusText").Text.Contains("PAK method used") && ReplaceSettings.Load().Method == ReplaceMethods.Loose && File.ReadAllText(configPath) == original,
                        "explicit loose with the loader off: method " + engine.LoadState().Method + ", zeroed " + zeroed(engine.LoadState()) + ", status '" + Get<Label>(form, "statusText").Text + "', setting '" + ReplaceSettings.Load().Method + "'");
                    clear();
                    // A loose install whose loader was turned off afterwards: the banner converts it to PAK.
                    new ReplaceSettings { Method = ReplaceMethods.Loose, LastMode = InstallModes.Replace }.Save();
                    LooseLoader.Write(f.Game, LooseLoader.EnabledKey, "true", engine.ConfigBackupDir);
                    ReplaceMod explicitLoose = install("modA");
                    LooseLoader.Write(f.Game, LooseLoader.EnabledKey, "false", engine.ConfigBackupDir);
                    Require(explicitLoose != null && engine.LoadState().Method == ReplaceMethods.Loose, "explicit loose not respected with the loader on: " + engine.LoadState().Method);
                    Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Application.DoEvents();
                    Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                    Require(Get<Panel>(form, "gameBanner").Visible && Get<FlatButton>(form, "bannerLoader").Visible && Get<FlatButton>(form, "bannerPak").Visible && Get<FlatButton>(form, "bannerPak").Text == "Use PAK method", "banner actions for loose installs with the loader off");
                    // 2.4.1: the compact banner: one slim row, regular-weight text, compact secondary buttons.
                    {
                        NoticeBanner banner = Get<Panel>(form, "gameBanner") as NoticeBanner;
                        Require(banner != null && banner.Height == DpiMetrics.Px(form, NoticeBanner.RowHeight + NoticeBanner.Gap) && banner.TintHeight == DpiMetrics.Px(form, NoticeBanner.RowHeight) && !banner.Message.Font.Bold && banner.Message.Text.StartsWith("Loose file loader off: SF6 ignores loose replaced files."), "banner: " + (banner == null ? "not a NoticeBanner" : banner.Height + " px, bold " + banner.Message.Font.Bold + ", '" + banner.Message.Text + "'"));
                        foreach (FlatButton b in banner.Actions.Controls.OfType<FlatButton>().Where(b => b.Visible))
                            Require(!b.Primary && b.Height == DpiMetrics.Px(form, NoticeBanner.ButtonHeight) && b.Bottom <= banner.Actions.Height, "banner button '" + b.Text + "': primary " + b.Primary + ", " + b.Height + " px");
                        Require(TextRenderer.MeasureText(banner.Message.Text, banner.Message.Font).Width <= banner.Message.Width, "banner text is cut at " + form.ClientSize);
                        Render(form, Path.Combine(root, "installed-banner-loose-" + form.DeviceDpi + ".png"));
                    }
                    Call(form, "UsePakMethod"); WaitIdle(form);
                    Render(form, Path.Combine(root, "installed-banner-none-" + form.DeviceDpi + ".png"));
                    st = engine.LoadState();
                    Require(st.Method == ReplaceMethods.Pak && zeroed(st) > 0 && ReplaceSettings.Load().Method == "" && !Get<Panel>(form, "gameBanner").Visible, "Use PAK method: " + st.Method + ", zeroed " + zeroed(st) + ", setting '" + ReplaceSettings.Load().Method + "', banner " + Get<Panel>(form, "gameBanner").Visible);
                    // SF6 running: the conversion is refused and nothing changes.
                    clear(); new ReplaceSettings { Method = ReplaceMethods.Loose, LastMode = InstallModes.Replace }.Save();
                    LooseLoader.Write(f.Game, LooseLoader.EnabledKey, "true", engine.ConfigBackupDir); install("modA"); LooseLoader.Write(f.Game, LooseLoader.EnabledKey, "false", engine.ConfigBackupDir);
                    probe.Game = true; Call(form, "PollGame");
                    Call(form, "UsePakMethod"); WaitIdle(form);
                    Require(engine.LoadState().Method == ReplaceMethods.Loose, "Use PAK method ran while SF6 was running");
                    probe.Game = false; Call(form, "PollGame");
                    clear();
                    // 2.1.0: Fluffy open does not block loose or tool-mod changes (only PAK edits).
                    probe.Fluffy = true; Call(form, "PollGame");
                    LooseLoader.Write(f.Game, LooseLoader.EnabledKey, "true", engine.ConfigBackupDir);   // 2.4.4: loose installs need the loader on
                    Require(install("tool") != null, "tool mod not installed while Fluffy runs");
                    { ReplaceMod fluffyLoose = install("modA"); Require(fluffyLoose != null && engine.LoadState().Method == ReplaceMethods.Loose, "loose replacement not installed while Fluffy runs: " + (fluffyLoose == null ? "not installed" : "installed") + ", method " + engine.LoadState().Method + ", setting '" + ReplaceSettings.Load().Method + "', status " + Get<Label>(form, "statusText").Text + " / " + Summary(form)); }
                    clear();
                    probe.Fluffy = false; Call(form, "PollGame");
                    form.Close();
                }
            }
            finally
            {
                ThemedMessageBox.TestResponder = null; probe.Game = false; probe.Fluffy = false;
                // Leave the shared Data with no replacement recorded for this fixture game even if a step failed
                // (the later suites refuse a state recorded for another game folder).
                try { var e = new ReplaceEngine(f.Game, AppConfig.DataDir, ReplaceSettings.Load()); if (e.LoadState().Mods.Count > 0) e.RestoreAll(); } catch (Exception ex) { Console.WriteLine("cleanup: " + ex.Message); }
                saved.Save();
            }
        }

        private static void InstallWaits(MainForm form, ReplaceChecks.Fixture f)
        {
            ReplaceEngine engine = FormEngine(f);
            int before = engine.LoadState().Mods.Count;
            OptionNode extra = ExtraNode(form);
            MainForm.ReviewTestDelay = 400;
            try
            {
                extra.Checked = !extra.Checked;
                Require(!Get<FlatButton>(form, "installButton").Enabled, "Install stayed enabled after a change");
                Call(form, "InstallCurrent"); Application.DoEvents();
                Require(!Get<bool>(form, "busy") && engine.LoadState().Mods.Count == before, "Install used a stale result");
                Get<FlatButton>(form, "previewButton").PerformClick();
                Require(Get<bool>(form, "openReportWhenReady") && Get<Label>(form, "statusText").Text.Contains("eport opens when"), "Report did not wait for the running check");
            }
            finally { MainForm.ReviewTestDelay = 0; }
            WaitReview(form);
            Require(!Get<bool>(form, "openReportWhenReady") && Get<FlatButton>(form, "installButton").Enabled && form.LastReviewSelection == Selection(form), "the fresh result did not arrive or the report request was not consumed");
        }

        private static void ReportDialog(MainForm form, string root)
        {
            ReplacePlan plan = Get<ReplacePlan>(form, "replacePlan");
            using (Form report = (Form)Call(form, "CreateHealthReport", plan))
            {
                report.Opacity = 0; WindowChrome.LastDarkModeResult = -1; WindowChrome.LastCaptionResult = -1;
                report.Show(); Application.DoEvents();
                Require(WindowChrome.LastDarkModeResult == 0 && WindowChrome.LastCaptionResult == 0, "dark title bar attributes were not applied: " + WindowChrome.LastDarkModeResult + "/" + WindowChrome.LastCaptionResult);
                Require((string)report.Tag == "fits" && report.ClientSize.Height < DpiMetrics.Px(report, 640) && report.ClientSize.Height >= DpiMetrics.Px(report, 260), "report not sized to its content: " + report.ClientSize + " " + report.Tag);
                var texts = AllControls(report).OfType<Control>().Select(c => c.Text).ToList();
                Require(texts.Contains("Re-check") && texts.Contains("Close"), "Re-check/Close missing");
                if (TestTier.Render) using (Bitmap image = (Bitmap)Call(form, "CaptureWindowImage", report)) image.Save(Path.Combine(root, "report-dialog-" + report.DeviceDpi + ".png"), ImageFormat.Png);
                report.Close();
            }
        }

        private static void ConflictLink(MainForm form, ReplaceChecks.Fixture f, FakeProcessProbe probe, string root)
        {
            ReplaceEngine engine = FormEngine(f);
            Load(form, f, "modB"); WaitReview(form);
            Call(form, "InstallCurrent"); WaitReview(form);
            ReplaceMod alt = engine.LoadState().Mods.Single(m => m.Name.StartsWith("Cammy Alt"));
            Load(form, f, "modA"); WaitReview(form);
            Require(Details(form).StartsWith("Cammy Outfit 2 already has '" + alt.Name + "' · overrides 1 of its 2 files; 1 stays active") && Get<Label>(form, "planDetails").ForeColor == Palette.Accent && Summary(form).StartsWith("Ready to install"), "footer conflict line: " + Details(form));
            var view = Get<ConflictView>(form, "conflictView");
            Require(view.Entries.Count >= 1 && view.Entries[0].Link == "Uninstall '" + alt.Name + "'" && view.Entries[0].LinkEnabled && view.Entries[0].Text.EndsWith("already has '" + alt.Name + "'.") && view.Entries[0].Detail.StartsWith("Enabled · installed ") && view.Entries[0].Detail.Contains("This install overrides 1 of them; the other one stays active"), "inspector conflict entry (1.0.8: headline + details): " + view.Entries[0].Text + " / " + view.Entries[0].Detail);
            Require(view.Height > 0 && Get<Panel>(form, "replacesPanel").ClientRectangle.Contains(BoundsIn(view, Get<Panel>(form, "replacesPanel"))), "conflict lines clipped");
            Render(form, Path.Combine(root, "library-conflict-" + form.DeviceDpi + ".png"));
            var beside = new ReplaceConflict { Kind = "stack", ModName = "Pose Pack", Enabled = true, Areas = new List<string> { "reframework/data" }, Text = "Also on reframework/data files" }; ReplacePlan shownPlan = Get<ReplacePlan>(form, "replacePlan"); int listed = view.Entries.Count;
            shownPlan.ConflictList.Add(beside); Call(form, "UpdateConflictView"); Require(view.Entries.Count == listed && view.Entries.All(e => !e.Text.Contains("Pose Pack")), "a mod without a shared file is listed"); shownPlan.ConflictList.Remove(beside);   // the user, 1.8
            probe.Fluffy = true; Call(form, "PollGame");
            Require(!view.Entries[0].LinkEnabled && view.Entries[0].LinkTip.Contains("Close the external mod manager"), "link not disabled while Fluffy runs");
            probe.Fluffy = false; Call(form, "PollGame");
            Require(view.Entries[0].LinkEnabled, "link not enabled again");
            var before = ReplaceChecks.Snapshot(f.Game); int forms = Application.OpenForms.Count;
            Require(view.Activate(0), "link did not run");
            WaitReview(form);
            Require(Application.OpenForms.Count == forms, "a dialog opened");
            // 1.0.1: uninstall means uninstall: no copy kept, no Undo line in the inspector or the status strip.
            Require(engine.LoadState().Find(alt.Id) == null && !engine.ListRemoved().Any(r => r.Record.Mod.Id == alt.Id) && !form.UndoAvailable, "not uninstalled for good (a copy or an Undo was kept)");
            Require(!Details(form).Contains("already has") && view.Entries.All(e => e.Link != "Undo" && !e.Text.Contains("already has")), "warning not cleared / an Undo line is shown: " + Details(form) + " / " + String.Join(" | ", view.Entries.Select(e => e.Text + " [" + e.Link + "]")));
            Require(Get<Label>(form, "statusText").Text.Contains("Uninstalled '" + alt.Name + "'"), "status line");
            // Reinstalling it from the library (the way back) gives the same game folder byte for byte.
            Load(form, f, "modB"); WaitReview(form);
            Call(form, "InstallCurrent"); WaitReview(form);
            Require(Application.OpenForms.Count == forms && engine.LoadState().Mods.Count == 1 && engine.LoadState().Mods[0].Name == alt.Name && engine.LoadState().Mods[0].Enabled, "the reinstall from the library: " + String.Join(", ", engine.LoadState().Mods.Select(m => m.Name)));
            ReplaceChecks.SameSnapshot(before, ReplaceChecks.Snapshot(f.Game), "after reinstalling from the library");
            Load(form, f, "modA"); WaitReview(form);
            Require(Details(form).Contains("already has '" + alt.Name + "'"), "warning did not come back after the reinstall");
            form.ClientSize = new Size(DpiMetrics.Px(form, 1110), DpiMetrics.Px(form, 610)); form.PerformLayout(); Application.DoEvents(); Call(form, "UpdateFooter");
            Require(view.Height >= DpiMetrics.Px(form, 14) && Get<OptionTree>(form, "componentTree").ClientSize.Height >= DpiMetrics.Px(form, 270), "1110x610: conflict lines or options squeezed: " + view.Height);
            Require(view.PreferredHeightFor(view.Width) <= view.Height && view.Entries[0].Link.Length > 0, "1110x610: the conflict text and its Uninstall link do not fit: " + view.PreferredHeightFor(view.Width) + " > " + view.Height);
            Render(form, Path.Combine(root, "library-conflict-1110x610-" + form.DeviceDpi + ".png"));
            form.ClientSize = new Size(DpiMetrics.Px(form, 1232), DpiMetrics.Px(form, 640)); Application.DoEvents();
        }

        private static void NoAutomaticRemoval(MainForm form, ReplaceChecks.Fixture f, FakeProcessProbe probe, RecordingLauncher launcher)
        {
            ReplaceEngine engine = FormEngine(f);
            int forms = Application.OpenForms.Count;
            Call(form, "InstallCurrent"); WaitReview(form);   // modA on top of Cammy Alt
            ReplaceState s = engine.LoadState();
            Require(s.Mods.Count == 2 && s.Mods.All(m => m.Enabled) && s.Mods[0].Name.StartsWith("Cammy Colors"), "install removed or disabled another mod");
            var before = ReplaceChecks.Snapshot(f.Game); var order = s.Mods.Select(m => m.Id).ToList();
            Load(form, f, "modC"); WaitReview(form);
            Require(engine.LoadState().Mods.Select(m => m.Id).SequenceEqual(order) && Application.OpenForms.Count == forms, "opening another mod changed the installed mods or opened a dialog");
            ReplaceChecks.SameSnapshot(before, ReplaceChecks.Snapshot(f.Game), "after opening another mod with other mods installed");
        }

        private static void InstalledConflicts(MainForm form, string root)
        {
            Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); WaitReview(form);
            var list = Get<ListView>(form, "installedList");
            // 1.0.1: the Has conflicts filter is gone; the game-folder rows (Installed) carry the conflict data.
            Kind(form, "Installed");
            var rows = list.Items.Cast<ListViewItem>().Select(i => i.Tag).OfType<GameModRow>().Where(r => r.Mod != null).ToList();
            Require(rows.Count == 2 && rows.All(r => r.HasConflicts), "conflicting replacement rows: " + rows.Count + " (" + String.Join(", ", rows.Select(r => r.Name + (r.HasConflicts ? " +" : " -"))) + ")");
            GameModRow alt = rows.Single(r => r.Name.StartsWith("Cammy Alt"));
            Require(alt.Stacks.Any(x => x == "Cammy Outfit 2 · 2 mods · 'Cammy Colors' wins") && alt.Conflicts == 1 && alt.Shares.Single().Other.StartsWith("Cammy Colors") && !alt.Shares.Single().ThisWins, "row conflict data: " + String.Join("; ", alt.Stacks));
            foreach (ListViewItem i in list.Items) i.Selected = ((GameModRow)i.Tag) == alt;
            Application.DoEvents(); Call(form, "ShowInstalledSelection");
            Require(Get<ChipStrip>(form, "installedChips").Chips.Any(c => c.Text == "1 shared file"), "shared-file chip");
            TextBox help = Get<TextBox>(form, "installedHelp");
            Require(help.SelectionLength == 0 && help.HideSelection, "picking a row selected text in Files and fixes: " + help.SelectionLength);
            typeof(Control).GetMethod("OnClick", PrivateInstance).Invoke(Get<ChipStrip>(form, "installedChips"), new object[] { EventArgs.Empty }); Application.DoEvents();
            // 2.4.0: the chip scrolls to the section heading and selects nothing (no blue block in the card).
            int heading = help.GetLineFromCharIndex(help.Text.IndexOf("SHARED FILES", StringComparison.Ordinal));
            Require(help.SelectionLength == 0 && form.HelpFirstVisibleLine() == heading && help.Text.Contains("• 'Cammy Colors") && help.Text.Contains("(#1, enabled) · 1 shared file · 'Cammy Colors") && help.Text.Contains(ReplaceChecks.V1), "shared-files details: selection " + help.SelectionLength + ", first line " + form.HelpFirstVisibleLine() + " (heading " + heading + ")");
            // Keyboard focus (the edit control selects everything when tabbed into) leaves nothing selected; a selection made with the mouse stays.
            Func<MouseButtons> realButtons = MainForm.PressedMouseButtons; MainForm.PressedMouseButtons = delegate { return MouseButtons.None; };   // the real desktop's mouse must not matter
            try { help.SelectAll(); typeof(Control).GetMethod("OnEnter", PrivateInstance).Invoke(help, new object[] { EventArgs.Empty }); Application.DoEvents(); } finally { MainForm.PressedMouseButtons = realButtons; }
            Require(help.SelectionLength == 0, "keyboard focus left the whole Files and fixes text selected");
            help.Select(0, 12); Require(help.SelectedText.Length == 12, "a user selection must still work for copying");
            help.Select(0, 0);
            Render(form, Path.Combine(root, "installed-conflicts-" + form.DeviceDpi + ".png"));
            Kind(form, "All");
        }

        private static void FluffyFooter(MainForm form, ReplaceChecks.Fixture f, string fluffy)
        {
            string ini = Path.Combine(fluffy, "installed.ini"); string saved = File.ReadAllText(ini);
            try
            {
                File.WriteAllText(ini, saved + "[Fluffy Cammy]\r\nModName=Fluffy Cammy\r\ninstalltype=invalidate\r\nfile=natives/stm/product/model/esf/esf009/002/esf009_002_cmd_001.user.2\r\n");
                Load(form, f, "modC"); WaitReview(form);
                // 1.0.11 (the user): its own heading and a short line; Extra outfit mode says it above the toggle before switching.
                Label lockHint = Get<Label>(form, "modeLockHint");
                Require(Summary(form) == "Replace original is off" && Details(form) == "The external mod manager has 1 mod installed · uninstall it there or use Extra outfit · View report" && !Get<FlatButton>(form, "installButton").Enabled, "Fluffy footer: " + Summary(form) + " / " + Details(form));
                Require(StartChecks.SetupRow(form) == "" && lockHint.Text == "", "Replace original strip: " + StartChecks.SetupRow(form) + " / hint " + lockHint.Text);   // 1.8: the footer and the banner say it
                // 26 Nov 2026: and a banner across the top of the page, with Why? and Migrate mods here.
                NoticeBanner managerBanner = Get<NoticeBanner>(form, "libraryManagerBanner");
                Require(managerBanner.Visible && managerBanner.Message.Text == MainForm.ManagerLockText(1) && managerBanner.Actions.Controls.Find("libraryManagerBannerMigrate", false).Single().Visible,
                    "library banner while the other mod manager has a mod: " + managerBanner.Visible + " '" + managerBanner.Message.Text + "'");
                Render(form, Path.Combine(Path.GetDirectoryName(f.Mods), "library-external-lock-replace-" + form.DeviceDpi + ".png"));
                Call(form, "SetInstallMode", InstallModes.Slot, true); WaitReview(form);
                Require(!managerBanner.Visible, "the banner stays in Extra outfit mode (only Replace original is off)");
                Require(lockHint.Text == "· Replace off: the external mod manager has 1 mod" && lockHint.ForeColor == Palette.Accent && lockHint.PreferredWidth <= lockHint.Width, "Extra outfit hint: '" + lockHint.Text + "' " + lockHint.PreferredWidth + "/" + lockHint.Width);
                Render(form, Path.Combine(Path.GetDirectoryName(f.Mods), "library-external-lock-extra-" + form.DeviceDpi + ".png"));
                Call(form, "SetInstallMode", InstallModes.Replace, true); WaitReview(form);
                // 1.0.10: REFramework the external manager installed is updated there, so the notice offers no click.
                string dll = Path.Combine(f.Game, "dinput8.dll"), dir = Path.Combine(f.Game, "reframework"); bool hadDir = Directory.Exists(dir);
                byte[] oldDll = File.Exists(dll) ? File.ReadAllBytes(dll) : null;
                try
                {
                    File.WriteAllBytes(dll, Encoding.ASCII.GetBytes("REFramework 01.01.2025")); Directory.CreateDirectory(dir);
                    Call(form, "SetInstallMode", InstallModes.Slot, true);
                    // Out of date and no Slotsloader: one button for all of it.
                    Func<string> notice = delegate { return StartChecks.SetupRow(form); };
                    Require(notice().StartsWith("[Install REFramework, Slotsloader"), "notice before the external manager lists dinput8.dll: " + notice());
                    // The external manager starts listing the same dinput8.dll (the file doesn't change): the next poll follows (PR #9 review).
                    File.WriteAllText(ini, saved + "[Fluffy REFramework]\r\nModName=Fluffy REFramework\r\ninstalltype=normal\r\nfile=dinput8.dll\r\n");
                    Call(form, "CheckToolStamp");
                    Require(notice().StartsWith("[Install Slotsloader"), "REFramework that the external manager installed is offered: " + notice());
                    File.WriteAllText(ini, saved); Call(form, "CheckToolStamp");
                    Require(notice().StartsWith("[Install REFramework, Slotsloader"), "notice after the external manager stopped listing dinput8.dll: " + notice());
                }
                finally
                {
                    if (oldDll != null) File.WriteAllBytes(dll, oldDll); else if (File.Exists(dll)) File.Delete(dll);
                    if (!hadDir && Directory.Exists(dir)) Directory.Delete(dir, true);
                }
            }
            finally { File.WriteAllText(ini, saved); }
        }

        private static GameModRow SelectGameRow(MainForm form, Func<GameModRow, bool> match)
        {
            var list = Get<ListView>(form, "installedList");
            Kind(form, "All");
            ListViewItem item = list.Items.Cast<ListViewItem>().FirstOrDefault(i => i.Tag is GameModRow && match((GameModRow)i.Tag));
            foreach (ListViewItem i in list.Items) i.Selected = i == item;
            Application.DoEvents(); Call(form, "ShowInstalledSelection");
            return item == null ? null : (GameModRow)item.Tag;
        }

        private static void FluffyLink(MainForm form, ReplaceChecks.Fixture f, string fluffy, FakeProcessProbe probe)
        {
            string ini = Path.Combine(fluffy, "installed.ini"); string saved = File.ReadAllText(ini);
            string lua = Path.Combine(f.Game, "reframework", "autorun", "ui_tool.lua");
            MainForm.FluffyAutoRefresh = true;
            try
            {
                Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                int refreshes = form.FluffyRefreshCount;
                // "Fluffy" installs a tool mod: its file, its Mods folder and its installed.ini section.
                ReplaceChecks.Put(Path.Combine(fluffy, "Mods", "UI Tool"), "reframework/autorun/ui_tool.lua", System.Text.Encoding.UTF8.GetBytes("-- ui tool"));
                Directory.CreateDirectory(Path.GetDirectoryName(lua)); File.WriteAllText(lua, "-- ui tool");
                DateTime start = DateTime.UtcNow;
                File.WriteAllText(ini, saved + "[UI Tool]\r\nModID_v1=77\r\nModName=UI Tool\r\nShortModID_v1=7\r\ninstalltype=normal\r\nfile=reframework\\autorun\\ui_tool.lua\r\n");
                GameModRow row = null;
                while (DateTime.UtcNow < start.AddSeconds(2.5) && row == null)
                {
                    Application.DoEvents(); Thread.Sleep(20);
                    if (!form.Working) row = Get<List<GameModRow>>(form, "gameRows").FirstOrDefault(r => r.Fluffy != null && r.Name == "UI Tool");
                }
                double ms = (DateTime.UtcNow - start).TotalMilliseconds;
                Require(row != null && form.FluffyRefreshCount > refreshes, "the Fluffy install did not appear by itself within 2.5 s");
                Require(ms <= 2000, "the Fluffy install appeared after " + (int)ms + " ms (expected within 2 s)");
                WaitIdle(form);
                row = SelectGameRow(form, r => r.Fluffy != null && r.Name == "UI Tool");
                // 1.0.1: the external manager's mods are uninstalled there: Uninstall is off with the reason, the library item too.
                FlatButton remove = Get<FlatButton>(form, "removeInstalledButton");
                Require(row != null && remove.Visible && !remove.Enabled && remove.AccessibleDescription == "Uninstall it in the external mod manager.", "Fluffy row Uninstall: visible " + remove.Visible + ", enabled " + remove.Enabled + ", reason " + remove.AccessibleDescription);
                var item = new ToolStripMenuItem(); Call(form, "PopulateFluffyUninstall", item, Path.Combine(fluffy, "Mods", "UI Tool"));
                Require(item.Available && !item.Enabled && item.Text == "Uninstall mod (external manager) (uninstall it there)", "library item for the Fluffy source: " + item.Text + " enabled " + item.Enabled);
                var other = new ToolStripMenuItem(); Call(form, "PopulateFluffyUninstall", other, f.Mod("modA"));
                Require(!other.Available, "a non-Fluffy source offers the Fluffy uninstall");
                Call(form, "UninstallFluffyRow", row); WaitIdle(form);
                Require(File.Exists(lua) && File.ReadAllText(ini).Contains("[UI Tool]") && Get<Label>(form, "statusText").Text == "Uninstall it in the external mod manager.", "the refused external uninstall: " + Get<Label>(form, "statusText").Text);
                Console.WriteLine("NOTE Fluffy watcher (window): the install showed after " + (int)ms + " ms");
            }
            finally { MainForm.FluffyAutoRefresh = false; probe.Fluffy = false; File.WriteAllText(ini, saved); Call(form, "RefreshInstalled", (string)null); WaitIdle(form); }
        }

        private static void DriftDialog(MainForm form, ReplaceChecks.Fixture f, string fluffy, FakeProcessProbe probe)
        {
            string ini = Path.Combine(fluffy, "installed.ini"); string saved = File.ReadAllText(ini);
            ReplaceEngine engine = FormEngine(f);
            string seen = ""; DialogResult answer = DialogResult.Cancel; int asked = 0;
            ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box) { asked++; seen = box.Caption + "|" + String.Join("|", box.DialogButtons.Select(b => b.Text)) + "|" + box.MessageText; return answer; };
            try
            {
                Call(form, "SetInstallMode", InstallModes.Replace, true);
                Load(form, f, "tool"); WaitReview(form);
                Call(form, "InstallCurrent"); WaitReview(form);
                ReplaceMod tool = engine.LoadState().Mods.Single(m => m.SourcePath == f.Mod("tool"));
                File.WriteAllText(Path.Combine(f.Game, "amd_ags_x64.dll"), FluffyLinkChecks.Proxy196);
                File.WriteAllText(ini, saved + "[Suite]\r\nModName=SF6 Mod Suite\r\ninstalltype=normal\r\nfile=amd_ags_x64.dll\r\n");
                Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                Require(Get<Label>(form, "gameBannerText").Text.StartsWith("Game files changed") && Get<Label>(form, "gameBannerText").AccessibleDescription.Contains("SF6 Mod Suite"), "the banner must name the Fluffy mod: " + Get<Label>(form, "gameBannerText").Text);
                GameModRow row = SelectGameRow(form, r => r.Mod != null && r.Mod.Id == tool.Id);
                var before = ReplaceChecks.Snapshot(f.Game);
                answer = DialogResult.Cancel;
                Get<FlatButton>(form, "removeInstalledButton").PerformClick(); WaitIdle(form);
                Require(asked == 1 && seen.StartsWith(MainForm.DriftCaption + "|Restore &original|&Keep current file|Cancel|") && seen.Contains("amd_ags_x64.dll was replaced by the external mod manager's mod 'SF6 Mod Suite'") && form.LastDriftChoice == DriftChoice.Ask, "the question: " + seen);
                Require(engine.LoadState().Find(tool.Id) != null, "Cancel uninstalled the tool mod");
                ReplaceChecks.SameSnapshot(before, ReplaceChecks.Snapshot(f.Game), "after Cancel");
                answer = DialogResult.No;   // Keep current file
                row = SelectGameRow(form, r => r.Mod != null && r.Mod.Id == tool.Id);
                Get<FlatButton>(form, "removeInstalledButton").PerformClick(); WaitIdle(form);
                ReplaceState s = engine.LoadState();
                Require(asked == 2 && form.LastDriftChoice == DriftChoice.KeepCurrent && s.Find(tool.Id) == null && s.Released.Any(r => r.Path == "amd_ags_x64.dll" && r.Original != null) && File.ReadAllText(Path.Combine(f.Game, "amd_ags_x64.dll")) == FluffyLinkChecks.Proxy196, "Keep current file from the window");
                Require(Get<Label>(form, "statusText").Text.Contains("Uninstalled"), "status: " + Get<Label>(form, "statusText").Text);
            }
            finally
            {
                ThemedMessageBox.TestResponder = null;
                File.WriteAllText(ini, saved);
                try { engine.RestoreAll(DriftChoice.RestoreOriginal); } catch (Exception ex) { Console.WriteLine("cleanup: " + ex.Message); }
                Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
            }
            Require(File.ReadAllText(Path.Combine(f.Game, "amd_ags_x64.dll")) == "genuine AMD AGS library" && engine.LoadState().Released.Count == 0, "cleanup did not restore the genuine file");
        }

        private static void DuplicateExtra(MainForm form, ReplaceChecks.Fixture f)
        {
            Call(form, "SetInstallMode", InstallModes.Slot, true);
            Load(form, f, "modB");
            Require(form.ReviewPending && Summary(form) == "", "slot mode did not review automatically (1.0.12: the footer waits for the result): " + Summary(form));
            WaitReview(form);
            Require(Get<CompositionPlan>(form, "plan") != null && Summary(form).StartsWith("Ready to install"), "slot review: " + Summary(form));
            Get<ComboBox>(form, "targetCharacter").SelectedItem = "Cammy"; Get<PaddedTextField>(form, "outfitName").Text = "Alt Extra";
            Require(Get<FlatButton>(form, "installButton").Enabled, "Install not enabled after the automatic review");
            Call(form, "InstallCurrent"); WaitReview(form);
            Load(form, f, "modB"); WaitReview(form);
            Require(Details(form).StartsWith("Already installed as 'Alt Extra' for Cammy") && Get<Label>(form, "planDetails").ForeColor == Palette.Accent, "duplicate note: " + Details(form));
        }

        private static void LoaderOffer(MainForm form, ReplaceChecks.Fixture f)
        {
            var seen = new List<string>(); DialogResult answer = DialogResult.Yes;
            string decoy = Path.Combine(f.Mods, "SF6_SlotsLoader_v9.9.zip"), tool = Path.GetFullPath(Path.Combine(f.Mods, "loader under another name.zip"));
            ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box) { seen.Add(box.Caption + "|" + box.MessageText); return answer; };
            using (var server = new LoaderChecks.LoopbackServer())
            {
                string cached = null;
                try
                {
                    // 1. The pinned bytes are in a library under another name: found by hash, nothing downloaded.
                    File.WriteAllBytes(decoy, LoaderChecks.FixtureZip("decoy 9.9"));
                    File.WriteAllBytes(tool, LoaderChecks.FixtureZip("ui library copy"));
                    LoaderRelease.Pin = LoaderChecks.Pin(File.ReadAllBytes(tool), "https://127.0.0.1:1/never-requested.zip");
                    ShowLibrary(form); Call(form, "SetInstallMode", InstallModes.Slot, true); form.LastLoaderFile = null;
                    Call(form, "OfferSlotsLoaderInstall"); WaitIdle(form);
                    LoaderFile hit = form.LastLoaderFile;
                    Require(hit != null && hit.Source == LoaderSource.Library && String.Equals(hit.Path, tool, StringComparison.OrdinalIgnoreCase), "library copy: " + (hit == null ? "none" : hit.Source + " " + hit.Path));
                    Require(seen.Count == 0, "the library copy asked: " + String.Join(" / ", seen));
                    Require(form.IsReplaceMode && String.Equals(Get<ModPackage>(form, "package").SourcePath, tool, StringComparison.OrdinalIgnoreCase), "the library copy did not open in Replace original");
                    // 2. Not in the libraries: downloaded at once (the click is the consent), verified, opened in Replace original.
                    byte[] bytes = LoaderChecks.FixtureZip("ui download");
                    server.Routes["/loader.zip"] = new LoaderChecks.LoopbackServer.Route { Body = bytes };
                    LoaderPin pin = LoaderChecks.Pin(bytes, server.Base + "/loader.zip");
                    LoaderRelease.Pin = pin; LoaderRelease.AllowLoopbackHttp = true;
                    cached = Path.Combine(LoaderRelease.DownloadDir, pin.Asset);
                    seen.Clear(); form.LastLoaderFile = null;
                    Call(form, "OfferSlotsLoaderInstall"); WaitIdle(form);
                    LoaderFile got = form.LastLoaderFile;
                    Require(seen.Count == 0, "the download asked: " + String.Join(" / ", seen));
                    Require(got != null && got.Source == LoaderSource.Download && got.Path == Path.GetFullPath(cached) && File.ReadAllBytes(cached).SequenceEqual(bytes) && !File.Exists(cached + ".part") && server.Requests == 1, "download: " + (got == null ? "none" : got.Source + " " + got.Path) + ", requests " + server.Requests);
                    Require(form.IsReplaceMode && String.Equals(Get<ModPackage>(form, "package").SourcePath, got.Path, StringComparison.OrdinalIgnoreCase), "the download did not open in Replace original");
                    WaitReview(form);
                    ReplacePlan health = Get<ReplacePlan>(form, "replacePlan");
                    Require(health != null && health.CanInstall && health.RootFiles >= 2, "the health check of the downloaded loader: " + (health == null ? "none" : health.CanInstall + ", " + health.RootFiles + " game-root files"));
                    // 3. Again: the verified copy in Data\downloads, no request, no question.
                    seen.Clear(); Call(form, "OfferSlotsLoaderInstall"); WaitIdle(form);
                    Require(form.LastLoaderFile.Source == LoaderSource.Cache && server.Requests == 1 && seen.Count == 0, "cache: " + form.LastLoaderFile.Source + " / " + String.Join(" / ", seen));
                    // 4. A failed download: one message with the reason and the release page; nothing kept.
                    File.Delete(cached); LoaderRelease.Pin = LoaderChecks.With(pin, server.Base + "/gone.zip"); form.LastLoaderFile = null;
                    Call(form, "OfferSlotsLoaderInstall"); WaitIdle(form);
                    string status = Get<Label>(form, "statusText").Text;
                    Require(form.LastLoaderFile == null && status.StartsWith("Couldn't download Slotsloader " + pin.Version + ": HTTP 404 Not Found from 127.0.0.1") && status.Contains(pin.ReleasePage + " and drop the zip on the window") && !File.Exists(cached) && !File.Exists(cached + ".part"), "failure: " + status);
                }
                finally
                {
                    ThemedMessageBox.TestResponder = null; LoaderRelease.Pin = LoaderPin.Release; LoaderRelease.AllowLoopbackHttp = false;
                    if (File.Exists(decoy)) File.Delete(decoy);
                    if (File.Exists(tool)) File.Delete(tool);
                    if (cached != null && File.Exists(cached)) File.Delete(cached);
                }
            }
        }

        private static void SlotsLoaderNotice(MainForm form, ReplaceChecks.Fixture f)
        {
            ShowLibrary(form);
            Call(form, "SetInstallMode", InstallModes.Slot, true);
            Require(StartChecks.SetupRow(form).StartsWith("[Install REFramework, Slotsloader"), "button without REFramework: " + StartChecks.SetupRow(form));
            string dll = Path.Combine(f.Game, "dinput8.dll"), dir = Path.Combine(f.Game, "reframework"); bool hadDir = Directory.Exists(dir);
            try
            {
                File.WriteAllBytes(dll, Encoding.ASCII.GetBytes("placeholder REFramework, no build date")); Directory.CreateDirectory(dir);
                Call(form, "SetInstallMode", InstallModes.Slot, true);
                Require(StartChecks.SetupRow(form).StartsWith("[Install Slotsloader"), "button without Slotsloader: " + StartChecks.SetupRow(form));
            }
            finally { File.Delete(dll); if (!hadDir && Directory.Exists(dir)) Directory.Delete(dir, true); }
        }

        private static string Sha(byte[] b) { using (var sha = System.Security.Cryptography.SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(b)).Replace("-", ""); }
        private static byte[] ReFrameworkZip(string dll)
        {
            using (var ms = new MemoryStream())
            {
                using (var zip = new System.IO.Compression.ZipArchive(ms, System.IO.Compression.ZipArchiveMode.Create, true))
                    foreach (var e in new[] { new KeyValuePair<string, string>("dinput8.dll", dll), new KeyValuePair<string, string>("reframework_revision.txt", "fixture revision") })
                        using (var w = new StreamWriter(zip.CreateEntry(e.Key).Open())) w.Write(e.Value);
                return ms.ToArray();
            }
        }
        private static void ReFrameworkFlow(MainForm form, ReplaceChecks.Fixture f)
        {
            // Reading builds.
            ReFrameworkBuild up = ReFrameworkBuild.Parse(Encoding.ASCII.GetBytes("x 961c151d2e87f2686a955a9be24d316f1362bf21 date 31.08.2026 a2cd2f0a734e68fc9bc2127a7f4a385487afb484 Upscaler v1.31.08.20261 x"));
            ReFrameworkBuild nightly = ReFrameworkBuild.Parse(Encoding.ASCII.GetBytes("d052e8fd3fd41d0a1a33394fcf6e6c19be39b1ee 11.10.2026")), old = ReFrameworkBuild.Parse(Encoding.ASCII.GetBytes("built 01.01.2025")), none = ReFrameworkBuild.Parse(Encoding.ASCII.GetBytes("no date here"));
            ReFrameworkPin supported = ReFrameworkRelease.Supported;
            var engine = new ReplaceEngine(f.Game, AppConfig.DataDir, ReplaceSettings.Load());   // the window's Data (the fixture engine keeps its own)
            Require(up.BuildDate == new DateTime(2026, 8, 31) && up.Commit == "a2cd2f0a734e68fc9bc2127a7f4a385487afb484" && up.Upscaler && !up.OlderThan(supported), "upscaler build: " + up.BuildDate + " " + up.Commit);
            Require(nightly.BuildDate == new DateTime(2026, 10, 11) && !nightly.Upscaler && !nightly.OlderThan(supported) && old.OlderThan(supported) && none.BuildDate == null && !none.OlderThan(supported), "nightly/old/unknown builds");
            Require(supported.Size == 13272178 && supported.Sha256 == "27376E1DA177DDCDE9C46B3541BDC6FA1AD54A11D0CAB9F7782EFF0481455E94" && supported.Url == "https://github.com/praydog/REFramework-nightly/releases/download/" + supported.Tag + "/REFramework.zip", "supported pin");
            // Only a plain REFramework record is updated in place; a mod bundling dinput8.dll with other files keeps its record.
            Func<string, string[], ReplaceMod> record = delegate(string id, string[] paths) { return new ReplaceMod { Id = id, Files = paths.Select(p => new ModFile { Path = p }).ToList() }; };
            ReplaceMod plainRecord = record("plain", new[] { "dinput8.dll" }), bundleRecord = record("bundle", new[] { "dinput8.dll", "reframework/autorun/helper.lua" }), other = record("other", new[] { "natives/stm/x.tex" });
            string[] plainZip = { "dinput8.dll", "reframework_revision.txt" };
            Require(ReplacePlanner.ReFrameworkUpdateTarget(new[] { other, plainRecord }, plainZip) == "plain", "a plain REFramework record is not updated in place");
            Require(ReplacePlanner.ReFrameworkUpdateTarget(new[] { bundleRecord, plainRecord }, plainZip) == null && ReplacePlanner.ReFrameworkUpdateTarget(new[] { bundleRecord }, plainZip) == null, "a bundle holding dinput8.dll would be replaced");
            Require(ReplacePlanner.ReFrameworkUpdateTarget(new[] { plainRecord }, new[] { "dinput8.dll", "reframework/plugins/x.dll" }) == null, "a bundle would replace the plain REFramework record");
            string dll = Path.Combine(f.Game, "dinput8.dll"), dir = Path.Combine(f.Game, "reframework"); bool hadDir = Directory.Exists(dir);
            Func<string> notice = delegate { Call(form, "SetInstallMode", InstallModes.Slot, true); return StartChecks.SetupRow(form); };
            // One Random for every write: a new Random() per call is seeded from the tick count, so two writes inside one
            // timer tick got the same time (and these texts the same length), and the poll saw no change.
            var dllTimes = new Random();
            Action<string> putDll = delegate(string text) { File.WriteAllBytes(dll, Encoding.ASCII.GetBytes(text)); File.SetLastWriteTimeUtc(dll, DateTime.UtcNow.AddSeconds(-dllTimes.Next(10, 100000))); };
            using (var server = new LoaderChecks.LoopbackServer())
            {
                try
                {
                    ShowLibrary(form);
                    Require(notice().StartsWith("[Install REFramework, Slotsloader"), "missing: " + notice());
                    putDll("REFramework 11.10.2026");
                    Require(notice().StartsWith("[Install Slotsloader"), "not started yet, no Slotsloader: " + notice());   // 1.8: what a click can mend comes first
                    ToolStatus fresh = ToolStatus.Detect(f.Game, engine.Fluffy());
                    Require(MainForm.ReFrameworkNotice(fresh) == "Start SF6 once so REFramework can finish setting up. Extra outfits load after that.", "not started: " + MainForm.ReFrameworkNotice(fresh));
                    Directory.CreateDirectory(dir);
                    Require(notice().StartsWith("[Install Slotsloader"), "current build: " + notice());
                    putDll("REFramework 01.01.2025");
                    Require(notice().StartsWith("[Install REFramework, Slotsloader"), "old build: " + notice());
                    // 1.0.10 (tester report): a dinput8.dll replaced outside the Manager updates the notice at the next poll.
                    putDll("REFramework 13.10.2026"); Call(form, "CheckToolStamp");
                    Require(StartChecks.SetupRow(form).StartsWith("[Install Slotsloader"), "a REFramework updated outside the Manager kept the old button: " + StartChecks.SetupRow(form));
                    putDll("REFramework 01.01.2025"); Call(form, "CheckToolStamp");
                    Require(StartChecks.SetupRow(form).StartsWith("[Install REFramework, Slotsloader"), "poll after an older build: " + StartChecks.SetupRow(form));
                    // 1.0.16 (user report): Settings → Game files follows a change seen while another page was open, and
                    // one UpdateModeUi saw first while the tab was open.
                    Label toolLines = Get<Label>(form, "settingsToolStatus"); Panel settings = Get<Panel>(form, "settingsPage");
                    Call(form, "ShowPage", settings); Call(form, "ShowSettingsTab", true); Application.DoEvents();
                    Require(toolLines.Text.StartsWith("REFramework out of date"), "Settings with an older build: " + toolLines.Text);
                    ShowLibrary(form); putDll("REFramework 13.10.2026"); Call(form, "CheckToolStamp");
                    Call(form, "ShowPage", settings); Application.DoEvents();
                    Require(!toolLines.Text.Contains("REFramework out of date") && toolLines.Text.Contains("Slotsloader not installed"), "Settings kept the old REFramework line after another page saw the change: " + toolLines.Text);
                    putDll("REFramework 01.01.2025"); Call(form, "UpdateModeUi"); Call(form, "CheckToolStamp");
                    Require(toolLines.Text.StartsWith("REFramework out of date"), "Settings missed a change UpdateModeUi saw first: " + toolLines.Text);
                    ShowLibrary(form);
                    putDll("REFramework Upscaler 01.01.2025");
                    Require(notice().StartsWith("[Install Slotsloader"), "an upscaler build was called old: " + notice());
                    // One click: the pinned nightly downloaded, verified and opened in Replace original; Install puts it in.
                    putDll("REFramework 01.01.2025"); byte[] before = File.ReadAllBytes(dll);
                    byte[] first = ReFrameworkZip("REFramework fixture build one 12.10.2026");
                    server.Routes["/refw-one.zip"] = new LoaderChecks.LoopbackServer.Route { Body = first };
                    ReFrameworkPin pin = ReFrameworkRelease.Make("nightly-09998-fixture", "09998", first.Length, Sha(first), "fixture", new DateTime(2026, 10, 12));
                    pin.Url = server.Base + "/refw-one.zip"; ReFrameworkRelease.Pin = pin; LoaderRelease.AllowLoopbackHttp = true;
                    form.LastReFrameworkFile = null; Call(form, "OfferReFrameworkInstall"); WaitIdle(form);
                    LoaderFile got = form.LastReFrameworkFile;
                    Require(got != null && got.Source == LoaderSource.Download && File.ReadAllBytes(got.Path).SequenceEqual(first) && server.Requests == 1, "download: " + (got == null ? Get<Label>(form, "statusText").Text : got.Source + " " + got.Path));
                    Require(form.IsReplaceMode && String.Equals(Get<ModPackage>(form, "package").SourcePath, got.Path, StringComparison.OrdinalIgnoreCase), "not opened in Replace original: " + Get<Label>(form, "statusText").Text);
                    WaitReview(form);
                    Call(form, "InstallCurrent"); WaitReview(form);
                    List<ReplaceMod> refw = engine.LoadState().Mods.Where(m => m.Files.Any(x => x.Path == "dinput8.dll")).ToList();
                    Require(refw.Count == 1 && Encoding.ASCII.GetString(File.ReadAllBytes(dll)).Contains("build one"), "install: " + refw.Count + " records");
                    // A newer pin updates that record in place (one REFramework record).
                    byte[] second = ReFrameworkZip("REFramework fixture build two 13.10.2026");
                    server.Routes["/refw-two.zip"] = new LoaderChecks.LoopbackServer.Route { Body = second };
                    ReFrameworkPin pin2 = ReFrameworkRelease.Make("nightly-09999-fixture", "09999", second.Length, Sha(second), "fixture", new DateTime(2026, 10, 13));
                    pin2.Url = server.Base + "/refw-two.zip"; ReFrameworkRelease.Pin = pin2;
                    Call(form, "OfferReFrameworkInstall"); WaitIdle(form); WaitReview(form);
                    Call(form, "InstallCurrent"); WaitReview(form);
                    refw = engine.LoadState().Mods.Where(m => m.Files.Any(x => x.Path == "dinput8.dll")).ToList();
                    Require(refw.Count == 1 && Encoding.ASCII.GetString(File.ReadAllBytes(dll)).Contains("build two"), "update in place: " + refw.Count + " records");
                    // Uninstall puts the earlier dinput8.dll back.
                    string removed; engine.Uninstall(refw[0].Id, false, out removed);
                    Require(File.ReadAllBytes(dll).SequenceEqual(before), "uninstall did not restore the earlier dinput8.dll");
                }
                finally
                {
                    ReFrameworkRelease.Pin = ReFrameworkRelease.Supported; LoaderRelease.AllowLoopbackHttp = false;
                    foreach (ReplaceMod m in engine.LoadState().Mods.Where(m => m.Files.Any(x => x.Path == "dinput8.dll")).ToList()) { string removed; try { engine.Uninstall(m.Id, false, out removed); } catch (IOException) { } }
                    if (File.Exists(dll)) File.Delete(dll);
                    if (!hadDir && Directory.Exists(dir)) Directory.Delete(dir, true);
                }
            }
        }

        // 28 Dec 2026 (TextureLinks.cs)
        private static void SwapWithoutPack(MainForm form, ReplaceChecks.Fixture f)
        {
            const string M = "natives/stm/product/model/esf/esf001/001/01/esf001_001_01", T = "Product/Model/esf/esf028/C01/01/esf028_000_01_Body_ALBD.tex", Own = "Product/Model/esf/esf028/000/01/esf028_000_01_Body_ALBD.tex";
            string suffix = "." + GameReference.Tables(f.Game).TexVersion, own = "natives/stm/" + Own.ToLowerInvariant() + suffix; Func<string, byte[]> text = System.Text.Encoding.UTF8.GetBytes;
            ReplaceChecks.Put(f.Mods, "swap/modinfo.ini", text("name=Mai swap to Ryu\r\n")); ReplaceChecks.Put(f.Mods, "swap/" + M + ".mesh.230110883", FitNoteChecks.Mesh("Body")); ReplaceChecks.Put(f.Mods, "swap/" + M + "_v00.mdf2.31", FitNoteChecks.Mdf("Body=" + T));
            ReplaceChecks.Put(f.Mods, "swapbase/modinfo.ini", text("name=!BASE: Mai C1 ORIGINAL TEXTURE FILES\r\n")); ReplaceChecks.Put(f.Mods, "swapbase/natives/stm/" + T + suffix, ReplaceChecks.Tex(128));
            ReplaceChecks.Put(f.Game, own, ReplaceChecks.Tex(128));   // the game's own texture
            var engine = new ReplaceEngine(f.Game, AppConfig.DataDir, ReplaceSettings.Load());
            Func<Control, string> allText = null; allText = c => c.Text + "\n" + String.Concat(c.Controls.Cast<Control>().Select(allText));
            Action open = delegate { ShowLibrary(form); Call(form, "LoadPackage", new LibraryEntry { SourcePath = f.Mod("swap"), Name = "swap" }); WaitIdle(form); };
            Func<string> link = () => Mdf2File.Links(File.ReadAllBytes(Path.Combine(f.Game, (M + "_v00.mdf2.31").Replace('/', '\\')))).Single().Path; Func<ReplaceMod> record = () => engine.LoadState().Mods.Single(m => ReplacePlanner.SameSource(m.SourcePath, f.Mod("swap")));
            Action install = delegate { Call(form, "InstallReplacement"); WaitIdle(form); Application.DoEvents(); };
            string dll = Path.Combine(f.Game, OutfitLinks.LoaderDll), real = Path.Combine(f.Game, "amd_ags_x64_real.dll"); byte[] was = File.ReadAllBytes(dll); bool hadReal = File.Exists(real);
            try
            {
                Call(form, "SetInstallMode", InstallModes.Slot, true); open(); Label details = Get<Label>(form, "planDetails");
                Require(Get<CompositionPlan>(form, "plan").CanInstall && details.Text == "Textures missing · see Report" && Get<FlatButton>(form, "installButton").Enabled, "extra outfit, an older Slotsloader: " + details.Text);
                File.WriteAllText(dll, "a loader with " + OutfitEffects.FillsMark + " in it"); if (!hadReal) File.WriteAllText(real, "x");
                open(); Require(!details.Text.Contains("missing"), "extra outfit, a Slotsloader that fills textures in: " + details.Text);
                File.WriteAllBytes(dll, was); if (!hadReal) File.Delete(real);
                Call(form, "SetInstallMode", InstallModes.Replace, true); WaitIdle(form); ReplacePlan plan = Get<ReplacePlan>(form, "replacePlan");
                Require(plan.CanInstall && plan.Fixed == 1 && !details.Text.Contains("missing") && details.Text.Contains("1 auto-fixed"), "Replace original without the pack: " + details.Text);
                using (var report = (Form)Call(form, "CreateHealthReport", plan)) Require(allText(report).Contains("1 link of the mod's materials led nowhere (its texture pack isn't installed): it uses the game's own file now."), "the Report: " + allText(report));
                install(); Require(link() == Own && !engine.CheckInstalledFiles(record().Id).Any(i => i.Level == "warn"), "installed without the pack: " + link());
                // The pack: the swap's own link stays, now and after a check from the cache
                ModPackage pack = PackageReader.Load(f.Mod("swapbase"), ""); ReplacePlan prepared; string packId = ReplacePlanner.PrepareAndInstall(Composer.Plan(pack, Composer.DefaultSelection(pack, true), true), "", engine, pack.Name, false, null, out prepared).Id;
                open(); plan = Get<ReplacePlan>(form, "replacePlan"); Require(plan.Fixed == 0, "with the pack nothing is repaired: " + details.Text);
                install(); Require(link() == T && !engine.CheckInstalledFiles(record().Id).Any(i => i.Level == "warn"), "installed with the pack: " + link());
                engine.Uninstall(packId); Require(engine.CheckInstalledFiles(record().Id).Count(i => i.Level == "warn" && i.Text.EndsWith("Install the mod again: it uses the game's own textures then.")) == 1, "the pack is gone: " + String.Join(" | ", engine.CheckInstalledFiles(record().Id).Select(i => i.Text)));
                open(); install(); Require(link() == Own && !engine.CheckInstalledFiles(record().Id).Any(i => i.Level == "warn"), "installed again: " + link());
                // Another installed mod replaced the texture the swap now uses: said in the footer and the Report, Install stays available; not once that mod is gone, nor with the pack
                ReplaceChecks.Put(f.Mods, "goth/modinfo.ini", text("name=Mai Goth\r\n")); ReplaceChecks.Put(f.Mods, "goth/" + own, ReplaceChecks.Tex(256));
                ModPackage goth = PackageReader.Load(f.Mod("goth"), ""); string gothId = ReplacePlanner.PrepareAndInstall(Composer.Plan(goth, Composer.DefaultSelection(goth, true), true), "", engine, goth.Name, false, null, out prepared).Id;
                const string Said = "This swap uses Mai Outfit 1's textures, which 'Mai Goth' has replaced. Install the Mai C1 texture pack first to keep the original look.";
                open(); plan = Get<ReplacePlan>(form, "replacePlan"); Require(plan.CanInstall && Get<FlatButton>(form, "installButton").Enabled && plan.Items.Count(i => i.Level == "warn" && i.Text == Said) == 1 && details.Text == "Another mod replaced textures it uses · View report", "replaced by another mod: " + details.Text + " | " + String.Join(" | ", plan.Items.Where(i => i.Level == "warn").Select(i => i.Text)));
                using (var report = (Form)Call(form, "CreateHealthReport", plan)) Require(allText(report).Contains(Said), "the Report names the mod and the pack: " + allText(report));
                install(); Require(link() == Own && !record().Notes.Any(TextureLinks.IsNote), "installed with the warning: " + link() + " " + String.Join(" | ", record().Notes));
                packId = ReplacePlanner.PrepareAndInstall(Composer.Plan(pack, Composer.DefaultSelection(pack, true), true), "", engine, pack.Name, false, null, out prepared).Id; open(); Require(!Get<ReplacePlan>(form, "replacePlan").Items.Any(i => TextureLinks.IsNote(i.Text)), "warned with the pack installed: " + details.Text);
                engine.Uninstall(packId); engine.SetEnabled(gothId, false); open(); Require(!Get<ReplacePlan>(form, "replacePlan").Items.Any(i => TextureLinks.IsNote(i.Text)), "warned about a mod that is switched off: " + details.Text);
                engine.Uninstall(gothId);
            }
            finally { File.WriteAllBytes(dll, was); if (!hadReal && File.Exists(real)) File.Delete(real); engine.RestoreAll(); File.Delete(Path.Combine(f.Game, own.Replace('/', '\\'))); Call(form, "SetInstallMode", InstallModes.Replace, true); ShowLibrary(form); WaitIdle(form); }
        }

        private static void FitNote(MainForm form, ReplaceChecks.Fixture f)
        {
            Func<Control, string> allText = null; allText = c => c.Text + "\n" + String.Concat(c.Controls.Cast<Control>().Select(allText));
            try
            {
                FitNoteChecks.Window(f, () => Get<Label>(form, "planDetails").Text,
                    delegate { using (var report = (Form)(form.IsReplaceMode ? Call(form, "CreateHealthReport", Get<ReplacePlan>(form, "replacePlan")) : Call(form, "CreateOutfitHealthReport", new object[] { null }))) return allText(report); },
                    delegate(bool replace) { Call(form, "SetInstallMode", replace ? InstallModes.Replace : InstallModes.Slot, true); ShowLibrary(form); Call(form, "LoadPackage", new LibraryEntry { SourcePath = f.Mod("fit"), Name = "fit" }); WaitIdle(form); },
                    () => Get<FlatButton>(form, "installButton").Enabled);
            }
            finally { Call(form, "SetInstallMode", InstallModes.Replace, true); ShowLibrary(form); WaitIdle(form); }
        }

        private static void UninstallDependencies(MainForm form, ReplaceChecks.Fixture f)
        {
            ReplaceChecks.PutDependencies(f);
            var engine = new ReplaceEngine(f.Game, AppConfig.DataDir, ReplaceSettings.Load());
            Func<string, ReplaceMod> put = delegate(string mod)
            {
                ModPackage package = PackageReader.Load(f.Mod(mod), ""); ReplacePlan plan;
                return ReplacePlanner.PrepareAndInstall(Composer.Plan(package, Composer.DefaultSelection(package, true), true), "", engine, package.Name, false, null, out plan);
            };
            FlatButton uninstall = Get<FlatButton>(form, "uninstallToolsButton"), all = Get<FlatButton>(form, "installAllToolsButton"), single = Get<FlatButton>(form, "installSlotsLoaderButton");
            Action settings = delegate { Call(form, "ShowPage", Get<Panel>(form, "settingsPage")); Call(form, "ShowSettingsTab", true); Call(form, "LoadReplaceSettingsFields"); Application.DoEvents(); };
            Size before = form.ClientSize; int asked = 0; var responder = ThemedMessageBox.TestResponder;
            try
            {
                settings();
                Require(!uninstall.Visible, "shown with nothing to uninstall");
                put("refw"); ReplaceMod loader = put("tool"), core = put("core");
                form.ClientSize = new Size(DpiMetrics.Px(form, 1110), DpiMetrics.Px(form, 610)); settings();
                var shown = uninstall.Parent.Controls.Cast<Control>().Where(c => c.Visible).ToList();
                Require(uninstall.Visible && uninstall.Enabled && shown.All(c => c.Right <= uninstall.Parent.ClientSize.Width) && uninstall.Width >= TextRenderer.MeasureText(uninstall.Text, uninstall.Font).Width, "the button at 1110 wide: " + uninstall.Bounds + " in " + uninstall.Parent.ClientSize + ", beside " + String.Join(", ", shown.Select(c => c.Text)));
                if (TestTier.Render) Render(form, Path.Combine(Path.GetDirectoryName(f.Game), "settings-uninstall-dependencies.png"));
                string cli = ReplaceChecks.Cli("uninstall-tools", "--game", f.Game);
                Require(cli.StartsWith("1\n") && cli.Contains("To uninstall: Slotsloader and Native Core. REFramework stays.") && engine.LoadState().Mods.Count == 3, "the command without --yes: " + cli);
                ThemedMessageBox.TestResponder = delegate { asked++; return DialogResult.Cancel; };
                Call(form, "UninstallDependencies"); WaitIdle(form); string status = Get<Label>(form, "statusText").Text; settings();
                ReplaceState s = engine.LoadState();
                Require(asked == 0 && s.Mods.Count == 1 && s.Mods[0].Files.Any(x => x.Path == "dinput8.dll") && File.Exists(Path.Combine(f.Game, "dinput8.dll")) && !File.Exists(Path.Combine(f.Game, LoaderFlags.CorePlugin.Replace('/', '\\'))), "after the click: " + String.Join(", ", s.Mods.Select(m => m.Name)) + ", asked " + asked);
                Require(status.StartsWith("✓ Uninstalled Slotsloader and Native Core.") && status.Contains("Your extra outfits stay in costume_mods"), "status: " + status);
                Require(!uninstall.Visible && all.Visible && !single.Visible, "Install dependencies must take its place");
                put("core");
                cli = ReplaceChecks.Cli("uninstall-tools", "--game", f.Game, "--yes");
                Require(cli.StartsWith("0\n") && cli.Contains("Uninstalled Native Core.") && engine.LoadState().Mods.Count == 1 && ReplaceChecks.Cli("uninstall-tools", "--game", f.Game, "--yes").Contains("has no Slotsloader or Native Core installed"), "the command with --yes: " + cli);
            }
            finally
            {
                ThemedMessageBox.TestResponder = responder; engine.RestoreAll(); form.ClientSize = before; ShowLibrary(form); Call(form, "UpdateModeUi"); WaitIdle(form);
            }
        }
    }
}
