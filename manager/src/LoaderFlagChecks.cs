using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;

namespace SlotsInstaller
{
    // 1.0.19 (--replace-check): the suite loader's updater and menu settings (LoaderFlags.cs).
    internal static class LoaderFlagChecks
    {
        private static KeyValuePair<string, bool>[] K(params object[] pairs)
        {
            var list = new List<KeyValuePair<string, bool>>();
            for (int i = 0; i + 1 < pairs.Length; i += 2) list.Add(new KeyValuePair<string, bool>((string)pairs[i], (bool)pairs[i + 1]));
            return list.ToArray();
        }
        private static Dictionary<string, object> Obj(string text) { return Json.Serializer().DeserializeObject(text) as Dictionary<string, object>; }
        private static void Require(bool condition, string message) { ReplaceChecks.Require(condition, message); }
        // 1.1: three switches start on (LoaderFlagChoices); the checks below that mean "nothing chosen" use every switch off.
        internal static LoaderFlagChoices Off() { return new LoaderFlagChoices { OutfitNames = false, FighterSettingsName = false, ReplaySettings = false }; }

        internal static void Run(string root)
        {
            // ---- the key writer: only the key changes, the layout stays
            const string plugin = "{\n    \"display_nsfw\": false,\n    \"online_outfit\": \"Outfit 1\",\n    \"select_options_button\": \"R1\",\n    \"select_options_key\": \"C\"\n}\n";
            Require(LoaderFlags.WithKeys(null, K("menu_additions", false)) == "{\n  \"menu_additions\": false\n}\n", "a new file: " + LoaderFlags.WithKeys(null, K("menu_additions", false)));
            Require(LoaderFlags.WithKeys("  \r\n", K("menu_additions", true)) == "{\n  \"menu_additions\": true\n}\n", "a blank file is a new one");
            string added = LoaderFlags.WithKeys(plugin, K("menu_additions", false));
            Require(added == "{\n    \"menu_additions\": false," + plugin.Substring(1), "a key added first, in the file's indentation, the rest untouched: " + added);
            Require(LoaderFlags.WithKeys(added, K("menu_additions", false)) == added, "the same value writes nothing new");
            Require(LoaderFlags.WithKeys(added, K("menu_additions", true)) == added.Replace("\"menu_additions\": false", "\"menu_additions\": true"), "a value replaced in place");
            Require(LoaderFlags.WithKeys("[1]", K("x", true)) == null && LoaderFlags.WithKeys("{ broken", K("x", true)) == null && LoaderFlags.WithKeys("garbage", K("x", true)) == null, "not a JSON object: refused");
            Dictionary<string, object> rebuilt = Obj(LoaderFlags.WithKeys("{\"menu_additions\": \"no\", \"keep\": 7}", K("menu_additions", false)));
            Require(rebuilt != null && rebuilt["menu_additions"] is bool && !(bool)rebuilt["menu_additions"] && Convert.ToInt32(rebuilt["keep"]) == 7, "a key of another type is set, the others kept");
            const string updater = "{\n  \"check_for_updates\": true,\n  \"ignored_suite_version\": \"1.35.0\",\n  \"pending_cleanup\": [\n    \"a.dll.old-1\"\n  ]\n}\n";
            string off = LoaderFlags.WithKeys(updater, K("check_for_updates", false, "check_in_manager_mode", false));
            Dictionary<string, object> offObj = Obj(off);
            Require(offObj != null && !(bool)offObj["check_for_updates"] && !(bool)offObj["check_in_manager_mode"] && (string)offObj["ignored_suite_version"] == "1.35.0"
                && off.Contains("\"pending_cleanup\": [\n    \"a.dll.old-1\"\n  ]") && off.StartsWith("{\n  \"check_in_manager_mode\": false,\n  \"check_for_updates\": false,"), "the updater's own keys and layout kept: " + off);
            Require(Obj(LoaderFlags.WithKeys("﻿{\"a\":1}", K("menu_additions", false))).Count == 2 && Obj(LoaderFlags.WithKeys("{}", K("menu_additions", false))).Count == 1, "a BOM, a compact object, an empty object");

            // ---- which loader: by version (a release zip), else by the stage data only the suite line ships
            string zips = Path.Combine(root, "zips"); Directory.CreateDirectory(zips);
            Func<string, string, ReplaceMod> zipped = delegate(string name, string version)
            {
                string folder = Path.Combine(zips, name); Directory.CreateDirectory(folder);
                File.WriteAllText(Path.Combine(folder, "modinfo.ini"), "name=" + name + "\r\nversion=" + version + "\r\n");
                string zip = Path.Combine(zips, name + ".zip"); ZipFile.CreateFromDirectory(folder, zip);
                var mod = new ReplaceMod { Id = name, Name = name, SourcePath = zip, Enabled = true };
                mod.Files.Add(new ModFile { Path = LoaderCostumePak.PluginPath });
                return mod;
            };
            ReplaceMod byVersion = zipped("suite", "1.27.3"), forkByVersion = zipped("fork", "1.10.9"), first = zipped("first-contract-2", "1.18.0"), before = zipped("before", "1.17.0");
            Require(LoaderFlags.IsSuiteLoader(byVersion) && LoaderFlags.IsSuiteLoader(first) && !LoaderFlags.IsSuiteLoader(forkByVersion) && !LoaderFlags.IsSuiteLoader(before), "the suite line starts at 1.18.0");
            byVersion.Enabled = false;
            Require(!LoaderFlags.IsSuiteLoader(byVersion) && !LoaderFlags.IsSuiteLoader(null), "a loader turned off sets nothing");
            var unknown = new ReplaceMod { Id = "u", Name = "u", SourcePath = Path.Combine(zips, "gone"), Enabled = true };
            unknown.Files.Add(new ModFile { Path = LoaderCostumePak.PluginPath });
            Require(!LoaderFlags.IsSuiteLoader(unknown), "no version and no stage data: not the suite line");
            unknown.Files.Add(new ModFile { Path = LoaderFlags.StageData.Replace('/', '\\') });
            Require(LoaderFlags.IsSuiteLoader(unknown), "no version, but the suite line's stage data");

            // ---- in a game folder
            var f = ReplaceChecks.Create(Path.Combine(root, "fixture"), false, ReplaceMethods.Loose);
            var original = ReplaceChecks.Snapshot(f.Game);
            string metadata = Path.Combine(f.Mod("tool"), "Tool Pack", "modinfo.ini");
            string state = Path.Combine(f.Game, LoaderFlags.UpdateStateRelative), settings = Path.Combine(f.Game, LoaderFlags.PluginSettingsRelative);

            // 1.1 (the user, 8 Dec 2026): no choices file yet = the Replays tab, the mod names and the mod name on Fighter
            // Settings on, the other three off; a file that says false keeps false
            LoaderFlagChoices fresh = LoaderFlags.Load(f.Data);
            Require(!File.Exists(Path.Combine(f.Data, LoaderFlags.FileName)) && fresh.ReplaySettings && fresh.OutfitNames && fresh.FighterSettingsName && !fresh.OnlineOutfitRow && !fresh.TitleScreen && !fresh.InterfacePacks
                && String.Join(",", LoaderFlags.MenuKeys(fresh).Where(k => k.Value).Select(k => k.Key).OrderBy(k => k, StringComparer.Ordinal)) == "menu_fighter_settings_name,menu_outfit_names,menu_outfit_options,menu_replay_settings", "the 1.1 defaults");
            File.WriteAllText(Path.Combine(f.Data, LoaderFlags.FileName), "{\"Format\":\"sf6-loader-flags-v1\",\"ReplaySettings\":false,\"OutfitNames\":false,\"FighterSettingsName\":false}");
            LoaderFlagChoices saidOff = LoaderFlags.Load(f.Data);
            Require(!saidOff.ReplaySettings && !saidOff.OutfitNames && !saidOff.FighterSettingsName, "a choices file that says off stays off");
            LoaderFlags.Save(f.Data, Off());
            File.WriteAllText(metadata, "name=Slotsloader Fork\r\nauthor=ZZtaii, Wael3rd\r\nversion=1.10.9\r\n");
            ReplaceMod fork = ReplaceChecks.Install(f, "tool", "Fork loader");
            Require(!File.Exists(state) && !File.Exists(settings) && !LoaderFlags.SuiteLoaderInstalled, "the Manager's own Slotsloader: nothing written");
            f.Engine.Uninstall(fork.Id);
            ReplaceChecks.SameSnapshot(original, ReplaceChecks.Snapshot(f.Game), "fork loader uninstalled");

            File.WriteAllText(metadata, "name=SF6 Slots Loader\r\nauthor=Wael3rd\r\nversion=1.27.3\r\nSlotsloaderContract=2\r\n");
            ReplaceChecks.Put(f.Mods, "tool/Tool Pack/" + LoaderFlags.StageData, Encoding.UTF8.GetBytes("stage paths"));
            ReplaceMod suite = ReplaceChecks.Install(f, "tool", "Suite loader");
            // the six switches that are a choice; the seventh (the costume options, first in the table) is always on and
            // always written true (3 Dec 2026, CostumeOptions below)
            LoaderMenu[] six = LoaderMenu.All.Where(m => m.IsRow).Take(7).Where(m => !m.Always).ToArray(), rows = LoaderMenu.All.Where(m => m.IsRow).ToArray();   // (25 Dec 2026: and three rows and a setting, NewRows below)
            Func<LoaderMenu, string> keyValue = m => m.Always ? "true" : "false";
            // the game folder's menu keys, one character each in LoaderMenu.All's order: 1 on, 0 off, - not set
            Func<string> menus = delegate { return String.Concat(LoaderMenu.All.Where(m => m.IsRow).Take(7).Select(m => { bool? v = LoaderFlags.Read(settings, m.Key); return v == null ? "-" : v.Value ? "1" : "0"; })); };
            Require(LoaderMenu.All.Length == 11 && rows.Length == 10 && LoaderMenu.All.Single(m => m.Hidden).Id == "di-sonar" && LoaderMenu.Shown.Length == 10 && String.Join(",", LoaderMenu.Shown.Where(m => m.InMore).Select(m => m.Id)) == "online-outfit,title-screen,interface-packs,music-volume,training-music" && LoaderMenu.All.Select(m => m.Key).Distinct().Count() == 11 && LoaderMenu.All.Select(m => m.Id).Distinct().Count() == 11
                && LoaderMenu.All.Select(m => m.Label).Distinct().Count() == 11 && rows.All(m => m.Key.StartsWith("menu_") && m.Key != LoaderFlags.MenuKey), "ten additions and a setting, each with its own name, key and words");
            // 13 Nov 2026: the Display NSFW Outfits row has no switch (nothing is NSFW in Manager mode, the loader leaves the row out)
            Require(LoaderMenu.ById("nsfw") == null && !LoaderMenu.All.Any(m => m.Key == "menu_nsfw_row" || m.Label.IndexOf("NSFW", StringComparison.OrdinalIgnoreCase) >= 0) && LoaderFlags.RetiredMenuKeys.Contains("menu_nsfw_row"), "no switch for the NSFW row");
            Require(LoaderFlags.SuiteLoaderInstalled && LoaderFlags.Read(state, LoaderFlags.UpdateKey) == false && LoaderFlags.Read(state, LoaderFlags.UpdateManagedKey) == false
                && LoaderFlags.Read(settings, LoaderFlags.MenuKey) == false && menus() == "1000000", "suite loader installed: no update check, nothing added to the menus but the costume options: " + menus());
            // 13 Nov 2026 (the user: "by default, let the outfits others see as drive tech"): a settings.json without the
            // "online_outfit" key gets DriveTech from the Manager, first in the file
            Require(File.ReadAllText(settings) == "{\n  \"online_outfit\": \"DriveTech\",\n  \"menu_additions\": false,\n" + String.Join(",\n", LoaderMenu.All.Where(m => m.IsRow).Select(m => "  \"" + m.Key + "\": " + keyValue(m))) + "\n}\n", "a new settings.json: the outfit others see, then the table's order: " + File.ReadAllText(settings));
            Require(LoaderFlags.OthersSeeDefault == "DriveTech" && LoaderFlags.OthersSee(f.Game, f.Data) == "DriveTech" && LoaderFlags.HasKey(settings, "online_outfit") && !LoaderFlags.HasKey(settings, "display_nsfw"), "DriveTech is the Manager's default");
            DateTime written = File.GetLastWriteTimeUtc(settings);
            Require(!LoaderFlags.Sync(f.Engine) && File.GetLastWriteTimeUtc(settings) == written, "a second sync writes nothing");

            // the plugin wrote its own settings since: its keys stay, ours come back
            File.WriteAllText(settings, plugin);
            Require(LoaderFlags.Sync(f.Engine) && File.ReadAllText(settings) == "{\n    \"menu_additions\": false," + String.Concat(LoaderMenu.All.Where(m => m.IsRow).Select(m => "\n    \"" + m.Key + "\": " + keyValue(m) + ",")) + plugin.Substring(1),
                "the plugin's own file gets the keys and keeps the rest: " + File.ReadAllText(settings));
            // the user picks two of them: only those reach the game, the update check inside the game stays off (not a choice)
            LoaderFlags.Save(f.Data, new LoaderFlagChoices { OutfitNames = false, FighterSettingsName = false, OnlineOutfitRow = true, ReplaySettings = true });
            Require(LoaderFlags.Sync(f.Engine) && menus() == "1100100" && LoaderFlags.Read(settings, LoaderFlags.MenuKey) == false && LoaderFlags.Read(state, LoaderFlags.UpdateKey) == false
                && LoaderFlags.Read(state, LoaderFlags.UpdateManagedKey) == false && File.ReadAllText(settings).EndsWith(plugin.Substring(1)), "two additions chosen: " + menus());
            LoaderFlags.Save(f.Data, new LoaderFlagChoices { OutfitNames = true, FighterSettingsName = true, TitleScreen = true, InterfacePacks = true, ReplaySettings = false });
            Require(LoaderFlags.Sync(f.Engine) && menus() == "1011011" && LoaderFlags.Load(f.Data).TitleScreen && LoaderFlags.Load(f.Data).InterfacePacks && LoaderFlags.Read(settings, LoaderFlags.MenuKey) == false, "the others, those under More too: " + menus());
            // the game folder still holds only the first trial build's single key: the six are added beside it
            File.WriteAllText(settings, "{ \"display_nsfw\": false, \"menu_additions\": false }");
            Require(LoaderFlags.Sync(f.Engine) && menus() == "1011011" && LoaderFlags.Read(settings, LoaderFlags.MenuKey) == false && LoaderFlags.Read(settings, "display_nsfw") == false,
                "a settings.json of the first trial build gets the six keys: " + File.ReadAllText(settings));
            // the game folder holds the seven keys of the trial build of 12 Nov 2026: the NSFW row's key is taken out again, on
            // its own line, as the last key and in a compact file; the plugin's own keys and the layout stay
            string sixLines = String.Concat(LoaderMenu.All.Where(m => m.IsRow).Select(m => "    \"" + m.Key + "\": " + (m.Value(LoaderFlags.Load(f.Data)) ? "true" : "false") + ",\n"));
            File.WriteAllText(settings, "{\n    \"menu_additions\": false,\n    \"menu_nsfw_row\": true,\n" + sixLines + plugin.Substring(2));
            Require(LoaderFlags.Sync(f.Engine) && File.ReadAllText(settings) == "{\n    \"menu_additions\": false,\n" + sixLines + plugin.Substring(2) && LoaderFlags.Read(settings, "menu_nsfw_row") == null,
                "the retired NSFW key goes, its line with it: " + File.ReadAllText(settings));
            Require(LoaderFlags.WithoutKeys("{\n  \"a\": 1,\n  \"menu_nsfw_row\": false\n}\n", LoaderFlags.RetiredMenuKeys) == "{\n  \"a\": 1\n}\n"
                && LoaderFlags.WithoutKeys("{ \"menu_nsfw_row\": false, \"a\": 1 }", LoaderFlags.RetiredMenuKeys) == "{ \"a\": 1 }" && Obj(LoaderFlags.WithoutKeys("{\"menu_nsfw_row\":true}", LoaderFlags.RetiredMenuKeys)).Count == 0
                && LoaderFlags.WithoutKeys(plugin, LoaderFlags.RetiredMenuKeys) == plugin && LoaderFlags.WithoutKeys("garbage", LoaderFlags.RetiredMenuKeys) == "garbage" && LoaderFlags.WithoutKeys(null, LoaderFlags.RetiredMenuKeys) == null
                && LoaderFlags.WithoutKeys("{ \"menu_nsfw_row\": \"text\" }", LoaderFlags.RetiredMenuKeys) == "{ \"menu_nsfw_row\": \"text\" }", "taking a key out: last key, compact, only key, none, not an object, not a boolean");
            // a choices file of that build (it has NsfwRow) reads as the other six
            File.WriteAllText(Path.Combine(f.Data, LoaderFlags.FileName), "{\"Format\":\"sf6-loader-flags-v1\",\"OutfitNames\":true,\"NsfwRow\":true,\"ReplaySettings\":true,\"FighterSettingsName\":false}");
            Require(LoaderFlags.Sync(f.Engine) && menus() == "1110000", "a choices file with NsfwRow: " + menus());
            // a choices file of the first trial build (one switch for everything, and the update check as a choice): every
            // addition on, the update check off whatever it says
            File.WriteAllText(Path.Combine(f.Data, LoaderFlags.FileName), "{\"Format\":\"sf6-loader-flags-v1\",\"UpdateCheckInGame\":true,\"MenuAdditions\":true}");
            File.WriteAllText(state, "{\n  \"check_for_updates\": true\n}\n");
            LoaderFlagChoices old = LoaderFlags.Load(f.Data);
            Require(six.All(m => m.Get(old)) && old.OutfitOptions == null && !old.MenuAdditions && LoaderFlags.Sync(f.Engine) && menus() == "1111111" && LoaderFlags.Read(settings, LoaderFlags.MenuKey) == false
                && LoaderFlags.Read(state, LoaderFlags.UpdateKey) == false && LoaderFlags.Read(state, LoaderFlags.UpdateManagedKey) == false,
                "the first trial build's choices: every addition of that build on (the costume options always), its update check ignored: " + menus());
            LoaderFlags.Save(f.Data, Off());
            Require(LoaderFlags.Sync(f.Engine) && menus() == "1000000" && LoaderFlags.Read(state, LoaderFlags.UpdateKey) == false, "and all off again but the costume options");
            Require(LoaderMenu.ById("Online-Outfit") == LoaderMenu.All[5] && LoaderMenu.ById("battle-damage") == LoaderMenu.All[4] && LoaderMenu.All[4].Label == "Battle Damage" && LoaderMenu.ById("replays") == LoaderMenu.All[1] && LoaderMenu.ById("options") == LoaderMenu.All[0] && LoaderMenu.All[0].Key == "menu_outfit_options" && LoaderMenu.ById("stage-select") == null, "a menu by its name on the command line");
            CostumeOptions(f, settings, plugin, menus);
            NewRows(f, settings, plugin);
            // 13 Nov 2026: "Outfit Others See" set from the Manager (the plugin's "online_outfit", a text)
            Require(LoaderFlags.WithText(null, "online_outfit", "DriveTech") == "{\n  \"online_outfit\": \"DriveTech\"\n}\n", "a new file: " + LoaderFlags.WithText(null, "online_outfit", "DriveTech"));
            Require(LoaderFlags.WithText(plugin, "online_outfit", "DriveTech") == plugin.Replace("\"Outfit 1\"", "\"DriveTech\"") && LoaderFlags.WithText(plugin, "online_outfit", "Outfit 1") == plugin,
                "a text replaced in place, the same text writes nothing new: " + LoaderFlags.WithText(plugin, "online_outfit", "DriveTech"));
            const string noKey = "{\n    \"display_nsfw\": false\n}\n";
            Require(LoaderFlags.WithText(noKey, "online_outfit", "DriveTech") == "{\n    \"online_outfit\": \"DriveTech\"," + noKey.Substring(1), "a text key added first, in the file's indentation: " + LoaderFlags.WithText(noKey, "online_outfit", "DriveTech"));
            Dictionary<string, object> retyped = Obj(LoaderFlags.WithText("{\"online_outfit\": 4, \"keep\": 7}", "online_outfit", "DriveTech"));
            Require(retyped != null && (string)retyped["online_outfit"] == "DriveTech" && Convert.ToInt32(retyped["keep"]) == 7 && LoaderFlags.WithText("garbage", "online_outfit", "DriveTech") == null,
                "a key of another type is set and the others kept; not a JSON object: refused");
            Require(LoaderFlags.OthersSeeValue("drivetech") == "DriveTech" && LoaderFlags.OthersSeeValue("Outfit 3") == "Outfit 3" && LoaderFlags.OthersSeeValue("outfit4") == "Outfit 4" && LoaderFlags.OthersSeeValue("Outfit 5") == "Outfit 1" && LoaderFlags.OthersSeeValue("random") == "Random" && LoaderFlags.OthersSeeValue("Any") == "Outfit 1" && LoaderFlags.OthersSeeValue(null) == "Outfit 1"
                && LoaderFlags.OthersSeeChoices.All(c => LoaderFlags.OthersSeeValue(c) == c) && String.Join(",", LoaderFlags.OthersSeeChoices.Where(LoaderFlags.OthersSeeNew)) == "Outfit 2,Outfit 3,Outfit 4,Random", "Outfit 1 to 4, DriveTech or Random in any case, else Outfit 1, as the plugin reads it");
            // Outfit 2 to 4 are offered only when the installed plugin holds the mark; it is read again when the file changes
            string plugDll = Path.Combine(f.Game, LoaderCostumePak.PluginPath.Replace('/', Path.DirectorySeparatorChar)); byte[] plugBytes = File.Exists(plugDll) ? File.ReadAllBytes(plugDll) : null;
            Directory.CreateDirectory(Path.GetDirectoryName(plugDll));
            File.WriteAllText(plugDll, "an older plugin"); bool knewOld = LoaderFlags.KnowsOutfits(f.Game);
            File.WriteAllText(plugDll, "a newer plugin " + LoaderFlags.OthersSeeMark + " end"); bool knewNew = LoaderFlags.KnowsOutfits(f.Game);
            if (plugBytes == null) File.Delete(plugDll); else File.WriteAllBytes(plugDll, plugBytes);
            Require(!knewOld && knewNew && !LoaderFlags.KnowsOutfits(Path.Combine(f.Game, "nowhere")), "the plugin's mark: old " + knewOld + ", new " + knewNew);
            // 30 Dec 2026: Random and how often each outfit comes up (the plugin's "online_outfit_chances", numbers)
            const string chances = "online_outfit_chances"; Func<int[], string> told = c => String.Join(",", c);
            Require(LoaderFlags.WithNumbers(null, chances, new[] { 1, 0, 3 }) == "{\n  \"online_outfit_chances\": [1, 0, 3]\n}\n" && LoaderFlags.WithNumbers("{\"online_outfit_chances\": [1,0,3]}", chances, new[] { 1, 0, 3 }) == "{\"online_outfit_chances\": [1,0,3]}"
                && LoaderFlags.WithNumbers("{\n    \"online_outfit_chances\": [ 1,\n 1 ],\n    \"keep\": [7]\n}\n", chances, new[] { 2, 0 }) == "{\n    \"online_outfit_chances\": [2, 0],\n    \"keep\": [7]\n}\n", "numbers written, kept as they are, replaced in place: " + LoaderFlags.WithNumbers("{\n    \"online_outfit_chances\": [ 1,\n 1 ],\n    \"keep\": [7]\n}\n", chances, new[] { 2, 0 }));
            Require(((object[])Obj(LoaderFlags.WithNumbers("{\"online_outfit_chances\": \"often\", \"keep\": 7}", chances, new[] { 5 }))[chances]).Length == 1 && LoaderFlags.WithNumbers("garbage", chances, new[] { 1 }) == null, "another type is set, a file that is no object refused");
            Require(told(LoaderFlags.OthersSeeChancesValue(null)) == "1,1,1,1,1" && told(LoaderFlags.OthersSeeChancesValue(new object[] { 0, 99, -4, "x" })) == "0,20,0,1,1", "missing chances are 1, out of range is brought back: " + told(LoaderFlags.OthersSeeChancesValue(new object[] { 0, 99, -4, "x" })));
            File.WriteAllText(settings, plugin); LoaderFlags.Sync(f.Engine);
            LoaderFlagChoices drawn = LoaderFlags.Load(f.Data); drawn.OthersSeePending = "Random"; drawn.OthersSeeChancesPending = new[] { 0, 2, 1, 1, 3 }; LoaderFlags.Save(f.Data, drawn);
            Require(told(LoaderFlags.OthersSeeChances(f.Game, f.Data)) == "0,2,1,1,3" && !File.ReadAllText(settings).Contains(chances), "chances that wait are what the Manager shows");
            Require(LoaderFlags.Sync(f.Engine) && LoaderFlags.ReadText(settings, "online_outfit") == "Random" && File.ReadAllText(settings).Contains("\"online_outfit_chances\": [0, 2, 1, 1, 3]") && LoaderFlags.Load(f.Data).OthersSeeChancesPending == null
                && told(LoaderFlags.OthersSeeChances(f.Game, f.Data)) == "0,2,1,1,3" && !LoaderFlags.Sync(f.Engine), "Random and its chances are written once: " + File.ReadAllText(settings));
            // a click while the settings are being written is a newer change: it waits on
            LoaderFlagChoices older = LoaderFlags.Load(f.Data); older.OthersSeeChancesPending = new[] { 5, 5, 5, 5, 5 }; LoaderFlags.Save(f.Data, older);
            LoaderFlagChoices newer = LoaderFlags.Load(f.Data); newer.OthersSeeChancesPending = new[] { 6, 5, 5, 5, 5 }; LoaderFlags.Save(f.Data, newer);
            typeof(LoaderFlags).GetMethod("WriteChances", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic).Invoke(null, new object[] { settings, f.Data, older });
            Require(File.ReadAllText(settings).Contains("[5, 5, 5, 5, 5]") && told(LoaderFlags.OthersSeeChances(f.Game, f.Data)) == "6,5,5,5,5" && LoaderFlags.Sync(f.Engine) && LoaderFlags.Load(f.Data).OthersSeeChancesPending == null && File.ReadAllText(settings).Contains("[6, 5, 5, 5, 5]"), "a click during a write was lost");
            // in the game folder: written once, then the file is the truth (the game's own row may change it later)
            File.WriteAllText(settings, plugin);
            LoaderFlags.Sync(f.Engine);
            Require(LoaderFlags.OthersSee(f.Game, f.Data) == "Outfit 1", "what the game folder holds is what the Manager shows");
            LoaderFlagChoices third = LoaderFlags.Load(f.Data); third.OthersSeePending = "Outfit 3"; LoaderFlags.Save(f.Data, third);
            Require(LoaderFlags.Sync(f.Engine) && LoaderFlags.ReadText(settings, "online_outfit") == "Outfit 3" && LoaderFlags.OthersSee(f.Game, f.Data) == "Outfit 3" && !LoaderFlags.Sync(f.Engine), "Outfit 3 is written and shown: " + LoaderFlags.ReadText(settings, "online_outfit"));
            File.WriteAllText(settings, plugin);
            LoaderFlagChoices seen = LoaderFlags.Load(f.Data); seen.OthersSeePending = "DriveTech"; LoaderFlags.Save(f.Data, seen);
            Require(LoaderFlags.OthersSee(f.Game, f.Data) == "DriveTech" && LoaderFlags.ReadText(settings, "online_outfit") == "Outfit 1", "a change that waits is what the Manager shows");
            Require(LoaderFlags.Sync(f.Engine) && LoaderFlags.ReadText(settings, "online_outfit") == "DriveTech" && LoaderFlags.Load(f.Data).OthersSeePending == null && menus() == "1000000"
                && File.ReadAllText(settings).Contains("\"select_options_key\": \"C\""), "the change is written once, the other keys kept: " + File.ReadAllText(settings));
            File.WriteAllText(settings, File.ReadAllText(settings).Replace("\"DriveTech\"", "\"Outfit 1\""));   // the game's own row changed it since
            Require(!LoaderFlags.Sync(f.Engine) && LoaderFlags.OthersSee(f.Game, f.Data) == "Outfit 1", "a later change made in the game is kept");
            // the default is for a file without the key only: Outfit 1 chosen (by the user here, or in the game) stays, and a key
            // that went missing gets the default again
            File.WriteAllText(settings, "{\n    \"display_nsfw\": false\n}\n");
            Require(LoaderFlags.OthersSee(f.Game, f.Data) == "DriveTech" && LoaderFlags.Sync(f.Engine) && LoaderFlags.ReadText(settings, "online_outfit") == "DriveTech" && LoaderFlags.Read(settings, "display_nsfw") == false,
                "no key: DriveTech is written beside the plugin's keys: " + File.ReadAllText(settings));
            seen = LoaderFlags.Load(f.Data); seen.OthersSeePending = "Outfit 1"; LoaderFlags.Save(f.Data, seen);
            Require(LoaderFlags.Sync(f.Engine) && LoaderFlags.ReadText(settings, "online_outfit") == "Outfit 1" && !LoaderFlags.Sync(f.Engine) && LoaderFlags.OthersSee(f.Game, f.Data) == "Outfit 1", "Outfit 1 chosen in the Manager stays over the default");
            File.WriteAllText(settings, File.ReadAllText(settings).Replace("\"Outfit 1\"", "7"));
            Require(!LoaderFlags.Sync(f.Engine) && LoaderFlags.OthersSee(f.Game, f.Data) == "Outfit 1", "a key of another type is the loader's Outfit 1 and is left alone");
            File.WriteAllText(settings, plugin); LoaderFlags.Sync(f.Engine);
            // a file that is not a settings object is left alone
            File.WriteAllText(state, "garbage");
            Require(!LoaderFlags.Sync(f.Engine) && File.ReadAllText(state) == "garbage", "an unreadable state.json is not replaced");
            File.Delete(state);
            Require(LoaderFlags.Sync(f.Engine) && LoaderFlags.Read(state, LoaderFlags.UpdateKey) == false, "a deleted state.json comes back at the next sync");

            // uninstalled: a file with other keys stays, one that holds only the Manager's keys goes
            f.Engine.Uninstall(suite.Id);
            Require(!LoaderFlags.SuiteLoaderInstalled && !File.Exists(state) && !Directory.Exists(Path.GetDirectoryName(state)) && File.Exists(settings)
                && File.ReadAllText(settings).Contains("\"display_nsfw\""), "uninstall: state.json (only the Manager's keys) removed, the plugin's settings kept");
            File.Delete(settings); Directory.Delete(Path.GetDirectoryName(settings)); Directory.Delete(Path.Combine(f.Game, "reframework", "data")); Directory.Delete(Path.Combine(f.Game, "reframework"));
            ReplaceChecks.SameSnapshot(original, ReplaceChecks.Snapshot(f.Game), "nothing else left behind");
            suite = ReplaceChecks.Install(f, "tool", "Suite loader");
            Require(File.Exists(state) && File.Exists(settings), "installed again");
            // a file that holds only the Manager's keys (the outfit others see among them) and a retired one goes at the uninstall too
            Require(LoaderFlags.ReadText(settings, "online_outfit") == "DriveTech", "installed again: the default is written again");
            File.WriteAllText(settings, File.ReadAllText(settings).Replace("{\n", "{\n  \"menu_nsfw_row\": false,\n"));
            f.Engine.Uninstall(suite.Id);
            ReplaceChecks.SameSnapshot(original, ReplaceChecks.Snapshot(f.Game), "uninstall leaves the game folder as it was");
            // the costume options chosen in the Manager: its key is one of the Manager's and goes with the file
            LoaderFlags.Save(f.Data, new LoaderFlagChoices { OutfitOptions = true, OutfitNames = false, FighterSettingsName = false, ReplaySettings = false });
            suite = ReplaceChecks.Install(f, "tool", "Suite loader");
            Require(LoaderFlags.Read(settings, "menu_outfit_options") == true, "installed again with the costume options chosen: " + File.ReadAllText(settings));
            f.Engine.Uninstall(suite.Id);
            ReplaceChecks.SameSnapshot(original, ReplaceChecks.Snapshot(f.Game), "uninstall with the costume options chosen leaves the game folder as it was");
            LoaderFlags.Save(f.Data, Off());
            ReplayOwnChecks(f, original);

            // the Native Core alone (beside the Manager's own Slotsloader): its updater is told, the plugin's settings are not touched
            ReplaceChecks.Put(f.Mods, "core/Native Core/modinfo.ini", Encoding.UTF8.GetBytes("name=SF6 Native Core\r\nauthor=Wael3rd\r\nversion=0.9.13\r\n"));
            ReplaceChecks.Put(f.Mods, "core/Native Core/" + LoaderFlags.CorePlugin, Encoding.UTF8.GetBytes("core"));
            ReplaceMod core = ReplaceChecks.Install(f, "core", "Native Core");
            Require(LoaderFlags.Read(state, LoaderFlags.UpdateKey) == false && !File.Exists(settings) && !LoaderFlags.SuiteLoaderInstalled, "Native Core alone: update check off, no menu setting");
            f.Engine.Uninstall(core.Id);
            ReplaceChecks.SameSnapshot(original, ReplaceChecks.Snapshot(f.Game), "Native Core uninstalled");
        }

