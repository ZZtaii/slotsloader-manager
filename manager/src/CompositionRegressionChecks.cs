using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace SlotsInstaller
{
    internal static class CompositionRegressionChecks
    {
        private const string Mesh = "natives/stm/product/model/esf/esf032/001/01/esf032_001_01.mesh.230110883";
        private const string Material = "natives/stm/product/model/esf/esf032/001/01/esf032_001_01.mdf2.40";
        private const string Texture = "natives/stm/product/model/esf/esf032/001/01/skin.tex.28";

        internal static int Run(string fixtureRoot)
        {
            string full = Path.GetFullPath(fixtureRoot);
            Safety.NoReparseChain(full);
            string run = Path.Combine(full,"composition-"+DateTime.UtcNow.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(run);
            Console.WriteLine("Composition fixture root: "+run);
            int failures = 0;
            Check("nested selections retain implicit-root main and required groups",delegate { RootRequirements(Path.Combine(run,"root-requirements")); },ref failures);
            Check("main files and a replacing overlay compose and install together",delegate { BaseOverlay(Path.Combine(run,"base-overlay")); },ref failures);
            Check("inferred alternatives exclude main files and only warn on peer conflicts",delegate { InferredAlternatives(Path.Combine(run,"inferred-alternatives")); },ref failures);
            Check("independent bundle requirements remain scoped to the selected branch",delegate { IndependentBranches(Path.Combine(run,"independent-branches")); },ref failures);
            Check("nested choice branches count their parent and child as one alternative",delegate { NestedBranches(Path.Combine(run,"nested-branches")); },ref failures);
            Check("case-insensitive IDs, dependencies and previews retain canonical identities",delegate { CaseHandling(Path.Combine(run,"case-handling")); },ref failures);
            Check("options follow MenuPriority (higher first), else plain options before groups, then name",delegate { OptionOrder(Path.Combine(run,"option-order")); },ref failures);
            Check("an option named after the game's main menu is not the mod's main files",delegate { MainMenuName(Path.Combine(run,"main-menu-name")); },ref failures);
            Check("'base' in an option's name does not make it main files",delegate { BaseInName(Path.Combine(run,"base-in-name")); },ref failures);
            Check("a pack of base textures outside outfit folders points to Replace original",delegate { SharedTextures(Path.Combine(run,"shared-textures")); },ref failures);
            Check("a mod with no outfit (shared parts, a material, sounds, game data) says Replace original; outfit files, any model, outfit parameters and outfit-named files keep it an outfit",delegate { NoOutfit(Path.Combine(run,"no-outfit")); },ref failures);
            Check("base textures as the default with the outfit's mesh in another option: the defaults stay the base alone and the error names the option with the mesh, or lists several",delegate { MeshOption(Path.Combine(run,"mesh-option")); },ref failures);
            Check("'choose one variant' wording never makes main files an alternative or refuses an install",delegate { ChooseOneWording(Path.Combine(run,"choose-one-wording")); },ref failures);
            Check("a choose-one group in the branch not taken asks for nothing",delegate { BranchNotTaken(Path.Combine(run,"branch-not-taken")); },ref failures);
            Check("a model whose material is only in a left-out group of options names that group",delegate { MaterialGroup(Path.Combine(run,"material-group")); },ref failures);
            Console.WriteLine("Composition regression checks: "+(13-failures)+" passed, "+failures+" failed.");
            return failures;
        }

        private static void Check(string name,Action test,ref int failures)
        {
            try { test(); Console.WriteLine("PASS "+name); }
            catch (Exception ex) { failures++; Console.WriteLine("FAIL "+name+": "+ex); }
        }
        private static void Require(bool condition,string message) { if (!condition) throw new InvalidOperationException(message); }
        private static void Put(string root,string path,string contents)
        {
            string file=Safety.Under(root,path); Directory.CreateDirectory(Path.GetDirectoryName(file));
            File.WriteAllText(file,contents,new UTF8Encoding(false));
        }
        private static ModPackage Load(string root) { return PackageReader.Load(root,""); }
        private static ModComponent Named(ModPackage package,string name) { return package.Components.Single(c=>c.Name==name); }
        private static CompositionPlan Plan(ModPackage package,params string[] ids) { return Composer.Plan(package,ids); }
        private static string Errors(CompositionPlan plan) { return String.Join(" | ",plan.Errors); }
        private static void InstallAndCheck(CompositionPlan plan,string root,string expectedMaterial)
        {
            Require(plan.CanInstall,"Valid fixture was rejected: "+Errors(plan));
            var result=Installer.Install(plan,Path.Combine(root,"game","reframework","costume_mods"),"Ingrid","Fixture outfit","",false);
            Require(File.ReadAllText(Safety.Under(result.Folder,Material))==expectedMaterial,"Installed material did not match the winning source component.");
            Require(result.FileCount==plan.Files.Count,"Installed file count differs from reviewed composition.");
        }
        // 2026-11-25: Ingrid C1 Bare Legs Bundle. "02 Variants" (pick one) holds "03 C1 Shoes" and "04 Barefoot", each "Choose
        // one outfit." With a C1 Shoes option ticked, Barefoot showed "Required · choose one".
        private static void BranchNotTaken(string root)
        {
            Put(root,"00/modinfo.ini","name=Bundle\ndummymod=true\n");
            Put(root,"01/modinfo.ini","name=01 Main files\naddonfor=Bundle\n"); Put(root,"01/"+Material,"main");
            Put(root,"02/modinfo.ini","name=02 Variants\naddonfor=Bundle\ndummymod=true\ndescription=Pick one option. Either from C1 Shoes or Barefoot\n");
            Put(root,"03/modinfo.ini","name=03 C1 Shoes\naddonfor=02 Variants\ndummymod=true\ndescription=Choose one outfit.\n");
            Put(root,"04/modinfo.ini","name=04 Barefoot\naddonfor=02 Variants\ndummymod=true\ndescription=Choose one outfit.\n");
            foreach (string s in new[]{"03","04"}) foreach (string o in new[]{"Full","Cape"})
            { Put(root,s+o+"/modinfo.ini","name="+s+" "+o+"\naddonfor="+(s=="03"?"03 C1 Shoes":"04 Barefoot")+"\n"); Put(root,s+o+"/"+Mesh,s+o); }
            ModPackage package=Load(root);
            // 2026-11-25: the wording alone makes no choose-one group and ticks nothing.
            Require(!package.Components.Any(c=>c.IsChoiceGroup) && Composer.DefaultSelection(package).SequenceEqual(new[]{Named(package,"01 Main files").Id}),"Worded groups: "+String.Join(",",Composer.DefaultSelection(package)));
            foreach (string g in new[]{"02 Variants","03 C1 Shoes","04 Barefoot"}) Named(package,g).BundleRule="Choose one";
            package.PrepareChoices();
            Func<string[],string> open=names=>String.Join(",",Composer.UnresolvedChoiceGroups(package,names.Select(n=>Named(package,n).Id)).Select(g=>g.Name));
            Require(open(new[]{"01 Main files","03 Full"})=="","Shoes picked, still open: "+open(new[]{"01 Main files","03 Full"}));
            Require(open(new[]{"01 Main files","04 Cape"})=="","Barefoot picked, still open: "+open(new[]{"01 Main files","04 Cape"}));
            Require(open(new[]{"01 Main files"})=="02 Variants","Main files only: "+open(new[]{"01 Main files"}));
        }
        private static void OptionOrder(string root)
        {
            string source=Path.Combine(root,"source");
            Put(source,"modinfo.ini","name=Bundle\ndummymod=true\n");
            Put(source,"Hair style/modinfo.ini","name=Hair style\naddonfor=Bundle\ndummymod=true\n");
            Put(source,"Hair style/Combined/modinfo.ini","name=Combined Hair\naddonfor=Hair style\n"); Put(source,"Hair style/Combined/"+Texture,"combined");
            Put(source,"Hair style/WT/modinfo.ini","name=WT Hair\naddonfor=Hair style\n"); Put(source,"Hair style/WT/"+Texture,"wt");
            // Main files carries the default hair (WT) and outfit (Full) byte for byte.
            Put(source,"Main files/modinfo.ini","name=Main files\naddonfor=Bundle\n"); Put(source,"Main files/"+Material,"main"); Put(source,"Main files/"+Mesh,"full"); Put(source,"Main files/"+Texture,"wt");
            Put(source,"Outfit/modinfo.ini","name=Outfit\naddonfor=Bundle\ndummymod=true\ndescription=Choose one\n");
            Put(source,"Outfit/Barefoot/modinfo.ini","name=Barefoot\naddonfor=Outfit\n"); Put(source,"Outfit/Barefoot/"+Mesh,"bare");
            Put(source,"Outfit/Full/modinfo.ini","name=Full\naddonfor=Outfit\n"); Put(source,"Outfit/Full/"+Mesh,"full");
            Put(source,"Extras/modinfo.ini","name=Character Select\nMenuPriority=1\n"); Put(source,"Extras/"+Mesh.Replace("esf032_001_01.mesh","extra.mesh"),"cs");
            Put(source,"Extras2/modinfo.ini","name=BattleHud\nMenuPriority=2\n"); Put(source,"Extras2/"+Mesh.Replace("esf032_001_01.mesh","hud.mesh"),"hud");
            Put(source,"Extras3/modinfo.ini","name=Credits\nMenuPriority=-1\n"); Put(source,"Extras3/"+Mesh.Replace("esf032_001_01.mesh","credits.mesh"),"credits");
            ModPackage package=Load(source);
            Func<string,string> children=parent=>String.Join(",",package.Components.Where(c=>c.ParentId==package.Components.Single(x=>x.Name==parent).Id).Select(c=>c.Name));
            // Fluffy's MenuPriority: higher first, unset = 0, ties by name.
            Require(children("Bundle")=="BattleHud,Character Select,Hair style,Main files,Outfit,Credits","Bundle order: "+children("Bundle"));
            Require(children("Hair style")=="WT Hair,Combined Hair","Hair order (default first): "+children("Hair style"));
            Require(children("Outfit")=="Full,Barefoot","Outfit order (default first): "+children("Outfit"));
            Require(package.Components.Where(c=>c.IsDefaultChoice).Select(c=>c.Name).OrderBy(n=>n).SequenceEqual(new[]{"Full","WT Hair"}),"Default options: "+String.Join(",",package.Components.Where(c=>c.IsDefaultChoice).Select(c=>c.Name)));
            Require(package.Name=="Bundle","Bundle name changed: "+package.Name);
            // A small option that changes files of a bigger one sits right after it.
            string flat=Path.Combine(root,"flat");
            Func<string,string> ui=n=>"natives/stm/product/ui/"+n+".tex.28";
            Put(flat,"Character Select/modinfo.ini","name=Character Select\n"); foreach (string n in new[]{"select","cart","frame","grid"}) Put(flat,"Character Select/"+ui(n),n);
            Put(flat,"BattleHud/modinfo.ini","name=BattleHud\n"); Put(flat,"BattleHud/"+ui("hud"),"hud"); Put(flat,"BattleHud/"+ui("gauge"),"gauge");
            Put(flat,"CFN/modinfo.ini","name=CFN and Devices\n"); Put(flat,"CFN/"+ui("cfn"),"cfn");
            Put(flat,"Cart/modinfo.ini","name=Cart Icon Remover\n"); Put(flat,"Cart/"+ui("cart"),"empty");   // by name it would come second
            ModPackage flatPackage=Load(flat);
            string top=String.Join(",",flatPackage.Components.Where(c=>c.ParentId==null).Select(c=>c.Name));
            Require(top=="BattleHud,CFN and Devices,Character Select,Cart Icon Remover","Flat order: "+top);
            // Numbered names are the author's order: a numbered group stays above a later plain option.
            string numbered=Path.Combine(root,"numbered");
            Put(numbered,"modinfo.ini","name=Cammy edits\ndummymod=true\n");
            Put(numbered,"Variants/modinfo.ini","name=1) Outfit Variants\ndummymod=true\n");
            Put(numbered,"Variants/Skimpy/modinfo.ini","name=Skimpy\n"); Put(numbered,"Variants/Skimpy/"+Mesh,"skimpy");
            Put(numbered,"Jiggle/modinfo.ini","name=2) Optional - Extra Jiggle\n"); Put(numbered,"Jiggle/"+ui("jiggle"),"jiggle");
            ModPackage numberedPackage=Load(numbered);
            string kids=String.Join(",",numberedPackage.Components.Where(c=>c.ParentId=="").Select(c=>c.Name));
            Require(kids=="1) Outfit Variants,2) Optional - Extra Jiggle","Numbered order: "+kids);
        }
        private static void RootRequirements(string root)
        {
            string source=Path.Combine(root,"source");
            Put(source,"main/modinfo.ini","name=Main files\n"); Put(source,"main/"+Material,"required shared material");
            Put(source,"outfits/modinfo.ini","name=Outfit choices\ndummymod=true\ndescription=Choose one outfit\n");
            Put(source,"outfits/dress/modinfo.ini","name=Dress\n"); Put(source,"outfits/dress/"+Mesh,"dress mesh");
            Put(source,"skins/modinfo.ini","name=Skin choices\ndummymod=true\ndescription=Choose one skin\n");
            Put(source,"skins/default/modinfo.ini","name=Default skin\n"); Put(source,"skins/default/"+Texture,"skin texture");
            ModPackage package=Load(source);
            // 2026-11-25: "Choose one skin" in a description asks for nothing; the rule from Reorder bundle does.
            Require(Plan(package,"main","outfits/dress").Needs.Count==0,"A worded group became required.");
            Named(package,"Outfit choices").BundleRule="Choose one"; Named(package,"Skin choices").BundleRule="Choose one"; package.PrepareChoices();
            CompositionPlan missing=Plan(package,"outfits/dress");
            // 1.0.19 (the user: "relax requirements ... install the mod anyways"): the main files guessed from the name
            // and the empty required skin group are both notes (Needs, Warnings); neither is an error.
            Require(missing.CanInstall && missing.Errors.Count==0 && missing.Warnings.Any(w=>w.Contains("'Main files' looks like")) && missing.MissingMains.Count==1
                && missing.Needs.Select(n=>n.Needed.Name).OrderBy(n=>n).SequenceEqual(new[]{"Main files","Skin choices"}) && missing.Warnings.Any(w=>w.Contains("an option from 'Skin choices'")),"Nested outfit lost its implicit-root notes: "+Errors(missing)+" / "+String.Join(" ",missing.Warnings));
            Require(Plan(package,"outfits/dress","skins/default").CanInstall,"Main files guessed from a name still blocked an install.");
            CompositionPlan noSkin=Plan(package,"main","outfits/dress");
            Require(noSkin.CanInstall && noSkin.Needs.Single().Needed.Name=="Skin choices" && noSkin.Needs.Single().Needed.IsDummy,"The empty required skin group was not a note: "+Errors(noSkin));
            Require(Composer.MissingNeeds(package,new[]{"main","outfits/dress"},false).Single().Needed.Name=="Skin choices" && Composer.MissingNeeds(package,new string[0],false).Count==0,"MissingNeeds differs from the plan.");
            Require(!Plan(package).CanInstall,"Nothing ticked was installable.");
            InstallAndCheck(Plan(package,"main","outfits/dress","skins/default"),root,"required shared material");
            Require(File.ReadAllText(Safety.Under(source,"main/"+Material))=="required shared material","Source material changed.");
        }
        private static void BaseOverlay(string root)
        {
            string source=Path.Combine(root,"source");
            Put(source,"modinfo.ini","name=Outfit bundle\ndummymod=true\n");
            Put(source,"main/modinfo.ini","name=Main files\n"); Put(source,"main/"+Mesh,"base mesh"); Put(source,"main/"+Material,"base material");
            Put(source,"blue/modinfo.ini","name=Blue recolor\n"); Put(source,"blue/"+Material,"blue material");
            ModPackage package=Load(source);
            Require(!package.IsChoice(package.Find("")),"A main/overlay pair was classified as alternatives.");
            CompositionPlan plan=Plan(package,"blue","main");
            Require(plan.Overrides.Count==1 && plan.Files[Material].Component.Id=="blue","Main-first overlay precedence changed.");
            InstallAndCheck(plan,root,"blue material");
        }
        private static void MainMenuName(string root)
        {
            foreach (string name in new[]{"Main","Main files","MAIN FILE","Mainfiles","Main mod","Mandatory","Required"})
                Require(Composer.IsBase(new ModComponent {Name=name}),"'"+name+"' is no longer main files.");
            foreach (string name in new[]{"MAIN: Mai C1 L","(Main) Belly Dancer 2.0"})
                Require(Composer.IsBase(new ModComponent {Name=name}),"'"+name+"' is no longer main files.");
            foreach (string name in new[]{"Faster StartUp (MAIN MENU)","Main-menu music","Main screen","Main theme","Training","Regular - shorts (base costume boots) no tights"})
                Require(!Composer.IsBase(new ModComponent {Name=name}),"'"+name+"' was taken for main files.");
            // 13 Nov 2026 (the user: "I guess we should remove the base as a main files keyword"): "base" in a name is an
            // ordinary word. These five were main files by their name until then.
            foreach (string name in new[]{"Base","Base costume","C1 XXL - Base","!BASE: Mai C1 ORIGINAL TEXTURE FILES","Marisa Base Model - Hair"})
                Require(!Composer.IsBase(new ModComponent {Name=name}) && !Composer.NamedLikeMain(name),"'"+name+"' was taken for main files.");
            // Sizes of one mesh named "main" are alternatives (DropTwinMains), as sizes named "base" were while "base" counted.
            string twins=Path.Combine(root,"twins");
            foreach (string size in new[]{"L","XL"}) { Put(twins,"C1 "+size+"/modinfo.ini","name=C1 "+size+" main\n"); Put(twins,"C1 "+size+"/"+Mesh,size+" mesh"); }
            Put(twins,"C1 chest/modinfo.ini","name=C1 L + Chest\n"); Put(twins,"C1 chest/"+Material,"chest");
            ModPackage twinned=Load(twins);
            Require(Composer.NamedLikeMain("C1 L main") && !Composer.IsBase(Named(twinned,"C1 L main")) && !Composer.IsBase(Named(twinned,"C1 XL main")),"Two sizes of one mesh were both main files.");
            Require(Composer.MissingNeeds(twinned,new[]{Named(twinned,"C1 XL main").Id},false).Count==0,"One size asked for the other.");
            // Sizes named "base": neither is main files; main files of two outfits are both still required.
            string sizes=Path.Combine(root,"sizes");
            foreach (string size in new[]{"L","XL"}) { Put(sizes,"C1 "+size+"/modinfo.ini","name=C1 "+size+" base\n"); Put(sizes,"C1 "+size+"/"+Mesh,size+" mesh"); }
            Put(sizes,"C1 chest/modinfo.ini","name=C1 L + Chest\n"); Put(sizes,"C1 chest/"+Material,"chest");
            ModPackage sized=Load(sizes);
            Require(!Composer.IsBase(Named(sized,"C1 L base")) && !Composer.IsBase(Named(sized,"C1 XL base")),"Two sizes of one mesh were both main files.");
            Require(Plan(sized,Named(sized,"C1 XL base").Id).Errors.All(e=>!e.StartsWith("Include main files")),"One size asked for the other: "+Errors(Plan(sized,Named(sized,"C1 XL base").Id)));
            // The plain size is the one ticked by default, not whichever name sorts first ("C1 L + Chest").
            foreach (string size in new[]{"L","XL"}) { Put(sizes,"C1 "+size+" + Skirt/modinfo.ini","name=C1 "+size+" + Skirt\n"); Put(sizes,"C1 "+size+" + Skirt/"+Mesh,size+" skirt mesh"); }
            ModPackage sizedAll=Load(sizes);
            var ticked=Composer.DefaultSelection(sizedAll).Select(id=>sizedAll.Find(id).Name).OrderBy(n=>n,StringComparer.Ordinal).ToList();
            Require(ticked.SequenceEqual(new[]{"C1 L + Chest","C1 L base"}),"Default size: "+String.Join(" | ",ticked));
            string outfits=Path.Combine(root,"outfits");
            Put(outfits,"C1/modinfo.ini","name=C1 - Main files\n"); Put(outfits,"C1/"+Mesh,"c1");
            Put(outfits,"C2/modinfo.ini","name=C2 - Main files\n"); Put(outfits,"C2/"+Material,"c2");
            ModPackage two=Load(outfits);
            Require(two.Components.Count(Composer.IsBase)==2,"Main files of two outfits are no longer both main files.");
            foreach (string mode in new[]{"mainmenu","training"})
            {
                Put(root,"startup/"+mode+"/modinfo.ini","name=Faster StartUp ("+(mode=="mainmenu" ? "MAIN MENU" : "TRAINING")+")\n");
                Put(root,"startup/"+mode+"/reframework/autorun/faster.lua","-- "+mode);
            }
            ModPackage package=Load(Path.Combine(root,"startup"));
            CompositionPlan plan=Composer.Plan(package,new[]{"training"},true);
            Require(plan.CanInstall,"The TRAINING option alone was rejected: "+Errors(plan));
        }
        // 17 Nov 2026 (robhal's base texture packs): textures in esf028/C01 alone say "Install this with Replace original";
        // textures in an outfit folder (001) keep the old message, and Replace original takes the pack as it is.
        private static void SharedTextures(string root)
        {
            string based=Path.Combine(root,"base");
            Put(based,"!Mai_C1_OriginalTextureFiles/modinfo.ini","name=!BASE: Mai C1 ORIGINAL TEXTURE FILES\n");
            Put(based,"!Mai_C1_OriginalTextureFiles/natives/STM/Product/Model/esf/esf028/C01/01/esf028_000_01_Body_ALBD.tex.143230113","albd");
            Put(based,"!Mai_C1_OriginalTextureFiles/natives/STM/Product/Model/esf/esf028/C01/00/esf028_000_00_FacialBlend_UV.gpbf.2","uv");
            ModPackage pack=Load(based);
            CompositionPlan extra=Composer.Plan(pack,Composer.DefaultSelection(pack));
            Require(!extra.CanInstall && extra.Errors.Contains(Composer.SharedTexturesHint),"Base textures as an extra outfit: "+Errors(extra));
            Require(Composer.Plan(pack,Composer.DefaultSelection(pack),true).CanInstall,"Base textures as Replace original: "+Errors(Composer.Plan(pack,Composer.DefaultSelection(pack),true)));
            string retex=Path.Combine(root,"retexture");
            Put(retex,"modinfo.ini","name=Skin retexture\n"); Put(retex,Texture,"skin");
            ModPackage plain=Load(retex);
            CompositionPlan other=Composer.Plan(plain,Composer.DefaultSelection(plain));
            Require(other.Errors.Any(e=>e.StartsWith("The selection has no outfit mesh")) && !other.Errors.Contains(Composer.SharedTexturesHint),"Textures of an outfit folder: "+Errors(other));
            Require(!Composer.SharedTexturesOnly(new[]{"natives/stm/product/model/esf/esf028/C01/01/x.mdf2.31","natives/stm/product/model/esf/esf028/C01/01/x.tex.241101895"}),"A material counts as base textures.");
            // 22 Dec 2026 (BaseTextures.cs): the packs a swap's materials need that nobody has
            const string body="natives/stm/product/model/esf/esf028/c01/01/body_albd.tex", face="natives/stm/product/model/esf/esf028/c01/00/face_albd.tex", juri="natives/stm/product/model/esf/esf016/C02/01/x_albd.tex", stock="natives/stm/product/model/esf/esf028/001/01/y_albd.tex", loose="natives/stm/product/model/esf/esf016/swm/z_albd.tex";
            Func<string[],string[],string[],string> missing=(named,brought,inGame)=>String.Join("|",BaseTextures.Missing(named,brought,()=>x=>inGame.Contains(x)));
            Require(missing(new[]{body,face,juri,stock,loose},new string[0],new string[0])=="Juri C2|Mai C1","both packs, no stock or other folder");
            Require(missing(new[]{body,face},new string[0],new[]{face})=="","one texture found: the pack is installed");
            Require(missing(new[]{body},new[]{"natives/STM/Product/Model/esf/esf028/C01/01/Body_ALBD.tex.241101895"},new string[0])=="","textures the mod brings itself");
            bool asked=false; BaseTextures.Missing(new[]{stock},new string[0],()=>{asked=true; return null;}); Require(!asked,"the game is read for a mod that needs no pack");
            Require(BaseTextures.Missing(new[]{body},new string[0],()=>null).Count==0,"no verdict without a readable game");
            // A note never stops an install, whatever fails while it is made (7-Zip blocked by Windows: Win32Exception); a cancel does.
            Func<Exception,IEnumerable<string>> fails=ex=>new[]{"a.mdf2.40"}.Select<string,string>(x=>{throw ex;});
            Require(BaseTextures.MissingIn(Path.GetTempPath(),fails(new System.ComponentModel.Win32Exception(5)),"").Count==0,"a failed read must give no note");
            bool cancelled=false; try { BaseTextures.MissingIn(Path.GetTempPath(),fails(new OperationCanceledException()),""); } catch (OperationCanceledException) { cancelled=true; } Require(cancelled,"a cancel must stop the read");
        }
        // 19 Dec 2026 (player reports: Ingrid's Monoid colours in esf032/000, a SiRN Bison material in esf026/000, voice and
        // announcer banks, avatar battle data): no file of an outfit and no model = no outfit (Composer.NoOutfit). Extra
        // outfit gives NoOutfitHint; Replace original takes it as it is.
        // 19 Dec 2026 (player report: Elena BLACK STIGMA Sim): base textures as the default option, the outfit's mesh and
        // material in another. The defaults stay the base alone; the error names the option(s) with the mesh.
        private static void MeshOption(string root)
        {
            const string folder="natives/stm/product/model/esf/esf029/001/01/";
            string one=Path.Combine(root,"one");
            Put(one,"Base/modinfo.ini","name=Base Textures Pants Version (Need!!!)\n");
            Put(one,"Base/natives/stm/product/model/SIM/ClothC_alb.tex.241101895","alb");
            Put(one,"Base/natives/stm/streaming/product/model/esf/esf029/001/01/esf029_001_01_Body_ALBD.tex.241101895","body");
            Put(one,"Base/natives/stm/product/model/esf/esf029/001/esf029_001_CMD_001.user.2","cmd");
            Put(one,"Pants/modinfo.ini","name=Pants SFW\n");
            Put(one,"Pants/"+folder+"esf029_001_01.mesh.230110883","mesh");
            Put(one,"Pants/"+folder+"esf029_001_01_v00.mdf2.31","mdf");
            Put(one,"Pants/natives/stm/product/model/esf/esf029/001/esf029_001_CMD_001.user.2","cmd");
            Put(one,"Pants/natives/stm/streaming/product/model/esf/esf029/001/01/esf029_001_01_Body_ALBD.tex.241101895","body");
            ModPackage pack=Load(one);
            string baseId=pack.Components.Single(c=>c.Name=="Base Textures Pants Version (Need!!!)").Id;
            List<string> extra=Composer.DefaultSelection(pack);
            Require(extra.SequenceEqual(new[]{baseId}),"Extra outfit defaults changed: "+String.Join(", ",extra));
            CompositionPlan alone=Composer.Plan(pack,extra);
            Require(alone.Errors.Contains("The selection has no outfit mesh. Tick Pants SFW: it has the outfit's mesh."),"the base alone: "+Errors(alone));
            Require(Composer.Plan(pack,new[]{baseId,pack.Components.Single(c=>c.Name=="Pants SFW").Id}).CanInstall,"the base with the pants does not install");
            Put(one,"Skirt/modinfo.ini","name=Skirt\n");
            Put(one,"Skirt/"+folder+"esf029_001_01.mesh.230110883","skirt");
            Put(one,"Skirt/natives/stm/product/model/esf/esf029/001/esf029_001_CMD_001.user.2","cmd");
            pack=Load(one);
            CompositionPlan two=Composer.Plan(pack,Composer.DefaultSelection(pack));
            Require(two.Errors.Contains("The selection has no outfit mesh. Tick one of the options that have one: Pants SFW, Skirt."),"two mesh options: "+Errors(two));
        }

        private static void NoOutfit(string root)
        {
            Func<string,string,ModPackage> mod=delegate(string name,string path) { string dir=Path.Combine(root,name); Put(dir,"modinfo.ini","name="+name+"\n"); Put(dir,path,"x"); return Load(dir); };
            var none=new[]{
                mod("monoid","natives/stm/product/model/esf/esf032/000/30/esf032_000_30_monad_albd.tex.241101895"),
                mod("material","natives/stm/product/model/esf/esf026/000/40/esf026_000_40_v00.mdf2.31"),
                mod("voice","natives/stm/product/sound/wwise/esf032_v_es.sbnk.1.x64"),
                mod("battle","natives/stm/product/avatarroom/data/battledata/npc_9000101_30_battledata.user.2"),
                mod("streamed","natives/stm/streaming/product/model/esf/esf032/000/30/esf032_000_30_monad_albd.tex.241101895") };
            foreach (ModPackage p in none)
            {
                Require(Composer.NoOutfit(p),p.Name+" was taken for an outfit");
                CompositionPlan extra=Composer.Plan(p,Composer.DefaultSelection(p));
                Require(!extra.CanInstall && extra.Errors.Contains(Composer.NoOutfitHint),p.Name+" as an extra outfit: "+Errors(extra));
                Require(Composer.Plan(p,Composer.DefaultSelection(p,true),true).CanInstall,p.Name+" as Replace original: "+Errors(Composer.Plan(p,Composer.DefaultSelection(p,true),true)));
            }
            var outfit=new[]{
                mod("retexture","natives/stm/product/model/esf/esf032/001/01/esf032_001_01_albd.tex.241101895"),
                mod("colours","natives/stm/product/model/esf/esf032/002/esf032_002_cmd_000.user.2"),
                mod("sharedmesh","natives/stm/product/model/esf/esf032/000/30/esf032_000_30.mesh.230110883"),
                mod("params","natives/stm/product/charparam/esf/esf032/esf032v01.scn.20"),
                mod("named","natives/stm/product/gui/esf032_001_icon.tex.241101895") };
            foreach (ModPackage p in outfit) Require(!Composer.NoOutfit(p),p.Name+" was taken for no outfit");
            Require(!Composer.Plan(outfit[0],Composer.DefaultSelection(outfit[0])).Errors.Contains(Composer.NoOutfitHint),"a retexture of an outfit got the no-outfit message");
            // Base textures in a fixed folder (esf028/C01) keep their own message.
            ModPackage based=mod("based","natives/stm/product/model/esf/esf028/C01/01/esf028_000_01_Body_ALBD.tex.241101895");
            Require(Composer.NoOutfit(based) && Composer.Plan(based,Composer.DefaultSelection(based)).Errors.Contains(Composer.SharedTexturesHint),"base textures: "+Errors(Composer.Plan(based,Composer.DefaultSelection(based))));
        }
        // 13 Nov 2026 (the user, of "Marisa Base Model - Hair and Clean": "why this mod has highlights for this? its a
        // wrong guess", then "I guess we should remove the base as a main files keyword"): two options with "Base" in
        // their names, the second an add-on of the first. Neither is main files, and the first alone leaves nothing out.
        private static void BaseInName(string root)
        {
            string source=Path.Combine(root,"source");
            Put(source,"00 Base - A/modinfo.ini","name=X Base Model - A\nMenuPriority=100\nNameAsBundle=X Base Model Bundle\n");
            Put(source,"00 Base - A/"+Mesh,"a mesh"); Put(source,"00 Base - A/"+Material,"a material");
            Put(source,"01 Base - B/modinfo.ini","name=X Base Model - B\nMenuPriority=90\nAddonFor=X Base Model - A\nRequirement=X Base Model - A\n");
            Put(source,"01 Base - B/"+Material,"b material");
            ModPackage package=Load(source);
            ModComponent a=Named(package,"X Base Model - A"), b=Named(package,"X Base Model - B");
            Require(package.Name=="X Base Model Bundle" && String.Equals(b.ParentId,a.Id,StringComparison.OrdinalIgnoreCase),"Fixture: B is not an add-on of A in '"+package.Name+"'.");
            Require(!Composer.IsBase(a) && !Composer.IsBase(b),"An option with 'Base' in its name is labelled Main files.");
            Require(Composer.DefaultSelection(package).SequenceEqual(new[]{a.Id}),"Default ticks: "+String.Join(" | ",Composer.DefaultSelection(package)));
            CompositionPlan alone=Plan(package,a.Id);
            Require(alone.CanInstall && alone.Needs.Count==0 && alone.MissingMains.Count==0 && Composer.MissingNeeds(package,new[]{a.Id},false).Count==0
                && !alone.Warnings.Any(w=>w.Contains("may not work without") || w.Contains("looks like")),"A alone has a note: "+String.Join(" | ",alone.Warnings));
            // The add-on without the option it names still says so (its AddonFor and Requirement, not a guess).
            var needs=Composer.MissingNeeds(package,new[]{b.Id},false);
            Require(needs.Count==1 && needs[0].Needed==a && needs[0].By==b,"B alone: "+String.Join(" | ",needs.Select(n=>n.Text)));
            CompositionPlan both=Plan(package,b.Id,a.Id);
            Require(both.CanInstall && both.Needs.Count==0 && both.Files[Material].Component==b,"A and B: the add-on does not win the file they share, or a note is left: "+Errors(both)+" / "+String.Join(" | ",both.Warnings));
        }
        private static void InferredAlternatives(string root)
        {
            Put(root,"modinfo.ini","name=Outfit bundle\ndummymod=true\n");
            Put(root,"main/modinfo.ini","name=Main files\n"); Put(root,"main/"+Mesh,"base mesh"); Put(root,"main/"+Material,"base material");
            foreach (string color in new[]{"blue","red"}) { Put(root,color+"/modinfo.ini","name="+color+" recolor\n"); Put(root,color+"/"+Material,color+" material"); }
            ModPackage package=Load(root); ModComponent group=package.Find("");
            Require(package.IsChoice(group) && !package.IsChoiceBranch(group,package.Find("main")) && package.IsChoiceBranch(group,package.Find("blue")),"Inferred branch membership includes main files or excludes a peer alternative.");
            Require(Plan(package,"main","blue").CanInstall && Plan(package,"main","red").CanInstall,"A base with one variant was rejected.");
            // 2026-11-23 (the user: guesses never refuse installs): peers inferred from shared files warn, never block.
            CompositionPlan both=Plan(package,"main","blue","red");
            Require(both.CanInstall && both.Warnings.Any(w=>w.Contains("looks like a choose-one group")),"Peer variants guessed from shared files: "+Errors(both));
        }
        // 2026-11-23: the user's Barefoot C. Viper bundles. "choose one variant" in the menu's description made Main files and
        // the Variants group alternatives, and Main files + a variant was refused.
        private static void ChooseOneWording(string root)
        {
            const string say="description=Enable Main files and choose one variant.\n";
            Put(root,"00 Menu/modinfo.ini","name=Viper Bundle\ndummymod=true\n"+say);
            Put(root,"01 Main/modinfo.ini","name=01 Main files - Viper\naddonfor=Viper Bundle\n"+say); Put(root,"01 Main/"+Material,"main material"); Put(root,"01 Main/"+Texture,"skin");
            Put(root,"02 Variants/modinfo.ini","name=02 Variants - Viper\naddonfor=Viper Bundle\ndummymod=true\n"+say);
            foreach (string v in new[]{"Wings","Remove Wings"}) { Put(root,"03 "+v+"/modinfo.ini","name="+v+" - Viper\naddonfor=02 Variants - Viper\nrequirement=01 Main files - Viper\n"+say); Put(root,"03 "+v+"/"+Mesh,v+" mesh"); }
            ModPackage package=Load(root);
            ModComponent menu=Named(package,"Viper Bundle"), variants=Named(package,"02 Variants - Viper");
            string main=Named(package,"01 Main files - Viper").Id, wings=Named(package,"Wings - Viper").Id, bare=Named(package,"Remove Wings - Viper").Id;
            Require(!package.IsChoice(menu) && package.IsChoice(variants) && package.IsChoiceBranch(variants,package.Find(wings)),"Main files counted as an alternative to the variants.");
            CompositionPlan picked=Plan(package,main,bare);
            Require(picked.CanInstall && picked.Errors.Count==0 && !picked.Warnings.Any(w=>w.Contains("choose-one")),"Main files + one variant: "+Errors(picked)+" / "+String.Join(" / ",picked.Warnings));
            CompositionPlan both=Plan(package,main,wings,bare);
            Require(both.CanInstall && both.Warnings.Any(w=>w.StartsWith("'02 Variants - Viper' looks like a choose-one group")),"Two variants of a guessed group: "+Errors(both));
            // A choose-one set in the bundle layout blocks two picks in Replace original and for the Assistant. An Extra outfit
            // takes them since 3 Dec 2026 (Add-on mode): the ones that share files are one choice in the game (InGameChoices.cs).
            variants.BundleRule="Choose one"; package.PrepareChoices();
            CompositionPlan explicitBoth=Plan(package,main,wings,bare);
            Require(explicitBoth.CanInstall && explicitBoth.Warnings.Any(w=>w.StartsWith("'02 Variants - Viper' is choose one")) && explicitBoth.StrictErrors().Contains("Choose one option in '02 Variants - Viper'."),"An explicit Choose one: two picks of an Extra outfit: "+Errors(explicitBoth));
            Require(!Composer.Plan(package,new[]{main,wings,bare},true).CanInstall,"An explicit Choose one accepted two picks in Replace original.");
            InGameChoices.Menu twoVariants=InGameChoices.Of(explicitBoth);
            Require(twoVariants.Choices.Count==1 && twoVariants.Choices[0].Count==2 && twoVariants.KeptOwn==null,"Two variants sharing a mesh are not one in-game choice.");
            InstallAndCheck(Plan(package,main,bare),root,"main material");
        }
        private static void IndependentBranches(string root)
        {
            foreach (string branch in new[]{"A","B"})
            {
                Put(root,branch+"-header/modinfo.ini","name=Bundle "+branch+"\ndummymod=true\n");
                Put(root,branch+"-main/modinfo.ini","name="+branch+" Main files\naddonfor=Bundle "+branch+"\n"); Put(root,branch+"-main/"+Mesh,branch+" mesh");
                Put(root,branch+"-skins/modinfo.ini","name="+branch+" skin options\naddonfor=Bundle "+branch+"\ndummymod=true\ndescription=Choose one skin\n");
                Put(root,branch+"-skin/modinfo.ini","name="+branch+" skin\naddonfor="+branch+" skin options\n"); Put(root,branch+"-skin/"+Material,branch+" material");
            }
            ModPackage package=Load(root);
            Require(Composer.DefaultSelection(package).SequenceEqual(new[]{"A-main"}),"A worded skin group was ticked: "+String.Join(",",Composer.DefaultSelection(package)));
            foreach (string branch in new[]{"A","B"}) Named(package,branch+" skin options").BundleRule="Choose one";
            package.PrepareChoices();
            Require(Plan(package,"A-main","A-skin").CanInstall,"Inactive Bundle B blocked a complete Bundle A.");
            CompositionPlan missing=Plan(package,"A-main");
            // 1.0.19: the empty required group of the branch in use is a note; nothing of Bundle B is named.
            Require(missing.CanInstall && missing.Needs.Single().Needed.Name=="A skin options" && missing.Warnings.All(w=>!w.Contains("B skin")),"Independent branch requirements escaped their scope: "+Errors(missing)+" / "+String.Join(" ",missing.Warnings));
            // The Assistant keeps the strict rule for the branch in use only (from IntegrationTests, removed there in 1.0.21).
            Require(missing.StrictErrors().Count>0 && missing.StrictErrors().All(e=>e.IndexOf("B skin",StringComparison.OrdinalIgnoreCase)<0),"Strict errors for the Assistant: "+String.Join(" | ",missing.StrictErrors()));
            // 1.0.18: A's required skin group gets its option ticked too; nothing of Bundle B.
            Require(Composer.DefaultSelection(package).SequenceEqual(new[]{"A-main","A-skin"}),"Default selection crossed bundle branches: "+String.Join(",",Composer.DefaultSelection(package)));
        }
        // 27 Nov 2026: the layout of "Chun-Li - Volleyball Girl" and seven bundles like it. The model is in "1) Main Files"
        // and "3) Outfit Style"; its material file only in "2) Skin Options" (Default has the body one only).
        private static void MaterialGroup(string root)
        {
            const string head="natives/stm/product/model/esf/esf032/001/00/esf032_001_00.mesh.230110883", headMaterial="natives/stm/product/model/esf/esf032/001/00/esf032_001_00_v00.mdf2.31";
            string bodyMaterial="natives/stm/product/model/esf/esf032/001/01/esf032_001_01_v00.mdf2.31";
            Put(root,"1! Outfit/modinfo.ini","name=Outfit\ndummymod=true\n");
            Put(root,"1) Main Files/modinfo.ini","name=1) Main files\naddonfor=Outfit\n"); Put(root,"1) Main Files/"+head,"head"); Put(root,"1) Main Files/natives/stm/product/model/esf/esf032/001/volley/a_albd.tex.241101895","tex");
            Put(root,"2! Skin/modinfo.ini","name=2) Skin Options\naddonfor=Outfit\ndummymod=true\n");
            Put(root,"2) Default/modinfo.ini","name=Default\naddonfor=2) Skin Options\n"); Put(root,"2) Default/"+bodyMaterial,"default body");
            foreach (string look in new[]{"Oily","Sweaty"}) { Put(root,"2) "+look+"/modinfo.ini","name="+look+"\naddonfor=2) Skin Options\n"); Put(root,"2) "+look+"/"+bodyMaterial,look+" body"); Put(root,"2) "+look+"/"+headMaterial,look+" head"); }
            Put(root,"3! Style/modinfo.ini","name=3) Outfit Style\naddonfor=Outfit\ndummymod=true\n");
            foreach (string style in new[]{"Shoes","Barefeet"}) { Put(root,"3) "+style+"/modinfo.ini","name="+style+"\naddonfor=3) Outfit Style\n"); Put(root,"3) "+style+"/"+Mesh,style+" mesh"); }
            Put(root,"4! Extra/modinfo.ini","name=4) Optional\naddonfor=Outfit\ndummymod=true\n");
            Put(root,"4) Nails/modinfo.ini","name=Painted nails\naddonfor=4) Optional\n"); Put(root,"4) Nails/"+bodyMaterial,"nails body");
            ModPackage package=Load(root);
            string main=Named(package,"1) Main files").Id, bare=Named(package,"Barefeet").Id, skin=Named(package,"Default").Id, nails=Named(package,"Painted nails").Id;
            foreach (bool replace in new[]{true,false})
            {
                CompositionPlan left=Composer.Plan(package,new[]{main,bare},replace);
                Require(left.CanInstall,"Left-out skin blocked the install: "+Errors(left));
                Require(left.Needs.Any(n=>n.Needed.Name=="2) Skin Options") && left.Warnings.Any(w=>w.Contains("'2) Skin Options'") && w.Contains("esf032_001_01.mesh")),"No note for the left-out material: "+String.Join(" / ",left.Warnings));
                // Default holds only the body material, so the head model is not named (its stock material is the author's choice).
                Require(!left.Warnings.Any(w=>w.Contains("esf032_001_00.mesh")),"The head model was named: "+String.Join(" / ",left.Warnings));
                Require(left.StrictErrors().Any(e=>e.StartsWith("Choose an option in '2) Skin Options'") && e.Contains("'Default', 'Oily', 'Sweaty'")),"The Assistant was not stopped: "+String.Join(" | ",left.StrictErrors()));
                Require(!left.Warnings.Any(w=>w.Contains("has no body material")),"The extra-outfit note says the mod has no material: "+String.Join(" / ",left.Warnings));
                CompositionPlan full=Composer.Plan(package,new[]{main,bare,skin},replace);
                Require(full.Needs.All(n=>n.Needed.Name!="2) Skin Options") && full.StrictErrors().Count==0,"A picked skin still asks: "+String.Join(" | ",full.StrictErrors()));
                // A lone optional extra with the material (painted nails) gives the model its material and asks for nothing.
                CompositionPlan withNails=Composer.Plan(package,new[]{main,bare,nails},replace);
                Require(withNails.Needs.All(n=>n.Needed.Name!="2) Skin Options"),"The nails option did not count as the model's material.");
            }
            // The same model without the skin group: the lone optional extra is no reason to ask.
            Put(root+"-lone","1! Outfit/modinfo.ini","name=Outfit\ndummymod=true\n");
            Put(root+"-lone","1) Barefoot/modinfo.ini","name=Barefoot\naddonfor=Outfit\n"); Put(root+"-lone","1) Barefoot/"+Mesh,"mesh");
            Put(root+"-lone","4! Extra/modinfo.ini","name=4) Optional\naddonfor=Outfit\ndummymod=true\n");
            Put(root+"-lone","4) Nails/modinfo.ini","name=Painted nails\naddonfor=4) Optional\n"); Put(root+"-lone","4) Nails/"+bodyMaterial,"nails body");
            ModPackage lone=Load(root+"-lone");
            CompositionPlan barefoot=Composer.Plan(lone,new[]{Named(lone,"Barefoot").Id},true);
            Require(barefoot.Needs.Count==0 && barefoot.StrictErrors().Count==0,"A barefoot mesh with a lone optional material was flagged: "+String.Join(" | ",barefoot.StrictErrors()));
        }
        private static void NestedBranches(string root)
        {
            Put(root,"modinfo.ini","name=Outfit alternatives\ndummymod=true\ndescription=Choose one\n");
            foreach (string branch in new[]{"A","B"}) { Put(root,branch+"/modinfo.ini","name="+branch+" outfit\n"); Put(root,branch+"/"+Mesh,branch+" mesh"); }
            Put(root,"A/child/modinfo.ini","name=Attached texture\n"); Put(root,"A/child/"+Texture,"extra texture");
            ModPackage package=Load(root);
            Require(Plan(package,"A","A/child").CanInstall,"A branch and its child counted as two alternatives.");
            // 2026-11-23: "Choose one" here comes from the description, a guess: two branches warn, never block.
            CompositionPlan both=Plan(package,"A","B","A/child");
            Require(both.CanInstall && both.Warnings.Any(w=>w.Contains("looks like a choose-one group")),"Competing branches of a guessed group: "+Errors(both));
            Require(!Plan(package,"A/child").CanInstall,"A real contributing parent was not required.");
        }
        private static void CaseHandling(string root)
        {
            Put(root,"Header/modinfo.ini","name=Bundle Header\ndummymod=true\n"); Put(root,"Header/screenshot.PNG","preview marker");
            Put(root,"Main/modinfo.ini","name=Main files\naddonfor=  bUnDlE hEaDeR  \n"); Put(root,"Main/"+Material,"main material");
            Put(root,"Choices/modinfo.ini","name=Outfit choices\naddonfor=BUNDLE HEADER\ndummymod=true\ndescription=Choose one\n");
            Put(root,"Dress/modinfo.ini","name=Dress\naddonfor=OUTFIT CHOICES\n"); Put(root,"Dress/"+Mesh,"dress mesh");
            ModPackage package=Load(root);
            Require(package.Find("main").Id=="Main" && package.Find("HEADER").Id=="Header","Find did not resolve canonical IDs.");
            // Public fixture callers may supply mixed-case ParentIds. A new plan
            // rebuilds the indexes and must apply the same path identity rules.
            package.Find("Main").ParentId="hEaDeR"; package.Find("Choices").ParentId="HEADER"; package.Find("Dress").ParentId="cHoIcEs";
            CompositionPlan plan=Plan(package,"mAiN","DRESS","dress");
            Require(plan.CanInstall && plan.Layers.Select(c=>c.Id).SequenceEqual(new[]{"Main","Dress"}),"Mixed-case IDs changed selection identity: "+Errors(plan));
            Require(Plan(package,"dress").MissingMains.Select(c=>c.Id).SequenceEqual(new[]{"Main"}),"Mixed-case ancestry lost the in-scope main files.");
            Require(Encoding.UTF8.GetString(package.PreviewBytes("dress",""))=="preview marker","Ancestor preview lookup failed after indexing.");
            Require(Named(package,"Dress").ParentId=="cHoIcEs","Indexing unexpectedly rewrote model identity.");
        }
    }
}
