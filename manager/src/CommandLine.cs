using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;

namespace SlotsInstaller
{
    internal sealed class ModCheckReport
    {
        public string Format = "sf6-installer-check-v1";
        public string Source, Character, Scope = "Selected loose-native composition and byte integrity; not an in-game rendering test.";
        public bool CanInstall, IntegrityVerified;
        public int FileCount;
        public long TotalBytes;
        public List<string> SelectedIds = new List<string>();
        public List<string> Errors = new List<string>(), Warnings = new List<string>();
        public List<OptionSummary> Options = new List<OptionSummary>();
        public List<CheckedFile> Files = new List<CheckedFile>();
        public List<FileOverride> Overrides = new List<FileOverride>();
        public NativeCheckResult NativeLoader;
    }
    internal sealed class OptionSummary
    {
        public string Id, Name, ParentId;
        public bool Category, MainFiles, DefaultSelected;
        public int Files;
    }
    internal sealed class CheckedFile { public string Path, ComponentId, Sha256; public long Bytes; }

    // Console and GUI command dispatch share the same backend; no Form is created here.
    internal static class CommandLine
    {
        internal static bool Handles(string command)
        {
            return new[] { "--help", "-h", "help", "--list-options", "list-options", "--test-mod", "test-mod", "--test-loader", "test-loader" }.Contains(command) || ExtraCommands.Contains((command ?? "").TrimStart('-')) || ReplaceCommandLine.Commands.Contains((command ?? "").TrimStart('-'));
        }
        // 7 Dec 2026 (the user: "patch the CLI so it can install extra outfits"): the window's Extra outfit install,
        // list and uninstall, for testing without the window. install-extra runs every test-mod check first.
        internal static readonly string[] ExtraCommands = { "install-extra", "list-extras", "uninstall-extra", "material-update", "linked-outfits" };
        internal sealed class Options
        {
            internal string Command, Source, JsonFile, SelectionFile, Character, Loader, GameRoot, Sandbox, Name, Game, Out;
            internal string SevenZip = "";   // 1.0.11: empty = SevenZipTool finds one
            internal List<string> Selected = new List<string>();
            internal bool HasSelection;
        }
        internal static int Run(string[] args)
        {
            if (args.Length > 0 && ReplaceCommandLine.Commands.Contains(args[0].TrimStart('-'))) return ReplaceCommandLine.Run(args);
            if (args.Length > 0 && (args[0].TrimStart('-') == "list-extras" || args[0].TrimStart('-') == "uninstall-extra")) return ExtraOutfits(args);
            if (args.Length > 0 && args[0].TrimStart('-') == "linked-outfits") return OutfitLinksCommandLine.Run(args);   // 25 Dec 2026
            Options options = null;
            var report = new ModCheckReport();
            string installed = null;
            try
            {
                options = Parse(args);
                if (options.Command == "help") { Help(); return 0; }
                report.Source = options.Source;
                ValidateReportPath(options);
                using (var cancellation = new CancellationTokenSource())
                {
                    ConsoleCancelEventHandler cancel = delegate(object sender, ConsoleCancelEventArgs e) { e.Cancel = true; cancellation.Cancel(); };
                    Console.CancelKeyPress += cancel;
                    try
                    {
                        using (OperationContext.Begin(cancellation.Token, null))
                        using (var reader = new SourceReader(options.Source, options.SevenZip))
                        {
                            ModPackage package = PackageReader.Load(options.Source, reader, false);
                            if (package.Suite != null && File.Exists(Path.Combine(AppConfig.DataDir, "settings.json"))) package = ModSuite.Offer(package, AppConfig.Load());   // 25 Dec 2026: the boxes the window shows for this game
                            var defaults = Composer.DefaultSelection(package, package.Suite != null);
                            report.Character = options.Character ?? package.Character;
                            report.Options = package.Components.Select(c => new OptionSummary { Id = c.Id, Name = c.Name, ParentId = c.ParentId, Category = c.IsDummy, MainFiles = Composer.IsBase(c), DefaultSelected = defaults.Contains(c.Id, StringComparer.OrdinalIgnoreCase), Files = c.Assets.Count }).ToList();
                            if (options.Command == "list-options") { report.Warnings.AddRange(package.Warnings); Write(report, options); return 0; }
                            // material-update composes as Replace original does, and an outfit's rules (one fighter, a mesh) are notes.
                            bool materials = options.Command == "material-update";
                            var selected = ReadSelection(options, materials ? Composer.DefaultSelection(package, true) : defaults);
                            CompositionPlan plan = Composer.Plan(package, selected, materials);
                            // 1.8: as the window: the files say whose they are; of a mod for several fighters --character takes that
                            // one's, and without it install-extra puts one outfit in for each (FighterSplit.cs).
                            List<string> fighters = materials ? new List<string>() : FighterSplit.Codes(plan);
                            bool everyFighter = fighters.Count > 1 && options.Character == null && options.Command != "test-loader";
                            if (options.Character != null) plan = materials ? plan : FighterSplit.For(plan, FighterSplit.CodeOf(options.Character));
                            else if (fighters.Count == 1) report.Character = Characters.ByCode[fighters[0]];
                            else if (everyFighter) report.Character = String.Join(", ", fighters.Select(c => Characters.ByCode[c]));
                            report.SelectedIds = plan.Layers.Select(c => c.Id).ToList();
                            // 19 Dec 2026 (review): a stage mod's "no outfit" advice names Extra stage, as the window does.
                            if (!materials && plan.Errors.Contains(Composer.NoOutfitHint) && StageMods.Detect(package, null, null) != null)
                                plan.Errors[plan.Errors.IndexOf(Composer.NoOutfitHint)] = "A stage mod, not an outfit: install it with Extra stage or Replace original.";
                            (materials ? report.Warnings : report.Errors).AddRange(plan.Errors); report.Warnings.AddRange(plan.Warnings);
                            if (!materials) report.Warnings.AddRange(FitCheck.Notes(plan, options.SevenZip, options.GameRoot ?? options.Game ?? (File.Exists(Path.Combine(AppConfig.DataDir, "settings.json")) ? AppConfig.Load().GameRoot : null)));
                            report.Overrides = plan.Overrides; report.FileCount = plan.Files.Count; report.TotalBytes = plan.TotalBytes;
                            if (!materials && !everyFighter) ValidateCharacter(plan, fighters.Count > 1 && options.Character == null ? null : report.Character, report.Errors);
                            report.CanInstall = (plan.CanInstall || (materials && plan.Files.Count > 0)) && report.Errors.Count == 0;
                            Dictionary<string, string> hashes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                            if (report.CanInstall)
                            {
                                hashes = reader.VerifyFiles(plan.Files.Values);
                                report.IntegrityVerified = true;
                                if (options.Command == "test-loader") report.NativeLoader = NativeModCheck.Run(plan, report.Character, options.SevenZip, options.Loader, options.GameRoot, options.Sandbox);
                                if (options.Command == "install-extra") installed = everyFighter ? InstallExtras(plan, options, package) : InstallExtra(plan, report.Character, options, package);
                                if (options.Command == "material-update") installed = MaterialReport(plan, options, reader);
                            }
                            report.Files = plan.Files.OrderBy(f => f.Key, StringComparer.OrdinalIgnoreCase).Select(f => new CheckedFile { Path = f.Key, Bytes = f.Value.Asset.Size, ComponentId = f.Value.Component.Id, Sha256 = hashes.ContainsKey(f.Key) ? hashes[f.Key] : null }).ToList();
                            if (report.NativeLoader != null && !report.NativeLoader.Accepted) { report.CanInstall=false; report.Errors.Add("The native loader did not accept every detected outfit. Inspect the retained loader report and log."); }
                        }
                    }
                    finally { Console.CancelKeyPress -= cancel; }
                }
                Write(report, options);
                TextWriter result = options.JsonFile == "-" ? Console.Error : Console.Out;   // --json -: stdout stays JSON
                if (installed != null) result.WriteLine(installed);
                else if (options.Command == "install-extra") result.WriteLine("Not installed: the checks above failed. No game file was changed.");
                else if (options.Command == "material-update") result.WriteLine("Material files not checked: the checks above failed.");
                return report.Errors.Count == 0 ? 0 : 1;
            }
            catch (OperationCanceledException) { report.CanInstall=false; report.Errors.Add("Cancelled. No installed game outfit was changed."); WriteFailure(report, options); return 130; }
            catch (Exception ex) { report.CanInstall = false; report.Errors.Add(ex.Message); WriteFailure(report, options); return options == null ? 2 : 1; }
        }
        private static Options Parse(string[] args)
        {
            if (args.Length == 0) return new Options { Command = "help" };
            string command = args[0].TrimStart('-');
            if (command == "h" || command == "help") return new Options { Command = "help" };
            if (!new[] { "list-options", "test-mod", "test-loader", "install-extra", "material-update" }.Contains(command)) throw new ArgumentException("Unknown command. Run Slotsloader CLI.exe --help.");
            if (args.Length < 2 || args[1].StartsWith("--")) throw new ArgumentException(command + " requires an archive or extracted mod folder.");
            var result = new Options { Command = command, Source = Path.GetFullPath(args[1]) };
            for (int i = 2; i < args.Length; i++)
            {
                string key = args[i];
                if (i + 1 >= args.Length) throw new ArgumentException("Missing value for " + key);
                string value = args[++i];
                switch (key)
                {
                    case "--select": result.HasSelection = true; result.Selected.Add(value); break;
                    case "--selection": result.HasSelection = true; result.SelectionFile = Path.GetFullPath(value); break;
                    case "--sevenzip": result.SevenZip = Path.GetFullPath(value); break;
                    case "--json": result.JsonFile = value == "-" ? value : Path.GetFullPath(value); break;
                    case "--character": result.Character = ResolveCharacter(value); break;
                    case "--loader": result.Loader = Path.GetFullPath(value); break;
                    case "--game-root": result.GameRoot = Path.GetFullPath(value); break;
                    case "--sandbox": result.Sandbox = Path.GetFullPath(value); break;
                    case "--name": if (command != "install-extra") throw new ArgumentException("--name goes with install-extra."); result.Name = value; break;
                    case "--out": if (command != "material-update") throw new ArgumentException("--out goes with material-update."); result.Out = Path.GetFullPath(value); break;
                    case "--game": if (command != "install-extra" && command != "material-update") throw new ArgumentException("--game goes with install-extra or material-update."); result.Game = Path.GetFullPath(value); break;
                    default: throw new ArgumentException("Unknown option: " + key);
                }
            }
            if (result.SelectionFile != null && result.Selected.Count > 0) throw new ArgumentException("Use either --selection or repeated --select options.");
            if (command == "test-loader" && (result.Loader == null || result.GameRoot == null || result.Sandbox == null)) throw new ArgumentException("test-loader requires --loader, --game-root and a NEW --sandbox directory.");
            return result;
        }
        private static AppConfig ExtraConfig(string game)
        {
            AppConfig config = File.Exists(Path.Combine(AppConfig.DataDir, "settings.json")) ? AppConfig.Load() : AppConfig.Detected();
            if (game != null) config.GameRoot = game;
            if (String.IsNullOrWhiteSpace(config.GameRoot) || !Directory.Exists(config.GameRoot)) throw new IOException("Game folder not found: " + (config.GameRoot ?? "(none set)") + ". Set it in the app or pass --game.");
            return config;
        }