        // 28 Nov 2026 (the user: ticking the Replays tab sets every character to My Own, each one can then be changed in the
        // game): ReplayOwn.cs. Starts and ends with the suite loader uninstalled, nothing chosen, the game folder as `original`.
        private static void ReplayOwnChecks(ReplaceChecks.Fixture f, Dictionary<string, string> original)
        {
            string file = ReplayOwn.PathOf(f.Game), stateFile = Path.Combine(f.Data, ReplayOwn.StateFile);
            string registry = Path.Combine(f.Game, OutfitOrder.DataRelative, "registry.json");
            if (File.Exists(stateFile)) File.Delete(stateFile);
            LoaderMenu replays = LoaderMenu.ById("replays");
            Action<bool> tick = delegate(bool on) { LoaderFlagChoices c = LoaderFlags.Load(f.Data); replays.Set(c, on); LoaderFlags.Save(f.Data, c); LoaderFlags.Sync(f.Engine); };
            Func<Dictionary<string, object>> fighters = delegate { return Obj(File.ReadAllText(file))["fighters"] as Dictionary<string, object>; };
            Func<string, Dictionary<string, object>> entry = delegate(string fid) { object e; return fighters().TryGetValue(fid, out e) ? e as Dictionary<string, object> : null; };
            Func<string, string> mode = delegate(string fid) { var e = entry(fid); return e == null ? null : e["mode"] as string; };
            Action prune = delegate
            {
                foreach (string start in new[] { Path.GetDirectoryName(file), Path.GetDirectoryName(registry) })
                    for (string dir = start; dir.Length > f.Game.Length && Directory.Exists(dir) && !Directory.EnumerateFileSystemEntries(dir).Any(); dir = Path.GetDirectoryName(dir)) Directory.Delete(dir);
            };
            int all = Characters.ByCode.Count;

            // ticked with no loader: nothing in the game folder
            tick(true);
            Require(!File.Exists(file), "no loader: no replay_outfits.json");
            // a character newer than this Manager, named by the loader's registry
            ReplaceChecks.Put(f.Game, OutfitOrder.DataRelative + "\\registry.json", Encoding.UTF8.GetBytes("{\"possession\":[{\"fighter\":99,\"costume_no\":5,\"random\":true},{\"fighter\":13,\"costume_no\":0}],\"slots\":[]}"));
            ReplaceMod suite = ReplaceChecks.Install(f, "tool", "Suite loader");
            Require(File.Exists(file) && fighters().Count == all + 1 && fighters().Keys.All(k => mode(k) == "own") && mode("99") == "own" && mode("13") == "own" && ReplayOwn.OnlyOwn(file),
                "installed with the box ticked: every character on My Own, the registry's newer one too: " + File.ReadAllText(file));
            Require(File.ReadAllText(file).StartsWith("{\n    \"version\": 1,\n    \"fighters\": {\n        \"1\": {\"mode\":\"own\"},\n        \"2\": {\"mode\":\"own\"},") && File.ReadAllText(file).EndsWith("\"99\": {\"mode\":\"own\"}\n    }\n}\n"),
                "laid out as the tab writes it, by fighter id: " + File.ReadAllText(file));
            DateTime at = File.GetLastWriteTimeUtc(file);
            Require(!LoaderFlags.Sync(f.Engine) && File.GetLastWriteTimeUtc(file) == at, "a second sync writes nothing");

            // the player changes some in the game (the tab writes the whole file): Ryu on Outfit 3 colour 02, Ken Off (no entry),
            // Juri Off with her costume options kept, a stage and the music. Later syncs keep it.
            const string inGame = "{\n    \"version\": 1,\n    \"fighters\": {\n        \"1\": {\"mode\": \"forced\", \"costume\": 2, \"color\": 1},\n        \"16\": {\"mode\": \"off\", \"options\": {\"0\": {\"hat\": 1}}}\n    },\n    \"stage\": {\"mode\": \"forced\", \"id\": 20000},\n    \"bgm\": {\"mode\": \"character\"}\n}\n";
            File.WriteAllText(file, inGame);
            Require(!LoaderFlags.Sync(f.Engine) && File.ReadAllText(file) == inGame, "the choices made in the game stay");
            // unticked: the file stays (the loader still dresses replays from it)
            tick(false);
            Require(File.ReadAllText(file) == inGame, "unticked: the file is left as it is");
            // ticked again: every character Off goes to My Own; Ryu keeps his outfit, Juri her options; the stage and the music stay
            tick(true);
            Dictionary<string, object> after = Obj(File.ReadAllText(file)), ryu = entry("1"), juri = entry("16");
            Require(fighters().Count == all + 1 && (string)ryu["mode"] == "forced" && Convert.ToInt32(ryu["costume"]) == 2 && Convert.ToInt32(ryu["color"]) == 1 && ryu.Count == 3
                && (string)juri["mode"] == "own" && juri.ContainsKey("options") && mode("10") == "own" && after.ContainsKey("stage") && after.ContainsKey("bgm") && !ReplayOwn.OnlyOwn(file),
                "ticked again: Off to My Own, the rest kept: " + File.ReadAllText(file));
            // a file this Manager can't read is left alone
            tick(false);
            File.WriteAllText(file, "garbage");
            tick(true);
            Require(File.ReadAllText(file) == "garbage", "a damaged file is not replaced");
            tick(false);
            File.WriteAllText(file, "{\"version\": 2, \"fighters\": {}}");
            tick(true);
            Require(File.ReadAllText(file) == "{\"version\": 2, \"fighters\": {}}", "a newer format is not replaced");

            // the uninstall: a file the player changed stays, and a loader installed again keeps it
            File.Delete(file); tick(false); tick(true);
            Require(ReplayOwn.OnlyOwn(file) && fighters().Count == all + 1, "written again from nothing");
            string changed = File.ReadAllText(file).Replace("\"1\": {\"mode\":\"own\"}", "\"1\": {\"mode\":\"forced\",\"costume\":2,\"color\":0}");
            File.WriteAllText(file, changed);
            f.Engine.Uninstall(suite.Id);
            Require(File.ReadAllText(file) == changed, "uninstall: a file with the player's choices stays");
            suite = ReplaceChecks.Install(f, "tool", "Suite loader");
            Require(File.ReadAllText(file) == changed, "installed again: the player's choices are not overwritten");
            // the tick's own file goes with the loader; installed again with the box ticked, it comes back
            File.Delete(file); tick(false); tick(true);
            f.Engine.Uninstall(suite.Id);
            Require(!File.Exists(file), "uninstall: the tick's own My Own goes");
            suite = ReplaceChecks.Install(f, "tool", "Suite loader");
            Require(ReplayOwn.OnlyOwn(file), "installed again with the box ticked: My Own written again");
            // a file removed by hand while the loader is gone: written again at the next install
            f.Engine.Uninstall(suite.Id);
            Require(!File.Exists(file), "uninstalled again");
            suite = ReplaceChecks.Install(f, "tool", "Suite loader");
            File.Delete(file);
            f.Engine.Uninstall(suite.Id);
            suite = ReplaceChecks.Install(f, "tool", "Suite loader");
            Require(ReplayOwn.OnlyOwn(file), "removed by hand while installed, then reinstalled: written again");

            // ends as it began: nothing chosen, nothing left behind (the registry is the loader's: gone before the uninstall,
            // as it would be with the loader's own files)
            File.Delete(registry);
            LoaderFlags.Save(f.Data, Off());
            f.Engine.Uninstall(suite.Id);
            Require(!File.Exists(file), "the last uninstall takes the tick's file");
            // the fake registry made the loader's data folder, so the Manager kept its own records there (ManagerInstalls,
            // SwapRepairs write into it whenever it exists): the loader's folder, not this check's to judge
            foreach (string own in new[] { ManagerInstalls.FileName, SwapRepairFlag.FileName })
            {
                string p = Path.Combine(Path.GetDirectoryName(registry), own);
                if (File.Exists(p)) File.Delete(p);
            }
            prune();
            if (File.Exists(stateFile)) File.Delete(stateFile);
            ReplaceChecks.SameSnapshot(original, ReplaceChecks.Snapshot(f.Game), "My Own checks leave nothing behind");
        }

