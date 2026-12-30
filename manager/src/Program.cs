using System;
using System.IO;
using System.Runtime;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    internal static class Program
    {
        internal static bool Headless;

        [STAThread]
        private static int Main(string[] args)
        {
            int code = 1;
            Headless = args.Length > 0 && args[0].StartsWith("--") && args[0] != "--open";
            try
            {
                // The probe catches setup failures in its JSON report without creating Data.
                if (!(args.Length == 2 && args[0] == "--linux-runtime-probe")) LinuxRendering.Initialize();
                code = Run(args); Environment.ExitCode = code; return code;
            }
            catch (Exception error) { ShowError(error); return 1; }
            finally { LinuxPlatform.Shutdown(code); }
        }

        private static int Run(string[] args)
        {
            try
            {
                if (args.Length == 2 && args[0] == "--linux-runtime-probe") { Headless = true; return LinuxPlatform.RuntimeProbe(args[1]); }
#if CHECKS
                // The Linux checks are check sources too (build.ps1 -Checks); the released exe answers them with exit code 2 below.
                if (args.Length == 2 && args[0] == "--linux-check") { Headless = true; return LinuxPlatformChecks.Run(args[1]); }
                if (args.Length == 2 && args[0] == "--linux-ui-check")
                {
                    Headless = true; UiFonts.Initialize(); Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false);
                    return LinuxControlChecks.Run(args[1]);
                }
#endif
                LinuxPlatform.Initialize();
                UiFonts.Initialize();
                if (LinuxPlatform.IsLinux) RecycleBin.Current = new LinuxRecycleBin();
                if (args.Length == 1 && args[0].TrimStart('-') == "update-rollback" && Console.OpenStandardOutput() == Stream.Null) return ShowRollback();
                if (args.Length > 0 && CommandLine.Handles(args[0])) { Headless = true; Environment.ExitCode = CommandLine.Run(args); return Environment.ExitCode; }
                Headless = args.Length > 0 && args[0].StartsWith("--") && args[0] != "--open";
                // 1.0.1: the checks never use the real Recycle Bin (uninstall recycles source-less mods); --delete-check has its own stub.
#if CHECKS
                if (Headless && args[0] != "--delete-check") RecycleBin.Current = new CheckRecycleBin();
                if (args.Length == 2 && args[0] == "--root-option-audit") return RootOptionChoices.Audit(args[1]);
                if (args.Length == 2 && args[0] == "--install-speed-check") return InstallSpeedChecks.Run(args[1]);
                if (args.Length == 3 && args[0] == "--install-speed-check" && args[2] == "large") return InstallSpeedChecks.Run(args[1], true);
#else
                // 1.0.28: the released exe holds no checks and no screenshot mode (build.ps1 leaves the check sources
                // out; build.ps1 -Checks builds the exe test.ps1 runs). Such an argument ends here instead of opening the window.
                if (Headless && (args[0].EndsWith("-check") || args[0].StartsWith("--self-test") || args[0].StartsWith("--screenshot") || args[0] == "--make-replace-fixture" || args[0] == "--root-option-audit"))
                {
                    Console.Error.WriteLine("This build has no checks or screenshot mode: build with build.ps1 -Checks (test.ps1 does).");
                    return 2;
                }
#endif
                // 1.0.11: start-up code compiles on spare cores from a profile of the earlier starts (Data\startup.jitprofile,
                // rewritten by .NET as the app runs). Building the window took about 40% less time in tests.
                if (!Headless)
                {
                    OutfitLinks.FirstStart();   // before anything is written to Data
                    try { Directory.CreateDirectory(AppConfig.DataDir); ProfileOptimization.SetProfileRoot(AppConfig.DataDir); ProfileOptimization.StartProfile("startup.jitprofile"); }
                    catch (Exception profileError) { Log(profileError); }
                }
                StartTimes.Mark("main");
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
                Application.ThreadException += delegate(object sender, ThreadExceptionEventArgs e) { ShowError(e.Exception); };
                AppDomain.CurrentDomain.UnhandledException += delegate(object sender, UnhandledExceptionEventArgs e) { Log(e.ExceptionObject as Exception); };
#if CHECKS
                if ((args.Length == 2 || args.Length == 3) && args[0] == "--linux-visual-check")
                    return LinuxVisualChecks.Run(args[1], args.Length == 3 && args[2] == "external");
                if (args.Length > 0 && args[0] == "--self-test")
                {
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--self-test requires a workspace test directory.");
                    // A third argument `generated` runs the generated-fixture tests (group backend); without it only the
                    // real-archive tests run (group real-backend, which reads tests.local.json).
                    if (args.Length > 2 && args[2] != "generated") throw new ArgumentException("--self-test takes `generated` or nothing after the directory.");
                    return IntegrationTests.Run(args[1], args.Length > 2);
                }
#if ASSISTANT
                if (args.Length > 0 && args[0] == "--assistant-check")
                {
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--assistant-check requires a fixture output directory.");
                    return AssistantChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--assistant-ui-check")
                {
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--assistant-ui-check requires a fixture output directory.");
                    return AssistantUiChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--assistant-live-check")
                {
                    // Opt-in only: sends real requests with ANTHROPIC_API_KEY from this process's environment.
                    Headless = true;
                    if (args.Length < 3) throw new ArgumentException("--assistant-live-check requires a fixture output directory and a step (connect or full).");
                    return AssistantLiveCheck.Run(args[1], args[2], args.Length > 3 ? args[3] : null);
                }
#endif
                if (args.Length > 0 && args[0] == "--replace-check")
                {
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--replace-check requires a fixture output directory.");
                    return ReplaceChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--make-replace-fixture")
                {
                    // Screenshots: a generated game (synthetic PAKs), fixture mods and a fixture Fluffy instance in a NEW folder.
                    Headless = true;
                    if (args.Length < 2 || Directory.Exists(args[1])) throw new ArgumentException("--make-replace-fixture requires a new directory.");
                    ReplaceChecks.Fixture fixture = ReplaceChecks.Create(Path.GetFullPath(args[1]), false, ReplaceMethods.Pak);
                    string fluffy = Path.Combine(Path.GetFullPath(args[1]), "Fluffy", "Games", "SF6"); Directory.CreateDirectory(Path.Combine(fluffy, "Mods"));
                    File.WriteAllText(Path.Combine(fluffy, "installed.ini"), "[Fluffy Tool]\r\nModName=Fluffy Tool\r\ninstalltype=invalidate\r\nfile=reframework/autorun/fluffy_tool.lua\r\n");
                    Console.WriteLine(fixture.Game); Console.WriteLine(fixture.Mods); Console.WriteLine(Path.Combine(fluffy, "Mods"));
                    return 0;
                }
                if (args.Length > 0 && args[0] == "--replace-ui-check")
                {
                    if (args.Length < 2) throw new ArgumentException("--replace-ui-check requires a fixture output directory.");
                    return ReplaceUiChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--replace-real-check")
                {
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--replace-real-check requires an output directory.");
                    return ReplaceRealChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--self-test-extra")
                {
                    if (args.Length < 2) throw new ArgumentException("--self-test-extra requires a fixture output directory.");
                    return ExtraRegressionChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--set-check")
                {
                    if (args.Length < 2) throw new ArgumentException("--set-check requires a fixture output directory.");
                    return OutfitSetChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--set-ui-check")
                {
                    if (args.Length < 2) throw new ArgumentException("--set-ui-check requires a fixture output directory.");
                    return InstalledSetUiChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--layout-check")
                {
                    Headless = true;
                    return LayoutChecks.Run(args.Length > 1 ? args[1] : null);
                }
                if (args.Length > 0 && args[0] == "--tab-timing-check")
                {
                    // Read-only on a real game folder: page and Settings tab switches timed in a hidden window.
                    Headless = true;
                    if (args.Length < 3) throw new ArgumentException("--tab-timing-check requires an output directory and the game folder.");
                    return TabTimingChecks.Run(args[1], args[2]);
                }
                if (args.Length > 0 && args[0] == "--polish-check")
                {
                    if (args.Length < 2) throw new ArgumentException("--polish-check requires a fixture output directory.");
                    return PolishChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--filter-check")
                {
                    // 2.3.0 Filters panel: decoders, portraits, categories, filters and the panel in hidden windows.
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--filter-check requires a fixture output directory.");
                    return FilterChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--updates-check")
                {
                    // 2.4.0 update check, toasts, loader update in place and Manager self-update (loopback server, temp app copy).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--updates-check requires a new output directory.");
                    return UpdateChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--loader-check")
                {
                    // 2.3.1 pinned SlotsLoader fetch against a loopback server (no real network).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--loader-check requires a new output directory.");
                    return LoaderChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--loader-real-check")
                {
                    // Read-only on the real libraries; one anonymous GET of the pinned URL is recorded.
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--loader-real-check requires an output directory.");
                    return LoaderChecks.RunReal(args[1], AppDomain.CurrentDomain.BaseDirectory);
                }
                if (args.Length > 0 && args[0] == "--filter-real-check")
                {
                    // Read-only: real game portraits/stage names and the real libraries' categories.
                    Headless = true;
                    if (args.Length < 3) throw new ArgumentException("--filter-real-check requires an output directory and the game folder.");
                    return FilterRealChecks.Run(args[1], args[2]);
                }
                if (args.Length > 0 && args[0] == "--delete-check")
                {
                    // 2.4.1 library Delete on generated fixtures with a stub Recycle Bin (hidden window).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--delete-check requires a fixture output directory.");
                    return LibraryDeleteChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--convert-check")
                {
                    // 1.0.20 Convert RAR and 7Z to ZIP on generated 7Z fixtures, with a stub Recycle Bin (hidden window).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--convert-check requires a fixture output directory.");
                    return ConvertChecks.Run(args[1]);
                }
                if (args.Length > 0 && (args[0] == "--music-check" || args[0] == "--music-real-check"))
                {
                    // 30 Dec 2026: the songs of stage mods (hidden window, no sound).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException(args[0] + " requires a fixture output directory.");
                    return MusicChecks.Run(args[1], args[0] == "--music-real-check");
                }
                if (args.Length > 0 && args[0] == "--material-check")
                {
                    // 7 Dec 2026: the outdated-material repair on generated material files (hidden window).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--material-check requires a fixture output directory.");
                    return MaterialChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--material-real-check")
                {
                    // Read-only: every listed game material round trips and the repair changes none of them.
                    Headless = true;
                    if (args.Length < 3) throw new ArgumentException("--material-real-check requires an output directory and the game folder.");
                    return MaterialChecks.RunReal(args[1], args[2]);
                }
                if (args.Length > 0 && args[0] == "--convert-real-check")
                {
                    // Read-only for the real archive: a copy of a real RAR is converted inside the output directory.
                    Headless = true;
                    if (args.Length < 3) throw new ArgumentException("--convert-real-check requires an output directory and a RAR.");
                    return ConvertChecks.RunReal(args[1], args[2]);
                }
                if (args.Length > 0 && args[0] == "--lang-check")
                {
                    // 1.3: built-in translations, Help structure, translation kits (LangChecks.cs).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--lang-check requires an output directory.");
                    return LangChecks.Run(args[1], args.Length > 2 ? args[2] : null);
                }
                if (args.Length > 0 && args[0] == "--wording-check")
                {
                    // 2.5.1: no user-visible text names another product (literals, CLI, Assistant, window).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--wording-check requires a fixture output directory.");
                    return WordingChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--queue-check")
                {
                    // 1.0.6 search, display names, queue, Add to outfit (hidden window on generated fixtures).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--queue-check requires a fixture output directory.");
                    return QueueChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--links-check")
                {
                    // 25 Dec 2026: outfits whose big textures are kept once (OutfitLinks.cs), on a generated game (hidden window).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--links-check requires a fixture output directory.");
                    return OutfitLinkChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--suite-check")
                {
                    // 25 Dec 2026: the SF6 Mod Suite's all-in-one as options (ModSuite.cs), on generated games (hidden window).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--suite-check requires a fixture output directory.");
                    return ModSuiteChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--slots-check")
                {
                    // 2.5.0 several variants of one mod as extra slots: suggested names, hint, Reset options, Installed grouping (hidden window).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--slots-check requires a fixture output directory.");
                    return SlotChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--variants-check")
                {
                    // 2.5.0 variant on/off for dropped archives: choices file, listing, CLI, Assistant and the Installed page (hidden window).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--variants-check requires a fixture output directory.");
                    return VariantChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--history-check")
                {
                    // 2.4.1 install/usage history on generated fixtures (hidden windows).
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--history-check requires a fixture output directory.");
                    return HistoryChecks.Run(args[1]);
                }
                if (args.Length > 0 && args[0] == "--history-real-check")
                {
                    // Read-only: the user's SlotsLoader log (nothing is written to the game folder).
                    Headless = true;
                    if (args.Length < 3) throw new ArgumentException("--history-real-check requires an output directory and the game folder.");
                    return HistoryChecks.RunReal(args[1], args[2]);
                }
                if (args.Length > 0 && args[0] == "--field-check")
                {
                    if (args.Length < 2) throw new ArgumentException("--field-check requires a fixture output directory.");
                    return TextFieldChecks.Run(args[1]);
                }
#endif
                AppConfig config = AppConfig.Load();
                OutfitLinks.Settle(config.GameRoot);
                MainForm main = new MainForm(config);
                if (args.Length > 1 && args[0] == "--open") main.ConfigureOpeningSource(args[1]);
#if CHECKS
                if (args.Length > 0 && (args[0] == "--screenshot" || args[0] == "--screenshot-available"))
                {
                    Headless = true;
                    if (args.Length < 2) throw new ArgumentException("--screenshot requires an output PNG path.");
                    main.ConfigureScreenshot(args[1], args.Length > 2 ? args[2] : null, args.Length > 3 ? args[3] : null, args[0] == "--screenshot-available");
                }
#endif
                Application.Run(main);
                return Environment.ExitCode;
            }
            catch (Exception e)
            {
                ShowError(e);
                return 1;
            }
        }

        internal static void Log(Exception exception)
        {
            if (exception == null) return;
            try
            {
                Directory.CreateDirectory(AppConfig.DataDir);
                File.AppendAllText(Path.Combine(AppConfig.DataDir, "log.txt"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + Environment.NewLine + exception + Environment.NewLine + Environment.NewLine);
            }
            catch { }
        }

        // One diagnostic line in Data\log.txt (2.2.0: dialog metrics).
        internal static void LogLine(string text)
        {
            try
            {
                Directory.CreateDirectory(AppConfig.DataDir);
                File.AppendAllText(Path.Combine(AppConfig.DataDir, "log.txt"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + " " + text + Environment.NewLine);
            }
            catch { }
        }

        // 26 Dec 2026: the Help has people run it in PowerShell, where a windowed program's text goes nowhere: a refusal (textures
        // that can't be put back) must be seen, and so must the end, which can take a while.
        private static int ShowRollback()
        {
            string done;
            try { done = AppUpdater.RollbackCommand(); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; ShowError(ex); return 1; }
            LogLine("update-rollback: " + done);
            ThemedMessageBox.Show(done, "Slotsloader Manager", MessageBoxButtons.OK, MessageBoxIcon.Information);
            return 0;
        }
        internal static void ShowError(Exception exception)
        {
            Log(exception);
            Environment.ExitCode = 1;
            if (!Headless)
            {
                if (LinuxPlatform.IsWine && !UiFonts.Ready) MessageBox.Show(exception.Message, "Slotsloader Manager", MessageBoxButtons.OK, MessageBoxIcon.Error);
                else ThemedMessageBox.Show(exception.Message, "Slotsloader Manager", MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
        }
    }
}
