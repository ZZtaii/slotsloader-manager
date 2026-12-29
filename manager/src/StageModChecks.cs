using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 25 Nov 2026: Extra stage (StageMods.cs) on a generated game folder. Nothing here touches the real game.
    internal static class StageModChecks
    {
        private static void Require(bool condition, string message) { ReplaceChecks.Require(condition, message); }
        internal const string LevelPath = "natives/stm/product/level/scene/ess/ess0000_00/ess0000_00_level.scn.20";
        internal const string BeachPath = "natives/stm/product/environment/ess0200/ess0200_sand.tex.143221013";

        private static void Write(string path, string text) { Directory.CreateDirectory(Path.GetDirectoryName(path)); File.WriteAllText(path, text, new UTF8Encoding(false)); }
        private static void Write(string path, byte[] bytes) { Directory.CreateDirectory(Path.GetDirectoryName(path)); File.WriteAllBytes(path, bytes); }
        private static byte[] Png() { return Convert.FromBase64String("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg=="); }

        // The suite loader's footprint: its proxy DLL (over 200 KB) and its stage path list.
        internal static string Game(string root, bool loader)
        {
            string game = Path.Combine(root, "game");
            Directory.CreateDirectory(game);
            if (loader)
            {
                Write(Path.Combine(game, StageMods.LoaderDll), new byte[300 * 1024]);
                Write(Path.Combine(game, StageMods.StagePathsRelative), LevelPath + "\n" + BeachPath + "\nnatives/stm/product/camera/scene/ess/ess0100_00_camera.scn.20\n");
            }
            return game;
        }

        internal static void Engine(string root)
        {
            string game = Game(root, true), mods = Path.Combine(root, "mods");
            Require(StageMods.LoaderReady(game) && !StageMods.LoaderReady(Game(Path.Combine(root, "plain"), false)), "loader detection");
            Require(StageMods.PakHashes(new byte[] { 1, 2, 3 }).Count == 0 && StageMods.PakHashes(Encoding.ASCII.GetBytes("KPKA\u0004\0\u0008\0\u0001\0\0\0\0\0\0\0")).Count == 0, "garbage or an encrypted table read as a PAK");

            // A pack of two options over one beach file (alternatives), one with a picture; a one-option lamp; a stage PAK; a
            // PAK of something else; a fighter mod.
            string pack = Path.Combine(mods, "Night Pack");
            Write(Path.Combine(pack, "Option A", "modinfo.ini"), "name=Dusk\r\nauthor=Tester\r\n");
            Write(Path.Combine(pack, "Option A", BeachPath.Replace('/', '\\')), "dusk");
            Write(Path.Combine(pack, "Option B", "modinfo.ini"), "name=Midnight\r\nscreenshot=shot.png\r\n");
            Write(Path.Combine(pack, "Option B", BeachPath.Replace('/', '\\')), "midnight");
            Write(Path.Combine(pack, "Option B", "shot.png"), Png());
            string lamp = Path.Combine(mods, "Lamp");
            Write(Path.Combine(lamp, "modinfo.ini"), "name=Lamp\r\n");
            Write(Path.Combine(lamp, "natives", "stm", "product", "light", "stage", "ess0000", "lamp.user.2"), "lamp");
            string arena = Path.Combine(mods, "Arena"); Directory.CreateDirectory(arena);
            PakWriter.WriteFixture(Path.Combine(arena, "Arena.pak"), new List<KeyValuePair<string, byte[]>> { new KeyValuePair<string, byte[]>(LevelPath, Encoding.UTF8.GetBytes("arena")), new KeyValuePair<string, byte[]>("natives/stm/arena/new_prop.mesh.2109108288", Encoding.UTF8.GetBytes("prop")) }, 0, 0);
            string other = Path.Combine(mods, "Other"); Directory.CreateDirectory(other);
            PakWriter.WriteFixture(Path.Combine(other, "Other.pak"), new List<KeyValuePair<string, byte[]>> { new KeyValuePair<string, byte[]>("natives/stm/product/gui/menu/other.tex.143221013", Encoding.UTF8.GetBytes("ui")) }, 0, 0);
            string fighter = Path.Combine(mods, "Fighter");
            Write(Path.Combine(fighter, "natives", "stm", "product", "model", "esf", "esf001", "001", "01", "esf001_001_01.mesh.230110883"), "ryu");
            Write(Path.Combine(fighter, "natives", "stm", "product", "environment", "ess0200", "x.tex.143221013"), "beach");

            ModPackage packP = PackageReader.Load(pack, ""), lampP = PackageReader.Load(lamp, ""), arenaP = PackageReader.Load(arena, ""), otherP = PackageReader.Load(other, ""), fighterP = PackageReader.Load(fighter, "");
            StageInfo s = StageMods.Detect(packP, null, game);
            Require(s != null && s.Keys.SequenceEqual(new[] { "0200" }) && !s.FromPak, "natives pack: " + (s == null ? "none" : String.Join(",", s.Keys)));
            Require(StageMods.Detect(lampP, null, game).Keys.SequenceEqual(new[] { "0000" }), "lamp");
            Require(StageMods.Detect(arenaP, null, game) == null, "a PAK mod without its PAK read must stay undecided");
            using (var reader = new SourceReader(arena, ""))
            {
                StageInfo a = StageMods.Detect(arenaP, reader, game);
                Require(a != null && a.FromPak && a.Keys.SequenceEqual(new[] { "0000" }), "stage PAK: " + (a == null ? "none" : String.Join(",", a.Keys)));
                Require(StageMods.Detect(arenaP, reader, Path.Combine(root, "plain", "game")) == null, "a stage PAK without the stage list must not be a stage");
            }
            using (var reader = new SourceReader(other, "")) Require(StageMods.Detect(otherP, reader, game) == null, "a PAK of interface files is no stage");
            Require(StageMods.Detect(fighterP, null, game) == null, "a mod with fighter files is no stage mod");

            // Default ticks: one option is ticked, several are left to the user.
            Require(MainForm.StageDefaults(packP).Count == 0 && MainForm.StageDefaults(lampP).Count == 1 && MainForm.StageDefaults(arenaP).Count == 1, "defaults: pack " + MainForm.StageDefaults(packP).Count + ", lamp " + MainForm.StageDefaults(lampP).Count + ", arena " + MainForm.StageDefaults(arenaP).Count);

            // Install both options: one folder, one sub-folder per option with its modinfo.ini (and picture), the record.
            string stageRoot = StageMods.Root(game);
            Directory.CreateDirectory(Path.Combine(stageRoot, "Manual"));
            Write(Path.Combine(stageRoot, "Manual", "modinfo.ini"), "name=Manual\r\n");
            var both = packP.Components.Where(c => !c.IsDummy && c.Assets.Count > 0).Select(c => c.Id).ToList();
            InstallResult r = StageMods.Install(packP, both, game, "", "Night Pack");
            string installedPack = Path.Combine(stageRoot, "Night Pack");
            Require(r.Folder == installedPack && File.ReadAllText(Path.Combine(installedPack, "Dusk", BeachPath.Replace('/', '\\'))) == "dusk" && File.ReadAllText(Path.Combine(installedPack, "Midnight", BeachPath.Replace('/', '\\'))) == "midnight", "both options copied: " + r.Folder);
            string ini = File.ReadAllText(Path.Combine(installedPack, "Midnight", "modinfo.ini"));
            Require(ini.Contains("name=Midnight") && ini.Contains("screenshot=screenshot.png") && ini.Contains("nameAsBundle=Night Pack") && File.Exists(Path.Combine(installedPack, "Midnight", "screenshot.png")), "option modinfo: " + ini);
            Require(File.ReadAllText(Path.Combine(installedPack, "Dusk", "modinfo.ini")).Contains("author=Tester"), "author kept");
            List<StageInstall> listed = StageMods.List(game);
            Require(listed.Count == 1 && listed[0].Name == "Night Pack" && listed[0].Record.OptionIds.Count == 2 && String.Equals(listed[0].Record.SourcePath, Path.GetFullPath(pack), StringComparison.OrdinalIgnoreCase), "listed: " + String.Join(", ", listed.Select(x => x.Name)) + " (the hand-made folder must not be listed)");

            // Install again with one option: the same folder, the other option gone, nothing left over.
            StageMods.Install(packP, new[] { both[0] }, game, "", "Night Pack");
            Require(Directory.GetDirectories(installedPack).Length == 1 && StageMods.List(game).Single().Record.OptionIds.Count == 1, "an update keeps one folder with the ticked option only");
            Require(Directory.GetFileSystemEntries(stageRoot).Select(Path.GetFileName).OrderBy(n => n).SequenceEqual(new[] { "Manual", "Night Pack" }), "left over: " + String.Join(", ", Directory.GetFileSystemEntries(stageRoot).Select(Path.GetFileName)));

            // One-option mods are named after the mod; a stage PAK goes in as it is.
            StageMods.Install(lampP, MainForm.StageDefaults(lampP), game, "", "Lamp");
            StageMods.Install(arenaP, MainForm.StageDefaults(arenaP), game, "", "Arena");
            Require(File.Exists(Path.Combine(stageRoot, "Lamp", "Lamp", "natives", "stm", "product", "light", "stage", "ess0000", "lamp.user.2")), "lamp folder");
            Require(File.ReadAllBytes(Path.Combine(stageRoot, "Arena", "Arena", "Arena.pak")).SequenceEqual(File.ReadAllBytes(Path.Combine(arena, "Arena.pak"))), "the PAK is copied byte for byte");
            Require(StageMods.List(game).Count == 3, "three installed");

            // Nothing ticked, or no loader: refused, nothing changes.
            Refused(delegate { StageMods.Install(packP, new string[0], game, "", "Night Pack"); }, "Tick at least one option");
            string plain = Game(Path.Combine(root, "plain"), false);
            Refused(delegate { StageMods.Install(lampP, MainForm.StageDefaults(lampP), plain, "", "Lamp"); }, "needs Wael's Slots Loader");
            Require(!Directory.Exists(StageMods.Root(plain)), "a refused install made stage_mods");

            // Uninstall: only the Manager's folders, only that one.
            Refused(delegate { StageMods.Uninstall(game, Path.Combine(stageRoot, "Manual")); }, "was not installed by the Manager");
            Refused(delegate { StageMods.Uninstall(game, Path.Combine(root, "mods", "Lamp")); }, "not in the game's stage_mods");
            StageMods.Uninstall(game, installedPack);
            Require(!Directory.Exists(installedPack) && Directory.Exists(Path.Combine(stageRoot, "Lamp")) && Directory.Exists(Path.Combine(stageRoot, "Arena")) && Directory.Exists(Path.Combine(stageRoot, "Manual")), "uninstall removed the wrong folders");
            Require(File.Exists(Path.Combine(arena, "Arena.pak")) && File.Exists(Path.Combine(pack, "Option A", "modinfo.ini")), "the sources must never change");

            // The library lists a stage PAK as a Stage mod once the stage list is there, "PAK only" without it.
            Func<string> saved = StageMods.LibraryGameRoot;
            try
            {
                string zip = Path.Combine(root, "Arena.zip");
                System.IO.Compression.ZipFile.CreateFromDirectory(arena, zip);
                StageMods.LibraryGameRoot = delegate { return plain; };
                LibraryEntry before = Library.DescribeEntry(zip); Library.ForgetSource(zip); Library.IndexEntry(before, "");
                Require(before.MiscAreas.Contains(ModCategories.LabelPak) && before.StageIds.Count == 0, "without the list: " + String.Join(",", before.MiscAreas));
                StageMods.LibraryGameRoot = delegate { return game; };
                Library.ForgetSource(zip);
                LibraryEntry after = Library.DescribeEntry(zip); Library.IndexEntry(after, "");
                Require(ModCategories.IsStage(after) && after.StageIds.SequenceEqual(new[] { "0000" }) && !after.MiscAreas.Contains(ModCategories.LabelPak), "with the list: " + String.Join(",", after.MiscAreas) + " / " + String.Join(",", after.StageIds));
                Require(LibrarySearch.MatchesText(after, LibrarySearch.Parse("stage", MainForm.SearchCharacterTerm), delegate { return false; }, delegate { return false; }), "the library search 'stage' must find a stage PAK");
                Require(!ModCategories.IsStage(before), "a PAK-only entry was a Stage mod without the stage list");
            }
            finally { StageMods.LibraryGameRoot = saved; }
        }

        // 19 Dec 2026 (Mass Effect Virmire, Dotonbori At Night V2): a stage mod with an autorun script is an Extra stage.
        // The script goes to reframework\autorun, is recorded and leaves with the stage; another mod's file is never
        // replaced or removed; one the user changed after the install stays.
        internal static void Scripts(string root)
        {
            string game = Game(root, true), mods = Path.Combine(root, "mods");
            Directory.CreateDirectory(Path.Combine(game, "reframework", "autorun"));
            const string texPath = "natives/stm/product/environment/ess0000/ess0000_screen.tex.241101895";
            string movie = Path.Combine(mods, "Movie Stage");
            Write(Path.Combine(movie, "modinfo.ini"), "name=Movie Stage\r\n");
            Write(Path.Combine(movie, LevelPath.Replace('/', '\\')), "level");
            Write(Path.Combine(movie, texPath.Replace('/', '\\')), ReplaceChecks.TexRoundedUp());
            Write(Path.Combine(movie, "reframework", "autorun", "movie_stage.lua"), "-- plays the screen");
            ModPackage p = PackageReader.Load(movie, "");
            StageInfo s = StageMods.Detect(p, null, game);
            Require(s != null && s.Keys.SequenceEqual(new[] { "0000" }), "a stage with a script: " + (s == null ? "none" : String.Join(",", s.Keys)));
            string plugin = Path.Combine(mods, "Plugin Stage");
            Write(Path.Combine(plugin, "modinfo.ini"), "name=Plugin Stage\r\n");
            Write(Path.Combine(plugin, LevelPath.Replace('/', '\\')), "level");
            Write(Path.Combine(plugin, "reframework", "plugins", "stage.dll"), "dll");
            Require(StageMods.Detect(PackageReader.Load(plugin, ""), null, game) == null, "a plugin beside stage files made a stage mod");
            string alone = Path.Combine(mods, "Script Only");
            Write(Path.Combine(alone, "modinfo.ini"), "name=Script Only\r\n");
            Write(Path.Combine(alone, "reframework", "autorun", "only.lua"), "-- only");
            Require(StageMods.Detect(PackageReader.Load(alone, ""), null, game) == null, "a script alone made a stage mod");

            string script = Path.Combine(game, "reframework", "autorun", "movie_stage.lua"), stageRoot = StageMods.Root(game);
            Func<InstallResult> install = delegate { ModPackage again = PackageReader.Load(movie, ""); return StageMods.Install(again, MainForm.StageDefaults(again), game, "", "Movie Stage"); };
            Func<StageInstall> only = delegate { return StageMods.List(game).Single(); };
            InstallResult r = install();
            Require(File.ReadAllText(script) == "-- plays the screen" && only().Record.Scripts.SequenceEqual(new[] { "reframework/autorun/movie_stage.lua" }) && only().Record.ScriptHashes.Count == 1, "script not installed: " + r.Message);
            Require(r.Message.Contains("Added its REFramework script to reframework\\autorun.") && r.Message.Contains("Repaired the mip table of 1 texture."), "install message: " + r.Message);
            Require(!Directory.EnumerateFiles(only().Folder, "*.lua", SearchOption.AllDirectories).Any() && !Directory.EnumerateDirectories(stageRoot).Any(d => Path.GetFileName(d).StartsWith(".")), "a script or a working folder was left in stage_mods");
            byte[] tex = File.ReadAllBytes(Path.Combine(only().Folder, "Movie Stage", texPath.Replace('/', '\\'))); int repaired;
            Require(ModFixes.TextureMipCheck(tex, false, out repaired) == 0 && BitConverter.ToInt32(tex, 100) == 256, "the stage's texture was not repaired");
            Require(File.ReadAllBytes(Path.Combine(movie, texPath.Replace('/', '\\'))).SequenceEqual(ReplaceChecks.TexRoundedUp()), "the source texture changed");
            // An update writes the new script over its own.
            Write(Path.Combine(movie, "reframework", "autorun", "movie_stage.lua"), "-- plays the screen v2");
            install();
            Require(File.ReadAllText(script) == "-- plays the screen v2" && only().Record.Scripts.Count == 1, "an update did not write its script");
            StageMods.Uninstall(game, only().Folder);
            Require(!File.Exists(script) && Directory.Exists(Path.GetDirectoryName(script)) && StageMods.List(game).Count == 0, "uninstall left the script, removed autorun or kept the stage");
            // Another mod's file of the same name: kept, named, not recorded, not removed.
            Write(script, "-- someone else's");
            r = install();
            Require(File.ReadAllText(script) == "-- someone else's" && only().Record.Scripts.Count == 0 && r.Message.Contains("Kept the reframework\\autorun\\movie_stage.lua already in the game folder"), "another mod's script: " + r.Message);
            StageMods.Uninstall(game, only().Folder);
            Require(File.ReadAllText(script) == "-- someone else's", "uninstall removed another mod's script");
            // The same file already there: used as it is, still not ours.
            Write(script, "-- plays the screen v2");
            r = install();
            Require(only().Record.Scripts.Count == 0 && !r.Message.Contains("Kept the") && !r.Message.Contains("Added its"), "the same file already there: " + r.Message);
            StageMods.Uninstall(game, only().Folder);
            Require(File.Exists(script), "uninstall removed a script the stage did not put there");
            File.Delete(script);
            // Changed after the install: it stays, and uninstall says so.
            install(); Write(script, "-- edited by the user");
            string note = StageMods.Uninstall(game, only().Folder);
            Require(File.ReadAllText(script) == "-- edited by the user" && note.Contains("changed after the install") && StageMods.List(game).Count == 0, "a changed script: " + note);
            File.Delete(script);
            // A script in a folder of its own: the folder goes with it, autorun stays.
            Write(Path.Combine(movie, "reframework", "autorun", "movie", "screen.lua"), "-- screen");
            install();
            string nested = Path.Combine(game, "reframework", "autorun", "movie", "screen.lua");
            Require(File.Exists(nested) && only().Record.Scripts.Count == 2, "two scripts: " + String.Join(", ", only().Record.Scripts));
            StageMods.Uninstall(game, only().Folder);
            Require(!Directory.Exists(Path.GetDirectoryName(nested)) && Directory.Exists(Path.Combine(game, "reframework", "autorun")), "the script's own folder stayed or autorun went");
            File.Delete(Path.Combine(movie, "reframework", "autorun", "movie", "screen.lua"));

            // 19 Dec 2026 (review): two stages with one script (a newer download of the mod under another name). The second
            // finds the same file and uses it; uninstalling the first hands the script to the second instead of deleting it.
            string copy = Path.Combine(mods, "Movie Stage v2");
            foreach (string f in Directory.GetFiles(movie, "*", SearchOption.AllDirectories)) Write(copy + f.Substring(movie.Length), File.ReadAllBytes(f));
            Func<string, StageInstall> stage = delegate(string source) { return StageMods.List(game).Single(x => String.Equals(x.Record.SourcePath, source, StringComparison.OrdinalIgnoreCase)); };
            install();
            ModPackage second = PackageReader.Load(copy, "");
            StageMods.Install(second, MainForm.StageDefaults(second), game, "", "Movie Stage v2");
            Require(stage(copy).Record.Scripts.Count == 0 && stage(copy).Record.UsedScripts.SequenceEqual(new[] { "reframework/autorun/movie_stage.lua" }), "the second stage did not note the script it uses: " + String.Join(", ", stage(copy).Record.UsedScripts));
            StageMods.Uninstall(game, stage(movie).Folder);
            Require(File.ReadAllText(script) == "-- plays the screen v2", "uninstalling one stage removed the script another still uses");
            Require(stage(copy).Record.Scripts.SequenceEqual(new[] { "reframework/autorun/movie_stage.lua" }) && stage(copy).Record.ScriptHashes.Count == 1 && stage(copy).Record.UsedScripts.Count == 0, "the script was not handed to the other stage");
            StageMods.Uninstall(game, stage(copy).Folder);
            Require(!File.Exists(script) && StageMods.List(game).Count == 0, "the last stage using the script left it behind");
            // The second stage goes first: the first one's script stays.
            install(); StageMods.Install(second, MainForm.StageDefaults(second), game, "", "Movie Stage v2");
            StageMods.Uninstall(game, stage(copy).Folder);
            Require(File.ReadAllText(script) == "-- plays the screen v2" && stage(movie).Record.Scripts.Count == 1, "uninstalling the stage that only used the script changed it");
            StageMods.Uninstall(game, stage(movie).Folder);
            Require(!File.Exists(script), "the stage that wrote the script left it");
            // A newer version whose script changed: the older stage's script is used as it is and named; uninstalling the
            // older stage hands it over; installing the newer one again writes its own version.
            Write(Path.Combine(copy, "reframework", "autorun", "movie_stage.lua"), "-- plays the screen v3");
            install(); second = PackageReader.Load(copy, "");
            r = StageMods.Install(second, MainForm.StageDefaults(second), game, "", "Movie Stage v2");
            Require(File.ReadAllText(script) == "-- plays the screen v2" && stage(copy).Record.UsedScripts.Count == 1 && r.Message.Contains("Kept the reframework\\autorun\\movie_stage.lua of the installed stage Movie Stage: uninstall that stage, then install this one again"), "a newer version's script: " + r.Message);
            StageMods.Uninstall(game, stage(movie).Folder);
            Require(File.ReadAllText(script) == "-- plays the screen v2" && stage(copy).Record.Scripts.Count == 1, "uninstalling the older version removed the script the newer one runs");
            second = PackageReader.Load(copy, "");
            StageMods.Install(second, MainForm.StageDefaults(second), game, "", "Movie Stage v2");
            Require(File.ReadAllText(script) == "-- plays the screen v3" && stage(copy).Record.Scripts.Count == 1, "installing the newer version again did not write its script");
            StageMods.Uninstall(game, stage(copy).Folder);
            Require(!File.Exists(script) && StageMods.List(game).Count == 0, "the newer version left its script");

            // An update that no longer has a script it can't remove (open elsewhere): the update goes through and the new
            // record keeps the script, so a later uninstall still takes it; uninstall while it is open says so and keeps
            // the stage. A read-only mark on the stage's own script does not stop the uninstall.
            install();
            File.Delete(Path.Combine(movie, "reframework", "autorun", "movie_stage.lua"));
            using (new FileStream(script, FileMode.Open, FileAccess.Read, FileShare.Read))
            {
                r = install();
                Require(File.Exists(script) && only().Record.Scripts.SequenceEqual(new[] { "reframework/autorun/movie_stage.lua" }) && r.Message.StartsWith("Updated"), "a script the update could not remove: " + r.Message + " / " + String.Join(", ", only().Record.Scripts));
                string refused = null;
                try { StageMods.Uninstall(game, only().Folder); } catch (IOException ex) { refused = ex.Message; }
                Require(refused != null && refused.StartsWith("Couldn't remove reframework\\autorun\\movie_stage.lua from the game folder, so the stage stays installed") && StageMods.List(game).Count == 1, "uninstall with the script open: " + refused);
            }
            File.SetAttributes(script, FileAttributes.ReadOnly);
            StageMods.Uninstall(game, only().Folder);
            Require(!File.Exists(script) && StageMods.List(game).Count == 0, "the kept or read-only script was not removed with the stage");
            // An update leaves a script the user changed and says so.
            Write(Path.Combine(movie, "reframework", "autorun", "movie_stage.lua"), "-- plays the screen v2");
            install(); Write(script, "-- edited by the user");
            File.Delete(Path.Combine(movie, "reframework", "autorun", "movie_stage.lua"));
            r = install();
            Require(File.ReadAllText(script) == "-- edited by the user" && r.Message.Contains("Left reframework\\autorun\\movie_stage.lua in the game folder: it changed after the install."), "an update and a changed script: " + r.Message);
            StageMods.Uninstall(game, only().Folder); File.Delete(script);
            // The same while the mod still has the script: named once, as changed, not as another mod's file.
            Write(Path.Combine(movie, "reframework", "autorun", "movie_stage.lua"), "-- plays the screen v2");
            install(); Write(script, "-- edited by the user");
            r = install();
            Require(File.ReadAllText(script) == "-- edited by the user" && r.Message.Contains("it changed after the install.") && !r.Message.Contains("another mod's file") && only().Record.Scripts.Count == 0, "an update of a stage whose script the user changed: " + r.Message);
            StageMods.Uninstall(game, only().Folder); File.Delete(script);
        }

        // 19 Dec 2026 (SiRN Training Room): a music option with no song of its own goes in with its ticked stage option.
        internal static void Music(string root)
        {
            string game = Game(root, true), mod = Path.Combine(root, "mods", "Lab Stage");
            const string bgm = "natives/stm/product/sound/resource/snd_container/cnt_bgm/snd_cnt_bgm_battle_ess0000_00.user.2";
            Write(Path.Combine(mod, "Lab", "modinfo.ini"), "name=Lab Stage 1.2\r\n");
            Write(Path.Combine(mod, "Lab", LevelPath.Replace('/', '\\')), "level");
            Write(Path.Combine(mod, "Lab", bgm.Replace('/', '\\')), "host");
            Write(Path.Combine(mod, "Menu", "modinfo.ini"), "name=Choose BGM\r\nAddonFor=Lab Stage 1.2\r\nDummyMod=True\r\n");
            Write(Path.Combine(mod, "Alert", "modinfo.ini"), "name=Alert BGM\r\nAddonFor=Choose BGM\r\n");
            Write(Path.Combine(mod, "Alert", bgm.Replace('/', '\\')), "alert");
            Write(Path.Combine(mod, "Bison", "modinfo.ini"), "name=Bison BGM\r\nAddonFor=Choose BGM\r\n");
            Write(Path.Combine(mod, "Bison", bgm.Replace('/', '\\')), "bison");
            Write(Path.Combine(mod, "Song", "modinfo.ini"), "name=New Song\r\nAddonFor=Choose BGM\r\n");
            Write(Path.Combine(mod, "Song", "natives", "stm", "product", "sound", "wwise", "bgm_new_song.sbnk.1.x64"), "bank");
            ModPackage p = PackageReader.Load(mod, "");
            Func<string, string> id = n => p.Components.Single(c => c.Name == n).Id;
            Require(StageMods.MusicFile(bgm) && !StageMods.MusicFile("natives/stm/product/sound/sound_scene/wtc/wtc0404/wtc0404_bgm.scn.20") && !StageMods.MusicFile(LevelPath), "music files");
            Require(StageMods.MusicPick(p.Find(id("Alert BGM"))) && !StageMods.MusicPick(p.Find(id("New Song"))) && !StageMods.MusicPick(p.Find(id("Lab Stage 1.2"))), "music picks");
            Func<string[], InstallResult> install = names => StageMods.Install(PackageReader.Load(mod, ""), names.Select(id).ToList(), game, "", "Lab Stage");
            Func<StageInstall> only = delegate { return StageMods.List(game).Single(); };
            Func<string> folders = delegate { return String.Join(",", Directory.GetDirectories(only().Folder).Select(Path.GetFileName).OrderBy(n => n)); };
            Func<string, string> read = delegate(string folder) { string f = Path.Combine(only().Folder, folder, bgm.Replace('/', '\\')); return File.Exists(f) ? File.ReadAllText(f) : "none"; };
            // The stage and one song: one folder, the song's file over the stage's own copy.
            Require(StageMods.VariantCount(p, StageMods.Options(p, new[] { id("Lab Stage 1.2"), id("Alert BGM") })) == 1, "the footer's variant count");
            InstallResult r = install(new[] { "Lab Stage 1.2", "Alert BGM" });
            Require(folders() == "Lab Stage" && read("Lab Stage") == "alert" && r.Message.Contains("(1 variant)") && r.Message.Contains("Alert BGM goes in with Lab Stage 1.2, so it plays on that stage."), "stage + one song: " + folders() + " / " + read("Lab Stage") + " / " + r.Message);
            Require(only().Record.Music.SequenceEqual(new[] { "Alert BGM" }) && only().Record.MusicWith.SequenceEqual(new[] { "Lab Stage 1.2" }) && only().Record.Variants == 1 && only().Record.OptionIds.Count == 2 && only().Record.MusicIds.Count == 1 && only().Record.OptionIds.Contains(only().Record.MusicIds[0]), "the record of the song");
            // Two songs of the same file: both stay apart, said; the stage keeps its own music.
            r = install(new[] { "Lab Stage 1.2", "Alert BGM", "Bison BGM" });
            Require(folders() == "Alert BGM,Bison BGM,Lab Stage 1.2" && read("Lab Stage 1.2") == "host" && r.Message.Contains("Alert BGM and Bison BGM change the same music of Lab Stage 1.2: tick one of them") && only().Record.Music.Count == 0, "two songs: " + folders() + " / " + r.Message);
            // A song of its own (a music bank) stays apart: the loader adds it to the music list.
            r = install(new[] { "Lab Stage 1.2", "New Song" });
            Require(folders() == "Lab Stage 1.2,New Song" && read("Lab Stage 1.2") == "host" && !r.Message.Contains("goes in with"), "a song with a bank: " + folders());
            // A song ticked without its stage stays as it was.
            r = install(new[] { "Alert BGM" });
            Require(folders() == "Lab Stage" && read("Lab Stage") == "alert" && only().Record.Music.Count == 0, "a song alone: " + folders());
            StageMods.Uninstall(game, only().Folder);
        }

        internal static void Refused(Action action, string expected)
        {
            try { action(); }
            catch (IOException ex) { Require(ex.Message.Contains(expected), "refused with '" + ex.Message + "', expected '" + expected + "'"); return; }
            throw new InvalidOperationException("Not refused: " + expected);
        }

        // A two-option stage pack (the same beach file in both: alternatives) and a one-option lamp, in `dir`.
        internal static void Mods(string dir, out string pack, out string lamp)
        {
            pack = Path.Combine(dir, "Night Pack"); lamp = Path.Combine(dir, "Lamp");
            Write(Path.Combine(pack, "Option A", "modinfo.ini"), "name=Dusk\r\n");
            Write(Path.Combine(pack, "Option A", BeachPath.Replace('/', '\\')), "dusk");
            Write(Path.Combine(pack, "Option B", "modinfo.ini"), "name=Midnight\r\n");
            Write(Path.Combine(pack, "Option B", BeachPath.Replace('/', '\\')), "midnight");
            Write(Path.Combine(lamp, "modinfo.ini"), "name=Lamp\r\n");
            Write(Path.Combine(lamp, "natives", "stm", "product", "light", "stage", "ess0000", "lamp.user.2"), "lamp");
        }
    }

    // 25 Nov 2026: Extra stage in the window, on the replace-ui fixture's game folder (put back as it was afterwards).
    internal static partial class ReplaceUiChecks
    {
        internal static void ExtraStageUi(MainForm form, ReplaceChecks.Fixture f, string root)
        {
            string game = Get<AppConfig>(form, "config").GameRoot, dll = Path.Combine(game, StageMods.LoaderDll), list = Path.Combine(game, StageMods.StagePathsRelative);
            byte[] dllBefore = File.Exists(dll) ? File.ReadAllBytes(dll) : null;
            bool dataBefore = Directory.Exists(Path.Combine(game, "reframework", "data", "SF6_StageSlots_Data")), refBefore = Directory.Exists(Path.Combine(game, "reframework")), modsBefore = Directory.Exists(StageMods.Root(game));
            string modeBefore = Get<string>(form, "installMode");
            string pack, lamp; StageModChecks.Mods(Path.Combine(root, "extra-stage-mods"), out pack, out lamp);
            Func<ModPackage> shown = delegate { return Get<ModPackage>(form, "package"); };
            Action<string> open = delegate(string source)
            {
                Call(form, "LoadPackage", new LibraryEntry { SourcePath = source, Name = Path.GetFileName(source) });
                DateTime until = DateTime.UtcNow.AddSeconds(30);
                while ((Get<bool>(form, "busy") || shown() == null || !String.Equals(shown().SourcePath, source, StringComparison.OrdinalIgnoreCase)) && DateTime.UtcNow < until) { Application.DoEvents(); System.Threading.Thread.Sleep(5); }
                WaitIdle(form);
            };
            var toggle = Get<SegmentedToggle>(form, "modeToggle"); var install = Get<FlatButton>(form, "installButton");
            try
            {
                File.WriteAllBytes(dll, new byte[300 * 1024]);
                Directory.CreateDirectory(Path.GetDirectoryName(list));
                File.WriteAllText(list, StageModChecks.LevelPath + "\n" + StageModChecks.BeachPath + "\n");
                Call(form, "SetInstallMode", InstallModes.Slot, true); ShowLibrary(form);

                // Several options: Extra stage, nothing ticked, Install off; no character or outfit name; no Health.
                open(pack);
                Require(form.StageMode && toggle.Options[0] == MainForm.StageModeLabel && !Get<Panel>(form, "targetPanel").Visible && !Get<FlatButton>(form, "previewButton").Enabled, "Extra stage shown: mode " + form.StageMode + ", label " + toggle.Options[0] + ", target " + Get<Panel>(form, "targetPanel").Visible);
                Require(Get<List<string>>(form, "selectedOrder").Count == 0 && !install.Enabled && Get<Label>(form, "planSummary").Text == "Select options", "several options start unticked: " + String.Join(",", Get<List<string>>(form, "selectedOrder")) + " / " + Get<Label>(form, "planSummary").Text);
                // 26 Nov 2026: without the Native Core the notice offers it (one click, RunGameSetup); with it, the usual line.
                Func<string> stageNotice = delegate { return StartChecks.SetupRow(form); };
                Require(stageNotice() == "[Install Native Core for stage pictures]", "row without the Native Core: " + stageNotice());
                Render(form, Path.Combine(root, "extra-stage-no-core-" + form.DeviceDpi + ".png"));
                string corePlugin = Path.Combine(game, "reframework", "plugins", "sf6core_native.dll");
                Directory.CreateDirectory(Path.GetDirectoryName(corePlugin)); File.WriteAllBytes(corePlugin, new byte[16]);
                form.UpdateModeUi();
                Require(stageNotice() == "" && toggle.Descriptions[0] == MainForm.StageModeDescription, "row with everything there: " + stageNotice());   // 1.8: what a tick does is the toggle's hover text
                // Both alternatives ticked (in Extra outfit they would untick each other): both install as variants.
                List<string> both = shown().Components.Where(c => !c.IsDummy && c.Assets.Count > 0).Select(c => c.Id).ToList();
                var nodes = Get<Dictionary<string, OptionNode>>(form, "componentNodes");
                foreach (string id in both) nodes[id].Checked = true;
                Application.DoEvents();
                Require(Get<List<string>>(form, "selectedOrder").Count == 2 && install.Enabled && Get<Label>(form, "planSummary").Text == "Ready to install · 2 variants", "ticking both alternatives: " + String.Join(",", Get<List<string>>(form, "selectedOrder")) + " / " + Get<Label>(form, "planSummary").Text);
                // 1.8: the stage names are read after the start; a stage mod opened before that must not keep the file's code
                var namesBefore = MainForm.StageNames; string code = Get<Label>(form, "planDetails").Text; Require(code.StartsWith("Stage ess", StringComparison.Ordinal), "a stage without a name: " + code);
                var named = new PortraitReport { Cache = "miss" }; named.StageNames[code.Substring(9, 4)] = "Night Beach";
                Call(form, "FinishPortraits", named, null); Require(Get<Label>(form, "planDetails").Text == "Night Beach", "the stage's name after it was read: " + Get<Label>(form, "planDetails").Text);
                MainForm.StageNames = namesBefore; Call(form, "UpdateFooter");
                install.PerformClick(); WaitIdle(form);
                string folder = Path.Combine(StageMods.Root(game), "Night Pack");
                Require(Directory.Exists(Path.Combine(folder, "Dusk")) && Directory.Exists(Path.Combine(folder, "Midnight")) && Get<List<GameModRow>>(form, "gameRows").Count(r => r.Stage != null) == 1, "install: " + Get<Label>(form, "statusText").Text);
                FlatButton libraryUninstall = Get<FlatButton>(form, "libraryUninstallButton");
                Require(libraryUninstall.Text == "Uninstall" && libraryUninstall.Enabled && Get<Label>(form, "planDetails").Text.StartsWith("Installed with 2 variants", StringComparison.Ordinal), "installed state in the library: " + libraryUninstall.Text + " / " + Get<Label>(form, "planDetails").Text);

                // Opened again: the installed options are ticked. Replace original keeps the label and shows Health.
                open(lamp); open(pack);
                Require(Get<List<string>>(form, "selectedOrder").Count == 2, "reopened with its installed options: " + Get<List<string>>(form, "selectedOrder").Count);
                Call(form, "SetInstallMode", InstallModes.Replace, true);
                Require(!form.StageMode && toggle.Options[0] == MainForm.StageModeLabel && Get<FlatButton>(form, "previewButton").Enabled, "Replace original on a stage mod");
                Call(form, "SetInstallMode", InstallModes.Slot, true);

                // One option: ticked at once.
                open(lamp);
                Require(form.StageMode && Get<List<string>>(form, "selectedOrder").Count == 1 && install.Enabled, "a one-option stage mod starts ticked");

                // The Installed page: an Extra stage row with Uninstall; Uninstall deletes only its folder.
                Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
                GameModRow row = SelectGameRow(form, r => r.Stage != null);
                FlatButton remove = Get<FlatButton>(form, "removeInstalledButton");
                Require(row != null && row.Name == "Night Pack" && remove.Visible && remove.Enabled && remove.Text == "Uninstall" && Get<Label>(form, "installedTitle").Text == "Night Pack" && Get<TextBox>(form, "installedHelp").Text.Contains("• Midnight"), "stage row: " + (row == null ? "none" : row.Name) + " / " + remove.Text);
                // 26 Nov 2026: without the Native Core the row says its pictures are missing.
                File.Delete(corePlugin); Call(form, "ShowInstalledSelection"); Application.DoEvents();
                Require(Get<ChipStrip>(form, "installedChips").Chips.Any(c => c.Text == "No pictures: Native Core missing"), "stage row chip without the Native Core: " + String.Join(", ", Get<ChipStrip>(form, "installedChips").Chips.Select(c => c.Text)));
                Render(form, Path.Combine(root, "installed-stage-no-core-" + form.DeviceDpi + ".png"));
                Kind(form, "Installed"); Application.DoEvents();
                Require(!Get<ListView>(form, "installedList").Items.Cast<ListViewItem>().Any(i => i.Tag is GameModRow && ((GameModRow)i.Tag).Stage != null), "Installed (replacements) must not list an extra stage");
                row = SelectGameRow(form, r => r.Stage != null);
                remove.PerformClick(); WaitIdle(form);
                Require(!Directory.Exists(folder) && !Get<List<GameModRow>>(form, "gameRows").Any(r => r.Stage != null) && File.Exists(Path.Combine(pack, "Option A", "modinfo.ini")), "uninstall: " + Get<Label>(form, "statusText").Text);
            }
            finally
            {
                WaitIdle(form);
                Call(form, "ClosePackage");
                if (Directory.Exists(StageMods.Root(game)) && !modsBefore) Directory.Delete(StageMods.Root(game), true);
                if (!dataBefore && Directory.Exists(Path.Combine(game, "reframework", "data", "SF6_StageSlots_Data"))) Directory.Delete(Path.Combine(game, "reframework", "data", "SF6_StageSlots_Data"), true);
                if (!refBefore && Directory.Exists(Path.Combine(game, "reframework"))) Directory.Delete(Path.Combine(game, "reframework"), true);
                if (dllBefore != null) File.WriteAllBytes(dll, dllBefore); else if (File.Exists(dll)) File.Delete(dll);
                Call(form, "SetInstallMode", modeBefore, true);
                Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); WaitIdle(form);
            }
        }
    }
}