        // The window's Install as Extra outfit (MainForm.InstallSlot): the same name for the same fighter is a switch to the new
        // build; an outfit not installed by the Manager, or a disabled one, is never replaced.
        private static string InstallExtra(CompositionPlan plan, string character, Options options, ModPackage package)
        {
            AppConfig config = ExtraConfig(options.Game);
            string root = config.CostumeRoot;
            string name = String.IsNullOrWhiteSpace(options.Name) ? PresetInstaller.CleanName(FighterSplit.OutfitName(package, character)) : options.Name.Trim();
            InstalledOutfit existing = Directory.Exists(root) ? Installer.ListInstalled(root).FirstOrDefault(o => String.Equals(o.Character, character, StringComparison.OrdinalIgnoreCase) && String.Equals(o.Name, name, StringComparison.OrdinalIgnoreCase)) : null;
            bool replace = false;
            if (existing != null)
            {
                if (!existing.Managed) throw new InvalidOperationException("An outfit not installed by the Manager already uses the name '" + name + "'. Choose another --name.");
                if (!existing.Enabled) throw new InvalidOperationException("A disabled outfit already uses the name '" + name + "'. Enable or uninstall it, or choose another --name.");
                replace = true;
            }
            string sevenZip = String.IsNullOrEmpty(options.SevenZip) ? config.SevenZipPath : options.SevenZip;
            InstallResult result = Installer.Install(plan, root, character, name, sevenZip, replace);
            return (replace ? "Replaced '" : "Installed '") + name + "' for " + character + " as an extra outfit (" + ReplacePlanner.N(result.FileCount, "file") + ", " + Utilities.FriendlyBytes(result.Bytes) + ") in " + result.Folder + ". Restart SF6 to see changes.";
        }

