using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 3 Dec 2026 (--queue-check, beside "added parts as in-game options"): ticked options that ship a same file, installed
    // as one Extra outfit, are listed for the game's costume options (InGameChoices.cs, ManagerParts.cs), as the loader
    // reads the list (ManagerPartsChecks.Loader); Add to outfit puts such options on as one part each.
    internal static class InGameChoicesChecks
    {
        private const string M = "natives/stm/product/model/esf/esf016/001/";
        private const string Body = M + "01/esf016_001_01.mesh.230110883", BodyMaterial = M + "01/esf016_001_01_v00.mdf2.31";
        private const string Knife = M + "30/esf016_001_30.mesh.230110883", KnifeMaterial = M + "30/esf016_001_30_v00.mdf2.31";
        private const string Glasses = M + "07/esf016_001_07.mesh.230110883";
        private static void Require(bool condition, string message) { if (!condition) throw new InvalidOperationException(message); }

        internal static void Run(string root)
        {
            string game = Path.Combine(root, "ingame-game"), costumes = Path.Combine(game, "reframework", "costume_mods"), data = ManagerInstalls.Folder(game), mods = Path.Combine(root, "ingame-mods");
            Directory.CreateDirectory(costumes); Directory.CreateDirectory(mods); Directory.CreateDirectory(data);
            string weapons = Path.Combine(mods, "IG Weapons.zip"), alts = Path.Combine(mods, "IG Alts.zip");
            var texts = new Dictionary<string, string> {
                { "Main Files/modinfo.ini", "name=Main Files\r\n" }, { "Main Files/" + Body, "main body" }, { "Main Files/" + BodyMaterial, "main body material" },
                { "Glasses/modinfo.ini", "name=Glasses\r\n" }, { "Glasses/" + Glasses, "glasses mesh" } };
            foreach (string k in new[] { "A", "B", "C" })
            {
                texts["Knife " + k + "/modinfo.ini"] = "name=Knife " + k + "\r\n";
                texts["Knife " + k + "/" + Knife] = "knife " + k + " mesh";
                texts["Knife " + k + "/" + KnifeMaterial] = "knife " + k + " material " + k;
                texts["Knife " + k + "/natives/stm/product/model/esf/esf016/Knife" + k + "Tex/knife_albd.tex.241101895"] = "knife " + k + " texture";
            }
            ManagerPartsChecks.Zip(weapons, texts);
            ManagerPartsChecks.Zip(alts, new Dictionary<string, string> {
                { "Alt 1/modinfo.ini", "name=Alt 1\r\n" }, { "Alt 1/" + Body, "alt one body" },
                { "Alt 2/modinfo.ini", "name=Alt 2\r\n" }, { "Alt 2/" + Body, "alt two body longer" } });

            ModPackage p = PackageReader.Load(weapons, "");
            Func<string, string> id = name => p.Components.Single(x => x.Name == name && !x.IsDummy).Id;
            string main = id("Main Files"), a = id("Knife A"), b = id("Knife B"), c = id("Knife C"), g = id("Glasses");

            // ---- the menu a selection gives: the knives one choice (named after the word they share), Glasses On / Off
            CompositionPlan plan = Composer.Plan(p, new[] { main, a, b, c, g });
            Require(plan.CanInstall, "the selection is refused: " + String.Join(" ", plan.Errors));
            InGameChoices.Menu menu = InGameChoices.Of(plan);
            Require(menu.Any && menu.KeptOwn == null && menu.Choices.Count == 1 && menu.Choices[0].Select(x => x.Id).SequenceEqual(new[] { a, b, c }) && menu.Toggles.Select(x => x.Id).SequenceEqual(new[] { g }), "the menu's groups");
            List<KeyValuePair<string, string>> rows = InGameChoices.Rows(menu, "IG Slot");
            Require(rows.Count == 2 && rows[0].Key == "Knife" && rows[0].Value == "Knife C" && rows[1].Key == "Glasses" && rows[1].Value == "On", "the preview's rows: " + String.Join(", ", rows.Select(r => r.Key + "=" + r.Value)));
            Require(InGameChoices.Summary(menu) == "1 choice of 3 + 1 on/off option in the game menu", "summary: " + InGameChoices.Summary(menu));
            // nothing shares a file: no menu (an ordinary install), unless every option is asked for (Install as one outfit)
            CompositionPlan single = Composer.Plan(p, new[] { main, a, g });
            Require(!InGameChoices.Of(single).Any && InGameChoices.Of(single, true).Options.Select(x => x.Id).SequenceEqual(new[] { a, g }), "a selection without overlaps");
            Require(!InGameChoices.Of(Composer.Plan(p, new[] { main, a, b }, true)).Any, "a replacement got a menu");
            // every option shares a file and none is main files: the first stays the outfit's own (the loader needs some)
            ModPackage altPackage = PackageReader.Load(alts, "");
            InGameChoices.Menu altMenu = InGameChoices.Of(Composer.Plan(altPackage, altPackage.Components.Where(x => !x.IsDummy).Select(x => x.Id)));
            Require(altMenu.Any && altMenu.KeptOwn != null && altMenu.KeptOwn.Name == "Alt 1" && altMenu.Options.Single().Name == "Alt 2", "no main files: the first option is not kept as the outfit's own");
            // options meant to stack are never one choice (release review, 3 Dec 2026): a recolor that ships only some of
            // the jacket's files, a trim that requires its coat; the knives (the same files) are still one
            string stacks = Path.Combine(mods, "IG Stack.zip"), model = "natives/stm/product/model/esf/esf016/Stack/";
            ManagerPartsChecks.Zip(stacks, new Dictionary<string, string> {
                { "Main Files/modinfo.ini", "name=Main Files\r\n" }, { "Main Files/" + Body, "main body" },
                { "Jacket/modinfo.ini", "name=Jacket\r\n" }, { "Jacket/" + model + "jacket.mesh.241111606", "jacket mesh" }, { "Jacket/" + model + "jacket_albd.tex.241101895", "jacket texture" },
                { "Jacket Recolor/modinfo.ini", "name=Jacket Recolor\r\n" }, { "Jacket Recolor/" + model + "jacket_albd.tex.241101895", "red jacket texture" },
                { "Coat/modinfo.ini", "name=Coat\r\n" }, { "Coat/" + model + "coat.mesh.241111606", "coat mesh" }, { "Coat/" + model + "coat_albd.tex.241101895", "coat texture" },
                { "Coat Trim/modinfo.ini", "name=Coat Trim\r\nRequirement=Coat\r\n" }, { "Coat Trim/" + model + "coat_albd.tex.241101895", "trimmed coat texture" }, { "Coat Trim/" + model + "trim_albd.tex.241101895", "trim texture" },
                { "Knife A/modinfo.ini", "name=Knife A\r\n" }, { "Knife A/" + Knife, "knife a" },
                { "Knife B/modinfo.ini", "name=Knife B\r\n" }, { "Knife B/" + Knife, "knife b" } });
            ModPackage stackPackage = PackageReader.Load(stacks, "");
            CompositionPlan stackPlan = Composer.Plan(stackPackage, stackPackage.Components.Where(x => !x.IsDummy).Select(x => x.Id));
            InGameChoices.Menu stackMenu = InGameChoices.Of(stackPlan);
            Require(stackPlan.CanInstall && stackMenu.Any && stackMenu.Choices.Count == 1 && stackMenu.Choices[0].Select(x => x.Name).SequenceEqual(new[] { "Knife A", "Knife B" }) && stackMenu.Toggles.Count == 0
                && !stackMenu.Options.Any(x => x.Name.StartsWith("Jacket") || x.Name.StartsWith("Coat")),
                "stacking options stay the outfit's own: " + String.Join(", ", stackMenu.Options.Select(x => x.Name)) + (stackMenu.Why == null ? "" : " (" + stackMenu.Why + ")"));
            Require(!InGameChoices.Of(Composer.Plan(stackPackage, stackPackage.Components.Where(x => !x.IsDummy && !x.Name.StartsWith("Knife")).Select(x => x.Id))).Any, "only stacking options: no menu at all");

            // ---- installed: the folder as before (the last knife wins), the options recorded, listed for the loader
            Installer.Install(plan, costumes, "Juri", "IG Slot", "", false);
            string folder = Path.Combine(costumes, "Juri", "IG Slot");
            Func<string, string> inOutfit = path => { string f = Path.Combine(folder, path.Replace('/', '\\')); return File.Exists(f) ? File.ReadAllText(f) : null; };
            InstalledOutfit slot = Installer.ListInstalled(costumes).Single(o => o.Name == "IG Slot");
            Require(inOutfit(Knife) == "knife C mesh" && inOutfit(M.Replace("001/", "") + "KnifeATex/knife_albd.tex.241101895") == "knife A texture" && slot.MenuIds != null && slot.MenuIds.SequenceEqual(new[] { a, b, c, g }) && slot.SelectedIds.SequenceEqual(new[] { main, a, b, c, g }), "the install: folder or record");
            Require(ManagerParts.Apply(game, true), "the list was not written");
            ManagerPartsChecks.Entry e = ManagerPartsChecks.Loader(game).Single();
            Require(e.Source == "Juri/IG Slot" && e.Base == null && e.Parts.Select(x => x.Name).SequenceEqual(new[] { "Knife A", "Knife B", "Knife C", "Glasses" }) && e.Parts.All(x => x.On), "the list: " + File.ReadAllText(ManagerParts.FilePath(game)));
            Require(ManagerPartsChecks.Read(game, e.Parts[0].Dir, Knife) == "knife A mesh" && ManagerPartsChecks.Read(game, e.Parts[2].Dir, Knife) == "knife C mesh", "a knife's folder does not hold its own mesh");
            // what the loader keeps as the outfit's own: the folder without the parts' files (it refuses an outfit with none)
            var partPaths = new HashSet<string>(e.Parts.SelectMany(x => x.Files.Keys), StringComparer.OrdinalIgnoreCase);
            Require(Directory.EnumerateFiles(Path.Combine(folder, "natives"), "*", SearchOption.AllDirectories).Select(f => f.Substring(folder.Length + 1).Replace('\\', '/')).Count(x => !partPaths.Contains(x)) == 2, "the outfit's own files are not the main files");
            // a second sync changes nothing; the ids stay through a reinstall (a player's choice follows them)
            string[] ids = e.Parts.Select(x => x.Id).ToArray();
            Require(!ManagerParts.Apply(game, true), "a second sync wrote something");
            // ---- Edit options: the picks come back as they were, in their order; reinstalled, the same list
            string note;
            Require(Composer.RestoreSelection(p, slot.SelectedIds, out note, true).SequenceEqual(slot.SelectedIds), "Edit options trimmed the picks");
            Installer.Install(Composer.SavedPlan(p, slot.SelectedIds, false), costumes, "Juri", "IG Slot", "", true);
            ManagerParts.Apply(game, true);
            Require(ManagerPartsChecks.Loader(game).Single().Parts.Select(x => x.Id).SequenceEqual(ids), "a reinstall changed the parts' ids");
            // one knife only: nothing shares a file any more, the outfit leaves the list
            Installer.Install(Composer.Plan(p, new[] { main, b }), costumes, "Juri", "IG Slot", "", true);
            Require(Installer.ListInstalled(costumes).Single(o => o.Name == "IG Slot").MenuIds == null && ManagerParts.Apply(game, true) && ManagerPartsChecks.Loader(game).Count == 0, "one knife: still listed");

            // ---- Add to outfit: knives that share a file go on as one part each, the last one worn
            Installer.Install(Composer.Plan(p, new[] { main }), costumes, "Juri", "IG Base", "", false);
            ModPackage fresh = PackageReader.Load(weapons, "");
            Installer.AddToOutfit(Installer.ListInstalled(costumes).Single(o => o.Name == "IG Base"), costumes, Installer.SelectionFiles(fresh, new[] { a, b }), "");
            InstalledOutfit baseSlot = Installer.ListInstalled(costumes).Single(o => o.Name == "IG Base");
            Require(baseSlot.Parts.Count == 2 && baseSlot.Parts[0].SelectedIds.SequenceEqual(new[] { a }) && baseSlot.Parts[1].SelectedIds.SequenceEqual(new[] { b }) && File.ReadAllText(Path.Combine(baseSlot.Folder, Knife.Replace('/', '\\'))) == "knife B mesh", "Add to outfit did not split the knives");
            Require(ManagerParts.Apply(game, true) && ManagerPartsChecks.Loader(game).Single().Parts.Count == 2, "the split parts are not listed");
            // added again as they are: replaced, not doubled
            Installer.AddToOutfit(Installer.ListInstalled(costumes).Single(o => o.Name == "IG Base"), costumes, Installer.SelectionFiles(PackageReader.Load(weapons, ""), new[] { a, b }), "");
            Require(Installer.ListInstalled(costumes).Single(o => o.Name == "IG Base").Parts.Count == 2, "the knives were added twice");
            // options that share nothing stay one part, as before
            Installer.AddToOutfit(Installer.ListInstalled(costumes).Single(o => o.Name == "IG Base"), costumes, Installer.SelectionFiles(PackageReader.Load(weapons, ""), new[] { c, g }), "");
            Require(Installer.ListInstalled(costumes).Single(o => o.Name == "IG Base").Parts.Count == 3, "Knife C + Glasses were split");

            // ---- Name in game (InGameNames.cs, 3 Dec 2026): the modinfo name= line and the record change, nothing else;
            // reinstalls (Edit options, Add to outfit) keep it; empty gives the outfit name back
            Func<string, InstalledOutfit> find = name => Installer.ListInstalled(costumes).Single(o => o.Name == name);
            InstalledOutfit named = find("IG Slot");
            string ini = Path.Combine(named.Folder, "modinfo.ini");
            int lines = File.ReadAllLines(ini).Length;
            Require(InGameNames.Written(named.Folder) == "IG Slot" && InGameNames.WhyNot(named) == null, "before a rename: " + File.ReadAllText(ini));
            Require(InGameNames.Set(costumes, named, "  Knife <Girl>\t ") == "Knife Girl", "Set did not clean the name");
            named = find("IG Slot");
            Require(named.GameName == "Knife Girl" && InGameNames.Written(named.Folder) == "Knife Girl" && File.ReadAllLines(ini).Length == lines && Path.GetFileName(named.Folder) == "IG Slot", "a rename changed more than the name line: " + File.ReadAllText(ini));
            Installer.Install(Composer.Plan(p, new[] { main, a, b }), costumes, "Juri", "IG Slot", "", true);
            named = find("IG Slot");
            Require(named.GameName == "Knife Girl" && InGameNames.Written(named.Folder) == "Knife Girl", "a reinstall lost the name in game: " + File.ReadAllText(ini));
            Require(ManagerParts.Apply(game, true) && ManagerPartsChecks.Loader(game).Single(x => x.Source == "Juri/IG Slot").Parts.Count == 2, "the renamed outfit's parts are not listed by its folder");
            InstalledOutfit baseNamed = find("IG Base");
            InGameNames.Set(costumes, baseNamed, "Base");
            Installer.AddToOutfit(find("IG Base"), costumes, Installer.SelectionFiles(PackageReader.Load(weapons, ""), new[] { g }), "");
            Require(find("IG Base").GameName == "Base" && InGameNames.Written(baseNamed.Folder) == "Base", "Add to outfit lost the name in game");
            Require(InGameNames.Set(costumes, find("IG Base"), "") == "IG Base" && find("IG Base").GameName == null && InGameNames.Written(baseNamed.Folder) == "IG Base", "empty did not give the outfit name back");
            Require(InGameNames.Set(costumes, find("IG Slot"), "IG Slot") == "IG Slot" && find("IG Slot").GameName == null, "the outfit name typed again was kept as a separate name");
            var whole = new InstalledOutfit { Name = "Whole", Folder = named.Folder, Managed = true, WholeArchive = true };
            bool refused = false; try { InGameNames.Set(costumes, whole, "x"); } catch (IOException) { refused = true; }
            Require(refused && InGameNames.WhyNot(whole) != null && InGameNames.Written(named.Folder) == "IG Slot", "an Install all variants copy was renamed");
            Require(InGameNames.Clean(new string('a', 100)).Length == InGameNames.Longest && InGameNames.Clean("a‮b\r\nc") == "a b c", "Clean: " + InGameNames.Clean("a‮b\r\nc"));
            GameNamesChecks(game, costumes, find("IG Slot"), weapons);
            CostumeSwapChecks(root, mods, costumes);
        }

        // 3 Dec 2026 (the user's Elena Christie Cosplay: one look shipped for C1, C2 and C3): options that only repeat
        // another costume's look (the same meshes) are left out of Install as one outfit and of Install all variants.
        private static void CostumeSwapChecks(string root, string mods, string costumes)
        {
            const string E = "natives/stm/product/model/esf/esf016/";
            string swaps = Path.Combine(mods, "IG Swaps.zip");
            ManagerPartsChecks.Zip(swaps, new Dictionary<string, string> {
                { "Look C1/modinfo.ini", "name=Look C1\r\n" }, { "Look C1/" + E + "001/01/esf016_001_01.mesh.230110883", "look body" }, { "Look C1/" + E + "001/01/esf016_001_01_albd.tex.241101895", "white" },
                { "Look C1/backup_colors/snapshots/original/" + E + "001/esf016_001_cmd_001.user.2", "colour backup" }, { "Look C1/backup_colors/colorsync-backups.json", "{}" }, { "Look C1/" + E + "001/01/esf016_001_01_v00.mdf2.31", "material for 001" }, { "Look C1/" + E + "001/02/esf016_001_02.mesh.230110883", "look hair" },
                { "Look C2/modinfo.ini", "name=Look C2\r\n" }, { "Look C2/" + E + "002/01/esf016_002_01.mesh.230110883", "look body" }, { "Look C2/" + E + "002/01/esf016_002_01_albd.tex.241101895", "white" }, { "Look C2/" + E + "002/01/esf016_002_01_v00.mdf2.31", "material for 002" }, { "Look C2/" + E + "002/02/esf016_002_02.mesh.230110883", "look hair" }, { "Look C2/screenshot.jpg", "picture" },
                { "Look C3 Hair/modinfo.ini", "name=Look C3 Hair\r\n" }, { "Look C3 Hair/" + E + "003/02/esf016_003_02.mesh.230110883", "look hair" },
                { "Other C4/modinfo.ini", "name=Other C4\r\n" }, { "Other C4/" + E + "004/01/esf016_004_01.mesh.230110883", "another body!" },
                { "Recolor C5/modinfo.ini", "name=Recolor C5\r\n" }, { "Recolor C5/" + E + "005/01/esf016_005_01.mesh.230110883", "look body" }, { "Recolor C5/" + E + "005/01/esf016_005_01_albd.tex.241101895", "red" },
                { "Shared Textures/modinfo.ini", "name=Shared Textures\r\n" }, { "Shared Textures/" + E + "tex/shared_albd.tex.241101895", "shared texture" } });
            ModPackage p = PackageReader.Load(swaps, "");
            // Color Sync's snapshots (backup_colors) are no option and nothing of them is installed
            Require(!p.Components.Any(c => c.Name == "original") && p.Components.SelectMany(c => c.Assets.Concat(c.RootAssets)).All(a => a.EntryPath.IndexOf("backup_colors", StringComparison.OrdinalIgnoreCase) < 0)
                && p.ColourBackups.SequenceEqual(new[] { "Look C1/backup_colors/" }), "a colour backup became an option or a file: " + String.Join(", ", p.Components.Select(c => c.Name)) + " | " + String.Join(", ", p.ColourBackups));
            // Release review: only a costume that ships the body mesh and the same textures is a copy. A hairstyle (Look C3
            // Hair) or a texture made for each costume sits on that costume's clothes; a recolor (Recolor C5) has other textures.
            List<ModComponent> copies = CostumeSwaps.Of(p.Components);
            Require(copies.Select(c => c.Name).SequenceEqual(new[] { "Look C2" }), "the copies of Look C1: " + String.Join(", ", copies.Select(c => c.Name)));
            Require(CostumeSwaps.Note(copies) == "Leaves out 1 option that only repeats this look for Outfit 2.", "the note: " + CostumeSwaps.Note(copies));
            Require(CostumeSwaps.Of(p.Components.Where(c => c.Name == "Look C1" || c.Name == "Other C4")).Count == 0, "another look for another costume is no copy");
            Func<string, string, ModComponent> textureOnly = (name, path) => { var c = new ModComponent { Id = name, Name = name }; c.Assets.Add(new NativeAsset { EntryPath = name + "/" + path, DestinationPath = path, Size = 4, Crc = 7 }); return c; };
            Require(CostumeSwaps.Of(new[] { textureOnly("Body C1", E + "001/01/esf016_001_01_body_nrrc.tex.241101895"), textureOnly("Body C2", E + "002/01/esf016_002_01_body_nrrc.tex.241101895") }).Count == 0, "a body texture made for each costume is no copy");

            // Install all variants: the copy is written without the copies' folders and the colour backups, and reads back with the rest
            string previous = ArchiveInstalls.DataDirOverride; ArchiveInstalls.DataDirOverride = Path.Combine(root, "swap-data");
            try
            {
                InstallResult result = ArchiveInstalls.Install(swaps, costumes, "Juri", "IG Swaps");
                Require((result.PartsNote ?? "").Contains("left out 1 option that only repeats this look for Outfit 2") && result.PartsNote.Contains("left out its Color Sync colour backups"), "the result says what was left out: " + result.PartsNote + " | " + result.Message);
                using (var zip = System.IO.Compression.ZipFile.OpenRead(result.Folder))
                {
                    List<string> names = zip.Entries.Select(x => x.FullName).ToList();
                    Require(!names.Any(n => n.StartsWith("Look C2/") || n.Contains("backup_colors")) && new[] { "Look C1/", "Look C3 Hair/", "Other C4/", "Recolor C5/", "Shared Textures/" }.All(f => names.Any(n => n.StartsWith(f))),
                        "the copy's entries: " + String.Join(", ", names));
                    using (var reader = new System.IO.StreamReader(zip.GetEntry("Other C4/" + E + "004/01/esf016_004_01.mesh.230110883").Open())) Require(reader.ReadToEnd() == "another body!", "a kept file reads back");
                }
                Require(PackageReader.Load(result.Folder, "").Components.Where(c => !c.IsDummy).Select(c => c.Name).OrderBy(n => n).SequenceEqual(new[] { "Look C1", "Look C3 Hair", "Other C4", "Recolor C5", "Shared Textures" }), "the copy's options");
                File.Delete(result.Folder);
            }
            finally { ArchiveInstalls.DataDirOverride = previous; }
        }

        // 3 Dec 2026: manager_names.json (GameNameMap.cs, read by the loader of work\suite-game-names): names for Install
        // all variants copies, costume options rows and options, from what the loader listed; and the names window.
        private static void GameNamesChecks(string game, string costumes, InstalledOutfit slot, string archive)
        {
            string data = Path.Combine(game, OutfitOrder.DataRelative); Directory.CreateDirectory(data);
            string copy = Path.Combine(costumes, "Juri", "IG Copies.zip"); File.Copy(archive, copy, true);
            Require(GameNameMap.SourceOf(costumes, copy) == "Juri/IG Copies.zip" && GameNameMap.SourceOf(costumes, slot.Folder) == "Juri/IG Slot" && GameNameMap.SourceOf(costumes, @"C:\elsewhere\x") == "", "a source is the path below costume_mods");
            const string longLabel = "Juri/IG Copies.zip/IG Copies/01 Main files - IG Copies - Knife A";
            File.WriteAllText(Path.Combine(data, "variants.json"), "{\"archives\": [{\"source\": \"Juri/IG Copies.zip\", \"variants\": [{\"label\": \"" + longLabel + "\", \"slot\": \"Outfit III\"}, {\"label\": \"Juri/IG Copies.zip/IG Copies/01 Main files - IG Copies - Knife B\", \"slot\": \"Outfit IV\"}]}, {\"source\": \"Ryu/Other.zip\", \"variants\": [{\"label\": \"other\", \"slot\": \"Outfit II\"}]}]}");
            File.WriteAllText(Path.Combine(data, "costume_options.json"), "\uFEFF{\"format\": \"sf6-costume-options-1\", \"mods\": [{\"source\": \"juri/ig copies.zip\", \"groups\": [{\"name\": \"Knife\", \"options\": [{\"id\": \"a1\", \"name\": \"Knife A\", \"folder\": \"02A Knife A\"}, {\"name\": \"Knife B\", \"folder\": \"02B Knife B\"}]}]}, {\"source\": \"Juri/IG Copies.zip\", \"groups\": [{\"name\": \"Knife\", \"options\": [{\"id\": \"a1\", \"name\": \"Knife A\"}]}]}]}");
            List<NameRow> rows = GameNameMap.Rows(game, "Juri/IG Copies.zip");
            Require(rows.Select(r => r.Kind + ":" + r.Key + "@" + r.Where).SequenceEqual(new[] { "variant:" + longLabel + "@Outfit III", "variant:Juri/IG Copies.zip/IG Copies/01 Main files - IG Copies - Knife B@Outfit IV", "group:Knife@", "option:a1@Knife", "option:02B Knife B@Knife" }) && rows.All(r => r.Given == null),
                "the rows of a copy (source in any case, a BOM, an option without id by its folder, each once): " + String.Join(" | ", rows.Select(r => r.Kind + ":" + r.Key + "@" + r.Where)));
            Require(GameNamesForm.RowText(rows[0]) == "Outfit III · Knife A" && GameNamesForm.RowText(rows[3]) == "Knife: Knife A", "the words beside the boxes: " + GameNamesForm.RowText(rows[0]));
            // the short names picked by default (the user's Ryu copies, 3 Dec 2026)
            Require(rows[0].Default == "IG Copies: Knife A" && rows[1].Default == "IG Copies: Knife B" && rows[2].Default == null && rows[3].Default == null, "the copies' short names: " + rows[0].Default + " | " + rows[2].Default);
            const string ryu = "Ryu/Swimsuit Sakura as Ryu C2.zip";
            string[] ryuLabels = { ryu + "/01 Main files - Swimsuit Sakura as Ryu C2 - Sakura hair - Original legs", ryu + "/01 Main files - Swimsuit Sakura as Ryu C2 - WT hair - Original legs", ryu + "/01 Main files - Swimsuit Sakura as Ryu C2 - Sakura hair - Slender legs" };
            List<string> ryuNames = ShortNames.ForGame(ryu, ryuLabels), ryuParts = ShortNames.Copies(ryu, ryuLabels);
            Require(ryuNames.SequenceEqual(new[] { "Swimsuit Sakura: Sakura hair, Original legs", "Swimsuit Sakura: WT hair, Original legs", "Swimsuit Sakura: Sakura hair, Slender legs" }) && ryuParts[1] == "WT hair, Original legs",
                "short names of the Ryu copies: " + String.Join(" | ", ryuNames));
            Require(ShortNames.ForGame(ryu, new[] { ryu + "/01 Main files - Swimsuit Sakura as Ryu C2" }).Single() == "Swimsuit Sakura" && ShortNames.Copies("Juri/X.zip", new[] { "Juri/X.zip/A - Same", "Juri/X.zip/B - Same" }).SequenceEqual(new[] { "A", "B" })
                && ShortNames.Copies("Juri/X.zip", new[] { "Juri/X.zip/01 A", "Juri/X.zip/02 A" }).SequenceEqual(new[] { "A", "A" }) == false, "a lone copy is the mod's name; shared pieces go; copies the rule made alike keep their pieces");
            Require(ShortNames.Shorter("06 Sakura hair - Swimsuit Sakura as Ryu C2", ryu) == "Sakura hair" && ShortNames.Shorter("Swimsuit Sakura as Ryu C2", ryu) == "Swimsuit Sakura" && ShortNames.Shorter("Hair styles", ryu) == null
                && ShortNames.Title("Chun-Li/Chun-Li Gorgeous Bunny.zip") == "Gorgeous Bunny" && ShortNames.Title("Ingrid/Ingrid C1 Bare Legs Bundle.zip") == "C1 Bare Legs"
                && ShortNames.Shorter("Main files - Chun-Li Gorgeous Bunny", "Chun-Li/Chun-Li Gorgeous Bunny.zip") == "Main files" && ShortNames.Shorter("Chun-Li Gorgeous Bunny", "Chun-Li/Chun-Li Gorgeous Bunny.zip") == "Gorgeous Bunny"
                && ShortNames.Piece("2B Outfit", "") == "2B Outfit" && ShortNames.Piece("02A Knife A", "") == "Knife A" && ShortNames.Piece("1) Body", "") == "Body", "rows and options: " + ShortNames.Shorter("06 Sakura hair - Swimsuit Sakura as Ryu C2", ryu));
            rows[0].Given = "  Knife <A>  "; rows[2].Given = "Weapon"; rows[4].Given = "Knife B";   // the same as its own: no name
            Require(GameNameMap.Save(game, costumes, "Juri/IG Copies.zip", rows) && !GameNameMap.Save(game, costumes, "Juri/IG Copies.zip", rows), "a save, then the same again changes nothing");
            string file = File.ReadAllText(GameNameMap.FilePath(game));
            var doc = (Dictionary<string, object>)Json.Serializer().DeserializeObject(file);
            var entry = (Dictionary<string, object>)((object[])doc["sources"]).Single();
            Require((string)doc["format"] == "sf6-manager-names-1" && (string)entry["source"] == "Juri/IG Copies.zip" && (string)((Dictionary<string, object>)entry["outfits"])[longLabel] == "Knife A"
                && (string)((Dictionary<string, object>)entry["groups"])["Knife"] == "Weapon" && !entry.ContainsKey("options"), "the file: " + file);
            List<NameRow> again = GameNameMap.Rows(game, "Juri/IG Copies.zip");
            Require(again[0].Given == "Knife A" && again[2].Given == "Weapon" && again[1].Given == null && again[4].Given == null, "the names read back");
            var written = (Dictionary<string, object>)entry["outfits"];
            Require(written.Count == 2 && (string)written["Juri/IG Copies.zip/IG Copies/01 Main files - IG Copies - Knife B"] == "IG Copies: Knife B" && ((object[])((Dictionary<string, object>)((Dictionary<string, object>)entry["auto"]))["outfits"]).Cast<string>().SequenceEqual(new[] { "Juri/IG Copies.zip/IG Copies/01 Main files - IG Copies - Knife B" }),
                "a copy without a typed name gets its short name, marked as the Manager's: " + file);
            // a second source; a source whose files are gone is dropped at the next save; all names cleared: the file goes
            GameNameMap.Save(game, costumes, "Juri/IG Slot", new[] { new NameRow { Kind = NameRow.Option, Key = "x", Own = "X", Given = "Ex" } });
            Require(GameNameMap.Read(game).Count == 2, "two sources");
            File.Delete(copy);
            GameNameMap.Save(game, costumes, "Juri/IG Slot", new[] { new NameRow { Kind = NameRow.Option, Key = "x", Own = "X", Given = "Ex 2" } });
            // files gone (a disabled outfit is moved out): its typed names stay, the Manager's short names go
            GameNameMap.Entry gone = GameNameMap.Of(GameNameMap.Read(game), "Juri/IG Copies.zip");
            Require(GameNameMap.Read(game).Count == 2 && gone != null && gone.Outfits.Count == 1 && gone.Outfits[longLabel] == "Knife A" && gone.Groups["Knife"] == "Weapon" && gone.Auto.Count == 0,
                "a gone copy keeps its typed names and drops the picked ones: " + File.ReadAllText(GameNameMap.FilePath(game)));
            GameNameMap.Save(game, costumes, "Juri/IG Copies.zip", new NameRow[0]);
            Require(GameNameMap.Save(game, costumes, "Juri/IG Slot", new NameRow[0]) && !File.Exists(GameNameMap.FilePath(game)) && !GameNameMap.Save(game, costumes, "Juri/IG Slot", new NameRow[0]), "nothing named: the file must go, once");
            File.WriteAllText(GameNameMap.FilePath(game), "{\"format\": \"other\"}");
            Require(GameNameMap.Read(game).Count == 0, "another format reads as nothing named");
            File.Delete(GameNameMap.FilePath(game));

            // the window: the outfit's name first, then the rows; an empty box gives the mod's own name back
            File.Copy(archive, copy, true);
            var list = new List<NameRow> { new NameRow { Kind = NameRow.Outfit, Key = slot.Name, Own = slot.Name } };
            list.AddRange(GameNameMap.Rows(game, "Juri/IG Copies.zip"));
            using (var form = new GameNamesForm(slot, list))
            {
                PaddedTextField outfit = form.FieldForTest(NameRow.Outfit, slot.Name), group = form.FieldForTest(NameRow.Group, "Knife");
                Require(outfit != null && group != null && outfit.Text == "" && outfit.PlaceholderText == slot.Name && group.PlaceholderText == "Knife", "the window's boxes");
                outfit.Text = "A very long name for the costume row";
                Require(form.CountForTest.Text.StartsWith("36 characters, long", StringComparison.Ordinal) && form.CountForTest.ForeColor == Palette.Accent, "the window's count: " + form.CountForTest.Text);
                group.Text = "  Weapon "; outfit.Text = slot.Name;
                List<NameRow> chosen = form.Rows;
                Require(chosen.Count == list.Count && chosen[0].Given == null && chosen.Single(r => r.Kind == NameRow.Group).Given == "Weapon" && chosen.Where(r => r.Kind != NameRow.Group && r.Kind != NameRow.Outfit).All(r => r.Given == null), "the window's names: the outfit's own name typed is no name");
                outfit.Text = "";
                Require(form.CountForTest.Text == "Empty: the mod's own name, \"" + slot.Name + "\"" && form.CountForTest.ForeColor == Palette.Muted, "the window's empty count: " + form.CountForTest.Text);
                // laid out and scaled like the app's other windows (the first build overran itself at 200%): every box and
                // label inside the window, nothing scrolls sideways
                form.StartPosition = FormStartPosition.Manual; form.Location = new System.Drawing.Point(-5000, -5000); form.Show(); Application.DoEvents();
                Panel names = form.Controls.Find("gameNamesList", true).OfType<Panel>().Single();
                Require(!names.HorizontalScroll.Visible && names.Controls.Cast<Control>().All(c => c.Right <= names.ClientSize.Width) && form.Controls.Cast<Control>().All(c => c.Right <= form.ClientSize.Width && c.Bottom <= form.ClientSize.Height),
                    "the names window must fit itself at " + form.DeviceDpi + " DPI: list " + names.ClientSize + ", widest " + names.Controls.Cast<Control>().Max(c => c.Right));
                if (TestTier.Render) using (var bitmap = new System.Drawing.Bitmap(form.Width, form.Height)) { form.DrawToBitmap(bitmap, new System.Drawing.Rectangle(0, 0, form.Width, form.Height)); bitmap.Save(Path.Combine(Path.GetDirectoryName(game), "names-window.png")); }
            }
            // the Installed page's refresh writes the short names once; a typed name stays through the next one
            Require(GameNameMap.SyncDefaults(game, costumes) && !GameNameMap.SyncDefaults(game, costumes), "the short names are written once");
            List<NameRow> synced = GameNameMap.Rows(game, "Juri/IG Copies.zip");
            GameNameMap.Entry auto = GameNameMap.Of(GameNameMap.Read(game), "Juri/IG Copies.zip");
            Require(auto != null && auto.Outfits[longLabel] == "IG Copies: Knife A" && auto.Auto.Contains("variant:" + longLabel) && synced[0].Given == null && synced[0].Default == "IG Copies: Knife A" && GameNameMap.Of(GameNameMap.Read(game), "Ryu/Other.zip") == null,
                "the written short names (a mod whose file is gone gets none)");
            synced[0].Given = "Mine"; GameNameMap.Save(game, costumes, "Juri/IG Copies.zip", synced);
            File.SetLastWriteTimeUtc(GameNameMap.FilePath(game), DateTime.UtcNow.AddMinutes(1));
            GameNameMap.SyncDefaults(game, costumes);
            Require(GameNameMap.Rows(game, "Juri/IG Copies.zip")[0].Given == "Mine" && GameNameMap.Of(GameNameMap.Read(game), "Juri/IG Copies.zip").Outfits[longLabel] == "Mine", "a typed name stays through the refresh");
            File.Delete(GameNameMap.FilePath(game));
            File.Delete(copy);
            ForecastChecks(game, costumes);
        }

        // 22 Dec 2026: names of a copy the loader has not started with yet (LabelForecast), and combinations it made no outfit of
        private static void ForecastChecks(string game, string costumes)
        {
            string data = Path.Combine(game, OutfitOrder.DataRelative), root = Path.GetDirectoryName(game), zips = Path.Combine(root, "forecast-zips");
            Directory.CreateDirectory(zips);
            const string M = "natives/stm/product/model/esf/esf016/001/";
            Func<string, string, Dictionary<string, string>, string> pack = delegate(string name, string menu, Dictionary<string, string> options)
            {
                string zip = Path.Combine(zips, name + ".zip"); if (File.Exists(zip)) File.Delete(zip);
                using (var archive = System.IO.Compression.ZipFile.Open(zip, System.IO.Compression.ZipArchiveMode.Create))
                {
                    Action<string, string> add = delegate(string path, string text) { using (var w = new StreamWriter(archive.CreateEntry(path).Open())) w.Write(text); };
                    if (menu != null) add(name + "/00 Menu/modinfo.ini", "name=" + menu + "\r\n");
                    foreach (var o in options)
                    {
                        string[] files = o.Value.Split('|');
                        add(name + "/" + o.Key + "/modinfo.ini", files[0].Replace(";", "\r\n") + "\r\n");
                        foreach (string f in files.Skip(1)) add(name + "/" + o.Key + "/" + M + f, o.Key + f);
                    }
                }
                return zip;
            };
            const string Body = "01/esf016_001_01.mesh.230110883", Hair = "02/esf016_001_02.mesh.230110883", Skin = "01/esf016_001_01_body_albd.tex.241101895";
            Func<string, string, List<string>> forecast = (zip, source) => LabelForecast.Of(PackageReader.Load(zip, ""), source);
            // the user's Desert Chun C1: a flat choose-one menu; nails alone (no mesh) are no outfit
            string flat = pack("FC Flat", "FC Flat", new Dictionary<string, string> {
                { "01 Main outfit", "name=Main outfit;AddonFor=FC Flat|" + Body + "|" + Hair }, { "02 Barefoot", "name=Barefoot, bigger feet;AddonFor=FC Flat;Requirement=Main outfit|" + Body },
                { "03 Nails", "name=Painted nails;AddonFor=FC Flat;Requirement=Main outfit|" + Skin }, { "04 Extra", "name=Sweat (Optional);AddonFor=FC Flat|" + Skin } });
            const string at = "Juri/FC Flat.zip/FC Flat/01 Main outfit";
            List<string> labels = forecast(flat, "Juri/FC Flat.zip");
            Require(labels != null && labels.SequenceEqual(new[] { at + " - Main outfit", at + " - Barefoot, bigger feet" }), "a flat menu: " + (labels == null ? "none" : String.Join(" | ", labels)));
            // two groups are crossed, the first varying fastest; no menu entry of their own
            labels = forecast(pack("FC Cross", null, new Dictionary<string, string> {
                { "01A Red", "name=Red;AddonFor=Body|" + Body }, { "01B Blue", "name=Blue;AddonFor=Body|" + Body },
                { "02A Long", "name=Long;AddonFor=Hair|" + Hair }, { "02B Short", "name=Short;AddonFor=Hair|" + Hair } }), "Juri/FC Cross.zip");
            Require(labels != null && labels.Select(l => l.Substring("Juri/FC Cross.zip/FC Cross/01A Red - ".Length)).SequenceEqual(new[] { "Red - Long", "Blue - Long", "Red - Short", "Blue - Short" }), "crossed groups: " + (labels == null ? "none" : String.Join(" | ", labels)));
            // outfits side by side carry their own names; an option's add-on is left to the loader
            labels = forecast(pack("FC Side", null, new Dictionary<string, string> { { "A", "name=Look A;NameAsBundle=FC Side|" + Body }, { "B", "name=Look B;NameAsBundle=FC Side|" + Body } }), "Juri/FC Side.zip");
            Require(labels != null && labels.SequenceEqual(new[] { "Look A", "Look B" }), "side by side: " + (labels == null ? "none" : String.Join(" | ", labels)));
            Require(forecast(pack("FC Kid", null, new Dictionary<string, string> { { "A", "name=Look A|" + Body }, { "B", "name=Long hair;AddonFor=Look A|" + Hair } }), "Juri/FC Kid.zip") == null, "an add-on of an option must not be forecast");

            // a flat menu numbered in steps: the step whose options replace each other is a choice of its own, the optional one is not
            labels = forecast(pack("FC Steps", "FC Steps", new Dictionary<string, string> {
                { "1 Main", "name=1) Main files;AddonFor=FC Steps|" + Body }, { "2a Long", "name=2) Long hair;AddonFor=FC Steps|" + Hair }, { "2b Short", "name=2) Short hair;AddonFor=FC Steps|" + Hair },
                { "3 Oil", "name=3) Oily skin (optional);AddonFor=FC Steps|" + Skin } }), "Juri/FC Steps.zip");
            Require(labels != null && labels.Count == 2 && labels[0].EndsWith("2) Long hair") && labels[1].EndsWith("2) Short hair"), "a flat menu in steps: " + (labels == null ? "none" : String.Join(" | ", labels)));
            // names: without a download's numbers, and never two alike after the cut to the longest name
            string many = new string('x', 70);
            List<string> cut = ShortNames.ForGame("Juri/" + many + "-2196-1-25-1749060634.zip", new[] { "Bunny barefoot - all", "Bunny barefoot - none" });
            Require(ShortNames.Title("Juri/Gore Magala-2149-1-5-1749102547.zip") == "Gore Magala" && ShortNames.Title("Chun-Li/Wolf Cut 3631 1 2026-06-28T10-39Z YG8AkuM76.zip") == "Wolf Cut" && ShortNames.Title("Juri/Look 2-5.zip") == "Look 2-5", "a download's numbers");
            Require(cut.SequenceEqual(new[] { "all", "none" }) || ShortNames.Distinct(cut), "cut names alike: " + String.Join(" | ", cut));
            string bare = Path.Combine(root, "forecast-no-loader"); Directory.CreateDirectory(Path.Combine(bare, @"reframework\costume_mods"));
            Require(!GameNameMap.SyncDefaults(bare, Path.Combine(bare, @"reframework\costume_mods")) && !Directory.Exists(Path.Combine(bare, OutfitOrder.DataRelative)), "a data folder made in a game without Slotsloader");

            string previous = ArchiveInstalls.DataDirOverride; ArchiveInstalls.DataDirOverride = Path.Combine(root, "forecast-data");
            try
            {
                // the loader's list is older than the install and holds the last version's labels
                string list = Path.Combine(data, "variants.json");
                Action<string, DateTime> listed = delegate(string variants, DateTime when) { File.WriteAllText(list, "{\"archives\": [{\"source\": \"Juri/FC Flat.zip\", \"variants\": [" + variants + "]}]}"); File.SetLastWriteTimeUtc(list, when); };
                Func<string, string, string> row = (label, slot) => "{\"label\": \"" + at + " - " + label + "\", \"enabled\": true, \"slot\": " + slot + "}";
                listed(row("Old one", "\"Outfit I\"") + ", " + row("Old two", "\"Outfit II\""), DateTime.UtcNow.AddMinutes(-10));
                InstallResult installed = ArchiveInstalls.Install(flat, costumes, "Juri", "FC Flat");
                Require(GameNameMap.SyncDefaults(game, costumes) && !GameNameMap.SyncDefaults(game, costumes), "a new copy's names are written before SF6 starts, once");
                GameNameMap.Entry entry = GameNameMap.Of(GameNameMap.Read(game), "Juri/FC Flat.zip");
                Require(entry != null && entry.Outfits.Count == 2 && entry.Outfits[at + " - Main outfit"] == "FC Flat: Main outfit" && entry.Outfits[at + " - Barefoot, bigger feet"] == "FC Flat: Barefoot, bigger feet",
                    "a new copy's names: " + (entry == null ? "none" : String.Join(" | ", entry.Outfits.Select(o => o.Key + " = " + o.Value))));
                // the loader has started since: its own list counts. A combination without a slot is no outfit: it gets no name
                // and doesn't lengthen the others'; one turned off keeps its name.
                listed(row("Main outfit", "\"Outfit I\"") + ", " + row("C4 Hair", "\"Outfit II\"") + ", " + row("Main outfit - C4 Hair", "null") + ", " + row("Off", "null").Replace("true", "false"), DateTime.UtcNow.AddMinutes(10));
                GameNameMap.SyncDefaults(game, costumes);
                entry = GameNameMap.Of(GameNameMap.Read(game), "Juri/FC Flat.zip");
                Require(entry != null && entry.Outfits.Count == 3 && entry.Outfits[at + " - Main outfit"] == "FC Flat: Main outfit" && entry.Outfits[at + " - C4 Hair"] == "FC Flat: C4 Hair" && entry.Outfits[at + " - Off"] == "FC Flat: Off",
                    "names beside a combination that is no outfit: " + (entry == null ? "none" : String.Join(" | ", entry.Outfits.Select(o => o.Key + " = " + o.Value))));
                // the same mod installed again: the loader's list has exactly these outfits, so what it says of them still counts
                listed(row("Main outfit", "\"Outfit I\"") + ", " + row("Barefoot, bigger feet", "null"), DateTime.UtcNow.AddMinutes(-10));
                GameNameMap.SyncDefaults(game, costumes);
                entry = GameNameMap.Of(GameNameMap.Read(game), "Juri/FC Flat.zip");
                Require(entry != null && entry.Outfits.Count == 1 && entry.Outfits[at + " - Main outfit"] == "FC Flat: Main outfit", "names after the same mod is installed again: " + (entry == null ? "none" : String.Join(" | ", entry.Outfits.Select(o => o.Key + " = " + o.Value))));
                listed(row("Main outfit", "\"Outfit I\"") + ", " + row("C4 Hair", "\"Outfit II\""), DateTime.UtcNow.AddMinutes(10));
                GameNameMap.SyncDefaults(game, costumes);
                // a typed name stays although the next version's forecast doesn't list its outfit
                List<NameRow> rows = GameNameMap.Rows(game, "Juri/FC Flat.zip"); rows.Single(r => r.Key == at + " - C4 Hair").Given = "Mine"; GameNameMap.Save(game, costumes, "Juri/FC Flat.zip", rows);
                File.SetLastWriteTimeUtc(list, DateTime.UtcNow.AddMinutes(-10));
                GameNameMap.SyncDefaults(game, costumes);
                entry = GameNameMap.Of(GameNameMap.Read(game), "Juri/FC Flat.zip");
                Require(entry.Outfits[at + " - C4 Hair"] == "Mine" && !entry.Auto.Contains("variant:" + at + " - C4 Hair") && entry.Outfits[at + " - Barefoot, bigger feet"] == "FC Flat: Barefoot, bigger feet", "a typed name went with a forecast: " + String.Join(" | ", entry.Outfits.Select(o => o.Key + " = " + o.Value)));
                File.Delete(installed.Folder); File.Delete(GameNameMap.FilePath(game));
            }
            finally { ArchiveInstalls.DataDirOverride = previous; }
        }
    }
}
