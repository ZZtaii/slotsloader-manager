using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 3 Dec 2026 (the user: "on first start, as i tab between menus its not smooth and theres delay"). Read-only on a real
    // game folder (no libraries): the main window, hidden, switches pages and Settings tabs twice; each switch is timed
    // with its painting, and the Settings parts that read the disk are timed on their own.
    internal static class TabTimingChecks
    {
        private const BindingFlags Any = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;

        internal static int Run(string output, string gameRoot)
        {
            Directory.CreateDirectory(output);
            var lines = new List<string>();
            MainForm.GameReadOnly = true;   // 19 Dec 2026: run against the real game, so its refresh writes nothing there
            bool previousAutoInstall = WindowsFormsSynchronizationContext.AutoInstall;
            WindowsFormsSynchronizationContext.AutoInstall = false;
            try
            {
                var clock = Stopwatch.StartNew();
                using (var form = new MainForm(new AppConfig { GameRoot = gameRoot, Libraries = new List<string>(), SevenZipPath = @"C:\Program Files\7-Zip\7z.exe" }))
                {
                    lines.Add("window built: " + clock.ElapsedMilliseconds + " ms");
                    typeof(MainForm).GetField("firstLoad", Any).SetValue(form, false);
                    form.ShowInTaskbar = false; form.Opacity = 0; form.Show();
                    form.ClientSize = new Size(Math.Min(DpiMetrics.Px(form, 1460), Screen.PrimaryScreen.WorkingArea.Width), Math.Min(DpiMetrics.Px(form, 920), Screen.PrimaryScreen.WorkingArea.Height));
                    Application.DoEvents();
                    lines.Add("shown at " + form.DeviceDpi + " DPI: " + clock.ElapsedMilliseconds + " ms");
                    // as the app does: the Settings tabs read the disk on a worker thread
                    MainForm.BackgroundTabLoads = true;
                    Func<string, object> field = n => typeof(MainForm).GetField(n, Any).GetValue(form);
                    Action<string, object[]> call = (n, a) => typeof(MainForm).GetMethod(n, Any).Invoke(form, a);
                    Action<string, Action> time = delegate(string what, Action act)
                    {
                        clock.Restart(); act(); form.Refresh(); Application.DoEvents();
                        lines.Add(what + ": " + clock.ElapsedMilliseconds + " ms");
                    };
                    for (int round = 1; round <= 2; round++)
                    {
                        lines.Add("-- round " + round);
                        time("page Installed", () => call("ShowPage", new[] { field("installedPage") }));
                        time("page Settings", () => call("ShowPage", new[] { field("settingsPage") }));
                        time("tab Files & replacements", () => call("ShowSettingsTab", new object[] { true }));
                        time("tab Slotsloader", () => call("ShowLoaderTab", null));
                        time("tab About", () => call("ShowAboutTab", null));
                        time("tab General", () => call("ShowSettingsTab", new object[] { false }));
                        time("page Mod library", () => call("ShowPage", new[] { field("libraryPage") }));
                        time("  LoadReplaceSettingsFields alone", () => call("LoadReplaceSettingsFields", null));
                        time("  LoadUpdateFields alone", () => call("LoadUpdateFields", null));
                        time("  LoadLoaderFlagFields alone", () => call("LoadLoaderFlagFields", null));
                    }
                    // pictures of the pages after the switches (the user, 3 Dec 2026: the warm-up broke layouts)
                    Action<string> shot = delegate(string name)
                    {
                        Application.DoEvents(); System.Threading.Thread.Sleep(300); Application.DoEvents(); form.Refresh();
                        using (var bitmap = new Bitmap(form.Width, form.Height)) { form.DrawToBitmap(bitmap, new Rectangle(0, 0, form.Width, form.Height)); bitmap.Save(Path.Combine(output, name + ".png")); }
                    };
                    call("ShowPage", new[] { field("settingsPage") }); call("ShowLoaderTab", null); shot("settings-slotsloader");
                    call("ShowSettingsTab", new object[] { true }); shot("settings-files");
                    call("ShowPage", new[] { field("installedPage") }); shot("installed");
                    lines.Add("-- the reads of Files & replacements, one by one");
                    var engine = (ReplaceEngine)typeof(MainForm).GetMethod("Engine", Any).Invoke(form, null);
                    ReplaceState state = null; FluffyInstalls fluffy = null; ToolStatus tools = null; string detail;
                    Action<string, Action> part = delegate(string what, Action act) { clock.Restart(); act(); lines.Add("  " + what + ": " + clock.ElapsedMilliseconds + " ms"); };
                    part("LoadState", () => state = engine.LoadState());
                    part("LooseLoader.State", () => LooseLoader.State(gameRoot, out detail));
                    part("Fluffy()", () => fluffy = engine.Fluffy());
                    part("ToolStatus.Detect", () => tools = ToolStatus.Detect(gameRoot, fluffy));
                    part("GameSetup.Needs", () => GameSetup.Needs(tools, state, fluffy, UpdateCheck.CoreInstallPin(UpdateSettings.Load())));
                    part("GamePaks.Cached", () => GamePaks.Cached(Path.Combine(gameRoot, "re_chunk_000.pak")).CountZeroed());
                    part("InstalledStoreBytes", () => MainForm.InstalledStoreBytes(engine.StoreRoot(state)));
                    part("ListRemoved", () => engine.ListRemoved());
                    part("PresetFiles", () => FluffyPresets.PresetFiles(fluffy.Roots));
                    part("LoaderFlags.Load + OthersSee", () => { LoaderFlags.Load(AppConfig.DataDir); LoaderFlags.OthersSee(gameRoot, AppConfig.DataDir); });
                    form.Close();
                }
            }
            catch (Exception ex) { lines.Add("FAIL: " + ex); }
            finally { WindowsFormsSynchronizationContext.AutoInstall = previousAutoInstall; }
            File.WriteAllLines(Path.Combine(output, "tab-timing.txt"), lines);
            foreach (string l in lines) Console.WriteLine(l);
            return lines.Exists(l => l.StartsWith("FAIL", StringComparison.Ordinal)) ? 1 : 0;
        }
    }
}