        // One outfit per fighter under the same name; one the Manager installed under it is switched, as InstallExtra does.
        private static string InstallExtras(CompositionPlan plan, Options options, ModPackage package)
        {
            AppConfig config = ExtraConfig(options.Game);
            string root = config.CostumeRoot, name = String.IsNullOrWhiteSpace(options.Name) ? PresetInstaller.CleanName(FighterSplit.OutfitName(package, null)) : options.Name.Trim();
            List<InstalledOutfit> there = Directory.Exists(root) ? Installer.ListInstalled(root).Where(o => String.Equals(o.Name, name, StringComparison.OrdinalIgnoreCase)).ToList() : new List<InstalledOutfit>();
            FightersResult result = FighterInstall.Install(plan, root, delegate(string character)
            {
                InstalledOutfit existing = there.FirstOrDefault(o => String.Equals(o.Character, character, StringComparison.OrdinalIgnoreCase));
                if (existing != null && (!existing.Managed || !existing.Enabled)) throw new IOException((existing.Managed ? "a disabled outfit" : "an outfit not installed by the Manager") + " already uses the name '" + name + "'.");
                return new FighterTarget { Name = name, Replace = existing != null };
            }, String.IsNullOrEmpty(options.SevenZip) ? config.SevenZipPath : options.SevenZip);
            return result.Text() + " as extra outfits named '" + name + "' (" + ReplacePlanner.N(result.FileCount, "file") + "). Restart SF6 to see changes.";
        }

