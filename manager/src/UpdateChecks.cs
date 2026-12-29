using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 2.4.0 --updates-check <new dir> (test.ps1 suite "updates"): the update check, toasts, SlotsLoader update in
    // place and the Manager self-update against a loopback GitHub-like server (no real network). The
    // self-update runs only on a temporary copy of the app folder.
    internal static class UpdateChecks
    {
        // The newer Manager the fixture catalogue offers: the running version + 1 (patch), so a version bump never breaks the check.
        private static readonly Version NextVersion = new Version(UpdateCheck.Running.Major, UpdateCheck.Running.Minor, Math.Max(0, UpdateCheck.Running.Build) + 1, 0);
        private static readonly string Next = NextVersion.Major + "." + NextVersion.Minor + "." + NextVersion.Build;
        // 1.0.19: one more, published without a checksum (refused): the loader-v* releases no longer give a refusal to show.
        private static readonly string After = NextVersion.Major + "." + NextVersion.Minor + "." + (NextVersion.Build + 1);
        private const BindingFlags Any = BindingFlags.NonPublic | BindingFlags.Public | BindingFlags.Instance | BindingFlags.Static;
        private static void Require(bool ok, string message) { if (!ok) throw new InvalidOperationException(message); }
        private static byte[] B(string s) { return Encoding.UTF8.GetBytes(s); }
        private static string Sha(byte[] b) { using (var sha = System.Security.Cryptography.SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(b)).Replace("-", ""); }

        // A SlotsLoader-shaped zip whose modinfo.ini says the version.
        internal static byte[] LoaderZip(string version)
        {
            using (var memory = new MemoryStream())
            {
                using (var zip = new ZipArchive(memory, ZipArchiveMode.Create, true))
                {
                    Action<string, string> add = delegate(string name, string text) { using (var w = new StreamWriter(zip.CreateEntry(name).Open())) w.Write(text); };
                    add("modinfo.ini", "name=SF6 Slots Loader\r\nversion=" + version + "-custom\r\nauthor=Fixture\r\nNameAsBundle=SF6 Slots Loader\r\n");
                    add("amd_ags_x64.dll", "fixture loader proxy " + version + new string('x', 2048));
                    add("amd_ags_x64_real.dll", "genuine AMD AGS library");
                    add("reframework/plugins/SF6_CostumeSlotsNative.dll", "fixture plugin " + version);
                    add("reframework/data/SF6_Costumes_Data/loader/version.txt", version);
                }
                return memory.ToArray();
            }
        }

        // 1.0.19: a loader zip with more files (path, text) beside the usual ones.
        internal static byte[] LoaderZip(string version, params string[] extra)
        {
            using (var memory = new MemoryStream())
            {
                using (var zip = new ZipArchive(memory, ZipArchiveMode.Create, true))
                using (var source = new ZipArchive(new MemoryStream(LoaderZip(version)), ZipArchiveMode.Read))
                {
                    foreach (ZipArchiveEntry e in source.Entries) using (Stream from = e.Open()) using (Stream to = zip.CreateEntry(e.FullName).Open()) from.CopyTo(to);
                    for (int i = 0; i + 1 < extra.Length; i += 2) using (var w = new StreamWriter(zip.CreateEntry(extra[i]).Open())) w.Write(extra[i + 1]);
                }
                return memory.ToArray();
            }
        }
        private static ReplaceMod InstallZip(ReplaceEngine engine, string zip, string name)
        {
            ModPackage package = PackageReader.Load(zip, "");
            CompositionPlan plan = Composer.Plan(package, Composer.DefaultSelection(package, true), true);
            ReplacePlan prepared; return ReplacePlanner.PrepareAndInstall(plan, "", engine, name, false, null, out prepared);
        }
        private static string GameText(string game, string rel) { string p = Path.Combine(game, rel.Replace('/', '\\')); return File.Exists(p) ? File.ReadAllText(p) : null; }

        // The maintainer's case: an old test script was at the fork's path before the fork was first installed; the fork
        // (1.10.9) backed it up; the suite line (no such script) replaced the fork's record and the old script came back.
        private static void LoaderSwitch(string root)
        {
            const string lua = "reframework/autorun/SlotsloaderOpponentOutfitSummary.lua", other = "reframework/autorun/other_tool.lua";
            ReplaceChecks.Fixture f = ReplaceChecks.Create(Path.Combine(root, "loader-switch"), true, ReplaceMethods.Loose);
            var config = new AppConfig { GameRoot = f.Game, Libraries = new List<string>(), SevenZipPath = "" };
            var probe = new FakeProcessProbe(); IProcessProbe previousProbe = GameProcesses.Probe; GameProcesses.Probe = probe;
            try
            {
                ReplaceEngine engine = ReplaceEngine.ForConfig(config);
                string ignored; foreach (ReplaceMod m in engine.LoadState().Mods.ToList()) engine.Uninstall(m.Id, false, out ignored);
                string oldScript = "-- an old test script from before the fork " + new string('o', 1700);
                File.WriteAllText(Path.Combine(f.Game, lua.Replace('/', '\\')), oldScript);
                File.WriteAllText(Path.Combine(f.Game, other.Replace('/', '\\')), "the user's own script");
                string genuine = GameText(f.Game, "amd_ags_x64.dll");
                string zips = Path.Combine(root, "loader-switch-zips"); Directory.CreateDirectory(zips);
                string fork = Path.Combine(zips, "SF6_Slotsloader_Fork_v1.10.9.zip"); File.WriteAllBytes(fork, LoaderZip("1.10.9", lua, "-- the fork's summary script"));
                string suite = Path.Combine(zips, "SF6_SlotsLoader_v1.27.7.zip"); File.WriteAllBytes(suite, LoaderZip("1.27.7"));
                ReplaceMod forkRecord = InstallZip(engine, fork, "Slotsloader Fork");
                ReplaceState s = engine.LoadState();
                // 1.0.19 no longer keeps a file at a Slotsloader's own path as an original (the takeover rule). The state a
                // 1.0.18 install left (the old script backed up as the fork's original) is written as it was.
                Require(GameText(f.Game, lua) == "-- the fork's summary script" && !s.Originals.Any(o => o.Path == lua) && s.Originals.Any(o => o.Path == "amd_ags_x64.dll"), "the fork installed over the old script; 1.0.19 keeps no original of it");
                string oldBackup = Path.Combine(root, "loader-switch-1.0.18-backup.bin"); File.WriteAllText(oldBackup, oldScript);
                s.Originals.Add(new OriginalBackup { Path = lua, Backup = oldBackup, Sha256 = ReplaceEngine.Sha(oldBackup), Size = new FileInfo(oldBackup).Length });
                DurableFile.WriteJson(engine.StatePath, s);
                string source; string from = InstalledLoader.Version(forkRecord, out source);
                ReleaseOffer approved = ReleaseOffer.Approved(LoaderPin.FromList(LoaderChecks.ListJson("1.27.7", "v1.40.0", "SF6_SlotsLoader_v1.27.7.zip", 10, new string('d', 64), "", "")));
                Require(from == "1.10.9-custom" && UpdateCheck.LoaderUpdate(approved, from, false) == approved, "the fork is offered 1.27.7: " + from);
                // The suite line replaces the fork's record in one step (the planner finds the Slotsloader record itself).
                ReplaceMod suiteRecord = InstallZip(engine, suite, "SF6 Slots Loader");
                s = engine.LoadState();
                Require(s.Mods.Count == 1 && s.Mods[0].Id == suiteRecord.Id && s.Find(forkRecord.Id) == null && InstalledLoader.Version(suiteRecord, out source) == "1.27.7-custom", "one step, one record: " + s.Mods.Count + " records");
                Require(GameText(f.Game, lua) == null && !s.Originals.Any(o => o.Path == lua), "the old script came back (or its backup stayed): " + (GameText(f.Game, lua) ?? "gone") + " / " + String.Join(", ", s.Originals.Select(o => o.Path)));
                Require(s.Originals.Count(o => o.Path == "amd_ags_x64.dll") == 1 && GameText(f.Game, "amd_ags_x64.dll") != genuine && GameText(f.Game, other) == "the user's own script", "the genuine library must stay backed up and other files alone");
                Require(File.ReadAllText(Path.Combine(AppConfig.DataDir, "log.txt")).Contains("Slotsloader replaced: " + lua + " removed with the old loader"), "the dropped original must be logged");
                // Uninstall: the game's own library back, the plugin gone, the old script not back.
                engine.Uninstall(suiteRecord.Id, false, out ignored);
                s = engine.LoadState();
                Require(GameText(f.Game, "amd_ags_x64.dll") == genuine && GameText(f.Game, LoaderCostumePak.PluginPath) == null && GameText(f.Game, lua) == null && s.Originals.Count == 0, "uninstall after the switch");
                // An ordinary tool mod: its original comes back on uninstall, and when another build without that file replaces it.
                string toolA = Path.Combine(zips, "Other Tool v1.zip"), toolB = Path.Combine(zips, "Other Tool v2.zip");
                WriteZip(toolA, other, "tool v1", "reframework/autorun/other_tool_data.lua", "data v1"); WriteZip(toolB, "reframework/autorun/other_tool_data.lua", "data v2");
                ReplaceMod a = InstallZip(engine, toolA, "Other Tool");
                Require(GameText(f.Game, other) == "tool v1", "the ordinary tool mod installed");
                engine.Uninstall(a.Id, false, out ignored);
                Require(GameText(f.Game, other) == "the user's own script", "an ordinary mod's original must come back on uninstall");
                a = InstallZip(engine, toolA, "Other Tool");
                ModPackage pb = PackageReader.Load(toolB, ""); CompositionPlan cb = Composer.Plan(pb, Composer.DefaultSelection(pb, true), true);
                ReplacePlan prepared; ReplacePlanner.PrepareAndInstall(cb, "", engine, "Other Tool", false, a.Id, out prepared);
                Require(GameText(f.Game, other) == "the user's own script" && GameText(f.Game, "reframework/autorun/other_tool_data.lua") == "data v2", "an ordinary mod replaced by a build without the file must still give the original back");
            }
            finally { CleanState(config); GameProcesses.Probe = previousProbe; }
        }
        private static void WriteZip(string path, params string[] entries)
        {
            using (var zip = ZipFile.Open(path, ZipArchiveMode.Create))
                for (int i = 0; i + 1 < entries.Length; i += 2) using (var w = new StreamWriter(zip.CreateEntry(entries[i]).Open())) w.Write(entries[i + 1]);
        }

        // A Slotsloader copied in by hand: the approved one installed through the Manager takes over.
        private static void Takeover(string root)
        {
            ReplaceChecks.Fixture f = ReplaceChecks.Create(Path.Combine(root, "takeover"), true, ReplaceMethods.Loose);
            var config = new AppConfig { GameRoot = f.Game, Libraries = new List<string>(), SevenZipPath = "" };
            var probe = new FakeProcessProbe(); IProcessProbe previousProbe = GameProcesses.Probe; GameProcesses.Probe = probe;
            try
            {
                ReplaceEngine engine = ReplaceEngine.ForConfig(config);
                string ignored; foreach (ReplaceMod m in engine.LoadState().Mods.ToList()) engine.Uninstall(m.Id, false, out ignored);
                string genuine = GameText(f.Game, "amd_ags_x64.dll");
                // By hand: the proxy over the game's library, the genuine one as amd_ags_x64_real.dll, the plugin and data, the user's costume mods and settings.
                byte[] handZip = LoaderZip("1.27.3");
                using (var zip = new ZipArchive(new MemoryStream(handZip), ZipArchiveMode.Read))
                    foreach (ZipArchiveEntry e in zip.Entries.Where(e => e.Name.Length > 0 && e.Name != "modinfo.ini"))
                    {
                        string to = Path.Combine(f.Game, e.FullName.Replace('/', '\\')); Directory.CreateDirectory(Path.GetDirectoryName(to));
                        using (Stream s = e.Open()) using (var o = File.Create(to)) s.CopyTo(o);
                    }
                File.WriteAllText(Path.Combine(f.Game, "amd_ags_x64_real.dll"), genuine);
                string costume = Path.Combine(f.Game, @"reframework\costume_mods\Cammy\my outfit.zip"), settings = Path.Combine(f.Game, LoaderFlags.PluginSettingsRelative);
                Directory.CreateDirectory(Path.GetDirectoryName(costume)); File.WriteAllText(costume, "the user's costume mod");
                Directory.CreateDirectory(Path.GetDirectoryName(settings)); File.WriteAllText(settings, "{\"menu_outfit_options\": true, \"select_options_key\": \"C\"}");   // 3 Dec 2026: the costume options key is the Manager's (always on); the plugin's own key is the user's data
                // 1.0.19: what a hand-installed Slotsloader Fork leaves that the new loader does not ship: a file with a known
                // fork file's exact bytes goes (a copy is kept); the same path edited by the user, and other files, stay.
                const string forkLua = "reframework/autorun/SlotsloaderOpponentOutfitSummary.lua", forkDoc = "reframework/costume_mods/README.txt", userLua = "reframework/autorun/my_script.lua";
                string forkText = "-- the fork's summary script (fixture)", editedDoc = "the fork's README, edited by the user";
                File.WriteAllText(Path.Combine(f.Game, forkLua.Replace('/', '\\')), forkText); File.WriteAllText(Path.Combine(f.Game, forkDoc.Replace('/', '\\')), editedDoc); File.WriteAllText(Path.Combine(f.Game, userLua.Replace('/', '\\')), "the user's script");
                ReplaceEngine.ForkLeftovers.Extra[forkLua] = new[] { Sha(B(forkText)) }; ReplaceEngine.ForkLeftovers.Extra[forkDoc] = new[] { Sha(B("the fork's README as shipped")) };
                Require(ReplaceEngine.ForkLeftovers.Table.ContainsKey(forkLua) && ReplaceEngine.ForkLeftovers.Table[forkLua][0] == "601CD2DE240470A700285CBDFC1F91CB9B922A20F11D8A40E0A91438243BBF49", "the real fork 1.10.9 script must be listed");
                string handProxy = GameText(f.Game, "amd_ags_x64.dll");
                Require(LoaderCostumePak.LoaderPresent(f.Game) && InstalledLoader.Record(engine.LoadState()) == null, "the fixture loader installed by hand");
                string approvedZip = Path.Combine(root, "takeover-zips", "SF6_SlotsLoader_v1.27.4.zip"); Directory.CreateDirectory(Path.GetDirectoryName(approvedZip)); File.WriteAllBytes(approvedZip, LoaderZip("1.27.4"));
                ReplaceMod record = InstallZip(engine, approvedZip, "SF6 Slots Loader");
                ReplaceState st = engine.LoadState();
                Require(InstalledLoader.Record(st) != null && InstalledLoader.Record(st).Id == record.Id && GameText(f.Game, LoaderCostumePak.PluginPath) == "fixture plugin 1.27.4" && GameText(f.Game, "amd_ags_x64.dll") != handProxy, "taken over: the approved files are in place");
                Require(st.Originals.Count == 1 && st.Originals[0].Path == "amd_ags_x64.dll" && File.ReadAllText(st.Originals[0].Backup) == genuine, "only the game's own library may be an original, and it must be the genuine one: " + String.Join(", ", st.Originals.Select(o => o.Path + "=" + File.ReadAllText(o.Backup).Substring(0, Math.Min(24, File.ReadAllText(o.Backup).Length)))));
                Require(File.ReadAllText(costume) == "the user's costume mod" && LoaderFlags.Read(settings, "menu_outfit_options") == true, "the user's costume mods and the loader's settings must stay (the Manager adds its own switches to the settings now; the user's key keeps its value)");
                Require(File.ReadAllText(Path.Combine(AppConfig.DataDir, "log.txt")).Contains("Slotsloader taken over: "), "the takeover must be logged");
                string[] kept = Directory.GetFiles(AppConfig.DataDir, "*", SearchOption.AllDirectories).Where(x => x.IndexOf("takeover-leftovers", StringComparison.OrdinalIgnoreCase) >= 0).ToArray();
                Require(GameText(f.Game, forkLua) == null && kept.Length == 1 && File.ReadAllText(kept[0]) == forkText && kept[0].EndsWith(forkLua.Replace('/', '\\'), StringComparison.OrdinalIgnoreCase)
                    && File.ReadAllText(Path.Combine(AppConfig.DataDir, "log.txt")).Contains("Slotsloader taken over: " + forkLua + " (a file of Slotsloader Fork that the new loader does not ship) removed; a copy is kept at "), "the fork's leftover script must go, with a copy and a log line: " + String.Join(", ", kept));
                Require(GameText(f.Game, forkDoc) == editedDoc && GameText(f.Game, userLua) == "the user's script" && !st.Originals.Any(o => o.Path == forkLua), "an edited fork file and the user's own files must stay");
                engine.Uninstall(record.Id, false, out ignored);
                Require(GameText(f.Game, "amd_ags_x64.dll") == genuine && GameText(f.Game, LoaderCostumePak.PluginPath) == null && GameText(f.Game, "amd_ags_x64_real.dll") == null && engine.LoadState().Originals.Count == 0, "uninstall: the game's own library, no loader file of the hand install back");
                Require(File.ReadAllText(costume) == "the user's costume mod" && LoaderFlags.ReadText(settings, "select_options_key") == "C", "the user's data must stay after the uninstall");
                Require(GameText(f.Game, forkLua) == null && GameText(f.Game, forkDoc) == editedDoc, "the fork's leftover must not come back at the uninstall");
            }
            finally { ReplaceEngine.ForkLeftovers.Extra.Clear(); CleanState(config); GameProcesses.Probe = previousProbe; }
        }
        // 1.0.22 (the user's SF6 would not start, 2026-11-23): a Slotsloader left in the game folder without its plugin (a
        // "Restore to vanilla" removes it) and with a proxy build not in KnownBuilds. Taken over, then "Turn outfit mods
        // off": the game must get AMD's own amd_ags_x64.dll back, never the old proxy without its amd_ags_x64_real.dll.
        private static void TakeoverWithoutPlugin(string root)
        {
            ReplaceChecks.Fixture f = ReplaceChecks.Create(Path.Combine(root, "takeover-noplugin"), true, ReplaceMethods.Loose);
            var config = new AppConfig { GameRoot = f.Game, Libraries = new List<string>(), SevenZipPath = "" };
            var probe = new FakeProcessProbe(); IProcessProbe previousProbe = GameProcesses.Probe; GameProcesses.Probe = probe;
            try
            {
                ReplaceEngine engine = ReplaceEngine.ForConfig(config);
                string ignored; foreach (ReplaceMod m in engine.LoadState().Mods.ToList()) engine.Uninstall(m.Id, false, out ignored);
                string genuine = GameText(f.Game, "amd_ags_x64.dll"), handProxy = "fixture loader proxy, a build no table knows" + new string('y', 4096);
                Action handInstall = delegate
                {
                    File.WriteAllText(Path.Combine(f.Game, "amd_ags_x64.dll"), handProxy);
                    File.WriteAllText(Path.Combine(f.Game, "amd_ags_x64_real.dll"), genuine);
                    string data = Path.Combine(f.Game, @"reframework\data\SF6_Costumes_Data\loader"); Directory.CreateDirectory(data); File.WriteAllText(Path.Combine(data, "version.txt"), "1.27.3.14");
                    Require(!File.Exists(Path.Combine(f.Game, LoaderCostumePak.PluginPath.Replace('/', '\\'))), "the fixture's hand install has no plugin");
                };
                string approvedZip = Path.Combine(root, "takeover-noplugin-zips", "SF6_SlotsLoader_v1.27.5.zip"); Directory.CreateDirectory(Path.GetDirectoryName(approvedZip)); File.WriteAllBytes(approvedZip, LoaderZip("1.27.5"));

                // A record made by the 1.0.21 rule (the genuine library not recognised): its kept "original" is the proxy.
                handInstall();
                ReplaceMod record = InstallZip(engine, approvedZip, "SF6 Slots Loader");
                ReplaceState st = engine.LoadState();
                Require(st.Originals.Count == 1 && File.ReadAllText(st.Originals[0].Backup) == handProxy, "fixture: without the genuine library known, the old rule keeps the proxy as the original");
                KnownBuilds.Extra[ReplaceEngine.Sha(B(genuine))] = "the game's own amd_ags_x64.dll (fixture)";
                engine.SetModsOff(true);
                Require(GameText(f.Game, "amd_ags_x64.dll") == genuine && GameText(f.Game, "amd_ags_x64_real.dll") == null, "outfit mods off with the old record: AMD's own amd_ags_x64.dll must be back, not the proxy without its _real file: " + (GameText(f.Game, "amd_ags_x64.dll") ?? "(none)").Substring(0, 20));
                Require(File.ReadAllText(Path.Combine(AppConfig.DataDir, "log.txt")).Contains("is put back from the genuine amd_ags_x64_real.dll"), "the fallback must be logged");
                engine.SetModsOff(false);
                st = engine.LoadState();
                Require(GameText(f.Game, "amd_ags_x64.dll") != genuine && GameText(f.Game, "amd_ags_x64_real.dll") == genuine && st.Originals.Count == 1 && File.ReadAllText(st.Originals[0].Backup) == genuine, "back on: the loader's proxy in place and the genuine library kept as the original");
                engine.Uninstall(record.Id, false, out ignored);
                Require(GameText(f.Game, "amd_ags_x64.dll") == genuine, "uninstall after back on: the game's own library");

                // The new rule: the genuine amd_ags_x64_real.dll beside an unknown non-AMD file marks an outside proxy.
                handInstall();
                record = InstallZip(engine, approvedZip, "SF6 Slots Loader");
                st = engine.LoadState();
                Require(st.Originals.Count == 1 && File.ReadAllText(st.Originals[0].Backup) == genuine, "takeover without the plugin: the genuine library must be the original");
                engine.SetModsOff(true);
                Require(GameText(f.Game, "amd_ags_x64.dll") == genuine && GameText(f.Game, "amd_ags_x64_real.dll") == null, "outfit mods off: the game's own library");
                engine.SetModsOff(false);
                engine.Uninstall(record.Id, false, out ignored);
                Require(GameText(f.Game, "amd_ags_x64.dll") == genuine && engine.LoadState().Originals.Count == 0, "uninstall: the game's own library, no original left");
            }
            finally { KnownBuilds.Extra.Clear(); CleanState(config); GameProcesses.Probe = previousProbe; }
        }
        // The engine's state is this run's one Data folder: what a check installed is uninstalled again (or the record
        // dropped), so the next check can use another fixture game.
        private static void CleanState(AppConfig config)
        {
            try
            {
                ReplaceEngine engine = ReplaceEngine.ForConfig(config); string ignored;
                foreach (ReplaceMod m in engine.LoadState().Mods.ToList()) engine.Uninstall(m.Id, false, out ignored, DriftChoice.RestoreOriginal);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); try { File.Delete(ReplaceEngine.ForConfig(config).StatePath); } catch (IOException) { } }
        }

        // Update, What's new, Skip this version, ✕ (the last one stands in the card's corner)
        private static List<FlatButton> ToastButtons(Panel toast) { return toast.Controls.OfType<FlowLayoutPanel>().Single().Controls.OfType<FlatButton>().Concat(toast.Controls.OfType<FlatButton>()).ToList(); }

        private sealed class Asset { internal string Name; internal byte[] Body; internal bool Digest = true; }
        private static Dictionary<string, object> Release(LoaderChecks.LoopbackServer server, string tag, bool pre, bool draft, params Asset[] assets)
        {
            var list = new List<object>();
            foreach (Asset a in assets)
            {
                string path = "/dl/" + tag + "/" + a.Name;
                server.Routes[path] = new LoaderChecks.LoopbackServer.Route { Body = a.Body };
                var d = new Dictionary<string, object> { { "name", a.Name }, { "size", a.Body.Length }, { "browser_download_url", server.Base + path } };
                if (a.Digest) d["digest"] = "sha256:" + Sha(a.Body).ToLowerInvariant();
                list.Add(d);
            }
            return new Dictionary<string, object> { { "tag_name", tag }, { "name", tag }, { "draft", draft }, { "prerelease", pre }, { "html_url", "https://github.com/" + LoaderPin.Repo + "/releases/tag/" + tag }, { "assets", list.ToArray() } };
        }
        // 1.0.19: the approved list names this zip (file SF6_SlotsLoader_v<version>.zip in release v<version>), served beside it.
        private static void Approve(LoaderChecks.LoopbackServer server, string version, byte[] zip)
        {
            string file = "SF6_SlotsLoader_v" + version + ".zip";
            server.Routes["/dl/approved/v" + version + "/" + file] = new LoaderChecks.LoopbackServer.Route { Body = zip };
            server.Routes["/dependencies.json"] = new LoaderChecks.LoopbackServer.Route { Body = B(LoaderChecks.ListJson(version, "v" + version, file, zip.Length, Sha(zip).ToLowerInvariant(), ",\"native_core\":{\"version\":\"0.9.14\"}", "")) };
        }
        private static void Publish(LoaderChecks.LoopbackServer server, params Dictionary<string, object>[] releases)
        {
            server.Routes["/releases"] = new LoaderChecks.LoopbackServer.Route { Body = B(new JavaScriptSerializer().Serialize(releases)) };
        }

        // 25 Dec 2026: the offer to a Manager of this version when these releases are out: "1.6 2026-12-20", a test build "1.7 2027-01-05 pre".
        private static string Offered(LoaderChecks.LoopbackServer server, string running, bool pre, params string[] releases)
        {
            var list = new List<Dictionary<string, object>>();
            foreach (string[] p in releases.Select(r => r.Split(' ')))
            {
                Dictionary<string, object> r = Release(server, "manager-v" + p[0], p.Contains("pre"), p.Contains("draft"), new Asset { Name = "Slotsloader-Manager-" + p[0] + "-portable.zip", Body = B("zip " + p[0]) });
                if (p[1] != "-") r["published_at"] = p[1] + "T12:00:00Z";
                list.Add(r);
            }
            var got = new List<string>();
            for (int i = 0; i < 2; i++, list.Reverse())   // the order GitHub lists them in must not matter
            {
                Publish(server, list.ToArray());
                UpdateCheckResult result = UpdateCheck.Check(pre, UpdateCheck.ParseVersion(running));
                result = new JavaScriptSerializer().Deserialize<UpdateCheckResult>(new JavaScriptSerializer().Serialize(result));   // as kept in Data
                ReleaseOffer offer = UpdateCheck.ManagerUpdate(result, UpdateCheck.ParseVersion(running));
                got.Add(offer == null ? "none" : offer.Version);
            }
            return got[0] == got[1] ? got[0] : got[0] + " or " + got[1];
        }
        private static void VersionOrder(LoaderChecks.LoopbackServer server, List<string> report)
        {
            string[] small = { "1.5 2026-12-19", "1.6 2026-12-20", "1.61 2026-12-28" }, next = small.Concat(new[] { "1.7 2027-01-05" }).ToArray();
            string[] nine = next.Concat(new[] { "1.8 2027-02-01", "1.9 2027-03-01" }).ToArray(), ten = nine.Concat(new[] { "1.10 2027-04-01" }).ToArray(), eleven = ten.Concat(new[] { "1.11 2027-05-01" }).ToArray();
            string[] skipped = { "1.7 2027-01-05", "1.8 2027-02-01", "1.10 2027-04-01" };
            int cases = 0;
            Action<string, string, string[]> expect = delegate(string running, string offer, string[] releases) { cases++; string got = Offered(server, running, false, releases); Require(got == offer, "a Manager " + running + " is offered " + got + ", not " + offer + " (out: " + String.Join(", ", releases) + ")"); };
            // 1.61 is a small update of 1.6: offered to it, and 1.7 is newer than both
            expect("1.6", "1.61", small); expect("1.61", "none", small); expect("1.5", "1.61", small);
            expect("1.5", "1.7", next); expect("1.6", "1.7", next); expect("1.61", "1.7", next); expect("1.7", "none", next);
            expect("1.7", "none", small);   // a test build of 1.7, not published yet
            expect("1.61", "1.62", small.Concat(new[] { "1.62 2026-12-30" }).ToArray()); expect("1.61", "1.6.2", small.Concat(new[] { "1.6.2 2026-12-30" }).ToArray()); expect("1.6.2", "1.7", next.Concat(new[] { "1.6.2 2026-12-30" }).ToArray());
            // 1.10 comes after 1.9, and the ones after it go by number
            expect("1.61", "1.9", nine); expect("1.9", "1.10", ten); expect("1.7", "1.10", ten); expect("1.61", "1.10", ten); expect("1.10", "none", ten); expect("1.11", "none", ten);
            expect("1.10", "1.11", eleven); expect("1.9", "1.11", eleven); expect("1.11", "none", eleven); expect("1.11", "none", eleven.Concat(new[] { "1.10.1 2027-05-20" }).ToArray());
            expect("1.8", "1.10", skipped); expect("1.10", "none", skipped); expect("1.10", "1.11", skipped.Concat(new[] { "1.11 2027-05-01" }).ToArray());   // no 1.9 was ever out
            // a late fix of an older version is no update of a newer one
            expect("1.6", "none", new[] { "1.5 2026-12-19", "1.6 2026-12-20", "1.5.1 2026-12-28" }); expect("1.5", "1.6", new[] { "1.5 2026-12-19", "1.6 2026-12-20", "1.5.1 2026-12-28" });
            expect("1.10", "none", ten.Concat(new[] { "1.9.1 2027-04-20" }).ToArray()); expect("1.61", "none", small.Concat(new[] { "1.5.1 2026-12-30" }).ToArray());
            // the older numbering, another first number, releases without a date (by number, as before)
            expect("1.0.9", "1.1", new[] { "1.0.9 2026-10-20", "1.0.29 2026-12-07", "1.1 2026-12-08" }); expect("1.0.9", "1.0.29", new[] { "1.0.9 2026-10-20", "1.0.29 2026-12-07" }); expect("1.0.29", "1.1", new[] { "1.0.29 2026-12-07", "1.1 2026-12-08" });
            expect("1.61", "2.0", eleven.Concat(new[] { "2.0 2027-06-01" }).ToArray()); expect("1.11", "2.0", eleven.Concat(new[] { "2.0 2027-06-01" }).ToArray()); expect("2.0", "none", eleven.Concat(new[] { "2.0 2027-06-01" }).ToArray());
            expect("1.9", "1.10", new[] { "1.9 -", "1.10 -" }); expect("1.6", "1.7", new[] { "1.6 -", "1.7 -" });
            // a test build is offered only with the setting, a draft never
            string[] test = small.Concat(new[] { "1.7 2027-01-05 pre", "1.8 2027-01-06 draft" }).ToArray();
            expect("1.61", "none", test); Require(Offered(server, "1.61", true, test) == "1.7", "test builds on: 1.61 must be offered the 1.7 test build");
            // a kept check of another Manager version (after an update or a rollback)
            Publish(server, next.Select(x => x.Split(' ')).Select(p => { var r = Release(server, "manager-v" + p[0], false, false, new Asset { Name = "Slotsloader-Manager-" + p[0] + "-portable.zip", Body = B("zip " + p[0]) }); r["published_at"] = p[1] + "T12:00:00Z"; return r; }).ToArray());
            UpdateCheckResult kept = UpdateCheck.Check(false, UpdateCheck.ParseVersion("1.61"));
            Require(kept.Manager.Version == "1.7" && UpdateCheck.ManagerUpdate(kept, UpdateCheck.ParseVersion("1.61")) != null && UpdateCheck.ManagerUpdate(kept, UpdateCheck.ParseVersion("1.7")) == null && UpdateCheck.ManagerUpdate(kept, UpdateCheck.ParseVersion("1.6")) != null, "a kept check after the update to 1.7, and after going back to 1.6");
            var old = new UpdateCheckResult { Ok = true, Manager = new ReleaseOffer { Product = UpdateProducts.Manager, Version = "1.61" } };   // kept by a Manager without this
            Require(UpdateCheck.ManagerUpdate(old, UpdateCheck.ParseVersion("1.7")) == null, "1.61 from an older Manager's kept check is offered to 1.7");
            // Slotsloader's own versions stay numbers
            ReleaseOffer loader = ReleaseOffer.Approved(LoaderPin.FromList(LoaderChecks.ListJson("1.47.0.1", "v1.47.0.1", "SF6_SlotsLoader_v1.47.0.1.zip", 1234, new string('c', 64), "", "")));
            Require(UpdateCheck.LoaderUpdate(loader, "1.9.8", false) == loader && UpdateCheck.LoaderUpdate(loader, "1.42.0.2", false) == loader && UpdateCheck.GoesBack(loader, "1.48") && !UpdateCheck.GoesBack(loader, "1.7"), "Slotsloader's versions compare by number");
            report.Add("  " + cases + " cases, each with the releases listed both ways");
        }

        internal static int Run(string root)
        {
            root = Path.GetFullPath(root);
            if (Directory.Exists(root) && Directory.EnumerateFileSystemEntries(root).Any()) throw new IOException("Choose a new folder for the update checks.");
            Directory.CreateDirectory(root);
            var report = new List<string>(); int failures = 0;
            Action<string, Action> check = delegate(string name, Action body)
            {
                var clock = Stopwatch.StartNew();
                try { body(); report.Add("PASS " + name + " (" + clock.ElapsedMilliseconds + " ms)"); }
                catch (Exception ex) { failures++; report.Add("FAIL " + name + ": " + ex.Message); Program.Log(ex); }
            };
            string previousApi = UpdateCheck.ApiUrl; bool previousHttp = SafeHttp.AllowLoopbackHttp;
            string settingsFile = UpdateSettings.FilePath; byte[] savedSettings = File.Exists(settingsFile) ? File.ReadAllBytes(settingsFile) : null;
            using (var server = new LoaderChecks.LoopbackServer())
            try
            {
                SafeHttp.AllowLoopbackHttp = true; UpdateCheck.ApiUrl = server.Base + "/releases";
                // 1.0.19: the approved list on the fixture server; its download URLs point there too (DependencyList.TestDownloadBase).
                UpdateCheck.ListUrl = server.Base + "/dependencies.json"; DependencyList.TestDownloadBase = server.Base + "/dl/approved";
                // The install link's fallback pin for these checks, whatever the build pins.
                UpdateCheck.PinOverride = LoaderPin.FromList(LoaderChecks.ListJson("1.9.7", "v1.9.7", "SF6_SlotsLoader_v1.9.7.zip", 1, new string('A', 64), "", ""));
                byte[] l197 = LoaderZip("1.9.7"), l198 = LoaderZip("1.9.8"), l199 = LoaderZip("1.9.9"), l200 = LoaderZip("2.0.0"), l196 = LoaderZip("1.9.6");
                byte[] portable = B("not a real zip"), other = B("other zip");
                string sums = Sha(portable) + "  Slotsloader-Manager-" + Next + "-portable.zip\n" + Sha(other) + "  extras.zip\n";
                Func<Dictionary<string, object>[]> catalogue = delegate
                {
                    return new[] {
                        // Old loader-v* releases stay in this repository for Managers 1.0.18 and older: 1.0.19 never reads them.
                        Release(server, "loader-v1.9.7", false, false, new Asset { Name = "SF6_SlotsLoader_v1.9.7.zip", Body = l197 }),
                        Release(server, "loader-v1.9.9", false, false, new Asset { Name = "SF6_SlotsLoader_v1.9.9.zip", Body = l199 }),
                        Release(server, "loader-v2.0.0", false, false, new Asset { Name = "SF6_SlotsLoader_v2.0.0.zip", Body = l200, Digest = false }),
                        Release(server, "manager-v" + Next, false, false, new Asset { Name = "Slotsloader-Manager-" + Next + "-portable.zip", Body = portable, Digest = false }, new Asset { Name = "extras.zip", Body = other, Digest = false }, new Asset { Name = "SHA256SUMS.txt", Body = B(sums), Digest = false }),
                        Release(server, "manager-v" + After, false, false, new Asset { Name = "Slotsloader-Manager-" + After + "-portable.zip", Body = portable, Digest = false }),
                        Release(server, "manager-v9.0.0", false, true, new Asset { Name = "Slotsloader-Manager-9.0.0-portable.zip", Body = portable }),
                        Release(server, "installer-v2.0.0", false, false, new Asset { Name = "SF6-SlotsLoader-Installer-2.0.0-portable.zip", Body = other }),
                        Release(server, "something-else-v5", false, false, new Asset { Name = "x.zip", Body = other })
                    };
                };
                Publish(server, catalogue());
                Approve(server, "1.9.8", l198);

                check("28 Dec 2026, the text of the update notice: the hand-written 'In short' section of the release notes, plain text, whole lines, short; notes without one give none", NewsText);
                check("28 Dec 2026, its way: the Manager's from its release, Slotsloader's and Native Core's one line from the approved list, read with it at a start and with a check; without one, or with a wrong one, the update is offered as before", delegate { NewsRead(server, l198); Publish(server, catalogue()); Approve(server, "1.9.8", l198); });
                check("1.0.19: the Slotsloader offer is the approved entry of dependencies.json (the loader-v* releases are not read); the Manager's releases as before: highest tagged version, drafts skipped, pre-releases only with the setting, a release without a verifiable checksum refused and logged, the *-portable.zip verified through SHA256SUMS.txt", delegate
                {
                    UpdateCheckResult off = UpdateCheck.Check(false), on = UpdateCheck.Check(true);
                    Require(off.Ok && off.Loader != null && off.Loader.Version == "1.9.8" && off.Loader.IsApproval && off.Loader.Sha256 == Sha(l198) && off.Loader.Size == l198.Length && off.Loader.Tag == "v1.9.8"
                        && off.Loader.Url == server.Base + "/dl/approved/v1.9.8/SF6_SlotsLoader_v1.9.8.zip" && off.Loader.HtmlUrl == "https://github.com/Wael3rd/SF6-ModSuite/releases/tag/v1.9.8" && off.ListReason == "", "approved: " + (off.Loader == null ? off.ListReason : off.Loader.Tag + " " + off.Loader.Url));
                    Require(on.Loader != null && on.Loader.Version == "1.9.8" && !on.Loader.Prerelease, "pre-releases on: the approved entry still: " + (on.Loader == null ? "none" : on.Loader.Version));
                    Require(!off.Refused.Concat(on.Refused).Any(r => r.StartsWith("loader-")), "a loader-v* release was read: " + String.Join("; ", off.Refused));
                    Require(off.Refused.Any(r => r.StartsWith("manager-v" + After + ": ") && r.Contains("no SHA-256 digest and the release has no SHA256SUMS.txt")), "refused: " + String.Join("; ", off.Refused));
                    string ignoredProduct, ignoredVersion;   // 1.0.0: a private-build tag is never a Manager release
                    Require(!UpdateCheck.ProductOf("installer-v2.0.0", out ignoredProduct, out ignoredVersion) && UpdateCheck.ProductOf("manager-v1.0.0", out ignoredProduct, out ignoredVersion) && ignoredProduct == UpdateProducts.Manager, "installer-v* tags must be ignored");
                    Require(off.Manager != null && off.Manager.Version == Next && off.Manager.Asset == "Slotsloader-Manager-" + Next + "-portable.zip" && off.Manager.DigestSource == "SHA256SUMS.txt" && off.Manager.Sha256 == Sha(portable), "manager: " + (off.Manager == null ? "none" : off.Manager.Tag + " " + off.Manager.Asset));
                    string log = File.ReadAllText(Path.Combine(AppConfig.DataDir, "log.txt"));
                    Require(log.Contains("Update check: refused manager-v" + After), "the refusal was not logged");
                    report.Add("  approved: Slotsloader " + off.Loader.Version + " (" + off.Loader.Asset + "); manager " + off.Manager.Version + " (" + off.Manager.DigestSource + "); refused: " + String.Join("; ", off.Refused));
                });
                check("1.0.19 the list read: unknown packages (native_core) and keys ignored and logged; a list the parser refuses (no slots_loader entry; the malformed lists are the loader group's) or one over 64 KB is refused and logged, and a missing list or an offline server is a reason, never an exception; the Manager part still works", delegate
                {
                    string why;
                    server.Routes["/dependencies.json"] = new LoaderChecks.LoopbackServer.Route { Body = B(LoaderChecks.ListJson("1.9.8", "v1.9.8", "SF6_SlotsLoader_v1.9.8.zip", l198.Length, Sha(l198).ToLowerInvariant(),
                        ",\"native_core\":{\"name\":\"SF6 Native Core\",\"version\":\"0.9.14\",\"release\":\"v1.37.0\",\"file\":\"SF6_NativeCore_0.9.14.zip\",\"size\":684069,\"sha256\":\"" + new string('b', 64) + "\"},\"something_new\":{\"x\":[1]}", ",\"updated\":\"2026-11-16\"")) };
                    ReleaseOffer read = UpdateCheck.ReadList(out why);
                    Require(read != null && read.Version == "1.9.8" && read.Sha256 == Sha(l198) && why == "" && File.ReadAllText(Path.Combine(AppConfig.DataDir, "log.txt")).Contains("not used here: something_new"), "unknown packages: " + why);   // 26 Nov 2026: native_core is used now (DependencyList.Core)
                    // 26 Nov 2026: the list's Native Core is read too, kept per Manager version like the loader's, and offered
                    // over an older core the Manager installed (never going back).
                    ReleaseOffer core;
                    UpdateCheck.ReadList(out why, out core);
                    Require(core != null && core.Product == UpdateProducts.Core && core.Version == "0.9.14" && core.IsApproval && core.AsPin().Label == "Native Core", "the list's native_core: " + (core == null ? "none" : core.Product + " " + core.Version));
                    var coreSettings = new UpdateSettings(); coreSettings.DismissedCore = "0.9.13"; coreSettings.RememberApprovedCore(core);
                    Require(coreSettings.ApprovedCore() == core && coreSettings.DismissedCore == "" && UpdateCheck.CoreInstallPin(coreSettings).Version == "0.9.14", "approved core kept: " + (coreSettings.ApprovedCore() == null ? "none" : coreSettings.ApprovedCore().Version));
                    coreSettings.ApprovedCoreBy = "0.0.1";
                    Require(coreSettings.ApprovedCore() == null, "an approved core read by another Manager version is not used");
                    Require(UpdateCheck.CoreUpdate(core, "0.9.13") == core && UpdateCheck.CoreUpdate(core, "0.9.14") == null && UpdateCheck.CoreUpdate(core, "0.9.14-mm1") == null && UpdateCheck.CoreUpdate(core, "0.9.15") == null && UpdateCheck.CoreUpdate(core, null) == null,
                        "CoreUpdate: older only");
                    Require(MainForm.SetupButtonText(new SetupNeeds { CoreUpdate = true }) == "Update Native Core" && MainForm.SetupButtonText(new SetupNeeds { CoreUpdate = true, Loader = true }) == "Install dependencies", "setup button for a core update");
                    // 1.0.21: the malformed lists themselves are the loader group's (20 lists through the same DependencyList.Parse);
                    // here one refused list for the log and the Skipped line, and the 64 KB cap of the read.
                    var bad = new Dictionary<string, string> {
                        { "no slots_loader", "{\"format\":1,\"source\":\"Wael3rd/SF6-ModSuite\",\"packages\":{\"native_core\":{}}}" },
                        { "too big", LoaderChecks.ListJson("1.9.8", "v1.9.8", "a.zip", 5, Sha(l198), "", ",\"pad\":\"" + new string('x', 70000) + "\"") } };
                    foreach (var b in bad)
                    {
                        server.Routes["/dependencies.json"] = new LoaderChecks.LoopbackServer.Route { Body = B(b.Value) };
                        UpdateCheckResult r = UpdateCheck.Check(false);
                        Require(r.Ok && r.Loader == null && r.ListReason.Length > 0 && r.Manager != null && MainForm.SkippedSummary(r).Contains("Couldn't read the approved Slotsloader list: " + r.ListReason), b.Key + ": " + r.ListReason + " / " + MainForm.SkippedSummary(r));
                        report.Add("  " + b.Key + ": " + r.ListReason);
                    }
                    Require(File.ReadAllText(Path.Combine(AppConfig.DataDir, "log.txt")).Contains("Update check: refused the approved Slotsloader list: dependencies.json: it has no slots_loader entry."), "a refused list must be logged");
                    server.Routes.Remove("/dependencies.json");
                    UpdateCheckResult missing = UpdateCheck.Check(false);
                    Require(missing.Ok && missing.Loader == null && missing.ListReason.StartsWith("HTTP 404"), "missing list: " + missing.ListReason);
                    UpdateCheck.ListUrl = "http://127.0.0.1:" + LoaderChecks.LoopbackServer.RefusedPort() + "/dependencies.json";
                    Require(UpdateCheck.ReadList(out why) == null && why == "could not connect to 127.0.0.1", "offline list: " + why);
                    UpdateCheck.ListUrl = server.Base + "/dependencies.json"; SafeHttp.RefusedLoopbackPort = 0;
                    Approve(server, "1.9.8", l198);
                });
                check("1.0.19 what is offered: the approved Slotsloader over a different recorded version (newer approved: an update, whoever installed the loader; older approved: going back, only over a loader the Manager installed from an approved zip, never over one the user installed); nothing when equal; the Manager only when newer than the running build; the install link: the approved entry, else the pin", delegate
                {
                    UpdateCheckResult on = UpdateCheck.Check(true);
                    ReleaseOffer approved = on.Loader;
                    Require(UpdateCheck.LoaderUpdate(approved, "1.9.7-custom-game-derived", false).Version == "1.9.8" && UpdateCheck.LoaderUpdate(approved, "1.9.7", true).Version == "1.9.8" && !UpdateCheck.GoesBack(approved, "1.9.7"), "newer approved");
                    Require(UpdateCheck.LoaderUpdate(approved, "1.9.8", true) == null && UpdateCheck.LoaderUpdate(approved, "1.9.8-custom", false) == null && UpdateCheck.LoaderUpdate(approved, "1.9.8.0", true) == null, "equal: nothing");
                    Require(UpdateCheck.LoaderUpdate(approved, "1.9.9", true) == approved && UpdateCheck.GoesBack(approved, "1.9.9"), "an approval taken back: go back to the approved version");
                    Require(UpdateCheck.LoaderUpdate(approved, "1.9.9", false) == null, "a newer loader the user installed is never offered a downgrade");
                    Require(UpdateCheck.LoaderUpdate(approved, null, true) == null && UpdateCheck.LoaderUpdate((ReleaseOffer)null, "1.9.7", true) == null, "no record or no approval: nothing");
                    // Which installs came from an approval: the build's pin, or a zip this Manager read from the list (the record's archive SHA-256).
                    var seen = new UpdateSettings(); seen.RememberApproved(approved, DateTime.UtcNow.ToString("o"));
                    Require(UpdateCheck.FromApproval(new ReplaceMod { ArchiveSha = Sha(l198) }, seen) && UpdateCheck.FromApproval(new ReplaceMod { ArchiveSha = UpdateCheck.PinOverride.Sha256.ToLowerInvariant() }, new UpdateSettings())
                        && !UpdateCheck.FromApproval(new ReplaceMod { ArchiveSha = Sha(l199) }, seen) && !UpdateCheck.FromApproval(new ReplaceMod { ArchiveSha = null }, seen) && !UpdateCheck.FromApproval(null, seen), "approved installs");
                    Require(seen.ApprovedLoader() == approved && seen.ApprovedSeen.SequenceEqual(new[] { Sha(l198) }), "remembered approval");
                    seen.ApprovedBy = "0.0.1"; Require(seen.ApprovedLoader() == null, "a list read by another Manager version is not used");
                    var oldStyle = new ReleaseOffer { Product = UpdateProducts.Loader, Version = "1.9.9", DigestSource = "GitHub digest", Url = "https://github.com/ZZtaii/slotsloader-manager/releases/download/loader-v1.9.9/x.zip" };
                    Require(!oldStyle.IsApproval && UpdateCheck.InstallPin(oldStyle) == UpdateCheck.PinOverride && UpdateCheck.InstallPin(null) == UpdateCheck.PinOverride && UpdateCheck.InstallPin(approved).Version == "1.9.8" && UpdateCheck.InstallPin(approved).Url == approved.Url, "install link: the approved entry, else the pin");
                    Require(UpdateCheck.ManagerUpdate(on, new Version(0, 1, 0, 0)).Version == Next && UpdateCheck.ManagerUpdate(on, NextVersion) == null && UpdateCheck.ManagerUpdate(on, new Version(UpdateCheck.Running.Major, UpdateCheck.Running.Minor + 1, 0, 0)) == null, "manager offers");
                });
                check("1.0.19 versions skipped in between: from any recorded Slotsloader (the fork 1.10.9, a local SF6_SlotsLoader_v1.27.3.14-manager.zip, 1.27.4; read from modinfo.ini or the file name) the offer is the approved 1.27.7 itself, in one step", delegate
                {
                    ReleaseOffer approved = ReleaseOffer.Approved(LoaderPin.FromList(LoaderChecks.ListJson("1.27.7", "v1.40.0", "SF6_SlotsLoader_v1.27.7.zip", 1234, new string('c', 64), "", "")));
                    string dir = Path.Combine(root, "skipped"); Directory.CreateDirectory(dir);
                    var cases = new[] { new[] { "SF6_Slotsloader_Fork_v1.10.9.zip", "1.10.9" }, new[] { "SF6_SlotsLoader_v1.27.3.14-manager.zip", "1.27.3.14" }, new[] { "SF6_SlotsLoader_v1.27.4.zip", "1.27.4" } };
                    foreach (string[] c in cases)
                    {
                        string zip = Path.Combine(dir, c[0]); File.WriteAllBytes(zip, LoaderZip(c[1]));
                        string source, fromZip = InstalledLoader.Version(new ReplaceMod { SourcePath = zip }, out source), fromName = InstalledLoader.Version(new ReplaceMod { SourcePath = Path.Combine(dir, "gone", c[0]) }, out source);
                        Require(fromZip == c[1] + "-custom" && fromName == c[1] && source == "file name", c[0] + ": " + fromZip + " / " + fromName);
                        foreach (string installed in new[] { fromZip, fromName })
                            foreach (bool fromApproval in new[] { true, false })
                                Require(UpdateCheck.LoaderUpdate(approved, installed, fromApproval) == approved && !UpdateCheck.GoesBack(approved, installed), c[0] + " (" + installed + "): not offered 1.27.7 directly");
                    }
                    report.Add("  1.10.9, 1.27.3.14 and 1.27.4 are each offered 1.27.7 directly");
                });
                check("25 Dec 2026 the Manager's own versions: 1.7 is newer than 1.61 and 1.10 newer than 1.9 (two digits after the first dot go by the publish date), a late 1.5.1 is no update of 1.6, test builds and drafts as before, a check kept by another version offers nothing wrong; Slotsloader's versions stay numbers", delegate
                {
                    try { VersionOrder(server, report); } finally { Publish(server, catalogue()); }
                });
                check("a 404 (private repository) and an offline server give a reason and no exception; the 24 h throttle", delegate
                {
                    UpdateCheck.ApiUrl = server.Base + "/missing";
                    UpdateCheckResult r404 = UpdateCheck.Check(false);
                    Require(!r404.Ok && r404.Status == 404 && r404.Reason.StartsWith("HTTP 404") && r404.Loader != null, "404: " + r404.Reason + " (the approved list is still read)");
                    UpdateCheck.ApiUrl = "http://127.0.0.1:" + LoaderChecks.LoopbackServer.RefusedPort() + "/releases";
                    UpdateCheckResult offline = UpdateCheck.Check(false);
                    Require(!offline.Ok && offline.Reason == "could not connect to 127.0.0.1", "offline: " + offline.Reason);
                    UpdateCheck.ApiUrl = server.Base + "/releases"; SafeHttp.RefusedLoopbackPort = 0;
                    var s = new UpdateSettings { LastCheckUtc = DateTime.UtcNow.AddHours(-2).ToString("o") };
                    Require(!s.Due(DateTime.UtcNow), "checked 2 h ago is not due");
                    s.LastCheckUtc = DateTime.UtcNow.AddHours(-25).ToString("o");
                    Require(s.Due(DateTime.UtcNow) && new UpdateSettings().Due(DateTime.UtcNow), "25 h ago / never must be due");
                });
                check("1.0.19 replacing one Slotsloader record with another (the fork to the suite line) never brings back files from before the first loader install (the old SlotsloaderOpponentOutfitSummary.lua); the genuine amd_ags_x64.dll stays backed up; an uninstall still restores originals; an ordinary mod's originals come back as before", delegate { LoaderSwitch(root); });
                check("1.0.19 a Slotsloader installed outside the Manager is taken over: its files at the loader's paths are replaced, not kept as originals (the genuine amd_ags_x64.dll is, from its amd_ags_x64_real.dll); costume_mods and the loader's settings are kept; a hand-installed fork's files the new loader does not ship are removed only with a known fork file's exact bytes (a copy kept, logged); an uninstall leaves the game's own library", delegate { Takeover(root); });
                check("1.0.22 a Slotsloader left without its plugin and with an unknown proxy build: the takeover keeps the genuine amd_ags_x64_real.dll as the original, and turning outfit mods off (also with a record made by the old rule) puts AMD's own amd_ags_x64.dll back, never the proxy", delegate { TakeoverWithoutPlugin(root); });                check("downloads are verified: a wrong published digest is refused and nothing is kept; a correct one lands in Data\\downloads", delegate
                {
                    string dir = Path.Combine(root, "dl");
                    DownloadFailure failure = null;
                    try { SafeHttp.Download(server.Base + "/dl/approved/v1.9.8/SF6_SlotsLoader_v1.9.8.zip", dir, "x.zip", l198.Length, Sha(l197), "Downloading", "published"); } catch (DownloadFailure f) { failure = f; }
                    Require(failure != null && failure.Reason.Contains("does not match the published build") && !Directory.EnumerateFiles(dir).Any(), "wrong digest: " + (failure == null ? "accepted" : failure.Reason));
                    string ok = SafeHttp.Download(server.Base + "/dl/approved/v1.9.8/SF6_SlotsLoader_v1.9.8.zip", dir, "x.zip", l198.Length, Sha(l198), "Downloading", "published");
                    Require(File.ReadAllBytes(ok).SequenceEqual(l198), "good download");
                });
                check("Manager self-update on a temporary copy of the app folder: stage (Manager exe, config and README, FileVersion = tag), apply (previous kept, running exes renamed to .old, new files in, 1.0.13: the CLI, CLI.md and VALIDATION.txt of an older install removed), .old cleanup and log at the next start, update-rollback, a failure mid-copy restores every file, a missing folder is refused; nothing else in Data changes", delegate { SelfUpdate(root); });
                check("1.0.11 bundled 7-Zip in a self-update: the 7-Zip folder is accepted only complete (7z.exe, 7z.dll, License.txt); apply replaces the app's copy (old files as .old, kept in previous); a failure after it puts the old copy back; .old removed at the next start; rollback restores it; a release without 7-Zip leaves the app's copy alone", delegate { SelfUpdateSevenZip(root); });
                check("1.0.11 which 7-Zip runs: an existing Settings path first, else an installed 7-Zip (with its 7z.dll), else the Manager's own copy beside the exe; with none usable (or only one too old for RAR5) a RAR/7Z read never downloads and names Install 7-Zip; the click fetches the pinned 7-Zip (a failed fetch says why there and in Settings, the next click tries again at once; a good one replaces a broken 7-Zip folder and a real 7Z archive is listed through it); an installed 7-Zip older than the Manager's copy gives way to it (same, newer or unknown version keeps its place)", delegate { SevenZipChoice(root, server); });
                check("25 Dec 2026 7-Zip by a click: without one the library's read downloads nothing, the RAR/7Z rows say Needs 7-Zip and the banner counts them; opening one names the button; Install 7-Zip fails with the reason and tries again at the next click, then the library reads the mods and the waiting one opens; Install dependencies takes 7-Zip along; the Convert question says so; a ZIP-only library shows no banner; a 7-Zip installed meanwhile is noticed", delegate { SevenZipClick(root, server); });
                if (TestTier.Full) check("window: toasts for both products (bottom-right above the status strip, stacked), keyboard reachable with accessible names, no tooltips; Skip this version is remembered, and only Check now shows it again; ✕ comes back at the next check; a 404 background check is silent and logged; Settings → Updates reports up to date and the 404 reason", delegate { Window(root, server, catalogue, l197, l198); });
                check("CLI update-check prints both products with source, asset, size and digest", delegate
                {
                    string text = ReplaceChecks.Cli("update-check", "--include-prereleases");
                    Require(text.StartsWith("0\n") && text.Contains("Slotsloader Manager installed: " + SafeHttp.AppVersion() + " · latest: " + Next) && text.Contains("SHA-256 " + Sha(l198)) && text.Contains("Source: " + server.Base + "/releases"), "update-check: " + text);
                    report.Add("  " + String.Join(" | ", text.Split('\n').Where(l => l.StartsWith("Slotsloader")).Select(l => l.Trim())));
                });
            }
            finally
            {
                UpdateCheck.ApiUrl = previousApi; UpdateCheck.ListUrl = UpdateCheck.DefaultListUrl; DependencyList.TestDownloadBase = null; SafeHttp.AllowLoopbackHttp = previousHttp; SafeHttp.RefusedLoopbackPort = 0; UpdateCheck.PinOverride = null; MainForm.AppDirOverride = null; MainForm.NoRelaunch = false; AppUpdater.FailAfterCopies = -1;
                AppUpdater.FailAfterSevenZip = false; SevenZipTool.AppDirOverride = null; SevenZipTool.InstalledOverride = null; SevenZipTool.ClearCache();
                SevenZipTool.Pin = SevenZipTool.Supported; SevenZipTool.DownloadDirOverride = null; SevenZipTool.ResetFetch();
                if (savedSettings != null) File.WriteAllBytes(settingsFile, savedSettings); else if (File.Exists(settingsFile)) File.Delete(settingsFile);
            }
            File.WriteAllLines(Path.Combine(root, "update-check.txt"), report.Concat(new[] { failures == 0 ? "ALL PASS" : failures + " FAILED" }));
            foreach (string line in report) Console.WriteLine(line);
            Console.WriteLine(failures == 0 ? "ALL PASS" : failures + " FAILED");
            return failures == 0 ? 0 : 1;
        }

        private static Dictionary<string, string> Snapshot(string dir, params string[] skip)
        {
            var d = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            if (!Directory.Exists(dir)) return d;
            foreach (string f in Directory.GetFiles(dir, "*", SearchOption.AllDirectories))
            {
                string rel = f.Substring(dir.Length).TrimStart('\\');
                if (skip.Any(s => rel.StartsWith(s, StringComparison.OrdinalIgnoreCase))) continue;
                try { d[rel] = LoaderRelease.HashFile(f); } catch (IOException) { d[rel] = "locked"; }
            }
            return d;
        }

        private static void SelfUpdate(string root)
        {
            string app = Path.Combine(root, "app-copy"), data = Path.Combine(root, "app-copy", "Data");
            Directory.CreateDirectory(data);
            string here = AppDomain.CurrentDomain.BaseDirectory;
            foreach (string f in AppUpdater.AppFiles)   // 1.0.13: an older install still has the CLI, CLI.md and VALIDATION.txt
            {
                string from = Path.Combine(here, f);
                if (File.Exists(from)) File.Copy(from, Path.Combine(app, f)); else File.WriteAllText(Path.Combine(app, f), "old " + f);
            }
            File.WriteAllText(Path.Combine(data, "settings.json"), "{}"); File.WriteAllText(Path.Combine(data, "replace-state.json"), "{\"keep\":true}");
            // 2.5.9: the installed copy bundles an older SlotsLoader zip; the release bundles a newer one.
            string bundle = Path.Combine(app, LoaderRelease.BundleFolder); Directory.CreateDirectory(bundle);
            File.WriteAllText(Path.Combine(bundle, "SF6_SlotsLoader_v1.9.7.zip"), "old loader");
            var before = Snapshot(app);
            // The release: the same exe (FileVersion of this build), new README, no CLI (1.0.13).
            string version = UpdateCheck.Running.ToString(3), zip = Path.Combine(root, "Slotsloader-Manager-" + version + "-portable.zip");
            using (var archive = ZipFile.Open(zip, ZipArchiveMode.Create))
                foreach (string f in AppUpdater.ReleaseFiles)
                {
                    if (f.EndsWith(".exe", StringComparison.OrdinalIgnoreCase) || f.EndsWith(".config", StringComparison.OrdinalIgnoreCase)) archive.CreateEntryFromFile(Path.Combine(app, f), f);
                    else using (var w = new StreamWriter(archive.CreateEntry(f).Open())) w.Write("new " + f);
                }
            using (var archive = ZipFile.Open(zip, ZipArchiveMode.Update)) using (var w = new StreamWriter(archive.CreateEntry(LoaderRelease.BundleFolder + "/SF6_SlotsLoader_v1.10.0.zip").Open())) w.Write("new loader");
            // A second bundled zip, or one in a deeper folder, is refused.
            Func<string, string> refused = delegate(string extra)
            {
                string bad = Path.Combine(root, "bad-" + Guid.NewGuid().ToString("N").Substring(0, 6) + ".zip"); File.Copy(zip, bad);
                using (var archive = ZipFile.Open(bad, ZipArchiveMode.Update)) using (var w = new StreamWriter(archive.CreateEntry(extra).Open())) w.Write("x");
                try { AppUpdater.Stage(bad, version, data); return null; } catch (IOException ex) { return ex.Message; }
            };
            string twoLoaders = refused(LoaderRelease.BundleFolder + "/other.zip"), deeper = refused(LoaderRelease.BundleFolder + "/sub/x.zip"), notZip = refused(LoaderRelease.BundleFolder + "/x.dll");
            Require(twoLoaders != null && twoLoaders.Contains("more than one bundled Slotsloader zip") && deeper != null && deeper.Contains("unexpected files") && notZip != null && notZip.Contains("unexpected files"), "bundled zip rules: " + twoLoaders + " | " + deeper + " | " + notZip);
            Exception wrong = null;
            try { AppUpdater.Stage(zip, "9.9.9", data); } catch (IOException ex) { wrong = ex; }
            Require(wrong != null && wrong.Message.Contains("not 9.9.9") && !Directory.Exists(Path.Combine(AppUpdater.UpdatesDir(data), "9.9.9")), "a FileVersion that does not match the tag must be refused: " + (wrong == null ? "accepted" : wrong.Message));
            string staged = AppUpdater.Stage(zip, version, data);
            Require(AppUpdater.ReleaseFiles.All(f => File.Exists(Path.Combine(staged, f))) && File.Exists(Path.Combine(staged, LoaderRelease.BundleFolder, "SF6_SlotsLoader_v1.10.0.zip")), "staged files");
            // A failure after 3 copied files puts everything back.
            AppUpdater.FailAfterCopies = 3;
            Exception mid = null; try { AppUpdater.Apply(app, staged, AppUpdater.PreviousDir(data), "old", version, data); } catch (IOException ex) { mid = ex; }
            AppUpdater.FailAfterCopies = -1;
            var afterFailure = Snapshot(app, "Data\\updates");
            Require(mid != null && before.All(kv => afterFailure.ContainsKey(kv.Key) && afterFailure[kv.Key] == kv.Value) && !Directory.GetFiles(app, "*.old").Any(), "a failed update left changes: " + String.Join(", ", before.Where(kv => !afterFailure.ContainsKey(kv.Key) || afterFailure[kv.Key] != kv.Value).Select(kv => kv.Key)));
            // A folder that cannot be written is refused without changes.
            Exception notWritable = null; try { AppUpdater.Apply(Path.Combine(root, "missing-app"), staged, null, "old", version, data); } catch (IOException ex) { notWritable = ex; }
            Require(notWritable != null && notWritable.Message.Contains("is not writable") && !Directory.Exists(Path.Combine(root, "missing-app")), "unwritable folder: " + (notWritable == null ? "accepted" : notWritable.Message));
            // The real apply.
            AppUpdater.Apply(app, staged, AppUpdater.PreviousDir(data), "old", version, data);
            Require(File.ReadAllText(Path.Combine(app, "README.md")) == "new README.md" && File.Exists(Path.Combine(app, "Slotsloader Manager.exe.old")) && File.Exists(Path.Combine(app, "Slotsloader CLI.exe.old")), "apply: new files and .old exes");
            Require(AppUpdater.OptionalFiles.All(f => !File.Exists(Path.Combine(app, f))), "apply: the CLI, CLI.md and VALIDATION.txt left in the app folder: " + String.Join(", ", AppUpdater.OptionalFiles.Where(f => File.Exists(Path.Combine(app, f)))));
            Require(AppUpdater.AppFiles.All(f => File.Exists(Path.Combine(AppUpdater.PreviousDir(data), f))) && LoaderRelease.HashFile(Path.Combine(AppUpdater.PreviousDir(data), "README.md")) == before["README.md"], "the previous version was not kept");
            Require(Directory.GetFiles(bundle).Select(Path.GetFileName).SequenceEqual(new[] { "SF6_SlotsLoader_v1.10.0.zip" }) && File.ReadAllText(Path.Combine(bundle, "SF6_SlotsLoader_v1.10.0.zip")) == "new loader"
                && File.ReadAllText(Path.Combine(AppUpdater.PreviousDir(data), LoaderRelease.BundleFolder, "SF6_SlotsLoader_v1.9.7.zip")) == "old loader", "bundled loader: the new zip replaces the old one, which is kept for rollback: " + String.Join(", ", Directory.GetFiles(bundle).Select(Path.GetFileName)));
            Require(File.ReadAllText(Path.Combine(data, "settings.json")) == "{}" && File.ReadAllText(Path.Combine(data, "replace-state.json")) == "{\"keep\":true}", "other Data content changed");
            // Next start: .old removed, logged once.
            string line = AppUpdater.CleanupAfterUpdate(app, data);
            Require(line != null && line.Contains("old -> " + version) && !Directory.GetFiles(app, "*.old").Any() && AppUpdater.CleanupAfterUpdate(app, data) == null, "cleanup at the next start: " + line);
            // Rollback restores the kept files exactly.
            AppUpdater.Rollback(app, data);
            var afterRollback = Snapshot(app, "Data");
            Require(before.Where(kv => !kv.Key.StartsWith("Data")).All(kv => afterRollback[kv.Key] == kv.Value), "rollback did not restore the previous files");
            AppUpdater.CleanupAfterUpdate(app, data);
        }

        // 1.0.11: a release zip of this build's exes and configs, placeholder docs, and the given extra entries
        // (all 7 files, as the releases for the updaters of 1.0.12 and older carry them).
        private static string ReleaseZip(string root, string app, string name, params string[] extra)
        {
            string zip = Path.Combine(root, name);
            using (var archive = ZipFile.Open(zip, ZipArchiveMode.Create))
            {
                foreach (string f in AppUpdater.AppFiles)
                {
                    if (f.EndsWith(".exe", StringComparison.OrdinalIgnoreCase) || f.EndsWith(".config", StringComparison.OrdinalIgnoreCase)) archive.CreateEntryFromFile(Path.Combine(app, f), f);
                    else using (var w = new StreamWriter(archive.CreateEntry(f).Open())) w.Write("new " + f);
                }
                foreach (string e in extra) using (var w = new StreamWriter(archive.CreateEntry(e).Open())) w.Write("new " + e);
            }
            return zip;
        }

        private static void SelfUpdateSevenZip(string root)
        {
            string app = Path.Combine(root, "app-7z"), data = Path.Combine(app, "Data"), here = AppDomain.CurrentDomain.BaseDirectory;
            Directory.CreateDirectory(data);
            foreach (string f in AppUpdater.AppFiles)
            {
                string from = Path.Combine(here, f);
                if (File.Exists(from)) File.Copy(from, Path.Combine(app, f)); else File.WriteAllText(Path.Combine(app, f), "old " + f);
            }
            string seven = Path.Combine(app, SevenZipTool.BundleFolder); Directory.CreateDirectory(seven);
            foreach (string f in SevenZipTool.BundleFiles) File.WriteAllText(Path.Combine(seven, f), "old " + f);
            var before = Snapshot(app, "Data");
            string version = UpdateCheck.Running.ToString(3);
            string[] full = SevenZipTool.BundleFiles.Select(f => SevenZipTool.BundleFolder + "/" + f).ToArray();
            Func<string[], string> stageError = delegate(string[] extra)
            {
                string bad = ReleaseZip(root, app, "bad7-" + Guid.NewGuid().ToString("N").Substring(0, 6) + ".zip", extra);
                try { AppUpdater.Stage(bad, version, data); return null; } catch (IOException ex) { return ex.Message; }
            };
            string partial = stageError(new[] { full[0] }), unknown = stageError(full.Concat(new[] { SevenZipTool.BundleFolder + "/7zFM.exe" }).ToArray()), deeper = stageError(new[] { SevenZipTool.BundleFolder + "/x/7z.exe" });
            Require(partial != null && partial.Contains("7-Zip folder is incomplete") && unknown != null && unknown.Contains("unexpected files") && deeper != null && deeper.Contains("unexpected files"), "7-Zip folder rules: " + partial + " | " + unknown + " | " + deeper);
            string staged = AppUpdater.Stage(ReleaseZip(root, app, "with7z.zip", full), version, data);
            Require(SevenZipTool.BundleFiles.All(f => File.Exists(Path.Combine(staged, SevenZipTool.BundleFolder, f))), "staged 7-Zip files");
            // A failure once the 7-Zip files are in puts the old copy (and everything else) back.
            AppUpdater.FailAfterSevenZip = true;
            Exception failed = null; try { AppUpdater.Apply(app, staged, AppUpdater.PreviousDir(data), "old", version, data); } catch (IOException ex) { failed = ex; }
            AppUpdater.FailAfterSevenZip = false;
            var afterFailure = Snapshot(app, "Data");
            Require(failed != null && before.All(kv => afterFailure.ContainsKey(kv.Key) && afterFailure[kv.Key] == kv.Value) && afterFailure.Count == before.Count, "a failed update left changes: " + String.Join(", ", afterFailure.Keys.Where(k => !before.ContainsKey(k) || before[k] != afterFailure[k])));
            AppUpdater.Apply(app, staged, AppUpdater.PreviousDir(data), "old", version, data);
            Require(SevenZipTool.BundleFiles.All(f => File.ReadAllText(Path.Combine(seven, f)) == "new 7-Zip/" + f && File.ReadAllText(Path.Combine(seven, f + ".old")) == "old " + f), "apply: new 7-Zip files, old ones as .old");
            Require(SevenZipTool.BundleFiles.All(f => File.ReadAllText(Path.Combine(AppUpdater.PreviousDir(data), SevenZipTool.BundleFolder, f)) == "old " + f), "the previous 7-Zip copy was not kept");
            string line = AppUpdater.CleanupAfterUpdate(app, data);
            Require(line != null && line.Contains("7-Zip\\7z.exe.old") && !Directory.GetFiles(seven, "*.old").Any(), "cleanup at the next start: " + line);
            AppUpdater.Rollback(app, data);
            AppUpdater.CleanupAfterUpdate(app, data);
            Require(SevenZipTool.BundleFiles.All(f => File.ReadAllText(Path.Combine(seven, f)) == "old " + f) && !Directory.GetFiles(seven, "*.old").Any(), "rollback did not restore the 7-Zip copy");
            // A release without 7-Zip (1.0.10 and older) leaves the app's copy as it is.
            string plain = AppUpdater.Stage(ReleaseZip(root, app, "without7z.zip"), version, data);
            AppUpdater.Apply(app, plain, AppUpdater.PreviousDir(data), "old", version, data);
            AppUpdater.CleanupAfterUpdate(app, data);
            Require(SevenZipTool.BundleFiles.All(f => File.ReadAllText(Path.Combine(seven, f)) == "old " + f) && File.ReadAllText(Path.Combine(app, "README.md")) == "new README.md", "a release without 7-Zip changed the app's copy");
        }

        private static void SevenZipChoice(string root, LoaderChecks.LoopbackServer server)
        {
            string real = SevenZipTool.Resolve("");   // the PC's own 7-Zip, before the overrides
            if (String.IsNullOrEmpty(real)) throw new InvalidOperationException("this PC has no 7-Zip to test the Manager's copy with");
            string dir = Path.Combine(root, "7z-choice"), installed = Path.Combine(dir, "installed"), broken = Path.Combine(dir, "broken"), app = Path.Combine(dir, "app"), downloads = Path.Combine(dir, "downloads");
            foreach (string d in new[] { installed, broken, Path.Combine(app, SevenZipTool.BundleFolder) }) Directory.CreateDirectory(d);
            File.WriteAllText(Path.Combine(installed, "7z.exe"), "x"); File.WriteAllText(Path.Combine(installed, "7z.dll"), "x");
            File.WriteAllText(Path.Combine(broken, "7z.exe"), "x");   // no 7z.dll: not usable
            string chosen = Path.Combine(dir, "chosen.exe"); File.WriteAllText(chosen, "x");
            var candidates = new List<string> { Path.Combine(broken, "7z.exe"), Path.Combine(installed, "7z.exe") };
            SevenZipTool.InstalledOverride = delegate { return candidates; }; SevenZipTool.AppDirOverride = app; SevenZipTool.DownloadDirOverride = downloads; SevenZipTool.ResetFetch(); SevenZipTool.ClearCache();
            string source;
            Require(SevenZipTool.Resolve(chosen, out source) == chosen && source == "settings" && SevenZipTool.Describe(chosen) == "Found", "a Settings path that exists comes first: " + source);
            Require(SevenZipTool.Resolve(Path.Combine(dir, "gone.exe"), out source) == Path.Combine(installed, "7z.exe") && source == "installed", "a missing Settings path falls back to the installed 7-Zip (the one without 7z.dll skipped): " + source);
            Require(SevenZipTool.Describe("").StartsWith("Using your installed 7-Zip · ") && !SevenZipTool.NeedsFetch(""), "Settings note for an installed 7-Zip: " + SevenZipTool.Describe(""));
            candidates.Clear(); SevenZipTool.ClearCache();
            Require(SevenZipTool.Resolve("", out source) == "" && source == "none" && SevenZipTool.NeedsFetch("") && SevenZipTool.Describe("") == "Not found · RAR and 7Z mods need it · click to install it", "nothing installed or the Manager's own: " + source + " · " + SevenZipTool.Describe(""));
            // The pinned 7-Zip (a fixture zip with this PC's 7z.exe and 7z.dll) is served here; first from a missing address.
            string zipFile = Path.Combine(dir, "7-Zip-fixture.zip");
            using (ZipArchive zip = ZipFile.Open(zipFile, ZipArchiveMode.Create))
                foreach (string f in SevenZipTool.BundleFiles)
                    using (Stream s = zip.CreateEntry(f).Open()) { byte[] bytes = f == "License.txt" ? Encoding.UTF8.GetBytes("7-Zip licence (fixture)") : File.ReadAllBytes(Path.Combine(Path.GetDirectoryName(real), f)); s.Write(bytes, 0, bytes.Length); }
            byte[] zipBytes = File.ReadAllBytes(zipFile);
            server.Routes["/tool/7z.zip"] = new LoaderChecks.LoopbackServer.Route { Body = zipBytes };
            var pin = new SevenZipTool.Release { Version = "26.00", Asset = "7-Zip-fixture.zip", Size = zipBytes.Length, Sha256 = SafeHttp.HashFile(zipFile), Url = server.Base + "/tool/gone.zip" };
            SevenZipTool.Pin = pin;
            string rar = Path.Combine(dir, "mod.rar"); File.WriteAllText(rar, "not really a rar");
            Func<string, Exception> read = delegate(string path) { try { using (new SourceReader(path, "")) { } return null; } catch (IOException ex) { return ex; } };
            Exception none = read(rar);
            Require(none is SevenZipMissingException && none.Message.Contains("none is installed") && none.Message.Contains("Click Install 7-Zip in the Mod library") && SevenZipTool.Fetches == 0, "reading without 7-Zip: " + SevenZipTool.Fetches + " fetch(es), " + (none == null ? "read" : none.Message));
            Func<string> install = delegate { try { return SevenZipTool.Install(""); } catch (IOException ex) { return ex.Message; } };
            string failed = install();
            Require(failed.StartsWith("Couldn't download 7-Zip 26.00: HTTP 404") && SevenZipTool.Fetches == 1, "a failed install: " + failed);
            Require(SevenZipTool.Describe("").StartsWith("Not found · Couldn't download 7-Zip 26.00: HTTP 404") && SevenZipTool.Describe("").EndsWith(" · click to try again") && !File.Exists(Path.Combine(app, SevenZipTool.BundleFolder, "7z.dll")), "Settings after a failed fetch: " + SevenZipTool.Describe(""));
            Require(read(rar) is SevenZipMissingException && SevenZipTool.ResolveOrFetch("") == "" && SevenZipTool.Fetches == 1, "a read or a conversion's next mod tried the failed fetch again: " + SevenZipTool.Fetches);
            Require(install().StartsWith("Couldn't download 7-Zip") && SevenZipTool.Fetches == 2, "the next click must try again at once: " + SevenZipTool.Fetches);
            // Then from the right address: a broken 7-Zip folder (7z.exe alone) is replaced and a real 7Z is listed.
            File.WriteAllText(Path.Combine(app, SevenZipTool.BundleFolder, "7z.exe"), "broken");
            pin.Url = server.Base + "/tool/7z.zip"; SevenZipTool.ResetFetch();
            string payload = Path.Combine(dir, "payload", "natives", "stm"); Directory.CreateDirectory(payload); File.WriteAllText(Path.Combine(payload, "a.txt"), "hello");
            string archive = Path.Combine(dir, "mod.7z");
            ProcessUtil.RunText(real, "a -t7z -y " + ProcessUtil.Quote(archive) + " " + ProcessUtil.Quote(Path.Combine(dir, "payload", "*")));
            Require(install() == SevenZipTool.BundledExe, "the click must return the 7z.exe that runs");
            using (var reader = new SourceReader(archive, ""))
                Require(reader.SevenZip == SevenZipTool.BundledExe && reader.Entries.Keys.Any(k => k.Replace('\\', '/').EndsWith("natives/stm/a.txt", StringComparison.OrdinalIgnoreCase)), "listed through the fetched 7-Zip: " + String.Join(", ", reader.Entries.Keys));
            Require(SevenZipTool.Fetches == 1 && SevenZipTool.BundleFiles.All(f => File.Exists(Path.Combine(app, SevenZipTool.BundleFolder, f))) && File.ReadAllBytes(SevenZipTool.BundledExe).SequenceEqual(File.ReadAllBytes(real))
                && File.Exists(Path.Combine(downloads, pin.Asset)) && !Directory.GetDirectories(app).Any(d => Path.GetFileName(d).StartsWith(SevenZipTool.BundleFolder + ".")), "the fetched copy: " + SevenZipTool.Fetches + " fetch(es)");
            Require(SevenZipTool.Resolve("", out source) == SevenZipTool.BundledExe && source == "bundled" && SevenZipTool.Describe("") == "Using the Manager's own 7-Zip" && !SevenZipTool.NeedsFetch(""), "the Manager's own copy: " + source);
            using (new SourceReader(archive, "")) { }
            Require(SevenZipTool.Fetches == 1, "a usable copy was fetched again");
            // An installed 7-Zip older than the bundled copy gives way to it; the same or a newer version, or none readable, keeps its place.
            Version realVersion = SevenZipTool.VersionOf(real);
            Require(realVersion != null && SevenZipTool.VersionOf(SevenZipTool.BundledExe) == realVersion, "the 7z.dll version was not read: " + realVersion);
            string old = Path.Combine(dir, "old"), newer = Path.Combine(dir, "newer");
            VersionedDll(Path.Combine(old, "7z.dll"), "9.20.0.0"); VersionedDll(Path.Combine(newer, "7z.dll"), "99.0.0.0");
            foreach (string d in new[] { old, newer }) File.WriteAllText(Path.Combine(d, "7z.exe"), "x");
            candidates.Add(Path.Combine(old, "7z.exe")); SevenZipTool.ClearCache();
            Require(SevenZipTool.Resolve("", out source) == SevenZipTool.BundledExe && source == "bundled" && SevenZipTool.Describe("") == "Using the Manager's own 7-Zip · newer than your installed 7-Zip 9.20", "an installed 9.20 gives way to the Manager's copy: " + source + " · " + SevenZipTool.Describe(""));
            // Without the Manager's copy, an installed 7-Zip too old for RAR5 (before 15.06) still reads what it can; what it can't asks for the newer one.
            SevenZipTool.AppDirOverride = Path.Combine(dir, "app-without-copy"); SevenZipTool.ClearCache();
            Require(SevenZipTool.Resolve("", out source) == candidates[0] && source == "installed" && SevenZipTool.NeedsFetch(""), "an installed 9.20 alone needs the Manager's copy: " + source);
            File.Copy(real, candidates[0], true);   // runs, and fails without its real 7z.dll, as an old one on a RAR5
            int before = SevenZipTool.Fetches; Exception tooOld = read(rar);
            Require(tooOld is SevenZipMissingException && tooOld.Message.StartsWith("This mod needs a newer 7-Zip than your installed 9.20.") && SevenZipTool.Fetches == before, "a RAR the installed 9.20 can't read: " + (tooOld == null ? "read" : tooOld.Message));
            Require(SevenZipTool.Describe("") == "Your 7-Zip 9.20 can't open newer RAR files · click to install 7-Zip 26.00", "Settings note for an installed 9.20: " + SevenZipTool.Describe(""));
            SevenZipTool.AppDirOverride = app; SevenZipTool.ClearCache();
            candidates[0] = Path.Combine(newer, "7z.exe"); SevenZipTool.ClearCache();
            Require(SevenZipTool.Resolve("", out source) == candidates[0] && source == "installed", "a newer installed 7-Zip comes first: " + source);
            candidates[0] = real; SevenZipTool.ClearCache();
            Require(SevenZipTool.Resolve("", out source) == real && source == "installed", "the same version installed comes first: " + source);
            candidates[0] = Path.Combine(installed, "7z.exe"); SevenZipTool.ClearCache();
            Require(SevenZipTool.Resolve("", out source) == candidates[0] && source == "installed", "an installed 7-Zip without a version keeps its place: " + source);
        }

        // 25 Dec 2026: the window without a 7-Zip (MainFormSevenZip.cs, GameSetup.WithSevenZip).
        private static void SevenZipClick(string root, LoaderChecks.LoopbackServer server)
        {
            SevenZipTool.InstalledOverride = null; SevenZipTool.ClearCache();
            string real = SevenZipTool.Resolve(""), dir = Path.Combine(root, "7z-click"), lib = Path.Combine(dir, "lib"), zips = Path.Combine(dir, "zips"), app = Path.Combine(dir, "app");
            foreach (string d in new[] { lib, zips, app }) Directory.CreateDirectory(d);
            Action<string, string> make = delegate(string file, string code)
            {
                string from = Path.Combine(dir, "src", Path.GetFileName(file)), native = Path.Combine(from, "natives", "stm", "product", "model", "esf", "esf" + code, "001", "01"); Directory.CreateDirectory(native);
                File.WriteAllText(Path.Combine(native, "esf" + code + "_001_01.mesh.230110883"), "x"); File.WriteAllText(Path.Combine(from, "modinfo.ini"), "name=" + Path.GetFileNameWithoutExtension(file) + "\r\n");
                ProcessUtil.RunText(real, "a -y " + ProcessUtil.Quote(file) + " " + ProcessUtil.Quote(Path.Combine(from, "*")));
            };
            string first = Path.Combine(lib, "First.7z"), second = Path.Combine(lib, "Second.7z");
            make(first, "001"); make(second, "001"); make(Path.Combine(lib, "Third.zip"), "001"); make(Path.Combine(zips, "Only.zip"), "001");
            string zipFile = Path.Combine(dir, "7-Zip-fixture2.zip");
            using (ZipArchive zip = ZipFile.Open(zipFile, ZipArchiveMode.Create))
                foreach (string f in SevenZipTool.BundleFiles)
                    using (Stream s = zip.CreateEntry(f).Open()) { byte[] bytes = f == "License.txt" ? Encoding.UTF8.GetBytes("7-Zip licence (fixture)") : File.ReadAllBytes(Path.Combine(Path.GetDirectoryName(real), f)); s.Write(bytes, 0, bytes.Length); }
            server.Routes["/tool/7z-click.zip"] = new LoaderChecks.LoopbackServer.Route { Body = File.ReadAllBytes(zipFile) };
            var pin = new SevenZipTool.Release { Version = "26.00", Asset = "7-Zip-fixture2.zip", Size = new FileInfo(zipFile).Length, Sha256 = SafeHttp.HashFile(zipFile), Url = server.Base + "/tool/gone-click.zip" };
            var candidates = new List<string>();
            SevenZipTool.InstalledOverride = delegate { return candidates; }; SevenZipTool.AppDirOverride = app; SevenZipTool.DownloadDirOverride = Path.Combine(dir, "downloads"); SevenZipTool.Pin = pin; SevenZipTool.ResetFetch(); SevenZipTool.ClearCache();

            // What Install dependencies installs, and what its button says.
            SetupNeeds only = GameSetup.WithSevenZip(new SetupNeeds(), ""), both = GameSetup.WithSevenZip(new SetupNeeds { Loader = true }, "");
            Require(only.Any && !only.Game && only.Text() == "7-Zip" && MainForm.SetupButtonText(only) == "Install 7-Zip" && both.Text() == "Slotsloader and 7-Zip" && MainForm.SetupButtonText(both) == "Install dependencies"
                && MainForm.SetupButtonText(GameSetup.WithSevenZip(new SetupNeeds { ReFramework = true, ReFrameworkUpdate = true }, "")) == "Install dependencies", "setup: " + only.Text() + " / " + both.Text());
            SetupResult result = GameSetup.Run(null, only, null, null, "", dir);
            Require(!result.SevenZip && result.Message.StartsWith("7-Zip was not installed: Couldn't download 7-Zip 26.00: HTTP 404"), "a failed setup: " + result.Message);
            pin.Url = server.Base + "/tool/7z-click.zip"; result = GameSetup.Run(null, only, null, null, "", dir);
            Require(result.SevenZip && result.Failed == null && result.Message == "Installed 7-Zip 26.00." && !GameSetup.WithSevenZip(new SetupNeeds(), "").Any, "setup: " + result.Message);
            Directory.Delete(Path.Combine(app, SevenZipTool.BundleFolder), true); Directory.Delete(SevenZipTool.DownloadDirOverride, true); pin.Url = server.Base + "/tool/gone-click.zip"; SevenZipTool.ResetFetch(); SevenZipTool.ClearCache();

            ReplaceChecks.Fixture game = ReplaceChecks.Create(Path.Combine(dir, "game"), true, ReplaceMethods.Loose);
            var config = new AppConfig { GameRoot = game.Game, Libraries = new List<string> { lib }, SevenZipPath = "" };
            IProcessProbe previousProbe = GameProcesses.Probe; GameProcesses.Probe = new FakeProcessProbe();
            SynchronizationContext previous = SynchronizationContext.Current; bool previousAuto = WindowsFormsSynchronizationContext.AutoInstall; WindowsFormsSynchronizationContext.AutoInstall = false;
            var asked = new List<string>(); ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box) { asked.Add(box.MessageText); return DialogResult.Cancel; };
            try
            {
                // Not disposed: that disposes the thread's one marshaling control, and the next window check would never see its work finish.
                SynchronizationContext.SetSynchronizationContext(new WindowsFormsSynchronizationContext());
                using (var form = new MainForm(config))
                {
                    Func<string, object> field = delegate(string name) { return typeof(MainForm).GetField(name, Any).GetValue(form); };
                    Action<string, Type[], object[]> call = delegate(string name, Type[] types, object[] values) { typeof(MainForm).GetMethod(name, Any, null, types, null).Invoke(form, values); };
                    typeof(MainForm).GetField("firstLoad", Any).SetValue(form, false);
                    form.ShowInTaskbar = false; form.Opacity = 0; form.MinimumSize = Size.Empty; form.Show(); form.ClientSize = new Size(DpiMetrics.Px(form, 1232), DpiMetrics.Px(form, 640)); Application.DoEvents();
                    Action<string> idle = delegate(string what) { DateTime end = DateTime.UtcNow.AddSeconds(15); int still = 0; while (still < 5 && DateTime.UtcNow < end) { Application.DoEvents(); Thread.Sleep(20); still = form.Working || form.Indexing || form.PackageLoading ? 0 : still + 1; } Require(still >= 5, what + " did not finish"); };
                    Action scan = delegate { call("RefreshLibrary", new[] { typeof(bool) }, new object[] { false }); idle("the library scan"); };
                    Func<string, LibraryEntry> row = delegate(string path) { return ((List<LibraryEntry>)field("library")).Single(e => String.Equals(e.SourcePath, path, StringComparison.OrdinalIgnoreCase)); };
                    Func<string> status = delegate { return ((Label)field("statusText")).Text; };
                    var banner = (NoticeBanner)field("sevenZipBanner"); FlatButton click = banner.Actions.Controls.OfType<FlatButton>().Single();
                    Action<string> picture = delegate(string name) { if (!TestTier.Render) return; using (var b = new Bitmap(form.Width, form.Height)) { form.DrawToBitmap(b, new Rectangle(0, 0, b.Width, b.Height)); b.Save(Path.Combine(dir, name + ".png")); } };

                    // The library's read: nothing is downloaded.
                    scan();
                    Require(SevenZipTool.Fetches == 0 && !Directory.Exists(Path.Combine(app, SevenZipTool.BundleFolder)), "the library's read downloaded 7-Zip");
                    Require(row(first).NeedsSevenZip && MainForm.LibraryCharacterLabel(row(second)) == "Needs 7-Zip" && !row(Path.Combine(lib, "Third.zip")).NeedsSevenZip && row(Path.Combine(lib, "Third.zip")).Detection != "Error", "rows without 7-Zip: " + MainForm.LibraryCharacterLabel(row(first)));
                    Require(banner.Visible && banner.Message.Text == "RAR and 7Z mods need 7-Zip to open. 2 mods in your library.", "banner: " + banner.Visible + ", " + banner.Message.Text);
                    picture("1-banner");
                    // Opening one: the reason names the button.
                    call("LoadPackage", new[] { typeof(LibraryEntry) }, new object[] { row(first) }); idle("opening a 7Z");
                    Require(field("package") == null && status().StartsWith("RAR and 7Z mods need 7-Zip, and none is installed. Click Install 7-Zip") && SevenZipTool.Fetches == 0, "opening without 7-Zip: " + status());
                    picture("2-opened");
                    // Settings: the note under the field is the button too.
                    var note = (Label)((Control)field("settingsPage")).Controls.Find("settingsSevenZipNote", true).Single(); ((Action)field("showSevenZipNote"))();
                    Require(note.Text == "Not found · RAR and 7Z mods need it · click to install it" && note.Cursor == Cursors.Hand, "Settings note: " + note.Text);
                    call("ShowPage", new[] { typeof(Panel) }, new[] { field("settingsPage") }); Application.DoEvents(); picture("3-settings-general");
                    call("ShowSettingsTab", new[] { typeof(bool) }, new object[] { true }); idle("the settings tab"); DateTime until = DateTime.UtcNow.AddSeconds(20);
                    var all = (FlatButton)field("installAllToolsButton"); while (!((Label)field("settingsToolStatus")).Text.Contains("7-Zip") && DateTime.UtcNow < until) { Application.DoEvents(); Thread.Sleep(20); }
                    Require(((Label)field("settingsToolStatus")).Text.Contains("No 7-Zip for RAR and 7Z mods") && all.Text.StartsWith("Install"), "Settings tools: " + ((Label)field("settingsToolStatus")).Text + " [" + all.Text + "]");
                    picture("4-settings-tools");
                    // Convert says that it downloads 7-Zip; Cancel leaves everything.
                    form.ConvertArchives();
                    Require(asked.Count == 1 && asked[0].Contains("7-Zip reads these mods. Convert also downloads 7-Zip 26.00 (") && SevenZipTool.Fetches == 0, "convert question: " + String.Join(" | ", asked));
                    call("ShowPage", new[] { typeof(Panel) }, new[] { field("libraryPage") }); Application.DoEvents();
                    // The button: a failed download, again at once, then a good one.
                    for (int i = 1; i <= 2; i++) { click.PerformClick(); idle("a failed install"); Require(status().StartsWith("Couldn't download 7-Zip 26.00: HTTP 404") && banner.Visible && SevenZipTool.Fetches == i, "a failed install: " + SevenZipTool.Fetches + ", " + status()); }
                    pin.Url = server.Base + "/tool/7z-click.zip"; click.PerformClick(); idle("the install");
                    Require(!banner.Visible && SevenZipTool.Fetches == 3 && File.Exists(SevenZipTool.BundledExe) && !row(first).NeedsSevenZip && row(first).Detection == row(Path.Combine(lib, "Third.zip")).Detection && row(second).DisplayName == "Second", "after the install: banner " + banner.Visible + ", " + row(first).Detection + ", " + row(second).DisplayName);
                    var open = (ModPackage)field("package"); Require(open != null && String.Equals(open.SourcePath, first, StringComparison.OrdinalIgnoreCase), "the mod that waited must open: " + (open == null ? "none" : open.SourcePath));
                    picture("5-installed");
                    // A ZIP-only library never sees the banner; a 7-Zip installed meanwhile is noticed when the window is back.
                    Directory.Delete(Path.Combine(app, SevenZipTool.BundleFolder), true); SevenZipTool.ClearCache(); Require(SevenZipTool.NeedsFetch(""), "fixture: 7-Zip is still there");
                    config.Libraries[0] = zips; scan(); Require(!banner.Visible && form.SevenZipNotice() == null, "a banner over a ZIP-only library");
                    config.Libraries[0] = lib; scan(); Require(banner.Visible && row(first).NeedsSevenZip, "the banner must come back with RAR/7Z mods");
                    candidates.Add(real); form.CheckToolStamp(); idle("the read after 7-Zip's own installer");
                    Require(!banner.Visible && !row(first).NeedsSevenZip && SevenZipTool.Fetches == 3 && status() == "✓ Using your installed 7-Zip.", "7-Zip installed meanwhile: " + status());
                }
                // The banner, its button and the reason in the status strip fit in every built-in language at the usual window size.
                candidates.Clear(); SevenZipTool.ClearCache(); config.Libraries[0] = lib;
                foreach (string code in new[] { "en", "fr", "es", "ja", "zh-Hans" })
                {
                    Lang.UseForChecks(code);
                    using (var form = new MainForm(config))
                    {
                        typeof(MainForm).GetField("firstLoad", Any).SetValue(form, false);
                        form.ShowInTaskbar = false; form.Opacity = 0; form.MinimumSize = Size.Empty; form.Show(); form.ClientSize = new Size(DpiMetrics.Px(form, 1232), DpiMetrics.Px(form, 640)); Application.DoEvents();
                        Action idle = delegate { DateTime end = DateTime.UtcNow.AddSeconds(15); int still = 0; while (still < 5 && DateTime.UtcNow < end) { Application.DoEvents(); Thread.Sleep(20); still = form.Working || form.Indexing || form.PackageLoading ? 0 : still + 1; } Require(still >= 5, code + ": the window did not settle"); };
                        typeof(MainForm).GetMethod("RefreshLibrary", Any, null, new[] { typeof(bool) }, null).Invoke(form, new object[] { false }); idle();
                        LibraryEntry one = ((List<LibraryEntry>)typeof(MainForm).GetField("library", Any).GetValue(form)).Single(e => String.Equals(e.SourcePath, first, StringComparison.OrdinalIgnoreCase));
                        typeof(MainForm).GetMethod("LoadPackage", Any, null, new[] { typeof(LibraryEntry) }, null).Invoke(form, new object[] { one }); idle();
                        var banner = (NoticeBanner)typeof(MainForm).GetField("sevenZipBanner", Any).GetValue(form); FlatButton click = banner.Actions.Controls.OfType<FlatButton>().Single(); var strip = (Label)typeof(MainForm).GetField("statusText", Any).GetValue(form);
                        Func<Control, int> width = delegate(Control c) { return System.Windows.Forms.TextRenderer.MeasureText(c.Text, c.Font, Size.Empty, TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine).Width; };
                        Require(banner.Visible && (code == "en") == (click.Text == "Install 7-Zip") && (code == "en") == banner.Message.Text.StartsWith("RAR and 7Z mods need"), code + ": not translated: " + click.Text + " | " + banner.Message.Text);
                        Require(width(click) <= click.Width && width(banner.Message) <= banner.Message.Width && width(strip) <= strip.Width, code + ": cut off: button " + width(click) + "/" + click.Width + ", banner " + width(banner.Message) + "/" + banner.Message.Width + ", status " + width(strip) + "/" + strip.Width);
                        if (TestTier.Render) using (var b = new Bitmap(form.Width, form.Height)) { form.DrawToBitmap(b, new Rectangle(0, 0, b.Width, b.Height)); b.Save(Path.Combine(dir, "language-" + code + ".png")); }
                    }
                }
            }
            finally { Lang.UseForChecks("en"); SynchronizationContext.SetSynchronizationContext(previous); WindowsFormsSynchronizationContext.AutoInstall = previousAuto; GameProcesses.Probe = previousProbe; ThemedMessageBox.TestResponder = null; }
        }

        // A tiny DLL with the given file version (stands in for an installed 7z.dll of that version).
        private static void VersionedDll(string path, string version)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            using (var compiler = new Microsoft.CSharp.CSharpCodeProvider())
            {
                var options = new System.CodeDom.Compiler.CompilerParameters { GenerateExecutable = false, OutputAssembly = path };
                var result = compiler.CompileAssemblyFromSource(options, "[assembly: System.Reflection.AssemblyFileVersion(\"" + version + "\")] class V { }");
                Require(!result.Errors.HasErrors && File.Exists(path), "test 7z.dll " + version + ": " + String.Join("; ", result.Errors.Cast<System.CodeDom.Compiler.CompilerError>().Select(e => e.ErrorText)));
            }
        }

        private const string NewsNotes = "Thanks for waiting!\r\n\r\n## In short\r\n<!-- shown in the Manager -->\r\nOld mods look right again, and effects work on **extra outfits**.\r\n\r\n- Mods with their own effects install as an extra outfit.\r\n* See the [guide](https://zztaii.com/x) for `swaps`.\r\n![picture](https://x/y.png)\r\n\r\n## What changed\r\n- Not shown\r\n";
        private const string NewsShown = "Old mods look right again, and effects work on extra outfits.\n- Mods with their own effects install as an extra outfit.\n- See the guide for swaps.";
        private static void NewsText()
        {
            Require(UpdateNews.From(NewsNotes) == NewsShown, "the section: " + UpdateNews.From(NewsNotes));
            foreach (string none in new[] { null, "", "## What changed\n- One", "In short\n- no heading", "## In short\n\n## What changed\n- One", "## In short term\n- One" }) Require(UpdateNews.From(none) == "", "no section: " + none + " gave " + UpdateNews.From(none));
            Require(UpdateNews.From("### In Short: ###\nOne *small* fix\n---\nnot this") == "One small fix" && UpdateNews.From("# in short\n2 * 3 \\* 4\u0007") == "2 * 3 * 4", "headings and marks: " + UpdateNews.From("### In Short: ###\nOne *small* fix\n---\nnot this") + " / " + UpdateNews.From("# in short\n2 * 3 \\* 4\u0007"));
            string[] many = UpdateNews.From("## In short\n" + String.Join("\n", Enumerable.Range(1, 20).Select(i => "- " + i + String.Concat(Enumerable.Repeat(" words", 60))))).Split('\n');
            Require(many.Length == UpdateNews.MaxLines && many.All(l => l.Length <= UpdateNews.MaxChars + 2 && l.EndsWith("words…")), "long notes: " + many.Length + " lines, " + many[0]);
        }
        private static void NewsRead(LoaderChecks.LoopbackServer server, byte[] zip)
        {
            const string File = "SF6_SlotsLoader_v1.9.8.zip"; string sha = Sha(zip).ToLowerInvariant(), core = ",\"native_core\":{\"version\":\"0.9.94\",\"release\":\"v1.9.8\",\"file\":\"SF6_NativeCore_0.9.94.zip\",\"size\":5,\"sha256\":\"" + sha + "\"NOTE}";
            Action<string, string> list = delegate(string loaderNote, string coreNote) { server.Routes["/dependencies.json"] = new LoaderChecks.LoopbackServer.Route { Body = B(LoaderChecks.ListJson("1.9.8", "v1.9.8", File, zip.Length, sha + (loaderNote == null ? "" : "\",\"note\":" + loaderNote + ",\"x\":\""), core.Replace("NOTE", coreNote == null ? "" : ",\"note\":" + coreNote), "")) }; };
            Dictionary<string, object> manager = Release(server, "manager-v" + Next, false, false, new Asset { Name = "Slotsloader-Manager-" + Next + "-portable.zip", Body = B("not a real zip") }); manager["body"] = NewsNotes; Publish(server, manager);
            list("\"Hair moves **again**.\\nTwo lines become one.\"", "\"Smaller fixes.\""); UpdateCheckResult r = UpdateCheck.Check(false);
            Require(r.Ok && r.Manager.News == NewsShown && r.Loader.News == "Hair moves again. Two lines become one." && r.Core.News == "Smaller fixes.", "with a check: " + r.Reason + r.ListReason + " / " + (r.Loader == null ? "no Slotsloader" : r.Loader.News) + " / " + (r.Core == null ? "no Native Core" : r.Core.News));
            // The list alone, as at a start; the settings file keeps it and a changed line replaces it
            string why; ReleaseOffer nc, read = UpdateCheck.ReadList(out why, out nc); var s = new UpdateSettings(); s.RememberApproved(read, "x"); s.RememberApprovedCore(nc); s.Save(); s = UpdateSettings.Load();
            Require(s.ApprovedLoader().News == r.Loader.News && s.ApprovedCore().News == "Smaller fixes.", "at a start"); list("\"Other words.\"", null); s.RememberApproved(UpdateCheck.ReadList(out why, out nc), "y"); s.RememberApprovedCore(nc); Require(s.ApprovedLoader().News == "Other words." && s.ApprovedCore().News == "", "changed later");
            foreach (string wrong in new[] { "5", "null", "[\"a\"]", "\"\"" }) { list(wrong, wrong); read = UpdateCheck.ReadList(out why, out nc); Require(read != null && nc != null && read.News == "" && nc.News == "", "a note that is no text: " + wrong + " " + why); }
            list("\"" + String.Concat(Enumerable.Repeat("words ", 90)) + "\"", null); read = UpdateCheck.ReadList(out why, out nc); Require(read.News.Length <= UpdateNews.MaxChars && read.News.EndsWith("words…"), "a long note: " + read.News.Length);
            new UpdateSettings().Save();
        }
        // The two cards with a text: laid out, inside the window, the text giving way when the window is small.
        private static void NewsCards(MainForm form, string root)
        {
            UpdateSettings s = UpdateSettings.Load(); string loaderNews = s.Approved.News, managerNews = s.Last.Manager.News; Size size = form.ClientSize;
            Action<string, string> show = delegate(string loader, string manager) { UpdateSettings n = UpdateSettings.Load(); n.Approved.News = loader; n.Last.Manager.News = manager; n.Save(); form.ShowUpdateToasts(); Application.DoEvents(); };
            Func<string, UpdateNewsView> view = p => form.UpdateToast(p).Controls.OfType<UpdateNewsView>().SingleOrDefault(); Panel status = (Panel)typeof(MainForm).GetField("statusPanel", Any).GetValue(form);
            Action<string> sound = delegate(string what)
            {
                foreach (string p in new[] { UpdateProducts.Loader, UpdateProducts.Manager })
                {
                    Panel card = form.UpdateToast(p); Rectangle at = form.RectangleToClient(card.RectangleToScreen(card.ClientRectangle)); var shown = card.Controls.Cast<Control>().Where(c => c.Visible).ToList();
                    Require(at.Top >= 0 && at.Bottom <= status.Top && at.Right <= form.ClientSize.Width, what + ": " + p + " stands at " + at);
                    foreach (Control c in shown) Require(card.ClientRectangle.Contains(c.Bounds) && shown.Where(o => o != c).All(o => !o.Bounds.IntersectsWith(c.Bounds)), what + ": " + p + " " + c.Name + c.GetType().Name + " at " + c.Bounds);
                    foreach (Label l in shown.OfType<Label>()) Require(TextRenderer.MeasureText(l.Text, l.Font).Width <= l.Width, what + ": cut text " + l.Text);
                }
            };
            int plain = form.UpdateToast(UpdateProducts.Manager).Height; Require(view(UpdateProducts.Manager) == null && view(UpdateProducts.Loader) == null, "a card without a text shows one"); sound("no text");
            string five = "Old mods look right again, and mods with their own effects work on extra outfits.\n- Add to outfit takes effect mods, such as a new Drive Impact.\n- Robhal's swaps no longer need a texture pack.\n- A warning when a mod's parts don't fit together.\n- Slotsloader options: the rarely used ones moved under More.";
            show("- Extra outfits with missing textures use the game's own.\n- Smaller fixes.", five);
            UpdateNewsView m = view(UpdateProducts.Manager), l2 = view(UpdateProducts.Loader); Require(m.Shown == 5 && !m.Cut && l2.Shown == 2 && !l2.Cut && form.UpdateToast(UpdateProducts.Manager).Height > plain + m.Height && form.UpdateToast(UpdateProducts.Manager).AccessibleDescription.Contains("texture pack"), "both texts: " + m.Shown + ", " + l2.Shown); sound("two texts");
            Render(form, Path.Combine(root, "toasts-news.png"));
            form.ClientSize = new Size(size.Width, DpiMetrics.Px(form, 470)); Application.DoEvents(); Require(m.Cut && m.Shown < 5, "a small window: " + m.Shown + " of 5 lines, height " + form.ClientSize.Height); sound("a small window");
            Render(form, Path.Combine(root, "toasts-news-small.png"));
            form.ClientSize = new Size(size.Width, DpiMetrics.Px(form, 300)); Application.DoEvents(); sound("no room for the text");
            form.ClientSize = size; Application.DoEvents(); Require(m.Shown == 5 && !m.Cut && m.Visible, "the text did not come back with the room");
            show(loaderNews, managerNews); Require(view(UpdateProducts.Manager) == null && form.UpdateToast(UpdateProducts.Manager).Height == plain, "the text did not go");
        }

        private static void Window(string root, LoaderChecks.LoopbackServer server, Func<Dictionary<string, object>[]> catalogue, byte[] l197, byte[] l198)
        {
            ReplaceChecks.Fixture f = ReplaceChecks.Create(Path.Combine(root, "window"), true, ReplaceMethods.Loose);
            File.Delete(Path.Combine(f.Game, "re_chunk_000.pak.patch_001.pak"));
            var config = new AppConfig { GameRoot = f.Game, Libraries = new List<string>(), SevenZipPath = "" };
            string loader197 = Path.Combine(root, "SF6_SlotsLoader_v1.9.7.zip"); File.WriteAllBytes(loader197, l197);
            var probe = new FakeProcessProbe(); IProcessProbe previousProbe = GameProcesses.Probe; GameProcesses.Probe = probe;
            ReplaceEngine engine = ReplaceEngine.ForConfig(config);
            string ignored; foreach (ReplaceMod m in engine.LoadState().Mods.ToList()) engine.Uninstall(m.Id, false, out ignored);
            SynchronizationContext previous = SynchronizationContext.Current; bool previousAuto = WindowsFormsSynchronizationContext.AutoInstall; WindowsFormsSynchronizationContext.AutoInstall = false;
            var asked = new List<string>(); DialogResult answer = DialogResult.Yes; string opened = null;
            ThemedMessageBox.TestResponder = delegate(ThemedMessageForm box) { asked.Add(box.Caption + "|" + box.MessageText); return answer; };
            MainForm.OpenUrlHook = delegate(string url) { opened = url; return true; };
            using (var ui = new WindowsFormsSynchronizationContext())
            try
            {
                SynchronizationContext.SetSynchronizationContext(ui);
                // SlotsLoader 1.9.7 installed by this app (its record's source names the version in modinfo.ini).
                ModPackage package = PackageReader.Load(loader197, "");
                CompositionPlan plan = Composer.Plan(package, Composer.DefaultSelection(package, true), true);
                ReplacePlan prepared; ReplaceMod installed = ReplacePlanner.PrepareAndInstall(plan, "", engine, "SF6 Slots Loader", false, null, out prepared);
                string source; Require(InstalledLoader.Version(installed, out source) == "1.9.7-custom" && source == "modinfo.ini", "installed version: " + source);
                string proxy197 = File.ReadAllText(Path.Combine(f.Game, "amd_ags_x64.dll"));
                var settings = new UpdateSettings { IncludePrereleases = true }; settings.Save();
                using (var form = new MainForm(config))
                {
                    typeof(MainForm).GetField("firstLoad", Any).SetValue(form, false);
                    form.ShowInTaskbar = false; form.Opacity = 0; form.MinimumSize = Size.Empty; form.Show();
                    form.ClientSize = new Size(DpiMetrics.Px(form, 1232), DpiMetrics.Px(form, 640)); Application.DoEvents();
                    Action<Func<bool>, string> wait = delegate(Func<bool> done, string what) { DateTime end = DateTime.UtcNow.AddSeconds(60); while (!done() && DateTime.UtcNow < end) { Application.DoEvents(); Thread.Sleep(10); } Require(done(), what + " did not finish"); Application.DoEvents(); };
                    // Background check (pre-releases on): both toasts.
                    int runs = form.UpdateChecksRun; form.RunUpdateCheck(false); wait(() => form.UpdateChecksRun > runs && !form.Working, "the background check");
                    Panel loaderToast = form.UpdateToast(UpdateProducts.Loader), managerToast = form.UpdateToast(UpdateProducts.Manager);
                    Require(loaderToast != null && managerToast != null && loaderToast.AccessibleName == "Slotsloader 1.9.8 is available (you have 1.9.7)" && managerToast.AccessibleName.StartsWith("Slotsloader Manager " + Next + " is available"), "toasts: " + (loaderToast == null ? "no loader toast" : loaderToast.AccessibleName) + " / " + (managerToast == null ? "no manager toast" : managerToast.AccessibleName));
                    var buttons = ToastButtons(loaderToast);
                    Require(buttons.Select(b => b.Text).SequenceEqual(new[] { "Update", "What's new", "Skip this version", "✕" }) && buttons.All(b => b.TabStop && b.CanFocus && !String.IsNullOrEmpty(b.AccessibleName)) && buttons[3].AccessibleName.StartsWith("Dismiss"), "toast buttons: " + String.Join(", ", buttons.Select(b => b.Text + "=" + b.AccessibleName)));
                    Panel host = (Panel)loaderToast.Parent; Panel status = (Panel)typeof(MainForm).GetField("statusPanel", Any).GetValue(form);
                    Rectangle hb = host.Bounds;
                    Require(hb.Bottom <= status.Top && hb.Right <= form.ClientSize.Width && hb.Right >= form.ClientSize.Width - DpiMetrics.Px(form, 40) && host.Controls.Count == 2 && form.Controls.GetChildIndex(host) == 0, "toast placement " + hb + " status top " + status.Top);
                    Require(UiAudit.ToolTipFindings(form).Count == 0, "tooltips: " + String.Join("; ", UiAudit.ToolTipFindings(form)));
                    buttons[0].Focus(); Application.DoEvents(); Require(buttons[0].Focused, "the Update button cannot take the keyboard focus");
                    buttons[1].PerformClick(); Require(opened == "https://github.com/Wael3rd/SF6-ModSuite/releases/tag/v1.9.8", "What's new: " + opened);
                    Render(form, Path.Combine(root, "toasts-stacked.png"));
                    NewsCards(form, root);
                    loaderToast = form.UpdateToast(UpdateProducts.Loader); managerToast = form.UpdateToast(UpdateProducts.Manager); buttons = ToastButtons(loaderToast);
                    // SF6 running: the update waits and says so.
                    probe.Game = true; typeof(MainForm).GetMethod("PollGame", Any).Invoke(form, null); Application.DoEvents();
                    int requests = server.Requests; buttons[0].PerformClick(); Application.DoEvents();
                    Label toastText = loaderToast.Controls.Find("toastText", true).OfType<Label>().First();
                    Require(toastText.Text == "Close SF6 to update Slotsloader to 1.9.8." && server.Requests == requests && form.UpdateToast(UpdateProducts.Loader) != null, "while SF6 runs: " + toastText.Text);
                    probe.Game = false; typeof(MainForm).GetMethod("PollGame", Any).Invoke(form, null); Application.DoEvents();
                    // Update in place: download + verify, health check, no question (2.4.1), the same record updated.
                    asked.Clear(); answer = DialogResult.Yes;
                    buttons[0].PerformClick();
                    Func<string> loaded = delegate { var p = (ModPackage)typeof(MainForm).GetField("package", Any).GetValue(form); return p == null ? "" : p.SourcePath; };
                    wait(() => form.UpdateToast(UpdateProducts.Loader) == null || asked.Any(a => a.StartsWith("Update Slotsloader|")) || (!form.Working && loaded().EndsWith("SF6_SlotsLoader_v1.9.8.zip") && typeof(MainForm).GetField("replacePlan", Any).GetValue(form) != null), "the Slotsloader update");
                    wait(() => !form.Working, "the in-place install");
                    string afterReview = ((Label)typeof(MainForm).GetField("statusText", Any).GetValue(form)).Text;
                    if (form.UpdateToast(UpdateProducts.Loader) != null) { ReplacePlan health = (ReplacePlan)typeof(MainForm).GetField("replacePlan", Any).GetValue(form); Program.LogLine("updates check: the health check had warnings (" + afterReview + "): " + String.Join(" | ", health.Items.Where(i => i.Level == "warn" || i.Level == "error").Select(i => i.Text)) + "; Install replacement"); typeof(MainForm).GetMethod("InstallReplacement", Any).Invoke(form, null); wait(() => !form.Working, "the install after the report"); }
                    ReplaceState state = engine.LoadState();
                    ReplaceMod record = InstalledLoader.Record(state);
                    Require(state.Mods.Count == 1 && state.Mods[0] == record && state.Find(installed.Id) == null && InstalledLoader.Version(record, out source) == "1.9.8-custom", "update in place: " + state.Mods.Count + " mods, version " + InstalledLoader.Version(record, out source));
                    Require(File.ReadAllText(Path.Combine(f.Game, "amd_ags_x64.dll")) != proxy197 && state.Originals.Any(o => o.Path.Equals("amd_ags_x64.dll", StringComparison.OrdinalIgnoreCase)), "the proxy was not updated or the genuine backup is gone");
                    Require(asked.Count == 0, "2.4.1: the toast's Update click is the consent, no question: " + String.Join(" / ", asked));
                    Require(String.Equals(record.ArchiveSha, Sha(l198), StringComparison.OrdinalIgnoreCase) && UpdateCheck.FromApproval(record, UpdateSettings.Load()), "the update installed from the approved zip must be recorded as such: " + record.ArchiveSha);
                    // 1.0.19: the maintainer takes the 1.9.8 approval back (the list approves 1.9.7 again): the list read at start
                    // offers going back, worded so, over this Manager-installed 1.9.8. Equal again: no offer.
                    Approve(server, "1.9.7", l197);
                    int reads = form.ListReadsRun; form.RunListRead(); wait(() => form.ListReadsRun > reads, "the list read");
                    Panel back = form.UpdateToast(UpdateProducts.Loader);
                    Require(back != null && back.AccessibleName == "Go back to Slotsloader 1.9.7, the approved version (you have 1.9.8)", "going back: " + (back == null ? "no toast" : back.AccessibleName));
                    var backButtons = ToastButtons(back);
                    Label backText = back.Controls.Find("toastText", true).OfType<Label>().First();
                    Require(backButtons[0].Text == "Go back" && backButtons[0].AccessibleName == "Go back to Slotsloader 1.9.7" && TextRenderer.MeasureText(backText.Text, backText.Font).Width <= backText.Width, "the going-back toast: " + backButtons[0].Text + ", text " + TextRenderer.MeasureText(backText.Text, backText.Font).Width + " of " + backText.Width + " px");
                    Require(form.UpdateSummary(new UpdateCheckResult { Ok = true, CheckedUtc = DateTime.UtcNow.ToString("o") }).Contains("back to Slotsloader 1.9.7 (you have 1.9.8)"), "summary: " + form.UpdateSummary(new UpdateCheckResult { Ok = true, CheckedUtc = DateTime.UtcNow.ToString("o") }));
                    Render(form, Path.Combine(root, "toast-go-back.png"));
                    Action<string, int> press = delegate(string product, int button) { ToastButtons(form.UpdateToast(product))[button].PerformClick(); Application.DoEvents(); };
                    Action<bool, string> checkAgain = delegate(bool byHand, string what) { int before = form.UpdateChecksRun; form.RunUpdateCheck(byHand); wait(() => form.UpdateChecksRun > before, what); };
                    // 25 Dec 2026: ✕ on the going-back offer closes it for good: not back with the list read, the next full check or
                    // another Manager version; the Settings line still says it. Another approved version offers it again, and the
                    // closed version stays offered to someone who has an older one.
                    Require(backButtons[3].Text == "✕" && backButtons[3].AccessibleName == "Close this offer until another Slotsloader version is approved", "the going-back ✕: " + backButtons[3].AccessibleName);
                    backButtons[3].PerformClick(); Application.DoEvents();
                    UpdateSettings closed = UpdateSettings.Load();
                    Require(form.UpdateToast(UpdateProducts.Loader) == null && closed.DismissedBack == "1.9.7" && closed.DismissedLoader == "", "going back closed");
                    closed.ApprovedBy = "0.0"; closed.Save();
                    reads = form.ListReadsRun; form.RunListRead(); wait(() => form.ListReadsRun > reads, "the list read (going back closed)");
                    Require(form.UpdateToast(UpdateProducts.Loader) == null && UpdateSettings.Load().ApprovedLoader().Version == "1.9.7", "a closed going-back offer came back with the list");
                    runs = form.UpdateChecksRun; form.RunUpdateCheck(false); wait(() => form.UpdateChecksRun > runs, "the check (going back closed)");
                    Require(form.UpdateToast(UpdateProducts.Loader) == null && form.UpdateSummary(form.LastUpdateResult).Contains("back to Slotsloader 1.9.7 (you have 1.9.8)"), "a closed going-back offer came back with the next check: " + form.UpdateSummary(form.LastUpdateResult));
                    // The user, the same day: Check now brings a closed going-back offer too, as it does a skipped version; the daily check
                    // and the list read leave that notice up, ✕ closes it again, and the daily check stays quiet.
                    checkAgain(true, "Check now (going back closed)");
                    Require(form.UpdateToast(UpdateProducts.Loader) != null && form.UpdateToast(UpdateProducts.Loader).AccessibleName == "Go back to Slotsloader 1.9.7, the approved version (you have 1.9.8)" && UpdateSettings.Load().DismissedBack == "1.9.7", "Check now does not bring back a closed going-back offer");
                    checkAgain(false, "the daily check with the going-back notice open"); reads = form.ListReadsRun; form.RunListRead(); wait(() => form.ListReadsRun > reads, "the list read with the going-back notice open");
                    Require(form.UpdateToast(UpdateProducts.Loader) != null, "the going-back notice that Check now had brought is gone");
                    press(UpdateProducts.Loader, 3); checkAgain(false, "the daily check after the second ✕");
                    Require(form.UpdateToast(UpdateProducts.Loader) == null && UpdateSettings.Load().DismissedBack == "1.9.7" && UpdateSettings.Load().DismissedLoader == "", "the second ✕ on going back");
                    ReleaseOffer closedOffer = UpdateSettings.Load().ApprovedLoader();
                    Require(UpdateSettings.Load().ClosedGoingBack(closedOffer, "1.9.8") && !UpdateSettings.Load().ClosedGoingBack(closedOffer, "1.9.6"), "a closed going-back offer hides the update from an older version");
                    Approve(server, "1.9.6", l197);
                    reads = form.ListReadsRun; form.RunListRead(); wait(() => form.ListReadsRun > reads, "the list read (another version)");
                    Require(form.UpdateToast(UpdateProducts.Loader) != null && form.UpdateToast(UpdateProducts.Loader).AccessibleName.StartsWith("Go back to Slotsloader 1.9.6"), "another approved version must be offered again");
                    Approve(server, "1.9.7", l197);
                    reads = form.ListReadsRun; form.RunListRead(); wait(() => form.ListReadsRun > reads, "the list read (1.9.7 again)");
                    // 26 Dec 2026: 1.9.6 was approved in between, so the ✕ of before is forgotten and 1.9.7 is offered again. Skip on that
                    // offer is the same as ✕; "Skip this version" said earlier to 1.9.7 as an update doesn't hide going back to it.
                    Require(form.UpdateToast(UpdateProducts.Loader) != null && form.UpdateToast(UpdateProducts.Loader).AccessibleName.StartsWith("Go back to Slotsloader 1.9.7") && UpdateSettings.Load().DismissedBack == "", "an approval taken back after another one: a ✕ of before still hides it");
                    press(UpdateProducts.Loader, 2); checkAgain(false, "the check after Skip on going back");
                    Require(form.UpdateToast(UpdateProducts.Loader) == null && UpdateSettings.Load().DismissedBack == "1.9.7" && UpdateSettings.Load().SkipLoader == "", "Skip on going back");
                    UpdateSettings skippedOnce = UpdateSettings.Load(); skippedOnce.DismissedBack = ""; skippedOnce.SkipLoader = "1.9.7"; skippedOnce.Save(); form.ShowUpdateToasts(); Application.DoEvents();
                    Require(form.UpdateToast(UpdateProducts.Loader) != null && skippedOnce.KeepsLoaderQuiet(skippedOnce.ApprovedLoader(), "1.9.6") && !skippedOnce.KeepsLoaderQuiet(skippedOnce.ApprovedLoader(), "1.9.8"), "a version skipped as an update hides going back to it");
                    skippedOnce.SkipLoader = ""; skippedOnce.Save();
                    // The same 1.9.8 installed by the user (not from an approved zip): no downgrade offered; the line says it is newer.
                    UpdateSettings manual = UpdateSettings.Load(); List<string> seenBefore = manual.ApprovedSeen.ToList(); manual.ApprovedSeen = manual.ApprovedSeen.Where(x => !x.Equals(Sha(l198), StringComparison.OrdinalIgnoreCase)).ToList(); manual.Save();
                    form.ShowUpdateToasts(); Application.DoEvents();
                    string manualLine = form.UpdateSummary(new UpdateCheckResult { Ok = true, CheckedUtc = DateTime.UtcNow.ToString("o") });
                    Require(form.UpdateToast(UpdateProducts.Loader) == null && manualLine.Contains("Slotsloader 1.9.8 (newer than the approved 1.9.7)"), "a loader the user installed: " + manualLine);
                    manual = UpdateSettings.Load(); manual.ApprovedSeen = seenBefore; manual.Save();
                    Approve(server, "1.9.8", l198);
                    reads = form.ListReadsRun; form.RunListRead(); wait(() => form.ListReadsRun > reads, "the list read (equal)");
                    Require(form.UpdateToast(UpdateProducts.Loader) == null && UpdateSettings.Load().ApprovedLoader().Version == "1.9.8", "equal to the approved version: no offer");
                    // At every start (the 24 h check not due): the list alone, quietly; offline keeps the last approval.
                    UpdateCheck.ListUrl = "http://127.0.0.1:" + LoaderChecks.LoopbackServer.RefusedPort() + "/dependencies.json";
                    UpdateSettings started = UpdateSettings.Load(); started.LastCheckUtc = DateTime.UtcNow.ToString("o"); started.AutoCheck = true; started.Save();
                    int startRuns = form.UpdateChecksRun; reads = form.ListReadsRun; asked.Clear();
                    int previousDelay = MainForm.UpdateStartDelayMs; MainForm.UpdateStartDelayMs = 1;
                    try { typeof(MainForm).GetMethod("StartUpdates", Any).Invoke(form, null); wait(() => form.ListReadsRun > reads, "the list read at start"); }
                    finally { MainForm.UpdateStartDelayMs = previousDelay; UpdateCheck.ListUrl = server.Base + "/dependencies.json"; SafeHttp.RefusedLoopbackPort = 0; }
                    Require(form.UpdateChecksRun == startRuns && asked.Count == 0 && UpdateSettings.Load().ApprovedLoader().Version == "1.9.8" && File.ReadAllText(Path.Combine(AppConfig.DataDir, "log.txt")).Contains("the approved Slotsloader list could not be read: could not connect to 127.0.0.1"),
                        "at start: the list alone, quiet when offline, the last approval kept");
                    // Skip this version / dismiss on the Manager toast.
                    var mbuttons = ToastButtons(managerToast);
                    mbuttons[3].PerformClick(); Application.DoEvents();
                    Require(form.UpdateToast(UpdateProducts.Manager) == null && UpdateSettings.Load().DismissedManager == Next, "dismiss");
                    runs = form.UpdateChecksRun; form.RunUpdateCheck(false); wait(() => form.UpdateChecksRun > runs, "the next check");
                    Require(form.UpdateToast(UpdateProducts.Manager) != null, "a dismissed update must come back at the next check");
                    ToastButtons(form.UpdateToast(UpdateProducts.Manager))[2].PerformClick(); Application.DoEvents();
                    runs = form.UpdateChecksRun; form.RunUpdateCheck(false); wait(() => form.UpdateChecksRun > runs, "the check after Skip");
                    Require(form.UpdateToast(UpdateProducts.Manager) == null && UpdateSettings.Load().SkipManager == Next, "Skip this version is not remembered");
                    // 25 Dec 2026: Check now shows a skipped version again and keeps the skip: the daily check stays quiet about it, also
                    // after ✕; Skip hides it again. The same for Slotsloader.
                    checkAgain(true, "Check now with a skipped version");
                    Require(form.UpdateToast(UpdateProducts.Manager) != null && form.UpdateToast(UpdateProducts.Manager).AccessibleName.StartsWith("Slotsloader Manager " + Next + " is available") && UpdateSettings.Load().SkipManager == Next, "Check now does not show a skipped version");
                    checkAgain(false, "the daily check with the notice open");
                    Require(form.UpdateToast(UpdateProducts.Manager) != null, "the daily check took the notice away that Check now had brought");
                    press(UpdateProducts.Manager, 3); Require(form.UpdateToast(UpdateProducts.Manager) == null, "✕ on a skipped version");
                    checkAgain(false, "the daily check after ✕");
                    Require(form.UpdateToast(UpdateProducts.Manager) == null && UpdateSettings.Load().SkipManager == Next, "the daily check shows a skipped version");
                    checkAgain(true, "Check now once more"); Require(form.UpdateToast(UpdateProducts.Manager) != null, "Check now after ✕");
                    press(UpdateProducts.Manager, 2); checkAgain(false, "the daily check after the second Skip");
                    Require(form.UpdateToast(UpdateProducts.Manager) == null && UpdateSettings.Load().SkipManager == Next, "the second Skip");
                    Approve(server, "1.9.9", l197); checkAgain(false, "the check with a newer Slotsloader"); press(UpdateProducts.Loader, 2);
                    checkAgain(false, "the daily check with Slotsloader skipped"); Require(form.UpdateToast(UpdateProducts.Loader) == null && UpdateSettings.Load().SkipLoader == "1.9.9", "Skip on Slotsloader is not remembered");
                    checkAgain(true, "Check now with Slotsloader skipped");
                    Require(form.UpdateToast(UpdateProducts.Loader) != null && form.UpdateToast(UpdateProducts.Loader).AccessibleName == "Slotsloader 1.9.9 is available (you have 1.9.8)" && UpdateSettings.Load().SkipLoader == "1.9.9", "Check now does not show a skipped Slotsloader");
                    Render(form, Path.Combine(root, "toasts-after-check-now.png"));
                    press(UpdateProducts.Loader, 3); press(UpdateProducts.Manager, 3); Approve(server, "1.9.8", l198); checkAgain(false, "the check with 1.9.8 approved again");
                    Require(form.UpdateToast(UpdateProducts.Loader) == null && form.UpdateToast(UpdateProducts.Manager) == null, "no notice may be left");
                    // Background 404: silent, logged.
                    UpdateCheck.ApiUrl = server.Base + "/missing"; asked.Clear();
                    runs = form.UpdateChecksRun; form.RunUpdateCheck(false); wait(() => form.UpdateChecksRun > runs, "the 404 check");
                    Require(asked.Count == 0 && File.ReadAllText(Path.Combine(AppConfig.DataDir, "log.txt")).Contains("Update check: HTTP 404"), "a 404 must be silent and logged");
                    // Settings → Slotsloader, upper section (13 Nov 2026, the user: the update settings have no tab of their own; they
                    // stand above the Slotsloader options): the 404 reason, then (with no newer release) one line
                    // "Up to date · Slotsloader 1.9.8 · Manager 2.4.0".
                    typeof(MainForm).GetMethod("ShowPage", Any).Invoke(form, new object[] { typeof(MainForm).GetField("settingsPage", Any).GetValue(form) });
                    FlatButton loaderTab = (FlatButton)typeof(MainForm).GetField("settingsLoaderTab", Any).GetValue(form);
                    Panel loaderPanel = (Panel)typeof(MainForm).GetField("settingsLoaderPanel", Any).GetValue(form);
                    loaderTab.PerformClick(); Application.DoEvents();
                    Require(loaderTab.Text == "Slotsloader" && loaderTab.Active && loaderPanel.Visible && typeof(MainForm).GetField("settingsUpdatesTab", Any) == null && typeof(MainForm).GetField("settingsUpdatesPanel", Any) == null
                        && !AllControls(form).OfType<FlatButton>().Any(b => b.Text == "Updates"), "the Slotsloader tab must open its page, and there must be no Updates tab");
                    runs = form.UpdateChecksRun; form.RunUpdateCheck(true); wait(() => form.UpdateChecksRun > runs, "the manual 404 check");
                    Require(form.LastUpdateMessage.StartsWith("Couldn't check for updates: HTTP 404"), "manual 404: " + form.LastUpdateMessage);
                    Require(form.UpdateToast(UpdateProducts.Manager) == null, "a Check now that could not read the releases must not show the skipped version of an earlier check");
                    UpdateCheck.ApiUrl = server.Base + "/releases";
                    Publish(server, catalogue().Where(r => !((string)r["tag_name"]).StartsWith("manager-v" + Next)).ToArray());
                    runs = form.UpdateChecksRun; form.RunUpdateCheck(true); wait(() => form.UpdateChecksRun > runs, "the manual check");
                    string upToDate = "Up to date · Slotsloader 1.9.8 · Manager " + UpdateCheck.ShortVersion(SafeHttp.AppVersion());
                    Require(form.LastUpdateMessage == upToDate + "\nSkipped manager-v" + After + ": no checksum", "up to date: " + form.LastUpdateMessage);
                    Label result = (Label)typeof(MainForm).GetField("settingsUpdateResult", Any).GetValue(form);
                    Label skipped = (Label)typeof(MainForm).GetField("settingsUpdateSkipped", Any).GetValue(form);
                    Require(result.Text == upToDate && result.Visible && skipped.Text == "Skipped manager-v" + After + ": no checksum" && skipped.ForeColor == Palette.Muted, "the Settings result: " + result.Text + " / " + skipped.Text);
                    Require(File.ReadAllText(Path.Combine(AppConfig.DataDir, "log.txt")).Contains("refused manager-v" + After + ": Slotsloader-Manager-" + After + "-portable.zip has no SHA-256 digest"), "the full reason of a skipped release belongs in the log");
                    // Copy and spacing: a caption names the section, "Check now" is a normal button in the row of the two boxes, a clear
                    // gap before the one-line result.
                    FlatButton checkNow = (FlatButton)typeof(MainForm).GetField("settingsCheckUpdates", Any).GetValue(form);
                    int gap = result.PointToScreen(Point.Empty).Y - checkNow.PointToScreen(new Point(0, checkNow.Height)).Y;
                    Require(checkNow.Text == "Check now" && !checkNow.Primary && gap >= DpiMetrics.Px(form, 12) && ((NoteLabel)result).LineCount == 1, "Check now button and result spacing: gap " + gap + " px, result lines " + ((NoteLabel)result).LineCount);
                    CheckBox autoUpdate = (CheckBox)typeof(MainForm).GetField("settingsAutoUpdate", Any).GetValue(form), prereleases = (CheckBox)typeof(MainForm).GetField("settingsPrereleases", Any).GetValue(form);
                    Require(autoUpdate.Visible && prereleases.Visible && autoUpdate.Top == prereleases.Top && autoUpdate.Left < prereleases.Left && prereleases.Right <= checkNow.Left
                        && autoUpdate.Width >= autoUpdate.PreferredSize.Width && prereleases.Width >= prereleases.PreferredSize.Width && AllControls(loaderPanel).OfType<Label>().Count(l => l.Text == "UPDATES") == 1,
                        "the two update boxes and Check now stand in one row under the UPDATES caption, their words whole: " + autoUpdate.Bounds + " " + prereleases.Bounds + " " + checkNow.Bounds);
                    Render(form, Path.Combine(root, "settings-updates-up-to-date.png"));
                    // 1.0.19: the in-game menus switches (LoaderFlags.cs). The fixture's Slotsloader (1.9.8) adds no menus: the boxes
                    // are shown unticked and not offered, and a choice is saved the moment a box changes. The update check inside
                    // the game is not offered at all (the user: not even as an option).
                    // One box per addition since the split (the user: "so i can pick and choose"), in LoaderMenu.Shown's order.
                    CheckBox[] gameMenus = (CheckBox[])typeof(MainForm).GetField("settingsGameMenus", Any).GetValue(form);
                    Label gameNote = (Label)typeof(MainForm).GetField("settingsGameNote", Any).GetValue(form);
                    Func<string> chosen = delegate { LoaderFlagChoices c = LoaderFlags.Load(AppConfig.DataDir); return String.Concat(LoaderMenu.Shown.Select(m => m.Get(c) ? "1" : "0")); };
                    Require(typeof(MainForm).GetField("settingsGameUpdates", Any) == null && !AllControls(loaderPanel).OfType<CheckBox>().Any(c => c.Text.IndexOf("inside the game", StringComparison.OrdinalIgnoreCase) >= 0),
                        "the update check inside the game must not be an option");
                    Require(gameMenus.Length == LoaderMenu.Shown.Length && gameMenus.Select((b, i) => b.Text == LoaderMenu.Shown[i].Label).All(same => same)
                        && !AllControls(loaderPanel).OfType<CheckBox>().Any(c => c.Text.IndexOf("Show the menus", StringComparison.OrdinalIgnoreCase) >= 0), "one box per addition, no single switch for all of them");
                    // 28 Dec 2026 (the user: ">more after first 4 entries and list them there"): closed at first, the four switches a new setup has on in view
                    Control moreGrid = (Control)typeof(MainForm).GetField("settingsGameMoreGrid", Any).GetValue(form); FlatButton moreButton = (FlatButton)typeof(MainForm).GetField("settingsGameMore", Any).GetValue(form);
                    Require(!moreGrid.Visible && moreButton.Visible && moreButton.Text == "▸  More" && String.Join(",", LoaderMenu.Shown.Where((m, i) => gameMenus[i].Visible && m.IsRow).Select(m => m.Id)) == "options,replays,names,fighter-settings",
                        "More starts closed: " + moreButton.Text);
                    Require(gameNote.PointToScreen(new Point(0, gameNote.Height)).Y <= loaderPanel.PointToScreen(new Point(0, loaderPanel.Height)).Y, "the options and their note must fit the tab with More closed");
                    Render(form, Path.Combine(root, "settings-loader-more-closed.png"));
                    typeof(Control).GetMethod("OnClick", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(moreButton, new object[] { EventArgs.Empty }); Application.DoEvents();
                    Require(moreGrid.Visible && moreButton.Text == "▾  Less" && gameMenus.All(b => b.Visible), "More opens: " + moreButton.Text);
                    Render(form, Path.Combine(root, "settings-loader-more-open.png"));
                    // 1.1: a new setup starts with three switches on (LoaderFlagChoices); they show ticked, muted, until offered.
                    LoaderFlagChoices fresh = new LoaderFlagChoices();
                    string defaults = String.Concat(LoaderMenu.Shown.Select(m => m.Always || m.Get(fresh) ? "1" : "0"));
                    Require(gameMenus.Select((b, i) => b.Visible && b.Checked == (defaults[i] == '1') && !b.AutoCheck).All(ok => ok) && gameNote.Text == "Save space needs a newer Slotsloader than yours.", "in-game switches with a Slotsloader that adds no menus: " + String.Concat(gameMenus.Select(b => b.Checked ? "1" : "0")) + " (new setup " + defaults + "), " + gameNote.Text);
                    // Not offered is muted text that stays readable, never a disabled control (Windows' own dark grey on this background).
                    Require(gameMenus.All(b => b.Enabled && b.ForeColor == Palette.Muted && !b.TabStop), "a switch not offered must be muted, not disabled");
                    typeof(CheckBox).GetMethod("OnClick", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(gameMenus[0], new object[] { EventArgs.Empty }); Application.DoEvents();   // a click, without touching the keyboard or the mouse
                    typeof(CheckBox).GetMethod("OnClick", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(gameMenus[2], new object[] { EventArgs.Empty }); Application.DoEvents();
                    Require(gameMenus[0].Checked && gameMenus[2].Checked == (defaults[2] == '1') && chosen() == defaults, "a box that is not offered must not change (the always-on costume options stay ticked): " + chosen());
                    int noteTop = gameNote.PointToScreen(Point.Empty).Y;
                    Require(gameMenus.All(b => b.PointToScreen(new Point(0, b.Height)).Y <= noteTop && b.Height >= b.PreferredSize.Height - DpiMetrics.Px(form, 2) && b.Width >= b.PreferredSize.Width),
                        "the in-game switches must show their words whole, above their note (bottom " + gameNote.PointToScreen(new Point(0, gameNote.Height)).Y + " of " + loaderPanel.PointToScreen(new Point(0, loaderPanel.Height)).Y + ", scale " + DpiMetrics.Px(form, 100) + "%): " + String.Join(", ", gameMenus.Select(b => b.Width + "x" + b.Height + " for " + b.PreferredSize.Width + "x" + b.PreferredSize.Height)));
                    Require(gameMenus.Select(b => b.PointToScreen(Point.Empty)).Distinct().Count() == gameMenus.Length && gameMenus[0].Top == gameMenus[1].Top && gameMenus[0].Left < gameMenus[1].Left && gameMenus[2].Top > gameMenus[0].Top, "the switches stand in two columns, none over another");
                    // 26 Dec 2026: Battle Damage adds no menu: it stands beside Save space, under a caption of their own.
                    Func<string, Control> named = n => AllControls(loaderPanel).First(c => c.Name == n); Func<Control, int> top = c => c.PointToScreen(Point.Empty).Y;
                    CheckBox damageBox = gameMenus[LoaderMenu.Shown.ToList().FindIndex(m => !m.IsRow)];
                    Require(gameMenus.Count(b => b.Parent == named("settingsGameMenusGrid")) == LoaderMenu.AlwaysShown && gameMenus.Count(b => b.Parent == moreGrid) == gameMenus.Length - 1 - LoaderMenu.AlwaysShown && top(named("settingsGameMenusGrid")) < top(moreButton) && top(moreButton) < top(moreGrid) && damageBox.Parent != named("settingsGameMenusGrid") && damageBox.Text == "Battle Damage" && named("settingsOtherCaption").Text == "OTHER SETTINGS"
                        && top(named("settingsGameMenusGrid")) < top(named("settingsOthersSeeCaption")) && top(named("settingsOthersSeeCaption")) < top(named("settingsOtherCaption")) && top(named("settingsOtherCaption")) < top(damageBox) && top(damageBox) == top(named("settingsKeepOnce")), "Battle Damage and Save space under a caption of their own");
                    // Every label of the tab whole in every built-in language (French and Japanese had some cut off).
                    var whole = new List<string>();
                    try
                    {
                        foreach (Lang.Language l in Lang.Available)
                        {
                            Lang.UseForChecks(l.Id);
                            foreach (CheckBox b in gameMenus.Concat(new[] { autoUpdate, prereleases, (CheckBox)named("settingsKeepOnce") }))
                            {
                                string words = b == autoUpdate ? "Check automatically (daily)" : b == prereleases ? "Include test builds" : b == named("settingsKeepOnce") ? MainForm.LinkedOutfitsLabel : LoaderMenu.Shown[Array.IndexOf(gameMenus, b)].Label;
                                using (var font = new Font(Lang.UiFont, b.Font.Size)) using (var other = new CheckBox { Text = words, Font = font, Padding = b.Padding, Visible = false })
                                {
                                    form.Controls.Add(other); other.Font = font; int needs = other.PreferredSize.Width; form.Controls.Remove(other);
                                    if (needs > b.Width) whole.Add(l.Code + " '" + Lang.T(words) + "' " + needs + " of " + b.Width);
                                }
                            }
                        }
                    }
                    finally { Lang.UseForChecks("en"); }
                    Require(whole.Count == 0, "labels cut off: " + String.Join(", ", whole));
                    // The update settings stand above the options, with a clear gap before the options' caption (the user: "so
                    // the ... options have some breathing space and don't immediately start on the tab").
                    Control privacy = checkNow, gameCaption = AllControls(loaderPanel).First(c => c.Name == "settingsGameCaption");
                    int breathing = gameCaption.PointToScreen(Point.Empty).Y - privacy.PointToScreen(new Point(0, privacy.Height)).Y;
                    Require(privacy.Visible && breathing >= DpiMetrics.Px(form, 16) && gameCaption.PointToScreen(Point.Empty).Y - loaderPanel.PointToScreen(Point.Empty).Y >= DpiMetrics.Px(form, 100),
                        "the options must start under the update settings, after a gap: " + breathing + " px");
                    // 13 Nov 2026: "Outfit Others See" as two choices under the boxes. With a Slotsloader that does not read it:
                    // muted, neither marked, and a click takes nothing.
                    RadioButton[] othersSee = (RadioButton[])typeof(MainForm).GetField("settingsOthersSee", Any).GetValue(form);
                    Require(othersSee.Select(r => r.Text).SequenceEqual(new[] { "Outfit 1", "Outfit 2", "Outfit 3", "Outfit 4", "DriveTech", "Random" }) && othersSee.All(r => r.Visible && r.Enabled && !r.Checked && !r.AutoCheck && r.ForeColor == Palette.Muted),
                        "the outfit others see, not offered: " + String.Join(", ", othersSee.Select(r => r.Text + " " + r.Checked + "/" + r.AutoCheck)));
                    int menusBottom = gameMenus.Where(b => b != damageBox).Max(b => b.PointToScreen(new Point(0, b.Height)).Y);
                    Control othersNote = named("settingsOthersSeeNote");
                    Require(othersNote.Visible && othersNote.Text.IndexOf("you own", StringComparison.Ordinal) > 0 && top(othersNote) >= othersSee[5].PointToScreen(new Point(0, othersSee[5].Height)).Y && top(othersNote) < top(named("settingsOtherCaption")) && ((NoteLabel)othersNote).LineCount == 1, "the notice about owning the outfit stands under the choices: " + othersNote.Text);
                    Require(Enumerable.Range(0, 6).All(i => othersSee[i].Top == othersSee[i / 3 * 3].Top && othersSee[i].Left == othersSee[i % 3].Left) && othersSee[3].Top >= othersSee[0].Bottom && othersSee[0].Right <= othersSee[1].Left && othersSee[1].Right <= othersSee[2].Left && othersSee[0].PointToScreen(Point.Empty).X == gameMenus[0].PointToScreen(Point.Empty).X
                        && othersSee.All(r => r.PointToScreen(Point.Empty).Y >= menusBottom && r.PointToScreen(new Point(0, r.Height)).Y <= noteTop && r.Width >= r.PreferredSize.Width && r.Height >= r.PreferredSize.Height - DpiMetrics.Px(form, 2)),
                        "the choices stand under the boxes, in two rows of three, above the note, their words whole: " + String.Join(", ", othersSee.Select(r => r.Width + " for " + r.PreferredSize.Width)));
                    typeof(RadioButton).GetMethod("OnClick", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(othersSee[1], new object[] { EventArgs.Empty }); Application.DoEvents();
                    Require(!othersSee[1].Checked && LoaderFlags.Load(AppConfig.DataDir).OthersSeePending == null, "a choice that is not offered must not be taken");
                    // An older Slotsloader with Outfit 3 saved, then one that knows Outfit 2 to 4
                    object[] was = (object[])typeof(MainForm).GetMethod("ReadLoaderFlagFields", Any).Invoke(form, null); object[] fields = (object[])was.Clone(); fields[1] = true; fields[2] = "Outfit 3";
                    Func<string> seenAs = () => String.Concat(othersSee.Select(r => r.AutoCheck ? r.Checked ? "X" : "o" : r.Checked ? "x" : "-")) + othersSee.Count(r => r.TabStop);
                    fields[5] = false; typeof(MainForm).GetMethod("ApplyLoaderFlagFields", Any).Invoke(form, new object[] { fields });
                    Require(seenAs() == "o-x-o-1" && othersNote.Text.IndexOf("you own", StringComparison.Ordinal) > 0 && othersNote.Text.IndexOf("newer Slotsloader", StringComparison.Ordinal) > 0 && ((NoteLabel)othersNote).LineCount == 1, "Outfit 3 saved, an older Slotsloader: " + seenAs() + " " + othersNote.Text);
                    fields[5] = true; typeof(MainForm).GetMethod("ApplyLoaderFlagFields", Any).Invoke(form, new object[] { fields });
                    Require(seenAs() == "ooXooo1", "Outfit 3 saved, a Slotsloader that knows it: " + seenAs());
                    // Random: how often each outfit comes up stands beside it, and only then
                    CountPill[] pills = (CountPill[])typeof(MainForm).GetField("settingsOthersSeeChances", Any).GetValue(form);
                    Require(pills.Length == 5 && pills.All(p => !p.Visible), "the chances show without Random");
                    fields[2] = "Random"; fields[6] = new[] { 1, 0, 3, 1, 20 }; typeof(MainForm).GetMethod("ApplyLoaderFlagFields", Any).Invoke(form, new object[] { fields }); Application.DoEvents();
                    Require(seenAs() == "oooooX1" && othersNote.Text.StartsWith("A random outfit you own", StringComparison.Ordinal) && ((NoteLabel)othersNote).LineCount == 1 && String.Join(",", pills.Select(p => p.Count)) == "1,0,3,1,20", "Random: " + seenAs() + " " + othersNote.Text);
                    Require(pills.Select((p, i) => p.Visible && p.Left >= othersSee[i].Right && p.Top >= othersSee[i].Top - 1 && p.Bottom <= othersSee[i].Bottom + 1 && p.Width >= DpiMetrics.Px(form, 60) && p.Right <= (i % 3 == 2 ? p.Parent.ClientSize.Width : othersSee[i % 3 + 1].Left)).All(ok => ok),
                        "each chance beside its outfit: " + String.Join(", ", pills.Select((p, i) => othersSee[i].Bounds + "/" + p.Bounds)));
                    // The arrows go from choice to choice and change no count (none is offered in this fixture but by hand)
                    MethodInfo keyDown = typeof(Control).GetMethod("OnKeyDown", Any); bool loadingWas = (bool)typeof(MainForm).GetField("loadingUpdateFields", Any).GetValue(form);
                    typeof(MainForm).GetField("loadingUpdateFields", Any).SetValue(form, true);
                    Func<int, Keys, int> arrow = (from, k) => { var e = new KeyEventArgs(k); keyDown.Invoke(othersSee[from], new object[] { e }); return e.Handled ? Array.FindIndex(othersSee, r => r.Checked) : -1; };
                    int[] walked = { arrow(5, Keys.Left), arrow(4, Keys.Left), arrow(3, Keys.Right), arrow(4, Keys.Down), arrow(5, Keys.Right), arrow(0, Keys.Up), arrow(5, Keys.Tab) };
                    Require(String.Join(",", walked) == "4,3,4,5,0,5,-1" && String.Join(",", pills.Select(p => p.Count)) == "1,0,3,1,20", "the arrows between the choices: " + String.Join(",", walked) + ", counts " + String.Join(",", pills.Select(p => p.Count)));
                    typeof(MainForm).GetField("loadingUpdateFields", Any).SetValue(form, loadingWas);
                    MethodInfo pressPill = typeof(CountPill).GetMethod("OnMouseDown", Any); Action<CountPill, Point> hit = (p, at) => pressPill.Invoke(p, new object[] { new MouseEventArgs(MouseButtons.Left, 1, at.X, at.Y, 0) });
                    hit(pills[0], pills[0].PlusPointForTest); hit(pills[1], pills[1].MinusPointForTest); hit(pills[2], pills[2].MinusPointForTest); hit(pills[4], pills[4].PlusPointForTest);
                    int[] kept = LoaderFlags.Load(AppConfig.DataDir).OthersSeeChancesPending;
                    Require(String.Join(",", pills.Select(p => p.Count)) == "2,0,2,1,20" && kept != null && String.Join(",", kept) == "2,0,2,1,20", "the clicks: " + String.Join(",", pills.Select(p => p.Count)) + " kept " + (kept == null ? "nothing" : String.Join(",", kept)));
                    var clear = LoaderFlags.Load(AppConfig.DataDir); clear.OthersSeeChancesPending = null; LoaderFlags.Save(AppConfig.DataDir, clear); typeof(MainForm).GetMethod("ShowLoaderPreview", Any).Invoke(form, new object[] { LoaderMenu.Shown[0].Id });   // (a click on a chance shows its option)
                    typeof(MainForm).GetMethod("ApplyLoaderFlagFields", Any).Invoke(form, new object[] { was });
                    // The picture, name and words of one option beside the list (the user: "help users learn what is what"): the
                    // first option when the tab opens, then the one the pointer or the keyboard is on.
                    LoaderPreviewPanel preview = (LoaderPreviewPanel)typeof(MainForm).GetField("settingsLoaderPreview", Any).GetValue(form);
                    Rectangle picture = preview.PictureBounds;
                    // 3 Dec 2026: the pictures are JPEG; every option has its own (the user: one was shown twice), the others-see choice uses the Outfit Others See row's (LoaderPreviewPanel.SameAs)
                    Require(new[] { "names", "fighter-settings", "options", "online-outfit", "replays", LoaderMenu.OthersSeeId }.All(id => preview.Count(id) > 0) && preview.Count("names") == 1 && preview.Count("fighter-settings") == 1 && LoaderPreviewPanel.ResourceName("names", ".jpg") != LoaderPreviewPanel.ResourceName("fighter-settings", ".jpg") && preview.Count("others-see") == 1 && preview.Count("title-screen") == 0,
                        "every picture there loads, shared ones once: names " + preview.Count("names") + ", fighter-settings " + preview.Count("fighter-settings"));
                    Require(preview.Visible && preview.OptionId == LoaderMenu.Shown[0].Id && preview.Title == LoaderMenu.Shown[0].Label && preview.About == LoaderMenu.Shown[0].About, "the first option is shown when the tab opens: " + preview.OptionId);
                    Require(preview.PointToScreen(Point.Empty).X >= gameMenus[1].PointToScreen(new Point(gameMenus[1].Width, 0)).X && picture.Width >= DpiMetrics.Px(form, 120) && picture.Height == picture.Width * 9 / 16
                        && picture.Right <= preview.ClientSize.Width && picture.Bottom + DpiMetrics.Px(form, 60) <= preview.ClientSize.Height && preview.BackColor != Palette.Background,
                        "the picture stands beside the options, 16:9, inside its panel with room for its words: " + picture + " in " + preview.ClientSize);
                    // The whole tab fits the smallest window the app allows (1110 x 650): the note under the options and the
                    // picture with its words.
                    // With More open the options scroll there: the note and every box are reached, and nothing scrolls sideways.
                    Size usual = form.Size; form.ShowMoreMenus(false);
                    form.Size = new Size(DpiMetrics.Px(form, 1110), DpiMetrics.Px(form, 650)); Application.DoEvents();
                    Rectangle small = preview.PictureBounds;
                    Require(gameNote.PointToScreen(new Point(0, gameNote.Height)).Y <= loaderPanel.PointToScreen(new Point(0, loaderPanel.Height)).Y && small.Width >= DpiMetrics.Px(form, 240)
                        && small.Bottom + DpiMetrics.Px(form, 60) <= preview.ClientSize.Height && small.Right <= preview.ClientSize.Width,
                        "the tab must fit the smallest window: note bottom " + gameNote.PointToScreen(new Point(0, gameNote.Height)).Y + " in " + loaderPanel.PointToScreen(new Point(0, loaderPanel.Height)).Y + ", picture " + small + " in " + preview.ClientSize);
                    ScrollableControl column = (ScrollableControl)named("settingsLoaderColumn");
                    Require(!column.VerticalScroll.Visible && !column.HorizontalScroll.Visible, "the options scroll with More closed");
                    form.ShowMoreMenus(true); Application.DoEvents();
                    column.ScrollControlIntoView(gameNote); Application.DoEvents();
                    Require(gameNote.PointToScreen(new Point(0, gameNote.Height)).Y <= loaderPanel.PointToScreen(new Point(0, loaderPanel.Height)).Y && !column.HorizontalScroll.Visible && gameMenus.All(b => b.Width >= b.PreferredSize.Width),
                        "More open in the smallest window: the note is out of reach or words are cut");
                    Render(form, Path.Combine(root, "settings-loader-more-open-smallest.png"));
                    form.Size = usual; Application.DoEvents();
                    typeof(Control).GetMethod("OnMouseEnter", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(gameMenus[3], new object[] { EventArgs.Empty });
                    Require(preview.OptionId == LoaderMenu.Shown[3].Id && preview.Title == LoaderMenu.Shown[3].Label && preview.About == LoaderMenu.Shown[3].About, "the pointer on an option shows that option: " + preview.OptionId);
                    typeof(Control).GetMethod("OnEnter", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(othersSee[0], new object[] { EventArgs.Empty });
                    Require(preview.OptionId == LoaderMenu.OthersSeeId && preview.Title == LoaderMenu.OthersSeeLabel && preview.About == LoaderMenu.OthersSeeAbout, "the keyboard on a choice shows that choice: " + preview.OptionId);
                    Require(LoaderMenu.Shown.All(m => m.About.Length > 20 && m.About.EndsWith(".") && m.About.IndexOf('—') < 0) && LoaderMenu.Shown.Select(m => m.About).Distinct().Count() == LoaderMenu.Shown.Length
                        && gameMenus.Select((b, i) => b.AccessibleDescription == LoaderMenu.Shown[i].About).All(same => same), "every addition says what it is, to a screen reader too");
                    // 1.1: the steps below count from all off; untick the switches a new setup starts with.
                    for (int i = 0; i < gameMenus.Length; i++) if (!LoaderMenu.Shown[i].Always && gameMenus[i].Checked) gameMenus[i].Checked = false;
                    Application.DoEvents();
                    Require(chosen() == "1000000000", "the new-setup switches untick: " + chosen());
                    gameMenus[2].Checked = true; Application.DoEvents();
                    Require(chosen() == "1010000000" && gameMenus[2].Checked && gameMenus.Count(b => b.Checked) == 2 && LoaderFlags.Load(AppConfig.DataDir).OutfitOptions == null, "ticking one box saves that choice alone, and does not choose the costume options: " + chosen());
                    gameMenus[5].Checked = true; gameMenus[2].Checked = false; Application.DoEvents();
                    Require(chosen() == "1000010000" && gameMenus.Count(b => b.Checked) == 2, "each box is its own choice: " + chosen());
                    // closed, More says that one of its options is on
                    form.ShowMoreMenus(false); Require(moreButton.Text == "▸  More (1 on)", "More closed with an option on: " + moreButton.Text); form.ShowMoreMenus(true);
                    gameMenus[5].Checked = false; Application.DoEvents();
                    Require(chosen() == "1000000000" && !File.Exists(Path.Combine(engine.GameRoot, LoaderFlags.UpdateStateRelative)) && !File.Exists(Path.Combine(engine.GameRoot, LoaderFlags.PluginSettingsRelative)),
                        "unticked again, and with a Slotsloader that reads none of this nothing is written to the game folder");
                    // The seventh switch, the in-game costume options, stands first and is always on (3 Dec 2026, the user: "make it
                    // unable to unselect costume options in the game actually since functionality depends on it now"): ticked,
                    // no response to a click, and unticked by code it is ticked again.
                    CheckBox optionsBox = gameMenus[0];
                    Require(LoaderMenu.Shown[0].Id == "options" && optionsBox.Text == "Costume options in the game" && optionsBox.Checked && !optionsBox.AutoCheck,
                        "the costume options box stands first, ticked and locked: " + optionsBox.Text);
                    optionsBox.Checked = false; Application.DoEvents();
                    Require(optionsBox.Checked && chosen() == "1000000000", "the costume options can't be unticked: " + chosen());
                    Render(form, Path.Combine(root, "settings-loader-not-offered.png"));
                    Publish(server, catalogue());
                    form.Close();
                }
                engine.RestoreAll();
            }
            finally
            {
                SynchronizationContext.SetSynchronizationContext(previous); WindowsFormsSynchronizationContext.AutoInstall = previousAuto;
                ThemedMessageBox.TestResponder = null; MainForm.OpenUrlHook = null; GameProcesses.Probe = previousProbe;
            }
        }
        private static IEnumerable<Control> AllControls(Control root) { foreach (Control c in root.Controls) { yield return c; foreach (Control d in AllControls(c)) yield return d; } }
        private static void Render(Form form, string file)
        {
            if (!TestTier.Render) return;   // 1.0.21: review PNGs only in a full run or with SLOTSLOADER_RENDER=1
            using (var b = new Bitmap(form.ClientSize.Width, form.ClientSize.Height))
            {
                form.DrawToBitmap(b, new Rectangle(Point.Empty, b.Size));
                // DrawToBitmap paints overlapping siblings in reverse z-order: draw the toasts (front-most) on top.
                Control host = form.Controls.OfType<FlowLayoutPanel>().FirstOrDefault(c => c.AccessibleName == "Updates available");
                if (host != null && host.Visible)
                    using (var t = new Bitmap(host.Width, host.Height)) using (Graphics g = Graphics.FromImage(b))
                    {
                        host.DrawToBitmap(t, new Rectangle(Point.Empty, t.Size));
                        Point at = form.PointToClient(host.PointToScreen(Point.Empty));
                        g.DrawImage(t, at.X + (form.Width - form.ClientSize.Width) / 2, at.Y + (form.Height - form.ClientSize.Height) - (form.Width - form.ClientSize.Width) / 2);
                    }
                using (var half = new Bitmap(b, b.Width / 2, b.Height / 2)) half.Save(file, ImageFormat.Png);
            }
        }
    }
}
