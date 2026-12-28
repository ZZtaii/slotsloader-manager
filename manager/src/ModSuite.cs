using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 25 Dec 2026 (the user): Wael's all-in-one zip of the SF6 Mod Suite. It is eight packages in one: installed as it is, it put its
    // own Slotsloader, Native Core and REFramework over the player's. Here its parts are options of the mod instead:
    //   - each feature is a tick box, so only the ones wanted go into the game; the features ticked are one installed entry;
    //   - an option without files of its own (ModComponent.Setting) is a switch in the feature's settings file in the game folder;
    //   - REFramework (dinput8.dll) is never installed from it, and neither are its programs;
    //   - Slotsloader and Native Core are offered only when the suite's copy is newer than the installed one, or none is
    //     installed, and start unticked over an installed one. Ticked, each becomes an entry of its own (ToolZip), like the
    //     Manager's own builds: Manager mode, updates and uninstalling stay as they are for those.
    // The parts are known by their files, not by the zip's name. A plugin this Manager does not know yet gets a row of its own.
    internal sealed class SuiteInfo
    {
        internal string Version = "", Contract = "";
        internal readonly Dictionary<string, string> Versions = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);     // package name -> version (modinfo.ini)
        internal readonly Dictionary<string, string> NeedsCore = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);    // option id -> oldest Native Core (README.txt)
        internal readonly List<ModComponent> All = new List<ModComponent>();   // every part, offered or not (ModSuite.Offer)
        internal NativeAsset FirstSettings;   // the Recording Manager's settings.json, in no option (ModSuite.WriteFirstSettings)
        // Set for the game it is opened for (ModSuite.Offer), else null: the options that start ticked, and its Offline only now.
        internal List<string> Ticks;
        internal bool? Offline;
        internal SuiteInfo For(List<string> ticks, bool offline) { var i = (SuiteInfo)MemberwiseClone(); i.Ticks = ticks; i.Offline = offline; return i; }
    }

    internal sealed class SuiteTool
    {
        internal string Id, Version, Installed;   // Installed: its version when known
        internal bool Present, Offered, Merged, Off;   // Merged: it is part of a whole-zip entry (a Manager up to 1.6). Off: its entry is turned off
    }

    internal static class ModSuite
    {
        internal const string Prefix = ":suite/", LoaderId = Prefix + "slotsloader", CoreId = Prefix + "native-core", OtherId = Prefix + "other", OfflineId = Prefix + "offline";
        private const string FeaturesGroup = ":suite-features", OnlineGroup = ":suite-online", ToolsGroup = ":suite-tools";
        internal const string RecordName = "SF6 Mod Suite";
        private const string Data = "reframework/data/", Plugins = "reframework/plugins/";
        internal const string ProfileIni = @"reframework\data\profile_mod.ini", CombosJson = @"reframework\data\SF6_CustomTrials_data\config.json", OnlineJson = @"reframework\data\sf6core\online.json", OnlineKey = "disable_online";
        internal const string RecordingSettings = Data + "SF6_CRSMNative_data/settings.json";
        private const string LoaderPackage = "SF6 Slots Loader", CorePackage = "SF6 Native Core";

        private sealed class Feature
        {
            internal string Id, Label, Key, Plugin, About, Core;   // Key: the package's name in modinfo.ini and README.txt
            internal string[] Files = new string[0];      // files and folders (with a slash at the end) beside the plugin
            internal bool Community;                      // it talks to the community server too (CommunityFiles)
            internal Feature[] Parts = new Feature[0];    // options under it
            internal string SwitchFile;                   // the settings file its switches are in
            internal string[] Switches = new string[0];   // its keys there: off when the option is not ticked, on (or no key) when it is
        }
        private static readonly Feature[] Features =
        {
            new Feature { Id = "recording", Label = "Recording Manager", Key = "SF6 Recording Manager", Plugin = "SF6_CRSMNative.dll", Core = "0.9.5",
                About = "30 recording slots per character, drills, slot names and shared drills, in Training's own menu.",
                Files = new[] { Data + "SF6_CRSMNative_data/", Data + "SF6_CRSM_data/" }, Community = true },
            new Feature { Id = "color", Label = "Color Mod", Key = "SF6 Color Mod", Plugin = "SF6_ColorModNative.dll", Core = "0.9.90",
                About = "More costume colours, a colour editor and Drive colours. Open the editor in Fighter Settings with F on the Color row.",
                Files = new[] { "reframework/color_mods/", Data + "SF6_ColorModNative_data/", Data + "SF6_NativeLocale_data/" } },
            new Feature { Id = "combos", Label = "Custom Combos", Key = "SF6 Custom Combos", Plugin = "SF6_CustomCombos.dll", Core = "0.9.14",
                About = "Record your own combos as trials, also from replays: Practice > Custom Combos.",
                Files = new[] { Data + "SF6_CustomTrials_data/_" }, Community = true,
                Parts = new[]
                {
                    new Feature { Id = "combos/community", Label = "Community combos", About = "The combos that come with it, made by the community. Without them the list starts empty.", Files = new[] { Data + "SF6_CustomTrials_data/" } },
                    new Feature { Id = "combos/recorder", Label = "Combo recorder", About = "The first row of every tab, to record a combo, and Start Combo Recording in a replay's pause menu.", SwitchFile = CombosJson, Switches = new[] { "rec" } },
                    new Feature { Id = "combos/share", Label = "Share and download combos", About = "The rows that send your combos to the community server and download others'.", SwitchFile = CombosJson, Switches = new[] { "share" } },
                } },
            new Feature { Id = "training", Label = "Training Lab", Key = "SF6 Training Lab", Plugin = "SF6_TrainingLab.dll", Core = "0.9.61",
                About = "Hitboxes, distances, hit confirm and footsies drills in Training. Each one starts off; turn it on in Training's menu." },
            new Feature { Id = "profile", Label = "Zen Mode", Key = "SF6 Profile Mod", Plugin = "profile_mod.dll", Core = "0.8.2",
                About = "Hides ranks, points, win streaks and player names. It starts off; turn it on in Battle Settings > Zen Mode. The options under it are part of the same plugin, so they need it.",
                Parts = new[]
                {
                    new Feature { Id = "profile/breathing", Label = "Breathing exercise", About = "A guided breathing exercise on Zen Mode's second tab, also offered after a few Ranked sets if you choose so there. Unticked, its matchmaking lock is off too.", Files = new[] { Data + "SF6_SuitePictures/" }, SwitchFile = ProfileIni, Switches = new[] { "zen_breath" } },
                    new Feature { Id = "profile/full", Label = "Full fighter profiles", About = "Opens the full Fighter Profile where the game opens the short one.", SwitchFile = ProfileIni, Switches = new[] { "full_profile" } },
                    new Feature { Id = "profile/steam", Label = "Steam name key", About = "R on a profile shows the player's Steam name in place of the ID. The name is read from steamcommunity.com when you press it.", SwitchFile = ProfileIni, Switches = new[] { "steam_name" } },
                    new Feature { Id = "profile/ratings", Label = "Battle Hub ratings", About = "Master Rate or League Points in the Battle Hub's player list and above the name plates.", SwitchFile = ProfileIni, Switches = new[] { "hub_rating", "hub_plate" } },
                    new Feature { Id = "profile/connection", Label = "Battle Hub connection icons", About = "Each player's connection (wired or Wi-Fi, and its bars) on the Battle Hub's name plates.", SwitchFile = ProfileIni, Switches = new[] { "hub_plate_conn" } },
                } },
        };
        private static IEnumerable<Feature> AllFeatures { get { return Features.Concat(Features.SelectMany(f => f.Parts)); } }
        // The community server's address: the Recording Manager's drills, and Custom Combos' sharing and Doctor's Office (cc_combo_net.hpp).
        private static readonly string[] CommunityFiles = { Data + "SF6_Community_data/" };
        private static readonly string[] CoreFiles = { LoaderFlags.CorePlugin, Data + "sf6core/" };
        private static readonly string[] LoaderFiles =
        {
            "amd_ags_x64.dll", "amd_ags_x64_real.dll", "SF6_SlotsClean.exe", LoaderCostumePak.PluginPath, Plugins + "report_mod.dll", Data + "SF6_ReportMod_data/", Data + "SF6_Costumes_Data/", Data + "SF6_CostumeSlots_data/",
            Data + "SF6_StageSlots_Data/", Data + "SF6_TitleSlots_Data/", "reframework/costume_mods/", "reframework/costume_mods_nsfw/", "reframework/stage_mods/", "reframework/title_mods/", "reframework/ui_mods/",
        };

        private static string Norm(string path) { return PakHash.Normalize(path ?? "").TrimStart('/'); }
        private static bool In(string path, string[] list) { return list.Any(x => x.EndsWith("/", StringComparison.Ordinal) || x.EndsWith("/_", StringComparison.Ordinal) ? path.StartsWith(x, StringComparison.OrdinalIgnoreCase) : path.Equals(x, StringComparison.OrdinalIgnoreCase)); }
        private static bool IsOffline(string id) { return String.Equals(id, OfflineId, StringComparison.OrdinalIgnoreCase); }
        internal static bool IsTool(string id) { return String.Equals(id, LoaderId, StringComparison.OrdinalIgnoreCase) || String.Equals(id, CoreId, StringComparison.OrdinalIgnoreCase); }
        private static bool Has(ReplaceMod m, string path) { return m != null && m.Files != null && m.Files.Any(f => f != null && Norm(f.Path).Equals(path, StringComparison.OrdinalIgnoreCase)); }
        private static bool HasFeature(IEnumerable<string> paths) { var set = new HashSet<string>(paths.Select(Norm), StringComparer.OrdinalIgnoreCase); return Features.Any(f => set.Contains(Plugins + f.Plugin)); }

        // ---- Records
        // The entry of the suite's features, and an entry of the whole zip made by a Manager up to 1.6 (one option, id "").
        internal static bool IsRecord(ReplaceMod m) { return m != null && m.SelectedIds != null && m.SelectedIds.Any(id => (id ?? "").StartsWith(Prefix, StringComparison.OrdinalIgnoreCase)); }
        internal static bool IsWholeRecord(ReplaceMod m) { return Has(m, LoaderCostumePak.PluginPath) && m.Files.Count > 0 && HasFeature(m.Files.Select(f => f.Path)); }
        // A whole-zip entry that is turned off is left as it is: it holds the only copy of its tools.
        internal static ReplaceMod Record(ReplaceState state) { return state == null ? null : state.Mods.FirstOrDefault(m => !m.Test && !m.PresetLayer && IsRecord(m)) ?? state.Mods.FirstOrDefault(m => m.Enabled && !m.Test && !m.PresetLayer && IsWholeRecord(m)); }
        internal static bool IsOffWhole(ReplaceMod m) { return m != null && !m.Enabled && IsWholeRecord(m); }
        private static Dictionary<string, string> PartVersions(string text)
        {
            var d = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (Match m in Regex.Matches(text ?? "", @"(SF6 [A-Za-z][A-Za-z ]*?) (\d+(?:\.\d+)+)")) d[m.Groups[1].Value] = m.Groups[2].Value;
            return d;
        }

        // ---- The zip as options (PackageReader). True when it is the all-in-one: Slotsloader's plugin and at least one feature's, or
        // the suite's own bundle name (its separate packages have names of their own), so a later one is known too.
        internal static bool Apply(ModPackage p, SourceReader reader)
        {
            ModComponent whole = p.Components.Count == 1 ? p.Components[0] : null;
            if (whole == null || whole.IsDummy || whole.Assets.Count > 0) return false;
            var paths = whole.RootAssets.ToDictionary(a => a, a => Norm(a.DestinationPath));
            string bundle; bool named = whole.Metadata != null && whole.Metadata.TryGetValue("NameAsBundle", out bundle) && String.Equals((bundle ?? "").Trim(), RecordName, StringComparison.OrdinalIgnoreCase);
            if (named ? !paths.Values.Any(IsPlugin) : !paths.Values.Contains(LoaderCostumePak.PluginPath, StringComparer.OrdinalIgnoreCase) || !HasFeature(paths.Values)) return false;

            var info = new SuiteInfo { Version = whole.Version ?? "" };
            foreach (var v in PartVersions(whole.Description)) info.Versions[v.Key] = v.Value;
            string contract; if (whole.Metadata != null && whole.Metadata.TryGetValue("SlotsloaderContract", out contract)) info.Contract = (contract ?? "").Trim();
            string readme = Readme(whole, reader);

            var left = new HashSet<NativeAsset>(whole.RootAssets);
            info.FirstSettings = left.FirstOrDefault(a => paths[a].Equals(RecordingSettings, StringComparison.OrdinalIgnoreCase)); left.Remove(info.FirstSettings);
            List<NativeAsset> community = left.Where(a => In(paths[a], CommunityFiles)).ToList();
            Func<string[], List<NativeAsset>> take = delegate(string[] list) { var got = left.Where(a => In(paths[a], list)).ToList(); foreach (NativeAsset a in got) left.Remove(a); return got; };
            Func<string, string, string, string, string, List<NativeAsset>, ModComponent> add = delegate(string id, string parent, string name, string about, string version, List<NativeAsset> files)
            {
                var c = new ModComponent { Id = id, ParentId = parent, Name = name, Description = about ?? "", Author = whole.Author, Version = version ?? "", AddonFor = "", IsDummy = files == null, PreviewEntry = whole.PreviewEntry, Setting = files != null && files.Count == 0 };
                if (files != null) c.RootAssets = files;
                if (files == null) c.BundleRule = "Choose any";
                info.All.Add(c); return c;
            };
            Func<string, string> versionOf = delegate(string package) { string v; return package != null && info.Versions.TryGetValue(package, out v) ? v : ""; };

            add(FeaturesGroup, null, "Features", "Tick the features you want in the game. Your REFramework, Slotsloader and Native Core stay as they are.", info.Version, null);
            foreach (Feature f in Features)
            {
                List<NativeAsset> plugin = take(new[] { Plugins + f.Plugin });
                if (plugin.Count == 0) continue;   // a zip without it
                string id = Prefix + f.Id;
                List<NativeAsset> own = plugin.Concat(take(f.Files)).ToList();
                if (f.Community) { own.AddRange(community); left.ExceptWith(community); }
                add(id, FeaturesGroup, f.Label, f.About, versionOf(f.Key), own);
                info.NeedsCore[id] = CoreNeed(readme, f.Key) ?? f.Core;
                foreach (Feature part in f.Parts)
                {
                    List<NativeAsset> files = take(part.Files);
                    if (files.Count == 0 && part.Switches.Length == 0) continue;
                    add(Prefix + part.Id, id, part.Label, part.About, versionOf(f.Key), files);
                }
            }
            List<NativeAsset> core = take(CoreFiles), loader = take(LoaderFiles);
            // A plugin of a later suite: its own row under its file name, with the data folder of that name.
            foreach (NativeAsset a in left.Where(a => IsPlugin(paths[a])).OrderBy(a => paths[a], StringComparer.OrdinalIgnoreCase).ToList())
            {
                string file = Path.GetFileNameWithoutExtension(paths[a]);
                left.Remove(a);
                add(Prefix + "plugin/" + file.ToLowerInvariant(), FeaturesGroup, file.Replace('_', ' '), "A feature this Manager doesn't know yet.", "", new[] { a }.Concat(take(new[] { Data + file + "/", Data + file + "_data/" })).ToList());
            }
            // Never installed: REFramework, the programs and whatever else stands beside the reframework folder.
            foreach (NativeAsset a in left.Where(a => !paths[a].StartsWith("reframework/", StringComparison.OrdinalIgnoreCase)).ToList()) left.Remove(a);
            if (left.Count > 0) add(OtherId, FeaturesGroup, "Other files", "Files of the suite this Manager doesn't know yet.", "", left.ToList());

            add(OnlineGroup, null, "Online", "What the suite may do online.", info.Version, null);
            add(OfflineId, OnlineGroup, "Offline only", "Turns off everything the suite does online: sharing, the Doctor's Office, news, update checks, bug reports, Steam names and the Battle Hub name plates. The game's own online play stays as it is. It is the game's Disable Online row, in Options > Interface > Other Settings.", "", new List<NativeAsset>());
            add(ToolsGroup, null, "Slotsloader and Native Core", "Offered only when yours is older or missing. Nothing is replaced unless you tick it.", info.Version, null);
            if (loader.Any(a => paths[a].Equals(LoaderCostumePak.PluginPath, StringComparison.OrdinalIgnoreCase))) add(LoaderId, ToolsGroup, "", "The suite's Slotsloader, as an entry of its own. It stays in Manager mode.", versionOf(LoaderPackage), loader);
            if (core.Any(a => paths[a].Equals(LoaderFlags.CorePlugin, StringComparison.OrdinalIgnoreCase))) add(CoreId, ToolsGroup, "", "The suite's Native Core, as an entry of its own. The features need it.", versionOf(CorePackage), core);
            foreach (ModComponent c in info.All.Where(c => IsTool(c.Id))) { c.Name = ToolName(c.Id, null, c.Version); if (info.Contract.Length > 0) c.Metadata["SlotsloaderContract"] = info.Contract; }   // what LoaderCostumePak.HonoursContract asks for

            p.Suite = info; p.Name = RecordName; p.Character = ""; p.Components.Clear(); p.Components.AddRange(info.All); p.RebuildIndexes(); p.PrepareChoices();
            p.Warnings.Add("This mod has no loose natives files, so it can't be an extra outfit.");
            return true;
        }
        private static bool IsPlugin(string path) { return Regex.IsMatch(path, "^" + Plugins + @"[^/]+\.dll$", RegexOptions.IgnoreCase); }
        private static string ToolName(string id, string installed, string version)
        {
            if (String.IsNullOrEmpty(version) && String.IsNullOrEmpty(installed)) return String.Equals(id, LoaderId, StringComparison.OrdinalIgnoreCase) ? "Install Slotsloader" : "Install Native Core";   // a zip without its modinfo.ini
            bool loader = String.Equals(id, LoaderId, StringComparison.OrdinalIgnoreCase);
            if (String.IsNullOrEmpty(installed)) return String.Format(loader ? "Install Slotsloader {0}" : "Install Native Core {0}", version);
            return String.Format(loader ? "Replace Slotsloader {0} with {1}" : "Replace Native Core {0} with {1}", UpdateCheck.ShortVersion(installed), version);
        }
        private static string Readme(ModComponent whole, SourceReader reader)
        {
            try { return reader != null && reader.Entries.ContainsKey("README.txt") ? Encoding.UTF8.GetString(reader.ReadBytes("README.txt", 1024 * 1024)) : ""; }
            catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); return ""; }
        }
        // "REQUIRES the SF6 Native Core package (0.9.90 or newer)" in the feature's own part of the all-in-one's README.txt.
        internal static string CoreNeed(string readme, string package)
        {
            Match head = Regex.Match(readme ?? "", "^" + Regex.Escape(package) + @" v[\d.]+\s*\r?\n=+", RegexOptions.Multiline);
            if (!head.Success) return null;
            int end = readme.IndexOf("\n--------------------", head.Index, StringComparison.Ordinal);
            string part = readme.Substring(head.Index, (end < 0 ? readme.Length : end) - head.Index);
            Match need = Regex.Match(part, @"REQUIRES[\s\S]{0,60}?Native Core(?: package)? \(?(\d+\.\d+(?:\.\d+)?) or newer");
            return need.Success ? need.Groups[1].Value : null;
        }

        // ---- Which options there are for this game
        internal static SuiteTool Tool(ModPackage p, string id, ReplaceState state, string gameRoot)
        {
            bool loader = String.Equals(id, LoaderId, StringComparison.OrdinalIgnoreCase);
            string path = loader ? LoaderCostumePak.PluginPath : LoaderFlags.CorePlugin, v, source;
            var t = new SuiteTool { Id = loader ? LoaderId : CoreId, Version = p.Suite.Versions.TryGetValue(loader ? LoaderPackage : CorePackage, out v) ? v : "" };
            ReplaceMod holder = Holder(state, path) ?? (state == null ? null : state.Mods.FirstOrDefault(m => Has(m, path) && !IsWholeRecord(m)));
            string inGame = null;
            try { if (!String.IsNullOrEmpty(gameRoot)) inGame = Path.Combine(gameRoot, path.Replace('/', '\\')); } catch (ArgumentException) { }
            if (inGame != null && !File.Exists(inGame)) inGame = null;
            t.Present = holder != null || inGame != null;
            t.Merged = holder != null && holder.Enabled && IsWholeRecord(holder); t.Off = holder != null && !holder.Enabled;
            if (holder != null && !t.Merged) t.Installed = InstalledLoader.Version(holder, out source);
            if (t.Installed == null && inGame != null && !t.Off) t.Installed = DllVersion(inGame);
            if (t.Installed == null && t.Merged) t.Installed = PartVersions(InstalledLoader.Modinfo(holder.SourcePath)).TryGetValue(loader ? LoaderPackage : CorePackage, out v) ? v : null;
            Version mine = UpdateCheck.ParseVersion(t.Installed), theirs = UpdateCheck.ParseVersion(t.Version);
            // Only a newer one (the user, 25 Dec 2026). One whose version can't be read is left alone.
            t.Offered = !t.Merged && p.Suite.All.Any(c => c.Id == t.Id) && (!t.Present || (theirs != null && mine != null && theirs > mine));
            return t;
        }
        // The entry whose copy of the file the game has: the highest one that is on.
        private static ReplaceMod Holder(ReplaceState state, string path) { return state == null ? null : state.Mods.FirstOrDefault(m => m.Enabled && Has(m, path)); }
        // The version in the plugin itself, for one without a readable source (put there by hand, its zip gone). Its file properties have
        // none; the text stands before another one in every Native Core from 0.9.29 and every Slotsloader from 1.27.5 looked at.
        internal static string DllVersion(string file)
        {
            try
            {
                if (!File.Exists(file)) return null;
                Match m = Regex.Match(File.ReadAllText(file, Bytes), @"\x00(\d+\.\d+\.\d+(?:\.\d+)?)\x00+(?:\[sf6core\]|menu_outfit_)");
                return m.Success ? m.Groups[1].Value : null;
            }
            catch (Exception ex) { if (ex is IOException || ex is UnauthorizedAccessException) return null; throw; }
        }
        // The same mod with the options this game is offered, and the ticks to start from: the installed entry's, else every
        // feature (a switch its settings file already has off stays off).
        internal static ModPackage Offer(ModPackage p, ReplaceEngine engine)
        {
            if (p == null || p.Suite == null || engine == null) return p;
            try { return Offer(p, engine.LoadState(), engine.GameRoot); }
            catch (IOException ex) { Program.Log(ex); return p; }
        }
        internal static ModPackage Offer(ModPackage p, AppConfig config) { return p == null || p.Suite == null || config == null || String.IsNullOrWhiteSpace(config.GameRoot) ? p : Offer(p, ReplaceEngine.ForConfig(config)); }
        // An installed entry's options once more (Reinstall, --update, a preset): with the game's Offline only as it is now.
        internal static ModPackage Again(ModPackage p, ReplaceEngine engine, ref List<string> saved)
        {
            if (p == null || p.Suite == null) return p;
            p = Offer(p, engine); saved = Restored(p, saved); return p;
        }
        internal static ModPackage Offer(ModPackage p, ReplaceState state, string gameRoot)
        {
            var offered = new List<ModComponent>(); bool coreMissing = false;
            foreach (ModComponent c in p.Suite.All)
            {
                if (!IsTool(c.Id)) { offered.Add(c); continue; }
                SuiteTool t = Tool(p, c.Id, state, gameRoot);
                if (!t.Offered) continue;
                offered.Add(c.Named(ToolName(c.Id, t.Present ? t.Installed : null, c.Version)));
                if (t.Id == CoreId && !t.Present) coreMissing = true;
            }
            offered.RemoveAll(c => c.IsDummy && !offered.Any(x => String.Equals(x.ParentId, c.Id, StringComparison.OrdinalIgnoreCase)));
            ReplaceMod record = Record(state);
            List<string> ticks = record != null && IsRecord(record) ? record.SelectedIds.Where(id => offered.Any(c => IsFeature(c) && String.Equals(c.Id, id, StringComparison.OrdinalIgnoreCase))).ToList()
                : offered.Where(IsFeature).Select(c => c.Id).Where(id => !SwitchedOff(gameRoot, AllFeatures.FirstOrDefault(f => Prefix + f.Id == id))).ToList();
            bool offline = OfflineOn(gameRoot);
            if (offline) ticks.Add(OfflineId);
            if (coreMissing) ticks.Add(CoreId);   // the features do nothing without one
            return p.With(offered, p.Suite.For(ticks, offline));
        }
        private static bool IsFeature(ModComponent c) { return !c.IsDummy && !IsTool(c.Id) && !IsOffline(c.Id); }
        internal static List<string> Defaults(ModPackage p) { return (p.Suite.Ticks ?? p.Components.Where(IsFeature).Select(c => c.Id).ToList()).Where(id => p.Find(id) != null).ToList(); }
        // The saved options of an entry: "" (the whole zip, a Manager up to 1.6) stands for every feature; Offline only is what the
        // game has now, as its own row changes it too; a tool is an entry of its own, never part of this one.
        internal static List<string> Restored(ModPackage p, IEnumerable<string> saved)
        {
            List<string> ids = (saved ?? new string[0]).ToList();
            if (ids.Count == 1 && ids[0] == "") ids = p.Suite.All.Where(IsFeature).Select(c => c.Id).ToList();
            ids.RemoveAll(id => p.Find(id) == null || IsTool(id) || (IsOffline(id) && p.Suite.Offline == false));
            if (p.Suite.Offline == true && !ids.Any(IsOffline)) ids.Add(OfflineId);
            return ids;
        }

        // ---- The health check: the features alone, with what happens to the tools said in the report
        internal static CompositionPlan Review(CompositionPlan composition, ReplaceState state, ReplaceEngine engine, List<HealthItem> items)
        {
            ModPackage p = composition.Package;
            List<string> ids = composition.Layers.Select(c => c.Id).ToList(), own = ids.Where(id => !IsTool(id)).ToList();
            SuiteTool loader = Tool(p, LoaderId, state, engine.GameRoot), core = Tool(p, CoreId, state, engine.GameRoot);
            foreach (SuiteTool t in new[] { loader, core })
            {
                bool isLoader = t == loader; string had = String.IsNullOrEmpty(t.Installed) ? "" : UpdateCheck.ShortVersion(t.Installed);
                if (ids.Contains(t.Id, StringComparer.OrdinalIgnoreCase))
                {
                    if (!t.Offered) items.Add(new HealthItem("error", String.Format(isLoader ? "Slotsloader {0} of this suite isn't newer than yours. Untick it to keep yours." : "Native Core {0} of this suite isn't newer than yours. Untick it to keep yours.", t.Version)));
                    else if (t.Off) items.Add(new HealthItem("warn", isLoader ? "Your Slotsloader is turned off in Installed. The newer one takes its place there and stays off until you turn it on." : "Your Native Core is turned off in Installed. The newer one takes its place there and stays off until you turn it on."));
                    else if (t.Present) items.Add(new HealthItem("info", String.Format(isLoader ? "Replaces Slotsloader {0} with {1}. It stays in Manager mode." : "Replaces Native Core {0} with {1}.", had, t.Version)));
                    else items.Add(new HealthItem("info", String.Format(isLoader ? "Installs Slotsloader {0}, in Manager mode." : "Installs Native Core {0}.", t.Version)));
                }
                else if (t.Present && had.Length > 0) items.Add(new HealthItem("info", String.Format(isLoader ? "Keeps your Slotsloader {0}." : "Keeps your Native Core {0}.", had)));
                else if (t.Present) items.Add(new HealthItem("info", isLoader ? "Keeps your Slotsloader." : "Keeps your Native Core."));
            }
            items.Add(new HealthItem("info", "REFramework is left as it is: the suite's copy is never installed."));
            bool offline = OfflineOn(engine.GameRoot); bool? wants = WantsOffline(composition);
            if (wants == true && !offline) items.Add(new HealthItem("info", "Turns Offline only on."));
            else if (wants == false && offline) items.Add(new HealthItem("info", "Turns Offline only off: the suite's online features work again."));
            else if (wants == null && p.Suite.Offline != null && p.Suite.Offline != offline) items.Add(new HealthItem("info", offline ? "Offline only stays on, as you set it in the game." : "Offline only stays off, as you set it in the game."));
            ReplaceMod record = Record(state);
            if (!composition.Layers.Any(c => IsFeature(c) && c.RootAssets.Count > 0))   // tools alone, or nothing with files
            {
                if (record != null && ids.Any(IsTool)) items.Add(new HealthItem("info", "No feature is ticked: the installed ones stay. To remove them, uninstall SF6 Mod Suite in Installed."));
                return composition;
            }
            if (record != null && !record.Enabled) items.Add(new HealthItem("warn", "SF6 Mod Suite is turned off in Installed. It is updated and stays off until you turn it on."));
            CompositionPlan features = own.Count == ids.Count ? composition : Composer.Plan(p, own, true);

            bool coreTicked = ids.Contains(CoreId, StringComparer.OrdinalIgnoreCase), coreOn = File.Exists(engine.GamePath(LoaderFlags.CorePlugin));
            if (!coreTicked && !coreOn) items.Add(new HealthItem("warn", core.Off ? "The features need Native Core, which is turned off. Turn it on in Installed." : core.Offered ? "The features need Native Core, which isn't installed. Tick it in the list." : "The features need Native Core, which isn't installed. This zip has none."));
            else
            {
                Version have = UpdateCheck.ParseVersion(coreTicked ? core.Version : core.Installed);
                foreach (ModComponent c in features.Layers)
                {
                    string need; Version oldest;
                    if (have == null || !p.Suite.NeedsCore.TryGetValue(c.Id, out need) || (oldest = UpdateCheck.ParseVersion(need)) == null || have >= oldest) continue;
                    items.Add(new HealthItem("warn", String.Format("{0} needs Native Core {1} or newer and stays off with yours ({2}). Tick Native Core in the list.", c.Name, need, UpdateCheck.ShortVersion(core.Installed))));
                }
            }
            foreach (Feature f in Features.Where(f => features.Layers.Any(c => c.Id == Prefix + f.Id)))
            {
                // A newer copy of the same plugin in an entry of its own (the feature's separate package): the suite's would hide it.
                ReplaceMod apart = Holder(state, Plugins + f.Plugin); string source, theirs, mine = apart == null || IsRecord(apart) || IsWholeRecord(apart) ? null : InstalledLoader.Version(apart, out source);
                Version a = UpdateCheck.ParseVersion(mine), b = p.Suite.Versions.TryGetValue(f.Key, out theirs) ? UpdateCheck.ParseVersion(theirs) : null;
                if (a != null && b != null && a > b) items.Add(new HealthItem("warn", String.Format("Your {0} {1} is newer than this suite's {2}, which would replace it in the game. Untick it here to keep yours.", f.Label, mine, theirs)));
                foreach (string file in f.Parts.Where(x => x.Switches.Length > 0).Select(x => x.SwitchFile).Distinct())
                    if (!CanSwitch(engine.GamePath(file))) items.Add(new HealthItem("warn", String.Format("The boxes under {0} change nothing: {1} can't be edited. It is read-only or not valid.", f.Label, file)));
            }
            if (features.Layers.Any(c => c.Id == Prefix + "recording") && File.Exists(engine.GamePath(RecordingSettings))) items.Add(new HealthItem("info", "Keeps your Recording Manager settings."));
            return features;
        }
        private static bool CanSwitch(string path)
        {
            try
            {
                if (!File.Exists(path)) return true;
                if ((File.GetAttributes(path) & FileAttributes.ReadOnly) != 0) return false;
                return !path.EndsWith(".json", StringComparison.OrdinalIgnoreCase) || LoaderFlags.WithKeys(File.ReadAllText(path, Encoding.UTF8), new[] { new KeyValuePair<string, bool>("rec", false) }) != null;
            }
            catch (Exception ex) { if (ex is IOException || ex is UnauthorizedAccessException) return false; throw; }
        }

        // The Recording Manager's settings are the player's, never an entry's: the suite's file is written when there is none, as the
        // plugin itself does at its first start, and stays as the player has it afterwards.
        internal static byte[] ReadFirstSettings(CompositionPlan composition, string sevenZip, ReplaceEngine engine)
        {
            NativeAsset file = composition == null || composition.Package.Suite == null || !composition.Layers.Any(c => c.Id == Prefix + "recording") ? null : composition.Package.Suite.FirstSettings;
            if (file == null || File.Exists(engine.GamePath(RecordingSettings))) return null;
            using (var reader = new SourceReader(composition.Package.SourcePath, sevenZip)) return reader.Entries.ContainsKey(file.EntryPath) ? reader.ReadBytes(file.EntryPath, 1024 * 1024) : null;
        }
        internal static void WriteFirstSettings(ReplaceEngine engine, ReplaceMod installed, byte[] settings)
        {
            string path = engine.GamePath(RecordingSettings);
            if (settings == null || !installed.Enabled || File.Exists(path)) return;
            try { Safety.NoReparseChain(path); Directory.CreateDirectory(Path.GetDirectoryName(path)); DurableFile.Write(path, settings); }
            catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; Program.Log(ex); }   // the plugin writes its own
        }

        // ---- Install: the ticked tools first, each from a zip of its own, then the features
        private static ReplaceMod Whole(ReplaceState state) { return state.Mods.FirstOrDefault(m => m.Enabled && !m.PresetLayer && IsWholeRecord(m)); }
        internal static bool InstallsTools(CompositionPlan composition, ReplaceEngine engine)
        {
            return composition != null && composition.Package.Suite != null && (composition.Layers.Any(c => IsTool(c.Id)) || Whole(engine.LoadState()) != null);
        }
        internal static ReplaceMod Install(CompositionPlan composition, string sevenZip, ReplaceEngine engine, string name, string replaceId, bool keepPlace, out ReplacePlan plan)
        {
            ModPackage p = composition.Package;
            ReplacePlan check = ReplacePlanner.Check(composition, sevenZip, engine, null, replaceId);   // everything is checked before the first entry changes
            if (!check.CanInstall) throw new IOException(String.Join(" ", check.Errors));
            ReplaceMod whole = Whole(engine.LoadState()), last = null;
            var done = new List<string>();   // the tools that are in, should the features fail
            plan = null;
            // An entry of the whole zip (a Manager up to 1.6) holds the tools as well. They move into entries of their own, as the
            // files the game has now, before the features take its place. One whose file comes from another entry already (the
            // player's own REFramework or a newer Native Core above it) has its entry, and stays as it is.
            Func<string, bool> holds = delegate(string path) { ReplaceMod has = whole == null ? null : Holder(engine.LoadState(), path); return has != null && has.Id == whole.Id && File.Exists(engine.GamePath(path)); };
            if (holds("dinput8.dll"))
                last = InstallZip(FileZip("REFramework-from_ModSuite", "REFramework", "", GameFiles(whole, engine, path => path.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase)), ""), sevenZip, engine, null, out plan);
            foreach (string id in new[] { CoreId, LoaderId })
            {
                bool loader = id == LoaderId;
                bool ticked = composition.Layers.Any(c => String.Equals(c.Id, id, StringComparison.OrdinalIgnoreCase));
                string zip = ticked ? ToolZip(p, id, sevenZip) : loader ? (whole == null ? null : WholeToolZip(p, whole, id, engine)) : holds(LoaderFlags.CorePlugin) ? WholeToolZip(p, whole, id, engine) : null;
                if (zip == null) continue;
                ReplaceMod old = loader ? null : engine.LoadState().Mods.FirstOrDefault(m => m.Enabled && !m.PresetLayer && ReplaceEngine.IsPlainNativeCore(m.Files.Select(f => f.Path)));   // Slotsloader's own is found by the install
                last = InstallZip(zip, sevenZip, engine, old == null ? null : old.Id, out plan);
                Program.LogLine("Mod Suite: " + last.Name + " installed as an entry of its own from " + Path.GetFileName(zip) + ".");
                if (loader) UnownedSlotsFlag.Ensure(engine.GameRoot);
                if (ticked) done.Add(loader ? "Slotsloader" : "Native Core");
            }
            if (!composition.Layers.Any(c => IsFeature(c) && c.RootAssets.Count > 0))
            {
                WriteOffline(engine.GameRoot, WantsOffline(composition));
                return last;
            }
            // The whole-zip entry is Slotsloader's own now: the features get a new one.
            if (!String.IsNullOrEmpty(replaceId) && ((whole != null && whole.Id == replaceId) || engine.LoadState().Find(replaceId) == null)) { replaceId = null; keepPlace = false; }
            try { return ReplacePlanner.PrepareAndInstall(Composer.Plan(p, composition.Layers.Select(c => c.Id).Where(id => !IsTool(id)).ToList(), true), sevenZip, engine, name, false, replaceId, keepPlace, out plan); }
            catch (Exception ex)
            {
                if (done.Count == 0 || !(ex is IOException || ex is UnauthorizedAccessException) || ex is SourceChangedException) throw;
                throw new IOException(String.Format(done.Count == 2 ? "Slotsloader and Native Core are installed, but the features are not: {0}" : done[0] == "Slotsloader" ? "Slotsloader is installed, but the features are not: {0}" : "Native Core is installed, but the features are not: {0}", ex.Message), ex);
            }
        }
        [ThreadStatic] internal static bool Unsplit;     // the zip is read as the one option it was up to Manager 1.6 (SourceRelink: such an entry's moved zip)
        [ThreadStatic] internal static bool Splitting;   // a tool goes in from this suite: the planner's word on a lone Slotsloader (TakesWhole) is not for it
        private static ReplaceMod InstallZip(string zip, string sevenZip, ReplaceEngine engine, string replaceId, out ReplacePlan plan)
        {
            bool before = Splitting; Splitting = true;
            try { return InstallZipCore(zip, sevenZip, engine, replaceId, out plan); } finally { Splitting = before; }
        }
        // Slotsloader on its own takes the place of the entry that has one: with an all-in-one entry of a Manager up to 1.6, everything else in it goes.
        internal static string TakesWhole(ReplaceState state, IEnumerable<string> paths)
        {
            if (Splitting || Whole(state) == null || !paths.Any(x => Norm(x).Equals(LoaderCostumePak.PluginPath, StringComparison.OrdinalIgnoreCase))) return null;
            return "Your Slotsloader is part of the SF6 Mod Suite's entry. This takes the place of all of it: its features, Native Core and REFramework go. Install the suite's zip once more first: its parts then get entries of their own.";
        }
        private static ReplaceMod InstallZipCore(string zip, string sevenZip, ReplaceEngine engine, string replaceId, out ReplacePlan plan)
        {
            ModPackage package = PackageReader.Load(zip, sevenZip);
            CompositionPlan composition = Composer.Plan(package, Composer.DefaultSelection(package, true), true);
            if (!composition.CanInstall) throw new IOException(String.Join(" ", composition.Errors));
            return ReplacePlanner.PrepareAndInstall(composition, sevenZip, engine, package.Name, false, replaceId, replaceId != null, out plan);
        }
        // Data\downloads\SF6_SlotsLoader_v1.48.0-ModSuite_1.79.0.zip: the suite's files of that package with its own modinfo.ini, as in
        // the package Wael publishes apart. The entry then has a source of its own, whatever happens to the suite's zip.
        internal static string ToolZip(ModPackage p, string id, string sevenZip)
        {
            bool loader = String.Equals(id, LoaderId, StringComparison.OrdinalIgnoreCase);
            ModComponent part = p.Suite.All.First(c => String.Equals(c.Id, id, StringComparison.OrdinalIgnoreCase));
            var files = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            using (var reader = new SourceReader(p.SourcePath, sevenZip))
            {
                List<NativeAsset> wanted = part.RootAssets.Where(a => !Skipped(a.DestinationPath, loader)).ToList();
                if (wanted.Any(a => !reader.Entries.ContainsKey(a.EntryPath) || reader.Entries[a.EntryPath].Size != a.Size)) throw new SourceChangedException();
                Dictionary<string, byte[]> read = reader.ReadManyBytes(wanted.Select(a => reader.Entries[a.EntryPath]), 64 * 1024 * 1024);
                foreach (NativeAsset a in wanted) files[Norm(a.DestinationPath)] = read[a.EntryPath];
            }
            return ToolFile(loader, part.Version, p.Suite.Version, files, p.Suite.Contract);
        }
        private static string WholeToolZip(ModPackage p, ReplaceMod whole, string id, ReplaceEngine engine)
        {
            bool loader = id == LoaderId; string v, info = InstalledLoader.Modinfo(whole.SourcePath);
            string version = DllVersion(engine.GamePath(loader ? LoaderCostumePak.PluginPath : LoaderFlags.CorePlugin)) ?? (PartVersions(info).TryGetValue(loader ? LoaderPackage : CorePackage, out v) ? v : "");   // the file the game has says it best
            Match suite = Regex.Match(info ?? "", @"^\s*version\s*=\s*(\S+)", RegexOptions.Multiline | RegexOptions.IgnoreCase), contract = Regex.Match(info ?? "", @"^\s*SlotsloaderContract\s*=\s*(\d+)", RegexOptions.Multiline | RegexOptions.IgnoreCase);
            return ToolFile(loader, version, suite.Success ? suite.Groups[1].Value : "", GameFiles(whole, engine, path => In(path, loader ? LoaderFiles : CoreFiles) && !Skipped(path, loader)), contract.Success ? contract.Groups[1].Value : p.Suite.Contract);
        }
        private static bool Skipped(string path, bool loader) { return loader ? ReplaceEngine.SkippedLoaderFile(path) : ReplaceEngine.SkippedCoreFile(path); }
        private static Dictionary<string, byte[]> GameFiles(ReplaceMod mod, ReplaceEngine engine, Func<string, bool> wanted)
        {
            return mod.Files.Select(f => Norm(f.Path)).Where(wanted).Distinct(StringComparer.OrdinalIgnoreCase).Where(f => File.Exists(engine.GamePath(f))).ToDictionary(f => f, f => File.ReadAllBytes(engine.GamePath(f)), StringComparer.OrdinalIgnoreCase);
        }
        private static string ToolFile(bool loader, string version, string suite, Dictionary<string, byte[]> files, string contract)
        {
            return FileZip((loader ? "SF6_SlotsLoader" : "SF6_NativeCore") + (version.Length == 0 ? "" : "_v" + version) + "-ModSuite" + (suite.Length == 0 ? "" : "_" + Regex.Replace(suite, @"[^\w.\-]", "")), loader ? LoaderPackage : CorePackage, version, files, loader ? contract : "");
        }
        private static string NotShown(string text) { return text; }   // a file's text, not the window's: tools\lang\extract_strings.py leaves it out
        // The same files give the same zip, so installing them again finds the one already there.
        private static string FileZip(string name, string title, string version, Dictionary<string, byte[]> files, string contract)
        {
            string ini = NotShown("name=" + title + "\r\n" + (version.Length == 0 ? "" : "version=" + version + "\r\n") + "description=From the SF6 Mod Suite.\r\nauthor=" + (title == "REFramework" ? "praydog" : "Wael") + "\r\n" + (contract.Length == 0 ? "" : "SlotsloaderContract=" + contract + "\r\n"));
            byte[] bytes;
            using (var memory = new MemoryStream())
            {
                using (var zip = new ZipArchive(memory, ZipArchiveMode.Create, true))
                    foreach (var f in new[] { new KeyValuePair<string, byte[]>("modinfo.ini", Encoding.UTF8.GetBytes(ini)) }.Concat(files.OrderBy(x => x.Key, StringComparer.OrdinalIgnoreCase)))
                    {
                        ZipArchiveEntry e = zip.CreateEntry(f.Key.Replace('\\', '/'), CompressionLevel.Optimal);
                        e.LastWriteTime = new DateTimeOffset(2020, 1, 1, 0, 0, 0, TimeSpan.Zero);
                        using (Stream s = e.Open()) s.Write(f.Value, 0, f.Value.Length);
                    }
                bytes = memory.ToArray();
            }
            string dir = LoaderRelease.DownloadDir;
            Directory.CreateDirectory(dir);
            for (int n = 1; ; n++)
            {
                string path = Path.Combine(dir, name + (n == 1 ? "" : "-" + n) + ".zip");
                if (File.Exists(path) && new FileInfo(path).Length == bytes.Length && File.ReadAllBytes(path).SequenceEqual(bytes)) return path;
                if (File.Exists(path)) continue;   // another build of the same version: an entry may still use it
                DurableFile.Write(path, bytes);
                return path;
            }
        }

        // ---- Offline only: the suite's own Disable Online (reframework\data\sf6core\online.json), which every plugin of the suite asks
        // before it sends anything. The game's Options have the same row, so the file is the truth: it is read when the mod opens and
        // written once by an install, never kept in step afterwards.
        internal static bool OfflineOn(string gameRoot) { return !String.IsNullOrEmpty(gameRoot) && LoaderFlags.Read(Path.Combine(gameRoot, OnlineJson), OnlineKey) == true; }
        // Only a box the player changed counts: one that is as it was when the mod was opened leaves the file alone, whatever the game
        // has by now. Null: leave it (also when the options were chosen without seeing how it stands).
        internal static bool? WantsOffline(CompositionPlan composition)
        {
            bool? was = composition == null || composition.Package.Suite == null ? null : composition.Package.Suite.Offline;
            if (was == null) return null;
            bool ticked = composition.Layers.Any(c => IsOffline(c.Id));
            return ticked == was.Value ? (bool?)null : ticked;
        }
        internal static void WriteOffline(string gameRoot, bool? on)
        {
            if (on == null || on.Value == OfflineOn(gameRoot)) return;
            string path = Path.Combine(gameRoot, OnlineJson);
            string next = LoaderFlags.WithKeys(File.Exists(path) ? File.ReadAllText(path, Encoding.UTF8) : null, new[] { new KeyValuePair<string, bool>(OnlineKey, on.Value) });
            if (next == null) next = "{\n  \"" + OnlineKey + "\": " + (on.Value ? "true" : "false") + "\n}\n";   // not a settings object: the plugins read it as online
            WriteText(path, next, new UTF8Encoding(false));
        }

        // ---- The switches of the features (Feature.Switches)
        // Kept as the entry's options say, where Slotsloader's settings are (LoaderFlags.Apply): only these keys, and only while the
        // entry is on. The plugins write settings of their own into the same files, so everything else in them stays. Once the entry
        // is off or gone its keys go again; Data\mod-suite-switches.txt says there are some, so a file a player made for a copy
        // installed by hand is never touched.
        internal const string SwitchesMarker = "mod-suite-switches.txt";
        internal static bool ApplySwitches(string gameRoot, string dataDir, ReplaceState state)
        {
            ReplaceMod mod = state == null ? null : state.Mods.FirstOrDefault(m => m.Enabled && IsRecord(m));
            string marker = Path.Combine(dataDir, SwitchesMarker);
            if (mod == null && !File.Exists(marker)) return false;
            if (mod != null && !File.Exists(marker)) DurableFile.Write(marker, Encoding.UTF8.GetBytes(NotShown("The Manager set switches of the SF6 Mod Suite in the game folder.\r\n")));
            bool changed = false;
            foreach (var file in AllFeatures.Where(f => f.Switches.Length > 0).GroupBy(f => f.SwitchFile))
            {
                var keys = new List<KeyValuePair<string, bool?>>();
                foreach (Feature f in file)
                {
                    Feature owner = Features.First(x => x.Parts.Contains(f));
                    bool there = mod != null && Has(mod, Plugins + owner.Plugin);
                    foreach (string key in f.Switches) keys.Add(new KeyValuePair<string, bool?>(key, there ? (bool?)mod.SelectedIds.Contains(Prefix + f.Id, StringComparer.OrdinalIgnoreCase) : null));
                }
                changed |= SetSwitches(Path.Combine(gameRoot, file.Key), gameRoot, keys);
            }
            if (mod == null) File.Delete(marker);
            return changed;
        }
        private static readonly Encoding Bytes = Encoding.GetEncoding(28591);   // an .ini's other lines come back byte for byte
        private static bool SetSwitches(string path, string gameRoot, List<KeyValuePair<string, bool?>> keys)
        {
            bool json = path.EndsWith(".json", StringComparison.OrdinalIgnoreCase);
            Encoding encoding = json ? new UTF8Encoding(false) : Bytes;
            string text = File.Exists(path) ? File.ReadAllText(path, encoding) : null;
            string next = json ? WithJsonSwitches(text, keys) : WithIniSwitches(text, keys);
            if (next == null || next == (text ?? "")) return false;
            if (next.Trim().Length > 0 && !Regex.IsMatch(next, @"^\s*\{\s*\}\s*$")) { WriteText(path, next, encoding); return true; }
            Safety.NoReparseChain(path);
            File.Delete(path);
            for (string dir = Path.GetDirectoryName(path); dir != null && dir.Length > gameRoot.Length && Directory.Exists(dir) && !Directory.EnumerateFileSystemEntries(dir).Any(); dir = Path.GetDirectoryName(dir)) Directory.Delete(dir);
            return true;
        }
        private static void WriteText(string path, string text, Encoding encoding)
        {
            Safety.NoReparseChain(path);
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            DurableFile.Write(path, encoding.GetBytes(text));
        }
        // The plugins take a missing key as on, so a key is added only to turn something off. True: on, false: off, null: no key.
        internal static string WithIniSwitches(string text, IEnumerable<KeyValuePair<string, bool?>> keys)
        {
            string t = text ?? "";
            foreach (var k in keys)
            {
                string line = @"^[ \t]*" + Regex.Escape(k.Key) + @"[ \t]*=[ \t]*([01])(?=[ \t]*(?:[;#][^\r\n]*)?\r?$)";
                if (k.Value == null) { t = Regex.Replace(t, line + @"[^\n]*\n?", "", RegexOptions.Multiline | RegexOptions.IgnoreCase); continue; }
                string value = k.Value.Value ? "1" : "0"; bool found = false;
                t = Regex.Replace(t, line, m => { found = true; return m.Value.Substring(0, m.Length - 1) + value; }, RegexOptions.Multiline | RegexOptions.IgnoreCase);
                if (!found && !k.Value.Value) t += (t.Length == 0 || t.EndsWith("\n", StringComparison.Ordinal) ? "" : "\r\n") + k.Key + "=0\r\n";
            }
            return t;
        }
        internal static string WithJsonSwitches(string text, List<KeyValuePair<string, bool?>> keys)
        {
            string t = LoaderFlags.WithoutKeys(text, keys.Where(k => k.Value == null).Select(k => k.Key));
            var set = keys.Where(k => k.Value == false || (k.Value == true && JsonOff(t, k.Key))).Select(k => new KeyValuePair<string, bool>(k.Key, k.Value.Value)).ToList();
            return set.Count == 0 ? t : LoaderFlags.WithKeys(t, set);
        }
        private static bool JsonOff(string text, string key) { return Regex.IsMatch(text ?? "", "\"" + Regex.Escape(key) + "\"\\s*:\\s*false\\b"); }
        private static bool SwitchedOff(string gameRoot, Feature f)
        {
            if (f == null || f.Switches.Length == 0 || String.IsNullOrEmpty(gameRoot)) return false;
            string path = Path.Combine(gameRoot, f.SwitchFile);
            try
            {
                if (!File.Exists(path)) return false;
                if (path.EndsWith(".json", StringComparison.OrdinalIgnoreCase)) return f.Switches.All(k => LoaderFlags.Read(path, k) == false);
                string text = File.ReadAllText(path, Bytes);
                return f.Switches.All(k => Regex.IsMatch(text, @"^[ \t]*" + Regex.Escape(k) + @"[ \t]*=[ \t]*0[ \t]*(?:[;#][^\r\n]*)?\r?$", RegexOptions.Multiline | RegexOptions.IgnoreCase));
            }
            catch (Exception ex) { if (ex is IOException || ex is UnauthorizedAccessException) return false; throw; }
        }
    }
}