        // 7 Dec 2026: what the outdated-material repair (MaterialUpdate.cs) does to a mod's material files, without installing.
        // With --out <NEW folder>, the repaired files are written there under their natives paths.
        private static string MaterialReport(CompositionPlan plan, Options options, SourceReader reader)
        {
            AppConfig config = ExtraConfig(options.Game);
            if (options.Out != null && (Directory.Exists(options.Out) || File.Exists(options.Out))) throw new IOException("--out must be a new folder.");
            if (options.Out != null && (NativeModCheck.IsWithin(options.Out, options.Source) || NativeModCheck.IsWithin(options.Out, config.GameRoot))) throw new IOException("Write --out outside the source mod and the game.");
            GamePaks paks = GamePaks.Load(config.GameRoot);
            GameReference reference = GameReference.Load(config.GameRoot, paks.Base, paks.Dlc);
            reference.ModPaths = plan.Files.Keys.ToList();
            int files = 0, changed = 0;
            var lines = new StringBuilder();
            foreach (var pair in plan.Files.OrderBy(p => p.Key, StringComparer.OrdinalIgnoreCase))
            {
                if (!MaterialUpdate.IsMaterial(pair.Key)) continue;
                files++;
                byte[] data = reader.ReadBytes(pair.Value.Asset.EntryPath, 256 * 1024 * 1024);
                List<FixResult> fixes = MaterialUpdate.Repair(ref data, reference, pair.Key, reference.ModPaths);
                foreach (FixResult fix in fixes) lines.AppendLine((fix.Changed ? "UPDATED " : "NOTE ") + pair.Key + ": " + fix.Message);
                if (!fixes.Any(x => x.Changed)) continue;
                changed++;
                if (options.Out != null)
                {
                    string target = Safety.Under(options.Out, pair.Key);
                    Directory.CreateDirectory(Path.GetDirectoryName(target));
                    File.WriteAllBytes(target, data);
                }
            }
            return lines.ToString() + ReplacePlanner.N(files, "material file") + " checked, " + changed + " updated for the current game" + (options.Out != null && changed > 0 ? " (written to " + options.Out + ")" : "") + ". Nothing was installed.";
        }