        // 25 Dec 2026: the rows of Slots Loader 1.38 to 1.45, and Character Damage Online ("Battle Damage" here): a setting of the game folder's file, not a
        // row (its row comes only with the throw rows). It is written once when chosen, then the file is the truth; and nothing about throws or
        // the Drive Rush is ever written (the user: "but it wouldn't enable the throw stuff right").
        private static void NewRows(ReplaceChecks.Fixture f, string settings, string plugin)
        {
            Func<string, bool?> read = key => LoaderFlags.Read(settings, key); LoaderMenu damage = LoaderMenu.ById("battle-damage"); Func<bool> on = () => LoaderFlags.IsOn(damage, LoaderFlags.Load(f.Data), f.Game);
            Action<Action<LoaderFlagChoices>> choose = delegate(Action<LoaderFlagChoices> set) { LoaderFlagChoices c = LoaderFlags.Load(f.Data); set(c); LoaderFlags.Save(f.Data, c); LoaderFlags.Sync(f.Engine); };
            Require(new[] { "menu_music_volume", "menu_training_music" }.All(k => read(k) == false) && read("menu_di_sonar") == false && read("online_damage") == null && !on(), "the new rows are left out and the damage is not touched until chosen: " + File.ReadAllText(settings));
            Dictionary<string, object> before = Obj(File.ReadAllText(settings)); choose(c => damage.Set(c, true)); Dictionary<string, object> after = Obj(File.ReadAllText(settings));
            Require(on() && read("online_damage") == true && LoaderFlags.Load(f.Data).OnlineDamage == null, "chosen: written once, then the file is the truth");
            Require(after.Count == before.Count + 1 && before.All(k => Object.Equals(after[k.Key], k.Value)) && !after.Keys.Any(k => k.StartsWith("throw") || k.StartsWith("raw_dr")), "only the damage setting may change: " + File.ReadAllText(settings));
            File.WriteAllText(settings, File.ReadAllText(settings).Replace("\"online_damage\": true", "\"online_damage\": false")); choose(c => { c.MusicVolume = true; });
            Require(!on() && read("online_damage") == false && read("menu_music_volume") == true && read("menu_training_music") == false, "changed in the game: another choice leaves it alone: " + File.ReadAllText(settings));
            choose(c => damage.Set(c, true)); choose(c => damage.Set(c, false)); Require(!on() && read("online_damage") == false, "and off again");
            LoaderFlags.Save(f.Data, Off()); File.WriteAllText(settings, plugin); LoaderFlags.Sync(f.Engine);
        }

