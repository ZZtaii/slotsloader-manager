using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // --suite-check: the SF6 Mod Suite's all-in-one as options (ModSuite.cs), with a small zip laid out like Wael's and generated games.
    internal static class ModSuiteChecks
    {
        private const string Refw = "dinput8.dll", Ags = "amd_ags_x64.dll", Loader = "reframework/plugins/SF6_CostumeSlotsNative.dll", Core = "reframework/plugins/sf6core_native.dll", Data = "reframework/data/";
        private const string Recording = "reframework/plugins/SF6_CRSMNative.dll", Color = "reframework/plugins/SF6_ColorModNative.dll", Combos = "reframework/plugins/SF6_CustomCombos.dll", Lab = "reframework/plugins/SF6_TrainingLab.dll", Profile = "reframework/plugins/profile_mod.dll";
        private static void Require(bool condition, string message) { if (!condition) throw new InvalidOperationException(message); }
        private static byte[] B(string text) { return Encoding.UTF8.GetBytes(text); }
        private static string Id(string id) { return ModSuite.Prefix + id; }

        // A suite zip: its version, its Slotsloader and its Native Core; `mark` goes into every plugin, so two suites differ.
        private static Dictionary<string, byte[]> Files(string suite, string loader, string core, string mark)
        {
            var f = new Dictionary<string, byte[]>();
            f["modinfo.ini"] = B("name=SF6 Mod Suite (all-in-one)\r\nversion=" + suite + "\r\nauthor=Wael\r\nNameAsBundle=SF6 Mod Suite\r\nSlotsloaderContract=2\r\ndescription=Every package: SF6 Recording Manager 2.2.20, SF6 Color Mod 0.30.2, SF6 Custom Combos 1.3.2, SF6 Native Core " + core + ", SF6 Mod Sorter 2.8.0, SF6 Profile Mod 1.7.2, SF6 Slots Loader " + loader + ", SF6 Training Lab 1.10.1\r\n");
            f["README.txt"] = B("SF6 Mod Suite v" + suite + "\r\n====\r\n\r\nSF6 Color Mod v0.30.2\r\n=====\r\n\r\nREQUIRES the SF6 Native Core package (0.9.95 or newer) from this release.\r\n\r\n------------------------------------------\r\n\r\nSF6 Custom Combos v1.3.2\r\n====\r\n\r\nno line about it\r\n");
            foreach (string p in new[] { Refw, Ags, "amd_ags_x64_real.dll", "SF6_SlotsClean.exe", "SF6_OVERDRIVE_Manager.exe", Loader, "reframework/plugins/report_mod.dll", Core, Recording, Color, Combos, Lab, Profile }) f[p] = B("MZ suite " + p + " " + mark);
            f["SF6_CrashReport.bat"] = B("bat"); f["REFramework_LICENSE.txt"] = B("licence");
            foreach (string p in new[] { "SF6_Costumes_Data/loader/x.json", "SF6_CostumeSlots_data/locale.json", "SF6_StageSlots_Data/loader/stage_paths.txt", "SF6_ReportMod_data/config.json", "sf6core/news.json", "SF6_CRSMNative_data/settings.json", "SF6_CRSM_data/locale.json", "SF6_Community_data/config.json", "SF6_ColorModNative_data/t.json",
                "SF6_CustomTrials_data/_labels/a.json", "SF6_CustomTrials_data/_end_delays.json", "SF6_CustomTrials_data/Juri/one.json", "SF6_CustomTrials_data/Ken/two.json", "SF6_SuitePictures/zen_bg.png" }) f[Data + p] = B("{\"" + p + "\":\"" + mark + "\"}");
            f["reframework/costume_mods/Juri/readme.txt"] = B("here");
            return f;
        }
        private static string Zip(string path, Dictionary<string, byte[]> files)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            using (ZipArchive zip = ZipFile.Open(path, ZipArchiveMode.Create)) foreach (var f in files) using (Stream s = zip.CreateEntry(f.Key, CompressionLevel.Fastest).Open()) s.Write(f.Value, 0, f.Value.Length);
            return path;
        }
        private static string Tool(string path, bool loader, string version)
        {
            var f = new Dictionary<string, byte[]> { { "modinfo.ini", B("name=" + (loader ? "SF6 Slots Loader" : "SF6 Native Core") + "\r\nversion=" + version + "\r\nauthor=Wael\r\n" + (loader ? "SlotsloaderContract=2\r\n" : "")) } };
            foreach (string p in loader ? new[] { Ags, "amd_ags_x64_real.dll", Loader, LoaderFlags.StageData } : new[] { Core }) f[p] = B("MZ mine " + p + " " + version);
            return Zip(path, f);
        }
        private sealed class Game
        {
            internal ReplaceChecks.Fixture F; internal string Suite;
            internal ReplaceEngine Engine { get { return F.Engine; } }
            internal string Read(string path) { string p = Path.Combine(F.Game, path.Replace('/', '\\')); return File.Exists(p) ? File.ReadAllText(p) : null; }
            internal void Write(string path, string text) { string p = Path.Combine(F.Game, path.Replace('/', '\\')); Directory.CreateDirectory(Path.GetDirectoryName(p)); File.WriteAllText(p, text); }
            internal List<ReplaceMod> Mods { get { return Engine.LoadState().Mods; } }
            internal ReplaceMod Of(string file) { return Mods.SingleOrDefault(m => m.Files.Any(x => x.Path.Equals(file, StringComparison.OrdinalIgnoreCase))); }
            internal ModPackage Open(string zip = null) { return ModSuite.Offer(PackageReader.Load(zip ?? Suite, ""), Engine); }
            internal ReplaceMod Install(string zip, params string[] ids)
            {
                ModPackage p = Open(zip); ReplacePlan plan;
                CompositionPlan c = Composer.Plan(p, ids.Length > 0 ? ids.ToList() : Composer.DefaultSelection(p, true), true);
                if (!c.CanInstall) throw new IOException(String.Join(" ", c.Errors));
                return ReplacePlanner.PrepareAndInstall(c, "", Engine, p.Name, false, null, out plan);
            }
            internal List<HealthItem> Report(params string[] ids) { ModPackage p = Open(); return ReplacePlanner.Check(Composer.Plan(p, ids.Length > 0 ? ids.ToList() : Composer.DefaultSelection(p, true), true), "", Engine).Items; }
        }
        private static Game NewGame(string root, string loader, string core, string suite = "1.78.5", string suiteLoader = "1.47.0", string suiteCore = "0.9.92")
        {
            var g = new Game { F = ReplaceChecks.Create(root, true, ReplaceMethods.Loose) };
            g.Suite = Zip(Path.Combine(g.F.Mods, "SF6_ModSuite_AllInOne_v" + suite + ".zip"), Files(suite, suiteLoader, suiteCore, "a"));
            if (loader != null) g.Install(Tool(Path.Combine(g.F.Mods, "SF6_SlotsLoader_v" + loader + ".zip"), true, loader));
            if (core != null) g.Install(Tool(Path.Combine(g.F.Mods, "SF6_NativeCore_" + core + ".zip"), false, core));
            return g;
        }
        private static string Said(List<HealthItem> items, string level) { return String.Join(" | ", items.Where(i => i.Level == level).Select(i => i.Text)); }

        internal static int Run(string output)
        {
            string root = Path.Combine(Path.GetFullPath(output), "suite-" + Guid.NewGuid().ToString("N").Substring(0, 6)); Directory.CreateDirectory(root);
            GameProcesses.Probe = new FakeProcessProbe();
            int failures = 0, n = 0;
            foreach (var t in new Dictionary<string, Action<string>> { { "the zip's parts are options", Parts }, { "which Slotsloader and Native Core are offered", Offered }, { "switch files", Switches }, { "features only", FeaturesOnly }, { "ticked tools are entries of their own", Tools },
                { "an all-in-one entry of a Manager up to 1.6", Whole }, { "a newer suite zip", Newer }, { "Offline only", Offline }, { "the player's own files", OwnFiles }, { "review: the server's address, first settings", Community }, { "review: Offline only is the player's", OfflineKept }, { "review: old all-in-one entries", OldEntries }, { "review: later and other zips", OtherZips }, { "review: a failed install, texts", Words }, { "review: imports and the Assistant", Elsewhere }, { "the page", Page } })
            {
                try { t.Value(Path.Combine(root, "g" + n++)); Console.WriteLine("PASS " + t.Key); }
                catch (Exception ex) { failures++; Console.WriteLine("FAIL " + t.Key + ": " + ex); }
            }
            Console.WriteLine((n - failures) + " of " + n + " Mod Suite checks passed.");
            return failures == 0 ? 0 : 1;
        }

        private static void Parts(string root)
        {
            Dictionary<string, byte[]> files = Files("1.78.5", "1.47.0", "0.9.92", "a");
            files["reframework/plugins/SF6_NewThing.dll"] = B("MZ"); files[Data + "SF6_NewThing_data/a.json"] = B("{}"); files[Data + "Loose/b.json"] = B("{}"); files["Another Program.exe"] = B("MZ");
            ModPackage p = PackageReader.Load(Zip(Path.Combine(root, "renamed.zip"), files), "");   // by its files, not by its name
            Func<string, string> of = id => { ModComponent c = p.Find(Id(id)); return c == null ? "none" : String.Join(",", c.RootAssets.Select(a => a.DestinationPath.Replace("reframework/data/", "").Replace("reframework/", "")).OrderBy(x => x, StringComparer.Ordinal)); };
            Require(p.Suite != null && p.Name == "SF6 Mod Suite" && p.Suite.Version == "1.78.5" && p.Suite.Contract == "2", "not seen as the suite: " + p.Name);
            Require(of("recording") == "SF6_CRSM_data/locale.json,SF6_Community_data/config.json,plugins/SF6_CRSMNative.dll", "Recording Manager: " + of("recording"));
            Require(of("combos") == "SF6_Community_data/config.json,SF6_CustomTrials_data/_end_delays.json,SF6_CustomTrials_data/_labels/a.json,plugins/SF6_CustomCombos.dll" && of("combos/community") == "SF6_CustomTrials_data/Juri/one.json,SF6_CustomTrials_data/Ken/two.json", "Custom Combos: " + of("combos") + " / " + of("combos/community"));
            Require(of("profile") == "plugins/profile_mod.dll" && of("profile/breathing") == "SF6_SuitePictures/zen_bg.png" && of("training") == "plugins/SF6_TrainingLab.dll" && of("color") == "SF6_ColorModNative_data/t.json,plugins/SF6_ColorModNative.dll", "the other features");
            Require(new[] { "combos/recorder", "combos/share", "profile/full", "profile/steam", "profile/ratings", "profile/connection", "offline" }.All(x => p.Find(Id(x)).Setting && p.Find(Id(x)).RootAssets.Count == 0 && p.Find(Id(x)).HasFiles(true) && !p.Find(Id(x)).HasFiles(false)), "the switches");
            Require(of("native-core") == "plugins/sf6core_native.dll,sf6core/news.json" && of("slotsloader").Contains("amd_ags_x64.dll") && of("slotsloader").Contains("plugins/SF6_CostumeSlotsNative.dll") && of("slotsloader").Contains("costume_mods/Juri/readme.txt"), "the tools: " + of("slotsloader"));
            Require(of("plugin/sf6_newthing") == "SF6_NewThing_data/a.json,plugins/SF6_NewThing.dll" && of("other") == "Loose/b.json", "a plugin of a later suite: " + of("plugin/sf6_newthing") + " / " + of("other"));
            // REFramework, the programs and notes are in no option at all, and every other file is in exactly one
            List<string> all = p.Components.SelectMany(c => c.RootAssets).Select(a => a.DestinationPath).ToList();
            Require(!all.Any(x => x == Refw || x == "SF6_CrashReport.bat" || x == "SF6_OVERDRIVE_Manager.exe" || x == "Another Program.exe" || x.StartsWith("REFramework_")), "a file that must never be installed: " + String.Join(",", all));
            Require(all.GroupBy(x => x).Where(x => x.Count() > 1).Select(x => x.Key).SequenceEqual(new[] { Data + "SF6_Community_data/config.json" }) && files.Keys.Where(x => x.StartsWith("reframework/") && !all.Contains(x)).SequenceEqual(new[] { ModSuite.RecordingSettings }), "a file in two options, or in none");
            Require(p.Suite.NeedsCore[Id("color")] == "0.9.95" && p.Suite.NeedsCore[Id("combos")] == "0.9.14" && p.Find(Id("color")).Version == "0.30.2" && p.Find(Id("native-core")).Version == "0.9.92", "versions and needs");
            Require(p.Components.Where(c => !c.IsDummy).All(c => c.Description.Length > 20 && c.Description.IndexOf('—') < 0), "every option says what it is");
            // not the suite: Slotsloader's own zip, a plugin of the suite alone
            Require(PackageReader.Load(Tool(Path.Combine(root, "l.zip"), true, "1.47.0"), "").Suite == null, "Slotsloader's own zip");
            Require(PackageReader.Load(Zip(Path.Combine(root, "c.zip"), new Dictionary<string, byte[]> { { "modinfo.ini", B("name=SF6 Color Mod\r\n") }, { Color, B("MZ") } }), "").Suite == null, "the Color Mod's own zip");
        }

        private static void Offered(string root)
        {
            int n = 0;
            // the installed one, the suite's one -> offered?
            foreach (var c in new[] { new[] { "1.42.0.1", "1.47.0", "yes" }, new[] { "1.47.0", "1.47.0", "no" }, new[] { "1.47.0.2", "1.47.0", "no" }, new[] { "1.47.0.2", "1.47.1", "yes" }, new[] { "1.48.0", "1.47.0", "no" }, new[] { "1.9.8", "1.47.0", "yes" }, new[] { "1.100.0", "1.47.0", "no" }, new[] { null, "1.47.0", "yes" } })
            {
                Game g = NewGame(Path.Combine(root, "l" + n++), c[0], "0.9.92", "1.78.5", c[1]); ModPackage p = g.Open(); ModComponent box = p.Find(ModSuite.LoaderId);
                Require((box != null) == (c[2] == "yes"), "Slotsloader " + c[0] + " with the suite's " + c[1]);
                Require(box == null || (!Composer.DefaultSelection(p, true).Contains(box.Id) && box.Name == (c[0] == null ? "Install Slotsloader " + c[1] : "Replace Slotsloader " + c[0] + " with " + c[1])), "its box starts unticked and names both: " + (box == null ? "" : box.Name));
                Require(p.Find(ModSuite.CoreId) == null, "the same Native Core is offered"); Require((p.Find(":suite-tools") != null) == (box != null), "an empty heading");
            }
            foreach (var c in new[] { new[] { "0.9.74", "0.9.92", "yes" }, new[] { "0.9.92", "0.9.92", "no" }, new[] { "0.9.100", "0.9.92", "no" }, new[] { null, "0.9.92", "yes" } })
            {
                Game g = NewGame(Path.Combine(root, "c" + n++), "1.47.0", c[0], "1.78.5", "1.47.0", c[1]); ModPackage p = g.Open(); ModComponent box = p.Find(ModSuite.CoreId);
                Require((box != null) == (c[2] == "yes"), "Native Core " + c[0] + " with the suite's " + c[1]);
                Require(Composer.DefaultSelection(p, true).Contains(ModSuite.CoreId) == (c[0] == null), "it starts ticked only when there is none: " + c[0]);
            }
            // turned off is still installed; one put there by hand, whose version can't be read, is left alone
            Game off = NewGame(Path.Combine(root, "off"), "1.47.0", "0.9.92"); off.Engine.SetEnabled(new List<string> { off.Of(Core).Id }, false); Require(off.Open().Find(ModSuite.CoreId) == null, "one that is turned off is offered again");
            Require(Said(off.Report(), "warn").Contains("Native Core, which is turned off"), "no word about the core that is off: " + Said(off.Report(), "warn"));
            Game hand = NewGame(Path.Combine(root, "hand"), null, null); hand.Write(Core, "MZ by hand"); hand.Write(Loader, "MZ by hand"); Require(hand.Open().Find(ModSuite.CoreId) == null && hand.Open().Find(ModSuite.LoaderId) == null, "copies put there by hand would be replaced");
            // asked for all the same (the command line, a stale page): refused, nothing changes
            Game same = NewGame(Path.Combine(root, "same"), "1.47.0.2", "0.9.92"); Dictionary<string, string> was = ReplaceChecks.Snapshot(same.F.Game); string error = null;
            try { same.Install(same.Suite, Id("color"), ModSuite.LoaderId); } catch (IOException ex) { error = ex.Message; }
            Require(error != null && error.Contains("isn't newer than yours"), "asked for by id: " + error);
            ModPackage stale = PackageReader.Load(same.Suite, ""); ReplacePlan plan; error = null;
            try { ReplacePlanner.PrepareAndInstall(Composer.Plan(stale, new[] { Id("color"), ModSuite.LoaderId, ModSuite.CoreId }, true), "", same.Engine, "x", false, null, out plan); } catch (IOException ex) { error = ex.Message; }
            Require(error != null && error.Contains("Slotsloader 1.47.0 of this suite isn't newer") && error.Contains("Native Core 0.9.92 of this suite isn't newer"), "a stale page: " + error);
            ReplaceChecks.SameSnapshot(was, ReplaceChecks.Snapshot(same.F.Game), "a refused install");
        }

        private static KeyValuePair<string, bool?> K(string key, bool? on) { return new KeyValuePair<string, bool?>(key, on); }
        private static void Switches(string root)
        {
            Func<string, KeyValuePair<string, bool?>[], string> ini = (t, k) => ModSuite.WithIniSwitches(t, k), json = (t, k) => ModSuite.WithJsonSwitches(t, k.ToList());
            Require(ini(null, new[] { K("a", true) }) == "" && ini(null, new[] { K("a", false), K("b", false) }) == "a=0\r\nb=0\r\n", "a new .ini holds only what is off");
            string own = "; mine\nvolume=7\n a = 0 ; why\nabc=0\nb=1"; string t2 = ini(own, new[] { K("a", true), K("b", false), K("c", false) });
            Require(t2 == "; mine\nvolume=7\n a = 1 ; why\nabc=0\nb=0\r\nc=0\r\n", "only its keys change: " + t2);
            Require(ini("a=0\r\nx=1\r\nb=0\r\n", new[] { K("a", null), K("b", null) }) == "x=1\r\n" && ini("a=0\r\na=0\r\n", new[] { K("a", true) }) == "a=1\r\na=1\r\n", "keys taken out; a key twice");
            Require(json(null, new[] { K("rec", true), K("share", null) }) == null && json(null, new[] { K("rec", false) }).Contains("\"rec\": false"), "a new .json holds only what is off");
            string j = json("{\n  \"frame_meter\": true,\n  \"rec\": false\n}\n", new[] { K("rec", true), K("share", false) }); Require(j.Contains("\"frame_meter\": true") && j.Contains("\"rec\": true") && j.Contains("\"share\": false"), "only its keys change: " + j);
            Require(json("not json", new[] { K("rec", false) }) == null, "a file that can't be read is left as it is");
        }

        private static readonly string[] Kept = { Refw, Ags, "amd_ags_x64_real.dll", Loader, Core };
        private static Dictionary<string, string> Texts(Game g) { return Kept.ToDictionary(x => x, g.Read); }
        private static void SameTools(Game g, Dictionary<string, string> was, string what) { foreach (var x in was) Require(g.Read(x.Key) == x.Value, what + ": " + x.Key + " changed"); }
        private static void FeaturesOnly(string root)
        {
            Game g = NewGame(root, "1.47.0.2", "0.9.92"); Dictionary<string, string> tools = Texts(g), before = ReplaceChecks.Snapshot(g.F.Game); List<string> ids = g.Mods.Select(m => m.Id).ToList();
            string info = Said(g.Report(), "info"); Require(info.Contains("Keeps your Slotsloader 1.47.0.2.") && info.Contains("Keeps your Native Core 0.9.92.") && info.Contains("REFramework is left as it is"), "the report: " + info);
            string warn = Said(g.Report(), "warn"); Require(warn.Contains("Color Mod needs Native Core 0.9.95 or newer"), "a feature the core is too old for warns, never refuses: " + warn);
            ReplaceMod all = g.Install(g.Suite); SameTools(g, tools, "all features");
            Require(g.Mods.Count == 3 && ids.All(i => g.Mods.Any(m => m.Id == i)) && all.SelectedIds.Count == 13 && !LoaderCostumePak.IsLoaderMod(all) && ModSuite.IsRecord(all), "one entry more: " + String.Join(",", g.Mods.Select(m => m.Name)));
            Require(new[] { Recording, Color, Combos, Lab, Profile }.All(x => g.Read(x) != null) && g.Read(ModSuite.ProfileIni) == null && g.Read(ModSuite.CombosJson) == null, "all features on, no switch written");
            ReplaceMod few = g.Install(g.Suite, Id("combos"), Id("combos/recorder"), Id("profile"), Id("profile/steam")); SameTools(g, tools, "fewer features");
            Require(g.Mods.Count == 3 && g.Read(Recording) == null && g.Read(Color) == null && g.Read(Data + "SF6_CustomTrials_data/Juri/one.json") == null && g.Read(Data + "SF6_CustomTrials_data/_end_delays.json") != null, "what is unticked goes");
            string ini = g.Read(ModSuite.ProfileIni), json = g.Read(ModSuite.CombosJson);
            Require(ini == "zen_breath=0\r\nfull_profile=0\r\nhub_rating=0\r\nhub_plate=0\r\nhub_plate_conn=0\r\n" && json.Contains("\"share\": false") && !json.Contains("rec"), "the switches: " + ini + json);
            // opened again: the ticks of the entry; nothing of it is asked twice
            Require(new HashSet<string>(Composer.DefaultSelection(g.Open(), true)).SetEquals(few.SelectedIds) && Composer.MatchesSavedSelection(g.Open(), few.SelectedIds, few.SelectedIds), "its ticks: " + String.Join(",", Composer.DefaultSelection(g.Open(), true)));
            g.Write(ModSuite.ProfileIni, ini + "zen_volume=4\r\n"); g.Engine.SetEnabled(new List<string> { few.Id }, false); Require(g.Read(ModSuite.ProfileIni) == "zen_volume=4\r\n" && g.Read(ModSuite.CombosJson) == null, "turned off: " + g.Read(ModSuite.ProfileIni));
            g.Engine.SetEnabled(new List<string> { few.Id }, true); Require(g.Read(ModSuite.ProfileIni) == "zen_volume=4\r\n" + ini, "turned on again"); File.Delete(Path.Combine(g.F.Game, ModSuite.ProfileIni));
            g.Engine.UninstallForGood(few.Id, DriftChoice.Ask, null); Require(!File.Exists(Path.Combine(g.F.Data, ModSuite.SwitchesMarker)), "the marker stayed");
            Dictionary<string, string> after = ReplaceChecks.Snapshot(g.F.Game); Require(after.Keys.Any(k => k.Replace('\\', '/').Equals(ModSuite.RecordingSettings, StringComparison.OrdinalIgnoreCase)), "the Recording Manager's settings are the player's: they stay");
            foreach (var d in new[] { before, after }) foreach (string k in d.Keys.Where(k => k.EndsWith("manager_installs.json") || k.Contains("SF6_CRSMNative_data")).ToList()) d.Remove(k);
            ReplaceChecks.SameSnapshot(before, after, "after the uninstall");
        }

        private static void Tools(string root)
        {
            Game g = NewGame(Path.Combine(root, "a"), "1.42.0.1", "0.9.74"); string refw = g.Read(Refw), oldLoader = g.Of(Loader).Id;
            string info = Said(g.Report(Id("color"), ModSuite.LoaderId, ModSuite.CoreId), "info"); Require(info.Contains("Replaces Slotsloader 1.42.0.1 with 1.47.0. It stays in Manager mode.") && info.Contains("Replaces Native Core 0.9.74 with 0.9.92."), info);
            ReplaceMod made = g.Install(g.Suite, Id("color"), Id("training"), ModSuite.LoaderId, ModSuite.CoreId); ReplaceMod loader = g.Of(Loader), core = g.Of(Core);
            Require(g.Mods.Count == 3 && made.Id != loader.Id && made.Id != core.Id && loader.Id != core.Id && loader.Name == "SF6 Slots Loader" && core.Name == "SF6 Native Core", "three entries: " + String.Join(", ", g.Mods.Select(m => m.Name + " " + m.Files.Count)));
            Require(g.Read(Loader).Contains("suite") && g.Read(Core).Contains("suite") && g.Read(Ags).Contains("suite") && g.Read(Refw) == refw, "the tools' files, and REFramework as it was");
            string source; Require(InstalledLoader.Version(loader, out source) == "1.47.0" && InstalledCore.Version(core) == "0.9.92" && loader.SourcePath.StartsWith(LoaderRelease.DownloadDir, StringComparison.OrdinalIgnoreCase) && LoaderFlags.IsSuiteLoader(loader), "their versions: " + InstalledLoader.Version(loader, out source));
            string mode = Directory.EnumerateFiles(g.F.Game, "manager_installs.json", SearchOption.AllDirectories).Select(File.ReadAllText).SingleOrDefault() ?? ""; Require(mode.IndexOf("SF6_CostumeSlotsNative", StringComparison.OrdinalIgnoreCase) >= 0 && LoaderFlags.Read(Path.Combine(g.F.Game, LoaderFlags.UpdateStateRelative), LoaderFlags.UpdateKey) == false, "not in Manager mode: " + mode);
            Require(g.Read("reframework/plugins/report_mod.dll") == null && g.Read("SF6_SlotsClean.exe") == null, "loader files the Manager never installs");
            Require(g.Open().Find(ModSuite.LoaderId) == null && g.Open().Find(ModSuite.CoreId) == null && !Composer.DefaultSelection(g.Open(), true).Any(ModSuite.IsTool), "offered again after the install");
            g.Engine.UninstallForGood(made.Id, DriftChoice.Ask, null); Require(g.Read(Loader).Contains("suite") && g.Read(Core).Contains("suite") && g.Read(Color) == null, "the tools stay when the features go");
            g.Engine.UninstallForGood(loader.Id, DriftChoice.Ask, null); Require(g.Read(Ags) == "genuine AMD AGS library", "the game's own amd_ags_x64.dll");
            // a tool alone; and with none installed the core comes with the features
            Game one = NewGame(Path.Combine(root, "b"), "1.42.0.1", "0.9.92"); one.Install(one.Suite, ModSuite.LoaderId); Require(one.Mods.Count == 2 && one.Read(Loader).Contains("suite") && one.Read(Core).Contains("mine"), "Slotsloader alone");
            Game none = NewGame(Path.Combine(root, "c"), null, null); none.Install(none.Suite); Require(none.Mods.Count == 2 && none.Read(Core).Contains("suite") && none.Read(Loader) == null && none.Read(Refw) == "reframework", "none installed: " + String.Join(", ", none.Mods.Select(m => m.Name)));
        }

        private static void Whole(string root)
        {
            // The entry a Manager up to 1.6 made: one option, id "", every file of the zip
            Game g = NewGame(root, null, null); ModPackage split = PackageReader.Load(g.Suite, ""), p = new ModPackage { SourcePath = g.Suite, Name = "SF6 Mod Suite", Character = "" };
            var c = new ModComponent { Id = "", Name = "SF6 Mod Suite (all-in-one)", Version = "1.78.5", Author = "Wael", Metadata = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) { { "SlotsloaderContract", "2" } } };
            c.RootAssets.AddRange(split.Suite.All.SelectMany(x => x.RootAssets)); c.RootAssets.Add(new NativeAsset { EntryPath = Refw, DestinationPath = Refw, Size = B("MZ suite dinput8.dll a").Length }); p.Components.Add(c); ReplacePlan plan;
            ReplaceMod old = ReplacePlanner.PrepareAndInstall(Composer.Plan(p, new[] { "" }, true), "", g.Engine, "SF6 Mod Suite", false, null, out plan); string source;
            Require(old.SelectedIds.Single() == "" && ModSuite.IsWholeRecord(old) && g.Read(Refw).Contains("suite") && InstalledLoader.Version(old, out source) == "1.78.5", "the old entry reads as in 1.6, so no Slotsloader update is offered over all of it: " + InstalledLoader.Version(old, out source));
            // opened with this build: all features ticked, no tool offered, and Install gives every tool an entry of its own first
            ModPackage now = g.Open(); Require(Composer.DefaultSelection(now, true).Count == 13 && now.Find(ModSuite.LoaderId) == null && Composer.RestoreSelection(now, old.SelectedIds, out source).Count == 13, "its ticks");
            g.Write(Loader, g.Read(Loader)); Dictionary<string, string> tools = Texts(g);
            // from another suite zip: the tools stay the ones the game has
            string newer = Zip(Path.Combine(g.F.Mods, "n.zip"), Files("1.79.0", "1.48.0", "0.9.93", "b"));
            ReplaceMod made = g.Install(newer, Id("color")); SameTools(g, tools, "the all-in-one entry split");
            Require(g.Mods.Count == 4 && g.Read(Color).EndsWith(" b") && g.Read(Recording) == null && g.Of(Loader).Name == "SF6 Slots Loader" && g.Of(Core).Name == "SF6 Native Core" && g.Of(Refw).Name == "REFramework" && ModSuite.IsRecord(made), "four entries: " + String.Join(", ", g.Mods.Select(m => m.Name + " " + m.Files.Count)));
            Require(InstalledLoader.Version(g.Of(Loader), out source) == "1.47.0" && LoaderFlags.IsSuiteLoader(g.Of(Loader)), "Slotsloader's version"); Require(g.Open(newer).Find(ModSuite.LoaderId) != null, "then the newer one is offered as usual");
        }

        private static void Newer(string root)
        {
            Game g = NewGame(root, "1.47.0.2", "0.9.92"); ReplaceMod first = g.Install(g.Suite, Id("color"), Id("profile"), Id("profile/full")); Dictionary<string, string> tools = Texts(g);
            string newer = Zip(Path.Combine(g.F.Mods, "another name.zip"), Files("1.80.0", "1.47.0", "0.9.92", "b")); ReplaceMod next = g.Install(newer);
            Require(g.Mods.Count == 3 && next.SourcePath == newer && new HashSet<string>(next.SelectedIds).SetEquals(first.SelectedIds) && g.Read(Color).EndsWith(" b") && g.Read(Recording) == null && g.Mods.All(m => m.Id != first.Id || m == next), "updated in place with its ticks: " + String.Join(",", next.SelectedIds)); SameTools(g, tools, "the update");
        }

        private static void Offline(string root)
        {
            Game g = NewGame(root, "1.47.0", "0.9.92"); Func<bool> on = () => ModSuite.OfflineOn(g.F.Game);
            Require(!Composer.DefaultSelection(g.Open(), true).Contains(ModSuite.OfflineId), "starts as the game has it: off"); g.Install(g.Suite, Id("color")); Require(!on() && g.Read(ModSuite.OnlineJson) == null, "written without need");
            g.Install(g.Suite, Id("color"), ModSuite.OfflineId); Require(on() && Composer.DefaultSelection(g.Open(), true).Contains(ModSuite.OfflineId), "ticked: on");
            // changed in the game: opening shows it, and no other install changes it back
            g.Write(ModSuite.OnlineJson, "{\"disable_online\": false, \"kept\": 1}"); Require(!Composer.DefaultSelection(g.Open(), true).Contains(ModSuite.OfflineId), "the entry's old tick is shown"); g.Install(Tool(Path.Combine(g.F.Mods, "x.zip"), false, "0.9.93")); Require(!on(), "another install wrote it");
            g.Install(g.Suite, Id("color"), ModSuite.OfflineId); Require(on() && g.Read(ModSuite.OnlineJson).Contains("kept"), "its other keys"); Require(Said(g.Report(Id("color")), "info").Contains("Turns Offline only off"), "no word before it goes online"); g.Install(g.Suite, Id("color")); Require(!on(), "unticked: off");
            // chosen without seeing the game's setting (the Assistant's defaults): never turned off
            g.Write(ModSuite.OnlineJson, "{\"disable_online\": true}"); ModPackage unseen = PackageReader.Load(g.Suite, ""); ReplacePlan plan; ReplacePlanner.PrepareAndInstall(Composer.Plan(unseen, Composer.DefaultSelection(unseen, true), true), "", g.Engine, "x", false, null, out plan); Require(on(), "turned off behind the player's back");
            g.Write(ModSuite.OnlineJson, "broken"); g.Install(g.Suite, Id("color"), ModSuite.OfflineId); Require(on(), "a broken file reads as online, so it is written again");
        }

        private static void OwnFiles(string root)
        {
            Game g = NewGame(root, "1.47.0", "0.9.92"); g.Write(ModSuite.ProfileIni, "; mine\nsteam_name=0\nhub_rating=0\n"); g.Write(ModSuite.RecordingSettings, "mine");
            LoaderFlags.Sync(g.Engine); Require(g.Read(ModSuite.ProfileIni) == "; mine\nsteam_name=0\nhub_rating=0\n", "a file for a copy installed by hand was changed");
            List<string> ticks = Composer.DefaultSelection(g.Open(), true); Require(!ticks.Contains(Id("profile/steam")) && ticks.Contains(Id("profile/ratings")) && ticks.Contains(Id("profile/full")), "the first ticks are what the file says: " + String.Join(",", ticks));
            Require(Said(g.Report(), "info").Contains("Keeps your Recording Manager settings.")); ReplaceMod made = g.Install(g.Suite); Require(g.Read(ModSuite.RecordingSettings) == "mine" && g.Read(ModSuite.ProfileIni).StartsWith("; mine\nsteam_name=0\nhub_rating=1\n"), "the player's files: " + g.Read(ModSuite.ProfileIni));
            g.Engine.UninstallForGood(made.Id, DriftChoice.Ask, null); Require(g.Read(ModSuite.RecordingSettings) == "mine" && g.Read(ModSuite.ProfileIni) == "; mine\n", "after the uninstall: " + g.Read(ModSuite.ProfileIni));
        }
        // ---- 25 Dec 2026, the findings of the separate review
        private static ReplaceMod OldWhole(Game g, string zip = null)   // the entry a Manager up to 1.6 made
        {
            ModPackage p; ReplacePlan plan; try { ModSuite.Unsplit = true; p = PackageReader.Load(zip ?? g.Suite, ""); } finally { ModSuite.Unsplit = false; }
            Require(p.Suite == null && p.Components.Count == 1, "read as one option");
            return ReplacePlanner.PrepareAndInstall(Composer.Plan(p, new[] { p.Components[0].Id }, true), "", g.Engine, "SF6 Mod Suite", false, null, out plan);
        }
        private static void Off(Game g, ReplaceMod m) { g.Engine.SetEnabled(new List<string> { m.Id }, false); }
        private static byte[] CoreDll(string version, string mark) { return B("MZ " + mark + "\0" + version + "\0\0[sf6core] "); }

        private static void Community(string root)
        {
            Game g = NewGame(root, "1.47.0", "0.9.92"); const string address = Data + "SF6_Community_data/config.json";
            g.Install(g.Suite, Id("combos"), Id("combos/share")); Require(g.Read(address) != null && g.Read(Recording) == null && g.Read(ModSuite.RecordingSettings) == null, "Custom Combos without the server's address");
            g.Install(g.Suite, Id("combos"), Id("recording")); Require(g.Read(address) != null && g.Read(ModSuite.RecordingSettings) != null, "both"); Require(!Said(g.Report(Id("combos"), Id("recording")), "info").Contains("file overrides"), "one file of both is no override");
            g.Write(ModSuite.RecordingSettings, "mine"); g.Install(g.Suite, Id("combos")); Require(g.Read(address) != null && g.Read(ModSuite.RecordingSettings) == "mine", "the Recording Manager unticked: the player's settings");
            g.Install(g.Suite, Id("recording")); Require(g.Read(address) != null && g.Read(ModSuite.RecordingSettings) == "mine", "and ticked again"); g.Install(g.Suite, Id("color")); Require(g.Read(address) == null, "neither: gone");
        }

        private static void OfflineKept(string root)
        {
            Game g = NewGame(root, "1.47.0", "0.9.92"); Func<bool> on = () => ModSuite.OfflineOn(g.F.Game); ReplacePlan plan; string[] ids = { Id("color") };
            Func<ModPackage, string[], CompositionPlan> pick = (p, x) => Composer.Plan(p, x, true); string said;
            // changed in the game while the mod is open, the box as it was
            ModPackage open = g.Open(); g.Write(ModSuite.OnlineJson, "{\"disable_online\": true}"); said = Said(ReplacePlanner.Check(pick(open, ids), "", g.Engine).Items, "info"); Require(said.Contains("Offline only stays on") && !said.Contains("Turns Offline only"), said);
            ReplacePlanner.PrepareAndInstall(pick(open, ids), "", g.Engine, "x", false, null, out plan); Require(on(), "turned on in the game, off again by an install");
            open = g.Open(); g.Write(ModSuite.OnlineJson, "{\"disable_online\": false}"); ReplacePlanner.PrepareAndInstall(pick(open, new[] { Id("color"), ModSuite.OfflineId }), "", g.Engine, "x", false, null, out plan); Require(!on(), "turned off in the game, on again by an install");
            // an installed entry's options once more (Reinstall, --update, a preset): whatever it was saved with
            foreach (bool was in new[] { true, false })
            {
                g.Write(ModSuite.OnlineJson, "{\"disable_online\": " + (was ? "true" : "false") + "}"); List<string> saved = was ? new List<string> { Id("color") } : new List<string> { Id("color"), ModSuite.OfflineId };
                ModPackage again = ModSuite.Again(PackageReader.Load(g.Suite, ""), g.Engine, ref saved); ReplacePlanner.PrepareAndInstall(pick(again, saved.ToArray()), "", g.Engine, "x", false, null, out plan); Require(on() == was, "its saved options changed Offline only from " + was);
            }
            g.Install(g.Suite, Id("color"), ModSuite.OfflineId); Require(on(), "the box ticked"); g.Install(g.Suite, Id("color")); Require(!on(), "the box unticked");
        }

        private static void OldEntries(string root)
        {
            // H1: no Slotsloader update over all of it; one put in by hand says what goes
            Game g = NewGame(Path.Combine(root, "a"), null, null); g.Write(Refw, "mine"); ReplaceMod old = OldWhole(g); string source; Require(ModSuite.IsWholeRecord(old) && InstalledLoader.Version(old, out source) == "1.78.5", "the old entry");
            string alone = Tool(Path.Combine(g.F.Mods, "SF6_SlotsLoader_v1.49.0.zip"), true, "1.49.0"); ModPackage tool = PackageReader.Load(alone, ""); Require(Said(ReplacePlanner.Check(Composer.Plan(tool, Composer.DefaultSelection(tool, true), true), "", g.Engine).Items, "warn").Contains("part of the SF6 Mod Suite's entry"), "no word before Slotsloader takes its place");
            // M4: off, on, off: the player's REFramework comes back
            Off(g, old); Require(g.Read(Refw) == "mine", "off: " + g.Read(Refw)); g.Write(Refw, "newer of mine"); g.Engine.SetEnabled(new List<string> { old.Id }, true); Off(g, old); Require(g.Read(Refw) == "newer of mine", "on and off: " + g.Read(Refw));
            // M3: turned off, it keeps all it has; the features go in beside it, the same zip or another
            int had = old.Files.Count; Require(g.Open().Find(ModSuite.CoreId) != null && Composer.DefaultSelection(g.Open(), true).Contains(ModSuite.CoreId), "nothing is in the game: Native Core is offered");
            ReplaceMod made = g.Install(g.Suite); Require(made.Enabled && made.Id != old.Id && g.Read(Color) != null && g.Read(Core) != null && g.Read(Refw) == "newer of mine" && g.Mods.Single(m => m.Id == old.Id).Files.Count == had, "beside the entry that is off: " + String.Join(", ", g.Mods.Select(m => m.Name + " " + m.Enabled + " " + m.Files.Count)));
            // M2: the player's newer Native Core and own REFramework above the old entry keep their entries
            Game h = NewGame(Path.Combine(root, "b"), null, null); OldWhole(h); ReplaceMod core = h.Install(Tool(Path.Combine(h.F.Mods, "SF6_NativeCore_0.9.95.zip"), false, "0.9.95")), refw = h.Install(Zip(Path.Combine(h.F.Mods, "nightly.zip"), new Dictionary<string, byte[]> { { "dinput8.dll", B("MZ nightly") } }));
            string later = Zip(Path.Combine(h.F.Mods, "n.zip"), Files("1.79.0", "1.48.0", "0.9.93", "b")); h.Install(later, Id("color")); Require(h.Of(Core).Id == core.Id && h.Of(Refw).Id == refw.Id && h.Read(Core).Contains("0.9.95") && h.Read(Refw) == "MZ nightly", "the player's own: " + String.Join(", ", h.Mods.Select(m => m.Name)));
            Require(h.Open(later).Find(ModSuite.CoreId) == null && h.Open(later).Find(ModSuite.LoaderId) != null, "an older Native Core is offered over 0.9.95, or no newer Slotsloader");
            // M2: its zip is gone: the version comes from the plugin
            Game z = NewGame(Path.Combine(root, "c"), null, null); Dictionary<string, byte[]> f = Files("1.77.0", "1.46.0", "0.9.91", "a"); f[Core] = CoreDll("0.9.91", "core"); f[Loader] = B("MZ x\01.46.0\0\0menu_outfit_"); string gone = Zip(Path.Combine(z.F.Mods, "old.zip"), f); OldWhole(z, gone); File.Delete(gone);
            z.Install(z.Suite, Id("color")); Require(InstalledCore.Version(z.Of(Core)) == "0.9.91" && InstalledLoader.Version(z.Of(Loader), out source) == "1.46.0" && z.Open().Find(ModSuite.CoreId) != null && z.Open().Find(ModSuite.LoaderId) != null, "versions without the zip: " + InstalledCore.Version(z.Of(Core)) + ", " + InstalledLoader.Version(z.Of(Loader), out source));
        }

        private static void OtherZips(string root)
        {
            // M5: known by its bundle name, whatever is left out of it
            Dictionary<string, byte[]> f = Files("1.90.0", "1.60.0", "0.9.99", "z"); foreach (string x in f.Keys.Where(x => x.Contains("CostumeSlots") || x == Ags).ToList()) f.Remove(x);
            ModPackage p = PackageReader.Load(Zip(Path.Combine(root, "no loader.zip"), f), ""); Require(p.Suite != null && p.Find(Id("color")) != null && p.Find(ModSuite.LoaderId) == null && !p.Components.Any(c => c.RootAssets.Any(a => a.DestinationPath == Refw)), "a suite without Slotsloader");
            f = Files("1.90.0", "1.60.0", "0.9.99", "z"); foreach (string x in new[] { Recording, Color, Combos, Lab, Profile }) { f["reframework/plugins/New_" + Path.GetFileName(x)] = f[x]; f.Remove(x); }
            p = PackageReader.Load(Zip(Path.Combine(root, "new names.zip"), f), ""); Require(p.Suite != null && p.Components.Count(c => c.Id.StartsWith(Id("plugin/"))) == 5 && !p.Components.Any(c => c.RootAssets.Any(a => a.DestinationPath == Refw)), "a suite with new plugin names");
            f["modinfo.ini"] = B("name=SF6 Color Mod\r\nversion=1\r\nNameAsBundle=SF6 Color Mod\r\n"); foreach (string x in f.Keys.Where(x => x.Contains("CostumeSlots") || x == Ags).ToList()) f.Remove(x); Require(PackageReader.Load(Zip(Path.Combine(root, "single.zip"), f), "").Suite == null, "another package is no suite");
            // without its modinfo.ini: no versions, the missing tools are still offered
            f = Files("1.78.5", "1.47.0", "0.9.92", "a"); f.Remove("modinfo.ini"); Game g = NewGame(Path.Combine(root, "g"), null, null); string bare = Zip(Path.Combine(g.F.Mods, "bare.zip"), f); Require(g.Open(bare).Find(ModSuite.CoreId).Name == "Install Native Core" && Composer.DefaultSelection(g.Open(bare), true).Contains(ModSuite.CoreId), "no modinfo.ini"); g.Install(bare); Require(g.Read(Core) != null && g.Read(Refw) == "reframework", "installed without a modinfo.ini");
            // tools put there by hand: their version is in the plugin
            Game hand = NewGame(Path.Combine(root, "h"), null, null); hand.F.Engine.LoadState(); Action<string> put = v => { hand.Write(Core, Encoding.UTF8.GetString(CoreDll(v, "hand"))); }; put("0.9.74"); Require(hand.Open().Find(ModSuite.CoreId) != null && hand.Open().Find(ModSuite.CoreId).Name == "Replace Native Core 0.9.74 with 0.9.92" && !Composer.DefaultSelection(hand.Open(), true).Contains(ModSuite.CoreId), "an older one put there by hand"); put("0.9.92"); Require(hand.Open().Find(ModSuite.CoreId) == null, "the same one");
        }

        private static void Words(string root)
        {
            Game g = NewGame(Path.Combine(root, "a"), "1.42.0", "0.9.74"); g.Install(g.Suite, Id("color")); string newer = Zip(Path.Combine(g.F.Mods, "n.zip"), Files("1.79.0", "1.48.0", "0.9.93", "b")), error = null;
            // M7: the features fail after the tools went in
            using (File.Open(Path.Combine(g.F.Game, Color.Replace('/', '\\')), FileMode.Open, FileAccess.Read, FileShare.Read)) { try { g.Install(newer, Id("color"), ModSuite.LoaderId, ModSuite.CoreId); } catch (IOException ex) { error = ex.Message; } }
            Require(error != null && error.StartsWith("Slotsloader and Native Core are installed, but the features are not: ") && g.Read(Loader).EndsWith(" b") && g.Read(Color).EndsWith(" a"), "what is in and what is not: " + error); g.Install(newer, Id("color")); Require(g.Read(Color).EndsWith(" b"), "installed again");
            // no feature ticked
            CompositionPlan none = Composer.Plan(g.Open(), new[] { ModSuite.OfflineId }, true); Require(!none.CanInstall && none.Errors.Contains("Tick at least one feature."), "Offline only alone: " + String.Join("|", none.Errors));
            Game t = NewGame(Path.Combine(root, "b"), "1.42.0", "0.9.92"); ReplaceMod made = t.Install(t.Suite, Id("color")); Require(Said(t.Report(ModSuite.LoaderId), "info").Contains("the installed ones stay"), "a tool alone");
            // turned off entries stay off, and it says so
            Off(t, made); Off(t, t.Of(Loader)); string warn = Said(t.Report(Id("color"), ModSuite.LoaderId), "warn"); Require(warn.Contains("SF6 Mod Suite is turned off") && warn.Contains("Your Slotsloader is turned off"), "turned off: " + warn);
            // switches that can't be written; a newer separate feature
            Game s = NewGame(Path.Combine(root, "c"), "1.47.0", "0.9.95"); s.Write(ModSuite.CombosJson, "{ // mine\n \"rec\": true, }"); s.Write(ModSuite.ProfileIni, "steam_name=1\n"); string ini = Path.Combine(s.F.Game, ModSuite.ProfileIni); File.SetAttributes(ini, FileAttributes.ReadOnly);
            warn = Said(s.Report(), "warn"); File.SetAttributes(ini, FileAttributes.Normal); Require(warn.Contains("The boxes under Custom Combos change nothing") && warn.Contains("The boxes under Zen Mode change nothing"), "switches: " + warn); Require(!Said(s.Report(Id("profile")), "warn").Contains("change nothing"), "writable again");
            s.Install(Zip(Path.Combine(s.F.Mods, "SF6_ColorMod_v0.31.0.zip"), new Dictionary<string, byte[]> { { "modinfo.ini", B("name=SF6 Color Mod\r\nversion=0.31.0\r\n") }, { Color, B("MZ newer") } })); Require(Said(s.Report(Id("color")), "warn").Contains("Your Color Mod 0.31.0 is newer than this suite's 0.30.2"), "a newer Color Mod: " + Said(s.Report(Id("color")), "warn"));
        }

        private static void Elsewhere(string root)
        {
            Game g = NewGame(root, "1.47.0", "0.9.92"); var entry = new LibraryEntry { SourcePath = g.Suite, Name = Path.GetFileNameWithoutExtension(g.Suite) };
            // M1, M6: another mod manager's preset, or its installed suite
            PresetMapping m = FluffyPresets.Map(new List<FluffyPresetEntry> { new FluffyPresetEntry { Section = entry.Name, ModName = "SF6 Mod Suite (all-in-one)" } }, new List<LibraryEntry> { entry }, "").Single(); Require(m.IsSuite && !m.Include && m.Entry == null && m.Package == null && m.Message.Contains("Install it from the Mod library"), "a preset with it: " + m.Message);
            var row = new MigrationRow { Name = "SF6 Mod Suite", Section = entry.Name, Type = "normal", Files = new List<string> { "dinput8.dll" } }; ModMigration.Match(row, PackageReader.Load(g.Suite, ""), null); Require(row.Source == null && row.Problem != null && row.Problem.Contains("Uninstall it in your other mod manager first"), "moving it: " + row.Problem);
            // M8: the Assistant sees the boxes the window has, with the installed ones ticked
            g.Install(g.Suite, Id("color")); g.Write(ModSuite.OnlineJson, "{\"disable_online\": true}"); var config = new AppConfig { GameRoot = g.F.Game, Libraries = new List<string>(), SevenZipPath = "" }; ModPackage seen = ModSuite.Offer(PackageReader.Load(g.Suite, ""), g.Engine);
            Require(seen.Find(ModSuite.LoaderId) == null && new HashSet<string>(Composer.DefaultSelection(seen, true)).SetEquals(new[] { Id("color"), ModSuite.OfflineId }), "its defaults: " + String.Join(",", Composer.DefaultSelection(seen, true)));
#if ASSISTANT
            ModPackage told = new AssistantWorkspace(config, new AssistantSettings()).Package(entry); Require(told.Suite.Offline == true && told.Find(ModSuite.LoaderId) == null && told.Find(ModSuite.CoreId) == null, "the Assistant's boxes are not the game's");
#endif
        }
        private static void Require(bool condition) { Require(condition, "not as expected"); }

        private static void Page(string root)
        {
            const BindingFlags Any = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
            Game g = NewGame(root, null, null); var engine = new ReplaceEngine(g.F.Game, AppConfig.DataDir, ReplaceSettings.Load()); g.F.Engine = engine; g.F.Data = AppConfig.DataDir;
            g.Install(Tool(Path.Combine(g.F.Mods, "SF6_SlotsLoader_v1.42.0.zip"), true, "1.42.0")); g.Install(Tool(Path.Combine(g.F.Mods, "SF6_NativeCore_0.9.92.zip"), false, "0.9.92"));
            using (var form = new MainForm(new AppConfig { GameRoot = g.F.Game, Libraries = new List<string>(), SevenZipPath = "" }) { ShowInTaskbar = false, StartPosition = FormStartPosition.Manual, Location = new System.Drawing.Point(-32000, -32000) })
            {
                form.Show(); Func<string, object> get = name => typeof(MainForm).GetField(name, Any).GetValue(form);
                Action settle = delegate { var t = Stopwatch.StartNew(); do { Application.DoEvents(); Thread.Sleep(15); } while ((form.Working || t.ElapsedMilliseconds < 400) && t.ElapsedMilliseconds < 30000); };
                settle(); typeof(MainForm).GetMethod("LoadPackage", Any, null, new[] { typeof(LibraryEntry) }, null).Invoke(form, new object[] { new LibraryEntry { SourcePath = g.Suite, Name = "SF6 Mod Suite" } }); settle();
                Func<Dictionary<string, OptionNode>> nodes = () => (Dictionary<string, OptionNode>)get("componentNodes"); Func<string, OptionNode> node = id => nodes()[id];
                Require((string)get("installMode") == InstallModes.Replace && nodes().Count == 18 && nodes().ContainsKey(ModSuite.LoaderId) && !nodes().ContainsKey(ModSuite.CoreId) && !node(ModSuite.LoaderId).Checked && node(Id("color")).Checked, "the list: " + String.Join(",", nodes().Keys));
                Require(node(Id("profile/full")).Inset > 0 && node(Id("profile")).Inset == 0 && node(Id("profile/full")).Bounds.X > node(Id("profile")).Bounds.X && ((OptionTree)get("componentTree")).Indent == 0, "the smaller parts are set in, nothing else");
                node(Id("profile")).Checked = false; Require(!node(Id("profile/full")).Checked && !node(Id("profile/breathing")).Checked, "a feature unticked takes its parts along"); node(Id("profile/steam")).Checked = true; Require(node(Id("profile")).Checked && !node(Id("profile/full")).Checked, "a part ticks its feature");
                foreach (string id in new[] { "recording", "training", "combos" }) node(Id(id)).Checked = false; node(ModSuite.LoaderId).Checked = true; settle();
                Require(((FlatButton)get("installButton")).Enabled, "Install: " + ((Label)get("planSummary")).Text); typeof(MainForm).GetMethod("InstallReplacement", Any).Invoke(form, null); settle();
                Require(g.Mods.Count == 3 && g.Read(Loader).Contains("suite") && g.Read(Refw) == "reframework" && g.Read(Color) != null && g.Read(Lab) == null, "installed from the page: " + String.Join(", ", g.Mods.Select(m => m.Name)) + " / " + ((Label)get("planSummary")).Text);
                Require(!nodes().ContainsKey(ModSuite.LoaderId) && !nodes().ContainsKey(":suite-tools") && node(Id("color")).Checked && node(Id("profile/steam")).Checked && !node(Id("training")).Checked, "its box goes once it is installed, the ticks stay: " + String.Join(",", nodes().Keys));
                Require(((FlatButton)get("installButton")).Enabled, "ready again"); form.Close();
            }
        }
    }
}
