using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: a mod for several fighters as extra outfits (FighterSplit.cs, MainFormFighters.cs): in the window, the queue, the CLI, a
    // recipe and as added parts; the archive is unpacked once; the windows that remember their size.
    internal static partial class SlotChecks
    {
        private const string Boots = "Ashley Boots", ForJuri = "Juri boots", ForCammy = "Cammy boots", ForBoth = "Laces for both";
        private static string BodyOf(string code) { return "natives/stm/product/model/esf/esf" + code + "/005/01/esf" + code + "_005_01"; }
        private static void PutBoots(string mod)
        {
            foreach (string name in new[] { ForJuri, ForCammy })
            {
                string code = name == ForJuri ? "016" : "009";
                Put(mod, name + "/modinfo.ini", "name=" + name + "\r\nnameasbundle=" + Boots + "\r\n");
                Put(mod, name + "/" + BodyOf(code) + ".mesh.230110883", "body " + code);
                Put(mod, name + "/" + BodyOf(code) + ".mdf2.40", "material " + code);
                Put(mod, name + "/natives/stm/custom/boots/boots_albd.tex.241101895", "boots");   // the same texture for both
            }
            Put(mod, ForBoth + "/modinfo.ini", "name=" + ForBoth + "\r\nnameasbundle=" + Boots + "\r\n");
            foreach (string code in new[] { "016", "009" }) Put(mod, ForBoth + "/natives/stm/product/model/esf/esf" + code + "/005/01/esf" + code + "_005_01_laces_albd.tex.241101895", "laces " + code);
        }
        private static List<string> FilesOf(string folder)
        {
            return Directory.GetFiles(folder, "*", SearchOption.AllDirectories).Select(f => f.Substring(folder.Length + 1).Replace('\\', '/')).Where(f => f.StartsWith("natives/", StringComparison.OrdinalIgnoreCase)).ToList();
        }
        // The outfit holds this fighter's body and the shared texture, nothing of the other fighter's.
        private static void OnlyOf(string folder, string code, string other, bool laces)
        {
            List<string> files = Directory.Exists(folder) ? FilesOf(folder) : new List<string>();
            Require(files.Any(f => f.Contains("/esf" + code + "/005/01/") && f.EndsWith(".mesh.230110883")) && !files.Any(f => f.Contains("/esf" + other + "/")) && files.Any(f => f.EndsWith("boots_albd.tex.241101895"))
                && files.Any(f => f.Contains("_laces_")) == laces, folder + ": " + String.Join(", ", files));
        }
        private static string Target(MainForm form) { return Convert.ToString(Get<ComboBox>(form, "targetCharacter").SelectedItem); }

        private static void SeveralFighters(MainForm form, string mods, string game, string root)
        {
            string mod = Path.Combine(mods, Boots), costumes = Path.Combine(game, "reframework", "costume_mods"), juri = Path.Combine(costumes, "Juri", Boots), cammy = Path.Combine(costumes, "Cammy", Boots);
            PutBoots(mod);
            Call(form, "ShowPage", Get<Panel>(form, "libraryPage")); Call(form, "SetInstallMode", InstallModes.Slot, true);
            Call(form, "LoadPackage", new LibraryEntry { SourcePath = mod, Name = Boots }); WaitIdle(form);
            var target = Get<ComboBox>(form, "targetCharacter");
            foreach (string id in new[] { ForJuri, ForCammy }) Tick(form, id, true);
            Tick(form, ForBoth, false);
            Require(form.ForEveryFighter && Target(form) == "All 2 fighters", "both ticked: " + Target(form));
            // The name of the first fighter in the mod's name is no name for the others' outfits
            Func<string, string, string> named = delegate(string name, string fighter)
            {
                var p = new ModPackage { Name = name };
                foreach (string code in new[] { "013", "016", "009" }) { var c = new ModComponent { Id = code, Name = code }; c.Assets.Add(new NativeAsset { DestinationPath = "natives/stm/product/model/esf/esf" + code + "/001/01/a.mesh" }); p.Components.Add(c); }
                return FighterSplit.OutfitName(p, fighter);
            };
            Require(named("RE4R Ashley Graham Boot \"AKI\"", null) == "RE4R Ashley Graham Boot" && named("Juri - Ashley Boots", "Cammy") == "Ashley Boots" && named("Boots (A.K.I) v2", "Juri") == "Boots v2", "names: " + named("RE4R Ashley Graham Boot \"AKI\"", null) + " | " + named("Juri - Ashley Boots", "Cammy") + " | " + named("Boots (A.K.I) v2", "Juri"));
            Require(named("Juri - Ashley Boots", "Juri") == "Juri - Ashley Boots" && named("Juri and Cammy boots", null) == "Juri and Cammy boots" && named("Ryu boots", null) == "Ryu boots" && named("Juri", null) == "Juri", "names that stay");
            // One fighter's options alone: that fighter, without a click
            Tick(form, ForCammy, false);
            Require(Target(form) == "Juri", "Juri alone: " + Target(form));
            Tick(form, ForCammy, true); Tick(form, ForJuri, false);
            Require(Target(form) == "Cammy", "Cammy alone: " + Target(form));
            Tick(form, ForJuri, true); Tick(form, ForBoth, true);
            Require(form.ForEveryFighter, "both again: " + Target(form));
            Render(form, Path.Combine(root, "library-two-fighters.png"));
            Install(form);
            OnlyOf(juri, "016", "009", true); OnlyOf(cammy, "009", "016", true);
            List<InstalledOutfit> outfits = Installer.ListInstalled(costumes).Where(o => o.Name == Boots).ToList();
            Require(outfits.Count == 2 && outfits.All(o => o.Managed && o.Enabled) && outfits.Single(o => o.Character == "Juri").SelectedIds.Count == 2, "installed: " + String.Join("; ", outfits.Select(o => o.Character + " " + String.Join("+", o.SelectedIds))));
            // Opened again: both ticked and both updated in place
            Call(form, "LoadPackage", new LibraryEntry { SourcePath = mod, Name = Boots }); WaitIdle(form);
            Require(form.ForEveryFighter && Same(Ticks(form), ForJuri, ForCammy, ForBoth), "reopened: " + Target(form) + " / " + String.Join(",", Ticks(form)));
            Install(form);
            Require(Installer.ListInstalled(costumes).Count(o => o.Name.StartsWith(Boots, StringComparison.Ordinal)) == 2, "installing again made more outfits");
            // Cammy picked by hand: only her outfit, and the pick stays while her options are ticked
            target.SelectedItem = "Cammy"; Application.DoEvents(); WaitIdle(form); Tick(form, ForBoth, false);
            Require(Target(form) == "Cammy" && !form.ForEveryFighter, "picked by hand: " + Target(form));
            string stamp = File.ReadAllText(Path.Combine(juri, ".slots-installer.json")); Install(form);
            string second = Directory.GetDirectories(Path.Combine(costumes, "Cammy")).Single(d => Path.GetFileName(d) != Boots && Path.GetFileName(d).StartsWith(Boots, StringComparison.Ordinal));
            OnlyOf(second, "009", "016", false);
            Require(File.ReadAllText(Path.Combine(juri, ".slots-installer.json")) == stamp, "Juri's outfit changed with Cammy's");
            // The queue: an outfit for each, under the next free name
            Type contextType = typeof(MainForm).GetNestedType("BatchInstallContext", BindingFlags.NonPublic); object context = Activator.CreateInstance(contextType, true);
            contextType.GetField("Root", PrivateInstance).SetValue(context, costumes); contextType.GetField("SevenZip", PrivateInstance).SetValue(context, ""); contextType.GetField("Game", PrivateInstance).SetValue(context, game);
            foreach (string sources in new[] { "ExtraSources", "ReplacedSources" }) contextType.GetField(sources, PrivateInstance).SetValue(context, new HashSet<string>(StringComparer.OrdinalIgnoreCase));
            contextType.GetField("TakenNames", PrivateInstance).SetValue(context, Installer.ListInstalled(costumes).GroupBy(o => o.Character).ToDictionary(g => g.Key, g => new HashSet<string>(g.Select(o => o.Name), StringComparer.OrdinalIgnoreCase), StringComparer.OrdinalIgnoreCase));
            object[] args = { new LibraryEntry { SourcePath = mod, Name = Boots }, context, false, null, null };
            typeof(MainForm).GetMethod("InstallOne", PrivateInstance).Invoke(form, args);
            Require((string)args[3] == MainForm.BatchStates.Installed && ((string)args[4]).StartsWith("Installed for 2 fighters", StringComparison.Ordinal), "the queue: " + args[3] + " / " + args[4]);
        }

        private static void FighterPlans(string root)
        {
            string mod = Path.Combine(root, "plans", Boots), costumes = Path.Combine(root, "plans", "game", "reframework", "costume_mods"); PutBoots(mod); Directory.CreateDirectory(costumes);
            File.WriteAllText(Path.Combine(root, "plans", "game", "StreetFighter6.exe"), "fixture");   // Linux writes to a game folder only with the game in it
            ModPackage package = PackageReader.Load(mod, "");
            CompositionPlan all = Composer.Plan(package, new[] { ForJuri, ForCammy, ForBoth });
            Require(all.CanInstall && FighterSplit.Codes(all).SequenceEqual(new[] { "009", "016" }), "the fighters of the ticks: " + String.Join(",", FighterSplit.Codes(all)) + " " + String.Join(" ", all.Errors));
            Require(FighterSplit.For(all, "016").Files.Keys.All(f => !f.Contains("/esf009/")) && FighterSplit.For(all, "016").Files.Count == 4 && FighterSplit.For(all, "001").Files.Count == all.Files.Count, "one fighter's files");
            // One that can't go in leaves the others installed and is named
            FightersResult some = FighterInstall.Install(all, costumes, delegate(string c) { if (c == "Cammy") throw new IOException("a disabled outfit already uses the name"); return new FighterTarget { Name = Boots }; }, "");
            Require(some.Installed.SequenceEqual(new[] { "Juri" }) && some.Text() == "Installed for 1 of 2 fighters · Cammy: a disabled outfit already uses the name", "one of two: " + some.Text());
            Require(!Directory.Exists(Path.Combine(costumes, "Cammy", Boots)), "Cammy's outfit was installed");
            // Naming one fighter for all the ticks takes only that one's files; a fighter the mod has nothing for is refused
            Installer.Install(all, costumes, "Cammy", "Alone", "", false); OnlyOf(Path.Combine(costumes, "Cammy", "Alone"), "009", "016", true);
            string wrong = null; try { Installer.Install(all, costumes, "Ryu", "Nobody", "", false); } catch (IOException ex) { wrong = ex.Message; }
            Require(wrong != null && wrong.Contains("not Ryu") && !Directory.Exists(Path.Combine(costumes, "Ryu")), "Ryu: " + wrong);
            // As parts on an outfit: this fighter's files, also after the outfit is put together again
            string plain = Path.Combine(root, "plans", "Plain"); Put(plain, "modinfo.ini", "name=Plain\r\n"); Put(plain, BodyOf("016") + ".mesh.230110883", "plain body");
            ModPackage plainMod = PackageReader.Load(plain, ""); CompositionPlan plainPlan = Composer.Plan(plainMod, Composer.DefaultSelection(plainMod, false));
            Installer.Install(plainPlan, costumes, "Juri", "Plain", "", false);
            Installer.AddToOutfit(Installer.ListInstalled(costumes).Single(o => o.Name == "Plain"), costumes, Installer.SelectionFiles(package, new[] { ForCammy, ForBoth }), "");
            string on = Path.Combine(costumes, "Juri", "Plain");
            Action<string> laced = when => { List<string> files = FilesOf(on); Require(files.Any(f => f.Contains("esf016_005_01_laces")) && !files.Any(f => f.Contains("/esf009/")), when + ": " + String.Join(", ", files)); };
            laced("added");
            Require(Installer.ListInstalled(costumes).Single(o => o.Name == "Plain").Parts.Single().Options.SequenceEqual(new[] { ForBoth }), "the added options");
            Installer.Install(plainPlan, costumes, "Juri", "Plain", "", true); laced("reinstalled");
            // A part that can't be read any more leaves the outfit's own file as it was
            string zip = Path.Combine(root, "plans", "Other body.zip"), body = "natives/stm/product/model/esf/esf016/005/01/esf016_005_01.mesh.230110883";
            using (var archive = System.IO.Compression.ZipFile.Open(zip, System.IO.Compression.ZipArchiveMode.Create)) using (var text = new StreamWriter(archive.CreateEntry(body, System.IO.Compression.CompressionLevel.NoCompression).Open())) text.Write("PARTBODY");
            ModPackage over = PackageReader.Load(zip, ""); string mesh = Path.Combine(costumes, "Juri", "Under", body.Replace('/', '\\'));
            Installer.Install(plainPlan, costumes, "Juri", "Under", "", false);
            Installer.AddToOutfit(Installer.ListInstalled(costumes).Single(o => o.Name == "Under"), costumes, Installer.SelectionFiles(over, over.Components.Select(c => c.Id)), "");
            Require(File.ReadAllText(mesh) == "PARTBODY", "the part's body");
            byte[] bytes = File.ReadAllBytes(zip); int at = System.Text.Encoding.ASCII.GetString(bytes).IndexOf("PARTBODY", StringComparison.Ordinal); bytes[at] ^= 1; File.WriteAllBytes(zip, bytes);
            InstallResult under = Installer.Install(plainPlan, costumes, "Juri", "Under", "", true);
            Require(under.PartsNote.Contains("removed ") && File.Exists(mesh) && File.ReadAllText(mesh) == "plain body", "a damaged part took the outfit's own file: " + under.PartsNote);
            // A recipe takes its fighter's options and files
            var draft = new RecipeDraft("Juri", "016", ""); string why = draft.AddLayer(mod, Boots, null);
            Require(why == null && draft.Layers.Single().Files.All(f => !f.Contains("/esf009/")) && !draft.Layers[0].SelectedIds.Contains(ForCammy) && draft.OtherFighters(package.Find(ForCammy)) && !draft.OtherFighters(package.Find(ForBoth)), "recipe: " + why);
            why = draft.ChangeLayer(draft.Layers[0], new[] { ForJuri, ForBoth }); Require(why == null, "recipe options: " + why);
            OutfitRecipes.Install(draft.ToRecipe("From a recipe"), costumes, "From a recipe", ""); OnlyOf(Path.Combine(costumes, "Juri", "From a recipe"), "016", "009", true);
            var ryu = new RecipeDraft("Ryu", "001", ""); why = ryu.AddLayer(mod, Boots, null); Require(why != null && why.Contains("not Ryu"), "a recipe for Ryu: " + why);
        }

        // A solid 7Z with both fighters: unpacked once, nothing left behind.
        private static void FighterArchive(string root)
        {
            const string sevenZip = @"C:\Program Files\7-Zip\7z.exe"; if (!File.Exists(sevenZip)) return;
            string mod = Path.Combine(root, "archive", Boots), archive = Path.Combine(root, "archive", "Boots.7z"), games = Path.Combine(root, "archive", "game"), costumes = Path.Combine(games, "reframework", "costume_mods"); PutBoots(mod); Directory.CreateDirectory(costumes);
            using (Process p = Process.Start(new ProcessStartInfo(sevenZip, "a -bd -ms=on \"" + archive + "\" \"" + mod + "\\*\"") { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true })) { p.StandardOutput.ReadToEnd(); p.WaitForExit(); Require(p.ExitCode == 0, "7-Zip"); }
            ModPackage package = PackageReader.Load(archive, sevenZip); CompositionPlan plan = Composer.Plan(package, new[] { ForJuri, ForCammy, ForBoth }); Require(plan.CanInstall, String.Join(" ", plan.Errors));
            int before = SharedExtraction.Runs, unpacked = 0; Func<string, string, string> run = SourceReader.SevenZipRun; FightersResult result;
            SourceReader.SevenZipRun = (exe, args) => { unpacked++; return run != null ? run(exe, args) : ProcessUtil.RunText(exe, args); };
            try { result = FighterInstall.Install(plan, costumes, c => new FighterTarget { Name = Boots }, sevenZip); } finally { SourceReader.SevenZipRun = run; }
            Require(unpacked == 1, "7-Zip ran " + unpacked + " times for two fighters with a texture of the same name");
            Require(result.Installed.Count == 2 && result.Failed.Count == 0 && SharedExtraction.Runs == before + 1, "7Z: " + result.Text() + ", unpacked " + (SharedExtraction.Runs - before));
            OnlyOf(Path.Combine(costumes, "Juri", Boots), "016", "009", true); OnlyOf(Path.Combine(costumes, "Cammy", Boots), "009", "016", true);
            string staging = Path.Combine(games, "reframework", ".slotsloader-installer-staging");
            Require(!Directory.Exists(staging) || Directory.GetFileSystemEntries(staging).Length == 0, "left in the staging folder: " + String.Join(", ", Directory.GetFileSystemEntries(staging)));
            // One fighter alone unpacks for itself
            Installer.Install(FighterSplit.For(plan, "016"), costumes, "Juri", "Alone", sevenZip, false); Require(SharedExtraction.Runs == before + 1, "one fighter used the shared unpacking");
            // An outfit with a part from the same archive: its files were already taken out of the shared unpacking
            Installer.Install(Composer.Plan(package, new[] { ForJuri }), costumes, "Juri", "Parts", sevenZip, false); string parts = Path.Combine(costumes, "Juri", "Parts");
            Func<InstalledOutfit> juri = () => Installer.ListInstalled(costumes).Single(o => o.Character == "Juri" && o.Name == "Parts");
            Installer.AddToOutfit(juri(), costumes, Installer.SelectionFiles(package, new[] { ForBoth }), sevenZip);
            result = FighterInstall.Install(plan, costumes, c => new FighterTarget { Name = "Parts", Replace = c == "Juri" }, sevenZip);
            OnlyOf(parts, "016", "009", true); OnlyOf(Path.Combine(costumes, "Cammy", "Parts"), "009", "016", true);
            Require(result.Text() == "Installed for 2 fighters \u00B7 Juri \u00B7 kept " + ForBoth + " from " + package.Name && juri().Parts.Count == 1, "the part from the same archive: " + result.Text());
            // A part whose mod is gone is named, as on an install for one fighter
            string extra = Path.Combine(root, "archive", "Extra"); Put(extra, "modinfo.ini", "name=Extra\r\n"); Put(extra, BodyOf("016") + "_extra_albd.tex.241101895", "extra"); ModPackage other = PackageReader.Load(extra, "");
            Installer.AddToOutfit(juri(), costumes, Installer.SelectionFiles(other, other.Components.Select(c => c.Id)), sevenZip); Directory.Delete(extra, true);
            result = FighterInstall.Install(plan, costumes, c => new FighterTarget { Name = "Parts", Replace = true }, sevenZip);
            Require(result.Text().EndsWith("(its mod is gone)", StringComparison.Ordinal) && result.Text().Contains(" \u00B7 removed "), "a part whose mod is gone: " + result.Text());
        }

        // install-extra: one outfit per fighter, or the named one's.
        private static void FighterCommands(string root)
        {
            string mod = Path.Combine(root, "cli", "Boots \u201CAKI\u201D"), game = Path.Combine(root, "cli", "game"), costumes = Path.Combine(game, "reframework", "costume_mods"); PutBoots(mod); Directory.CreateDirectory(costumes); File.WriteAllText(Path.Combine(game, "StreetFighter6.exe"), "MZ");
            Func<string[], string> run = delegate(string[] args)
            {
                TextWriter o = Console.Out, e = Console.Error;
                using (var text = new StringWriter()) { int code; try { Console.SetOut(text); Console.SetError(text); code = CommandLine.Run(args); } finally { Console.SetOut(o); Console.SetError(e); } return code + " " + text; }
            };
            string both = run(new[] { "install-extra", mod, "--select", ForJuri, "--select", ForCammy, "--name", "CLI Boots", "--game", game });
            Require(both.StartsWith("0 ", StringComparison.Ordinal) && both.Contains("Installed for 2 fighters"), both);
            OnlyOf(Path.Combine(costumes, "Juri", "CLI Boots"), "016", "009", false); OnlyOf(Path.Combine(costumes, "Cammy", "CLI Boots"), "009", "016", false);
            string one = run(new[] { "install-extra", mod, "--select", ForJuri, "--select", ForCammy, "--character", "Juri", "--name", "Just Juri", "--game", game });
            Require(one.StartsWith("0 ", StringComparison.Ordinal) && !Directory.Exists(Path.Combine(costumes, "Cammy", "Just Juri")), one); OnlyOf(Path.Combine(costumes, "Juri", "Just Juri"), "016", "009", false);
            string alone = run(new[] { "install-extra", mod, "--select", ForCammy, "--name", "Found", "--game", game });
            Require(alone.StartsWith("0 ", StringComparison.Ordinal) && Directory.Exists(Path.Combine(costumes, "Cammy", "Found")), alone);
            Require(PresetInstaller.CleanName("Boot \"AKI\"") == "Boot  AKI", "a mod name with quotes");
        }

        // The size a window was left in is the size it opens with; one nobody resized is not written down.
        private static void WindowSizes(string root)
        {
            string file = Path.Combine(root, "window-sizes.json"), before = RememberedSize.FileOverride; RememberedSize.FileOverride = file;
            try
            {
                bool maximize = false;
                Func<Size, Size> open = delegate(Size to)
                {
                    using (var window = new AddedPartsForm("Outfit", Enumerable.Range(0, 3).Select(i => new PartGraft { Mod = "Mod " + i, Options = new List<string> { "Option " + i }, Files = new List<string>() }).ToList(), g => false))
                    {
                        window.StartPosition = FormStartPosition.Manual; window.Location = new Point(-32000, -32000); window.Show(); Application.DoEvents(); Size was = window.ClientSize;
                        if (!to.IsEmpty) { window.ClientSize = to; Application.DoEvents(); }
                        if (maximize) { window.WindowState = FormWindowState.Maximized; Application.DoEvents(); }
                        Require(window.FormBorderStyle == FormBorderStyle.Sizable && window.MaximizeBox && window.MinimumSize.Height > 0, "the window can't be resized");
                        window.Close(); return was;
                    }
                };
                Size first = open(Size.Empty); Require(!File.Exists(file), "a size nobody changed was written");
                Size wanted = first + new Size(100, 60); open(wanted); Require(File.Exists(file), "the size was not kept");
                Size again = open(Size.Empty); Require(Math.Abs(again.Width - wanted.Width) <= 2 && Math.Abs(again.Height - wanted.Height) <= 2, "opened at " + again + ", left at " + wanted);
                // resized, then maximized: both are kept
                maximize = true; open(wanted + new Size(40, 30)); maximize = false;
                WindowSize kept = Json.Read<WindowSizeFile>(file).Windows.Single(); Require(kept.Maximized && kept.Height > 0, "maximized: " + kept.Width + " x " + kept.Height + " " + kept.Maximized);
                // wider than this display: made lower here, the width chosen on the large one stays
                kept.Width = 20000; kept.Height = 600; kept.Maximized = false; Json.Write(file, new WindowSizeFile { Windows = new List<WindowSize> { kept } });
                Size fitted = open(Size.Empty); Require(fitted.Width < 20000 && Json.Read<WindowSizeFile>(file).Windows.Single().Width == 20000, "untouched on a smaller display");
                open(fitted - new Size(0, 80)); WindowSize lower = Json.Read<WindowSizeFile>(file).Windows.Single(); Require(lower.Width == 20000 && lower.Height < 600, "only made lower: " + lower.Width + " x " + lower.Height);
                File.WriteAllText(file, "not json"); Require(open(Size.Empty) == first, "a broken file changed the size");
            }
            finally { RememberedSize.FileOverride = before; }
        }
    }
}