        // The seventh switch, the in-game costume options ("menu_outfit_options"). 13 Nov 2026 it was a choice that a game
        // folder's true written by hand decided until made here; 3 Dec 2026 (the user: "make it unable to unselect costume
        // options in the game actually since functionality depends on it now") it is always on: true is written whatever
        // the choices file or the game folder held. The suite loader is installed; ends as it began (nothing chosen, the
        // plugin's own file synced).
        private static void CostumeOptions(ReplaceChecks.Fixture f, string settings, string plugin, Func<string> menus)
        {
            LoaderMenu options = LoaderMenu.ById("options");
            string choicesFile = Path.Combine(f.Data, LoaderFlags.FileName);
            Func<bool> on = delegate { return LoaderFlags.IsOn(options, LoaderFlags.Load(f.Data), f.Game); };
            Require(options.Always && options.Unchosen == null && LoaderMenu.All.Count(m => m.Always) == 1 && options.Label == "Costume options in the game" && options.About.Contains("Always on"), "the costume options are the one always-on switch");
            // a choices file of an earlier build (no such field) and false in the game folder: on, true written in place
            File.WriteAllText(choicesFile, "{\"Format\":\"sf6-loader-flags-v1\",\"OutfitNames\":true,\"ReplaySettings\":true,\"FighterSettingsName\":false}");
            File.WriteAllText(settings, plugin.Replace("{\n", "{\n    \"menu_outfit_options\": false,\n"));
            Require(on() && LoaderFlags.Sync(f.Engine) && LoaderFlags.Read(settings, options.Key) == true && menus() == "1110000" && File.ReadAllText(settings).Contains("\n    \"menu_outfit_options\": true,\n"),
                "false in the game folder: true written in place: " + File.ReadAllText(settings));
            Require(!LoaderFlags.Sync(f.Engine), "a second sync writes nothing");
            // off chosen by an earlier build (the choices file says false), and off set here: still on
            File.WriteAllText(choicesFile, "{\"Format\":\"sf6-loader-flags-v1\",\"OutfitOptions\":false,\"OutfitNames\":false,\"FighterSettingsName\":false,\"ReplaySettings\":false}");
            LoaderFlagChoices chosen = LoaderFlags.Load(f.Data); options.Set(chosen, false); LoaderFlags.Save(f.Data, chosen);
            Require(options.Get(chosen) && on() && LoaderFlags.Sync(f.Engine) && LoaderFlags.Read(settings, options.Key) == true && menus() == "1000000", "off chosen: still on: " + menus());
            // no key, and a new file: written true, in the table's order (first)
            File.WriteAllText(settings, plugin);
            Require(LoaderFlags.Sync(f.Engine) && LoaderFlags.Read(settings, options.Key) == true && !LoaderFlags.Sync(f.Engine), "no key: written true");
            File.Delete(settings);
            Require(LoaderFlags.Sync(f.Engine) && File.ReadAllText(settings) == "{\n  \"online_outfit\": \"DriveTech\",\n  \"menu_additions\": false,\n" + String.Join(",\n", LoaderMenu.All.Where(m => m.IsRow).Select(m => "  \"" + m.Key + "\": " + (m.Value(chosen) ? "true" : "false"))) + "\n}\n"
                && File.ReadAllText(settings).Contains("\"menu_additions\": false,\n  \"menu_outfit_options\": true,\n"), "a new settings.json: seven keys in the table's order, the costume options on: " + File.ReadAllText(settings));
            LoaderFlags.Save(f.Data, Off());
            File.WriteAllText(settings, plugin); LoaderFlags.Sync(f.Engine);
        }
    }
}