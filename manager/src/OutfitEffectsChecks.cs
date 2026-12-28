using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace SlotsInstaller
{
    // 28 Dec 2026 (--queue-check, after "in-game choices"): effect files (product/vfx) on an extra outfit: a VFX mod with Add to outfit,
    // and an outfit whose mod has effects of its own. What the game does with them is the loader's part (outfit_vfx).
    internal static class OutfitEffectsChecks
    {
        private const string M = "natives/stm/product/model/esf/esf016/001/", Body = M + "01/esf016_001_01.mesh.230110883", Mat = M + "01/esf016_001_01_v00.mdf2.31", Hair = M + "02/esf016_001_02.mesh.230110883";
        private const string V = "natives/stm/Product/VFX/Character/FGM/esf016/EffectEditor/", Kick = V + "efd_10_esf016_1000_00.efx.3474371", Fire = V + "efd_10_esf016_2000_00.efx.3474371";
        private const string Other = "natives/stm/product/vfx/character/fgm/esf028/effecteditor/efd_10_esf028_1000_00.efx.3474371", Glow = "natives/stm/product/light/localcubemap/mods/fx_lc.tex.241101895", Spark = "natives/stm/product/vfx/character/cmn/effecteditor/efd_10_hit_00.efx.3474371";
        private static void Require(bool condition, string message) { if (!condition) throw new InvalidOperationException(message); }
        private static string Refusal(Action action) { try { action(); return null; } catch (IOException ex) { return ex.Message; } }

        internal static void Run(string root)
        {
            string game = Path.Combine(root, "fx-game"), costumes = Path.Combine(game, "reframework", "costume_mods"), mods = Path.Combine(root, "fx-mods");
            Directory.CreateDirectory(costumes); Directory.CreateDirectory(mods); Directory.CreateDirectory(ManagerInstalls.Folder(game));
            Func<string, Dictionary<string, string>, ModPackage> zip = delegate(string name, Dictionary<string, string> texts) { string file = Path.Combine(mods, name + ".zip"); ManagerPartsChecks.Zip(file, texts); return PackageReader.Load(file, ""); };
            Func<ModPackage, string, string> id = (p, name) => p.Components.Single(c => c.Name == name && !c.IsDummy).Id;
            Func<ModPackage, CompositionPlan> all = p => Installer.SelectionFiles(p, p.Components.Where(c => !c.IsDummy).Select(c => c.Id));
            Func<string, InstalledOutfit> find = name => Installer.ListInstalled(costumes).Single(o => o.Name == name);
            Func<InstalledOutfit, string, string> holds = delegate(InstalledOutfit o, string path) { string f = Path.Combine(o.Folder, path.Replace('/', '\\')); return File.Exists(f) ? File.ReadAllText(f) : null; };

            ModPackage outfit = zip("FX Outfit", new Dictionary<string, string> { { "modinfo.ini", "name=FX Outfit\r\n" }, { Body, "body" }, { Mat, "material" } });
            ModPackage purple = zip("FX Purple", new Dictionary<string, string> { { "modinfo.ini", "name=FX Purple\r\n" }, { Kick, "purple kick" }, { Fire, "purple fire" }, { Other, "another fighter's fire" }, { Glow, "a reflection map" } });
            ModPackage sparks = zip("FX Sparks", new Dictionary<string, string> { { "modinfo.ini", "name=FX Sparks\r\n" }, { Spark, "spark" } });
            ModPackage foreign = zip("FX Mai", new Dictionary<string, string> { { "modinfo.ini", "name=FX Mai\r\n" }, { Other, "fire" } });
            ModPackage hair = zip("FX Hair", new Dictionary<string, string> { { "modinfo.ini", "name=FX Hair\r\n" }, { Hair, "hair" } });

            // ---- alone it is no outfit, and says where it goes; Replace original takes it as before
            CompositionPlan alone = Composer.Plan(purple, Composer.DefaultSelection(purple));
            Require(Composer.NoOutfit(purple) && Composer.EffectsOnly(purple) && !alone.CanInstall && alone.Errors.Contains(Composer.EffectsHint), "effects alone: " + String.Join(" ", alone.Errors));
            Require(!Composer.EffectsOnly(sparks) && !Composer.EffectsOnly(outfit) && Composer.Plan(purple, Composer.DefaultSelection(purple, true), true).CanInstall, "what counts as effects alone");
            Require(Installer.FighterCodes(all(purple)).SetEquals(new[] { "016", "028" }) && Installer.SelectionCodes(all(purple)).Count == 0 && Installer.FighterCodes(all(outfit)).SetEquals(new[] { "016" }), "the fighters of a selection");

            // ---- added to an outfit, and to that one only
            Installer.Install(Composer.Plan(outfit, Composer.DefaultSelection(outfit)), costumes, "Juri", "FX One", "", false);
            Installer.Install(Composer.Plan(outfit, Composer.DefaultSelection(outfit)), costumes, "Juri", "FX Two", "", false);
            InstallResult added = Installer.AddToOutfit(find("FX One"), costumes, all(purple), "");
            Require(added.FileCount == 4 && holds(find("FX One"), Kick) == "purple kick" && holds(find("FX One"), Body) == "body" && holds(find("FX Two"), Kick) == null && find("FX One").Parts.Single().Files.Count == 4, "Add to outfit: " + added.Message);
            Require(!added.Message.Contains("newer Slotsloader"), "no Slotsloader is no older one: " + added.Message);
            // an older Slotsloader ignores them: said once, with the addition; one that shows them says nothing
            string dll = Path.Combine(game, OutfitLinks.LoaderDll);
            File.WriteAllText(dll, "an older loader"); File.WriteAllText(Path.Combine(game, "amd_ags_x64_real.dll"), "the game's");
            Require(Installer.AddToOutfit(find("FX One"), costumes, all(purple), "").Message.EndsWith("Its VFX need a newer Slotsloader than yours.") && find("FX One").Parts.Count == 1, "an older Slotsloader is not named");
            File.WriteAllText(dll, "a loader with " + OutfitEffects.LoaderMark + " in it");
            Require(!Installer.AddToOutfit(find("FX One"), costumes, all(purple), "").Message.Contains("newer Slotsloader"), "a Slotsloader that shows them is called older");
            // refused: another fighter's, and those all fighters share
            string no = Refusal(delegate { Installer.AddToOutfit(find("FX Two"), costumes, all(foreign), ""); });
            Require(no != null && no.Contains("Mai") && no.Contains("not Juri"), "another fighter's effects: " + no);
            Require(Refusal(delegate { Installer.AddToOutfit(find("FX Two"), costumes, all(sparks), ""); }) == Installer.SharedEffectsHint, "shared effects");

            // ---- the game's list of added parts: effects alone are not in it, and do not keep the others out
            Require(!ManagerParts.Apply(game, true) || ManagerPartsChecks.Loader(game).Count == 0, "effects alone were listed");
            Installer.AddToOutfit(find("FX One"), costumes, all(hair), "");
            Require(ManagerParts.Apply(game, true), "the list was not written");
            ManagerPartsChecks.Entry entry = ManagerPartsChecks.Loader(game).Single();
            Require(entry.Source == "Juri/FX One" && entry.Base == null && entry.Parts.Single().Name.Contains("FX Hair") && entry.Parts.Single().Files.Keys.All(f => !Installer.IsEffect(f)), "the list: " + File.ReadAllText(ManagerParts.FilePath(game)));
            Require(!ManagerParts.Apply(game, true), "a second sync wrote something");
            // the other order: the last one in the record is the one left out (the list stays valid)
            Installer.AddToOutfit(find("FX Two"), costumes, all(hair), ""); Installer.AddToOutfit(find("FX Two"), costumes, all(purple), "");
            Require(ManagerParts.Apply(game, true) && ManagerPartsChecks.Loader(game).Count == 2 && ManagerPartsChecks.Loader(game).All(x => x.Parts.Count == 1), "effects added last");
            // taken off again: the outfit as it was
            Installer.SetParts(find("FX Two"), costumes, Composer.Plan(outfit, Composer.DefaultSelection(outfit)), new List<PartGraft>(), "");
            Require(holds(find("FX Two"), Kick) == null && holds(find("FX Two"), Body) == "body", "effects taken off");

            // ---- a mod that has effects itself: one install, no "may ignore" note, effect options are worn and never a choice of the game's menu
            ModPackage bundle = zip("FX Bundle", new Dictionary<string, string> {
                { "Main Files/modinfo.ini", "name=Main Files\r\n" }, { "Main Files/" + Body, "body" }, { "Main Files/" + Mat, "material" },
                { "Red/modinfo.ini", "name=Red VFX\r\n" }, { "Red/" + Kick, "red kick" }, { "Red/" + Fire, "red fire" }, { "Red/" + Glow, "a reflection map" },
                { "Blue/modinfo.ini", "name=Blue VFX\r\n" }, { "Blue/" + Kick, "blue kick" }, { "Blue/" + Fire, "blue fire" },
                { "Hair A/modinfo.ini", "name=Hair A\r\n" }, { "Hair A/" + Hair, "hair a" }, { "Hair B/modinfo.ini", "name=Hair B\r\n" }, { "Hair B/" + Hair, "hair b" } });
            string main = id(bundle, "Main Files"), red = id(bundle, "Red VFX"), blue = id(bundle, "Blue VFX"), a = id(bundle, "Hair A"), b = id(bundle, "Hair B");
            CompositionPlan own = Composer.Plan(bundle, new[] { main, red });
            Require(own.CanInstall && !own.Warnings.Any(w => w.Contains("may ignore")) && !InGameChoices.Of(own, true).Any, "an outfit with effects: " + String.Join(" ", own.Errors.Concat(own.Warnings)));
            CompositionPlan both = Composer.Plan(bundle, new[] { main, red, blue, a, b });
            InGameChoices.Menu menu = InGameChoices.Of(both);
            Require(both.CanInstall && menu.Choices.Count == 1 && menu.Choices[0].Select(c => c.Name).SequenceEqual(new[] { "Hair A", "Hair B" }) && menu.Toggles.Count == 0 && menu.KeptOwn == null, "effects in the menu: " + String.Join(", ", menu.Options.Select(c => c.Name)));
            Installer.Install(both, costumes, "Juri", "FX Bundle", "", false);
            Require(holds(find("FX Bundle"), Kick) == "blue kick" && holds(find("FX Bundle"), Hair) == "hair b" && find("FX Bundle").MenuIds.SequenceEqual(new[] { a, b }), "the last effects ticked are not the ones worn");
            Require(ManagerParts.Apply(game, true) && ManagerPartsChecks.Loader(game).Single(x => x.Source == "Juri/FX Bundle").Parts.Select(x => x.Name).SequenceEqual(new[] { "Hair A", "Hair B" }), "the bundle's list");
        }
    }
}