        private static int ExtraOutfits(string[] args)
        {
            string command = args[0].TrimStart('-'), target = null, character = null, game = null;
            try
            {
                int i = 1;
                if (command == "uninstall-extra" && args.Length > 1 && !args[1].StartsWith("--")) { target = args[1]; i = 2; }
                for (; i < args.Length; i++)
                {
                    string key = args[i];
                    if (i + 1 >= args.Length) throw new ArgumentException("Missing value for " + key);
                    string value = args[++i];
                    switch (key)
                    {
                        case "--character": character = ResolveCharacter(value); break;
                        case "--game": game = Path.GetFullPath(value); break;
                        default: throw new ArgumentException("Unknown option: " + key);
                    }
                }
                if (command == "uninstall-extra" && target == null) throw new ArgumentException("uninstall-extra requires the outfit name (see list-extras).");
            }
            catch (ArgumentException ex) { Console.Error.WriteLine(ex.Message); return 2; }
            try
            {
                using (OperationContext.Begin(CancellationToken.None, null))
                {
                    AppConfig config = ExtraConfig(game);
                    string root = config.CostumeRoot;
                    List<InstalledOutfit> rows = Directory.Exists(root) ? Installer.ListInstalled(root) : new List<InstalledOutfit>();
                    if (character != null) rows = rows.Where(o => String.Equals(o.Character, character, StringComparison.OrdinalIgnoreCase)).ToList();
                    if (command == "list-extras")
                    {
                        foreach (InstalledOutfit o in rows.OrderBy(o => o.Character, StringComparer.OrdinalIgnoreCase).ThenBy(o => o.Name, StringComparer.OrdinalIgnoreCase))
                            Console.WriteLine("{0}  {1}  [{2}, {3}]", o.Character, o.Name, o.Managed ? "Manager" : "manual", o.Enabled ? "on" : "off");
                        Console.WriteLine(ReplacePlanner.N(rows.Count, "extra outfit") + " in " + root + ".");
                        return 0;
                    }
                    List<InstalledOutfit> matches = rows.Where(o => String.Equals(o.Name, target, StringComparison.OrdinalIgnoreCase)).ToList();
                    if (matches.Count == 0) { Console.Error.WriteLine("No extra outfit named '" + target + "'" + (character != null ? " for " + character : "") + " (see list-extras)."); return 1; }
                    if (matches.Count > 1) { Console.Error.WriteLine("Several fighters have an outfit named '" + target + "': " + String.Join(", ", matches.Select(o => o.Character)) + ". Add --character."); return 1; }
                    InstalledOutfit outfit = matches[0];
                    if (!outfit.Managed) { Console.Error.WriteLine("'" + outfit.Name + "' was not installed by the Manager; remove it in the window."); return 1; }
                    OutfitSetStore.UninstallResult r = OutfitSetStore.UninstallOutfits(root, new List<InstalledOutfit> { outfit }, RecycleBin.Current);
                    Console.WriteLine("Uninstalled '" + outfit.Name + "' for " + outfit.Character + (r.Recycled > 0 ? " (it had no source, so it went to the Recycle Bin)" : "") + (r.Kept.Count > 0 ? ". Still installed: " + String.Join("; ", r.Kept) : "") + ". Restart SF6 to see changes.");
                    return r.Kept.Count > 0 ? 1 : 0;
                }
            }
            catch (Exception ex) { Console.Error.WriteLine("ERROR: " + ex.Message); return 1; }
        }

        private static List<string> ReadSelection(Options options, List<string> defaults)
        {
            if (options.SelectionFile == null) return options.HasSelection ? options.Selected : defaults;
            string json = File.ReadAllText(options.SelectionFile, Encoding.UTF8).TrimStart();
            List<string> selected;
            if (json.StartsWith("[")) selected = Json.Serializer().Deserialize<List<string>>(json);
            else
            {
                InstallManifest saved = Json.Serializer().Deserialize<InstallManifest>(json);
                if (saved != null && !String.IsNullOrEmpty(saved.SourcePath) && !Path.GetFullPath(saved.SourcePath).Equals(options.Source, StringComparison.OrdinalIgnoreCase)) throw new IOException("The saved selection belongs to a different source. Use a JSON array of option IDs for an intentional source change.");
                selected = saved == null ? null : saved.SelectedIds;
            }
            if (selected == null || selected.Any(id => id == null)) throw new IOException("Selection must be a JSON array of option IDs or a Slotsloader Manager outfit manifest (.slots-installer.json) with SelectedIds.");
            return selected;
        }
        private static string ResolveCharacter(string value)
        {
            string code = value.StartsWith("esf", StringComparison.OrdinalIgnoreCase) ? value.Substring(3) : value;
            string name; if (Characters.ByCode.TryGetValue(code, out name)) return name;
            name = Characters.Names.FirstOrDefault(n => n.Equals(value, StringComparison.OrdinalIgnoreCase));
            if (name == null) throw new ArgumentException("Unknown character: " + value);
            return name;
        }
        private static void ValidateCharacter(CompositionPlan plan, string character, List<string> errors)
        {
            if (String.IsNullOrWhiteSpace(character)) { errors.Add("Character is ambiguous or unknown. Choose --character; assets are never retargeted."); return; }
            string expected = Characters.ByCode.First(p => p.Value == character).Key;
            // 28 Dec 2026 (the user, of itsB00's swaps): by the fighter's folder; a file's own name counts only outside those folders. A swap keeps
            // the names of the fighter its files came from (esf016/008/01/esf009_004_01_clotha_albd) and was refused for them.
            var codes = plan.Files.Keys.SelectMany(p => { var folders = System.Text.RegularExpressions.Regex.Matches(p, @"/esf/esf(\d{3})/", System.Text.RegularExpressions.RegexOptions.IgnoreCase); return (folders.Count > 0 ? folders : System.Text.RegularExpressions.Regex.Matches(p, @"/esf(\d{3})_", System.Text.RegularExpressions.RegexOptions.IgnoreCase)).Cast<System.Text.RegularExpressions.Match>().Select(m => m.Groups[1].Value); }).Distinct().ToList();
            if (codes.Any(c => c != expected)) errors.Add("Selected native files contain another character: " + String.Join(", ", codes.Select(c => "esf" + c)) + ".");
        }
        private static void ValidateReportPath(Options options)
        {
            if (options.JsonFile == null || options.JsonFile == "-") return;
            string path = options.JsonFile;
            if (File.Exists(path) || Directory.Exists(path)) throw new IOException("Report already exists; choose a new --json path.");
            if (NativeModCheck.IsWithin(path, options.Source) || (options.GameRoot != null && NativeModCheck.IsWithin(path, options.GameRoot)) || (options.Game != null && NativeModCheck.IsWithin(path, options.Game))) throw new IOException("Write reports outside the source mod and installed game.");
            Safety.NoReparseChain(path);
        }
        private static void Write(ModCheckReport report, Options options)
        {
            if (options.JsonFile == "-") { Console.WriteLine(Json.Serializer().Serialize(report)); return; }
            if (options.JsonFile != null) { Directory.CreateDirectory(Path.GetDirectoryName(options.JsonFile)); Json.WriteNew(options.JsonFile, report); }
            if (options.Command == "list-options") foreach (OptionSummary option in report.Options) Console.WriteLine("{0}  {1}  [{2}]  {3} files", option.Category ? "group" : option.DefaultSelected ? "default" : "option", option.Name, option.Id, option.Files);
            else Console.WriteLine("{0}: {1} files, {2}; integrity {3}.", report.Errors.Count == 0 ? "PASS" : "FAIL", report.FileCount, Utilities.FriendlyBytes(report.TotalBytes), report.IntegrityVerified ? "verified" : "not verified");
            foreach (string error in report.Errors) Console.WriteLine("ERROR: " + error);
            foreach (string warning in report.Warnings) Console.WriteLine("NOTE: " + warning);
            if (report.NativeLoader != null) Console.WriteLine("Native loader: {0}; {1} outfits retained, {2} rejected. Evidence: {3}", report.NativeLoader.Accepted ? "accepted" : "check failed", report.NativeLoader.Kept, report.NativeLoader.Rejected, report.NativeLoader.Sandbox);
            if (options.Command != "list-options") Console.WriteLine(report.Scope);
            if (options.JsonFile != null) Console.WriteLine("Report: " + options.JsonFile);
        }
        private static void WriteFailure(ModCheckReport report, Options options)
        {
            if (options == null) { foreach (string error in report.Errors) Console.Error.WriteLine(error); return; }
            // Never overwrite a report when validation itself rejected an existing destination.
            if (options.JsonFile != null && options.JsonFile != "-" && (File.Exists(options.JsonFile) || Directory.Exists(options.JsonFile))) options.JsonFile = null;
            try { ValidateReportPath(options); Write(report, options); }
            catch { foreach (string error in report.Errors) Console.Error.WriteLine(error); }
        }
        private static void Help()
        {
            Console.WriteLine("Slotsloader CLI (Slotsloader Manager). Works without the app window and without starting the game.");
            Console.WriteLine("  list-options <mod.zip|folder> [--json <new-report.json|->]");
            Console.WriteLine("  test-mod <source> [--select <id> ... | --selection <selection.json>] [--character <name|esfNNN>] [--json <new-report.json|->]");
            Console.WriteLine("  test-loader <source> [selection options] --loader <costume_loader.exe> --game-root <SF6 folder> --sandbox <NEW folder> [--json <new-report.json|->]");
            Console.WriteLine("Use --sevenzip <7z.exe> for RAR/7Z. Without selection options, only the normal default components are selected; incomplete bundles fail clearly.");
            Console.WriteLine("A selection JSON is an ordered array of IDs (the empty string is a valid root ID), or an installed .slots-installer.json manifest.");
            Console.WriteLine("test-mod verifies selected files and ZIP CRC without installing. test-loader copies the composition and loader metadata into a new sandbox; reads the original base PAK without writing it. DLC PAKs are omitted and reported.");
            Console.WriteLine("Exit codes: 0 passed, 1 validation failure, 2 invalid arguments, 130 cancelled. Passing does not prove rendered in-game compatibility.");
            Console.WriteLine("Extra outfits (the window's Install as Extra outfit):");
            Console.WriteLine("  install-extra <source> [selection options] [--character <name|esfNNN>] [--name <outfit name>] [--game <SF6 folder>] [--json <new-report.json|->]");
            Console.WriteLine("    Runs every test-mod check, then installs. The same name for the same fighter replaces that outfit, as in the window.");
            Console.WriteLine("  list-extras [--character <name>] [--game <SF6 folder>]");
            Console.WriteLine("  uninstall-extra <outfit name> [--character <name>] [--game <SF6 folder>]");
            Console.WriteLine("  material-update <source> [selection options] [--game <SF6 folder>] [--out <NEW folder>]");
            Console.WriteLine("    What the outdated-material repair (applied at every install) changes in the mod's material files; --out writes the repaired files.");
            ReplaceCommandLine.Help();
        }
    }

    internal static class CommandLineProgram
    {
        [STAThread] private static int Main(string[] args)
        {
            Program.Headless = true; int code = 1;
            try
            {
                if (args.Length == 2 && args[0] == "--linux-runtime-probe") { code = LinuxPlatform.RuntimeProbe(args[1]); return code; }
#if CHECKS
                if (args.Length == 2 && args[0] == "--linux-check") { code = LinuxPlatformChecks.Run(args[1]); return code; }
#endif
                // A diagnostic child of the fixture runner shares its authenticated helper,
                // but must never end or renew the owning application's session.
                if (LinuxPlatform.IsLinux && args.Length == 1 && args[0] == "replace-status" && Environment.GetEnvironmentVariable("SLOTSLOADER_LINUX_READONLY_CHILD") == "1") LinuxPlatform.Status();
                else LinuxPlatform.Initialize();
                if (LinuxPlatform.IsLinux) RecycleBin.Current = new LinuxRecycleBin();
                code = CommandLine.Run(args); return code;
            }
            catch (Exception ex) { Console.Error.WriteLine(ex.Message); return 1; }
            finally { Environment.ExitCode = code; LinuxPlatform.Shutdown(code); }
        }
    }
}
