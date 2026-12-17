using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace SlotsInstaller
{
    internal static class ModMigrationChecks
    {
        internal static void Run(string root, FakeProcessProbe probe)
        {
            var f = ReplaceChecks.Create(root,false,ReplaceMethods.Pak);
            string external = Path.Combine(root,"Games","SF6"), lib = Path.Combine(external,"Mods");
            string file = "reframework/autorun/shared.lua", ini = Path.Combine(external,"installed.ini");
            Action<string,string,string> put = (dir,path,text) => ReplaceChecks.Put(dir,path,Encoding.UTF8.GetBytes(text));
            put(lib,"Alpha/modinfo.ini","name=Alpha");
            put(lib,"Beta/modinfo.ini","name=Beta");
            put(lib,"Alpha/"+file,"first"); put(lib,"Beta/"+file,"final");
            put(external,"Backup/"+file,"stock"); put(f.Game,file,"final");
            string manifest = "[Alpha]\ninstalltype=normal\nfile="+file+"\n[Beta]\ninstalltype=invalidate\nfile="+file+"\n";
            File.WriteAllText(ini,manifest);
            f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {external}); };
            var entries = Library.Scan(new[] {lib},null);
            File.WriteAllText(ini,manifest.Replace("[Alpha]","[Alpha"));
            ReplaceChecks.Refused(delegate { ModMigration.Scan(f.Engine,entries,null); },"unreadable");
            File.WriteAllText(ini,manifest.Replace("[Beta]","[Beta"));
            ReplaceChecks.Refused(delegate { ModMigration.Scan(f.Engine,entries,null); },"unreadable");
            File.WriteAllText(ini,"file=unassigned.lua\n"+manifest);
            ReplaceChecks.Refused(delegate { ModMigration.Scan(f.Engine,entries,null); },"unreadable");
            File.WriteAllText(ini,"GameInstallService=Steam\nModName=Lost\n"+manifest);
            ReplaceChecks.Refused(delegate { ModMigration.Scan(f.Engine,entries,null); },"unreadable");
            // Newer versions of the other manager write their own settings above the first mod (a player's report, 1.3).
            string settings = "GameInstallService=Steam\r\nGameInstallPath=T:\\SteamLibrary\\steamapps\\common\\Street Fighter 6\r\n";
            File.WriteAllText(ini,settings+manifest.Replace("\n","\r\n"));
            var withSettings = ModMigration.Scan(f.Engine,entries,null);
            ReplaceChecks.Require(withSettings.Rows.Count == 2 && withSettings.Rows[0].Section == "Alpha" && withSettings.Rows[1].Section == "Beta" &&
                withSettings.Rows.All(r => r.Files.Count == 1),"settings above the first mod were not skipped");
            File.WriteAllText(ini,settings);
            ReplaceChecks.Require(FluffyInstalls.Parse(File.ReadAllText(ini),external,true).Count == 0,"settings alone read as a mod");
            File.WriteAllText(ini,manifest);
            var preview = ModMigration.Scan(f.Engine,entries.Where(e => !e.SourcePath.EndsWith("Beta")).ToList(),null);
            ReplaceChecks.Require(preview.Rows[1].Problem != null,"missing archive reported ready");
            ReplaceChecks.Refused(delegate { preview.SaveHandoff(f.Engine,null); },"Resolve every mod");
            ModMigration.Match(preview.Rows[1],PackageReader.Load(Path.Combine(lib,"Beta"),null),null);
            ReplaceChecks.Require(preview.SharedDetails(preview.Rows[0]).Contains("Beta"),"lost conflict winner");
            put(f.Game,file,"drift");
            ReplaceChecks.Refused(delegate { preview.SaveHandoff(f.Engine,null); },"doesn't match the file in the game");
            put(f.Game,file,"final");
            string copy = Path.Combine(root,"other-copy");
            put(copy,"modinfo.ini","name=Alternative");
            put(copy,file,"different download");
            ModMigration.Match(preview.Rows[0],PackageReader.Load(copy,null),null);
            ReplaceChecks.Refused(delegate { preview.SaveHandoff(f.Engine,null); },"Mods folder");
            ReplaceChecks.Require(!File.Exists(ModMigration.Pending(f.Engine)),"saved a mismatched covered layer");
            put(copy,file,"first");
            ModMigration.Match(preview.Rows[0],PackageReader.Load(copy,null),null);
            preview.SaveHandoff(f.Engine,null);
            preview.Forget(f.Engine);
            ModMigration.Match(preview.Rows[0],PackageReader.Load(Path.Combine(lib,"Alpha"),null),null);
            preview.SaveHandoff(f.Engine,null);
            string pending = ModMigration.Pending(f.Engine);
            var plan = ReplaceEngine.ReadJsonShared<ModMigration>(pending);
            plan.CompatibilityChecked = false;
            ReplaceChecks.Refused(delegate { plan.Waiting(f.Engine); },"Keep the remaining mods installed");
            plan.CompatibilityChecked = true;
            ReplaceChecks.Refused(delegate { plan.Restore(f.Engine,null); },"uninstall all");
            File.WriteAllText(ini,"garbled");
            ReplaceChecks.Refused(delegate { plan.Restore(f.Engine,null); },"unreadable");
            File.WriteAllText(ini,"");
            probe.Fluffy = true;
            ReplaceChecks.Refused(delegate { plan.Restore(f.Engine,null); },"Close your other mod manager"); probe.Fluffy = false;
            ReplaceChecks.Refused(delegate { plan.Restore(f.Engine,null); },"back to its original");
            put(f.Game,file,"stock");
            string first = Path.Combine(lib,"Alpha",file);
            var stamp = File.GetLastWriteTimeUtc(first);
            put(lib,"Alpha/"+file,"wrong"); File.SetLastWriteTimeUtc(first,stamp);
            ReplaceChecks.Refused(delegate { plan.Restore(f.Engine,null); },"changed");
            ReplaceChecks.Require(File.Exists(pending) && !f.Engine.JournalPending && File.ReadAllText(f.Engine.GamePath(file)) == "stock","failed import altered baseline");
            put(lib,"Alpha/"+file,"first"); File.SetLastWriteTimeUtc(first,stamp);
            try
            {
                MainForm.BeforeSourceStamp = delegate { MainForm.BeforeSourceStamp = null; put(f.Game,file,"changed during preparation"); };
                ReplaceChecks.Refused(delegate { plan.Restore(f.Engine,null); },"original game file changed");
            }
            finally { MainForm.BeforeSourceStamp = null; }
            ReplaceChecks.Require(File.Exists(pending) && !f.Engine.JournalPending && f.Engine.LoadState().Mods.Count == 0 &&
                File.ReadAllText(f.Engine.GamePath(file)) == "changed during preparation","migration overwrote or adopted the changed original");
            put(f.Game,file,"stock");
            ReplaceEngine.CrashAfterStep = 1;
            try { ReplaceChecks.Refused(delegate { plan.Restore(f.Engine,null); },"crash"); } finally { ReplaceEngine.CrashAfterStep = -1; }
            ReplaceChecks.Require(f.Engine.JournalPending && File.Exists(pending),"interrupted migration lost its recovery information");
            plan.Restore(f.Engine,null);
            var state = f.Engine.LoadState();
            ReplaceChecks.Require(state.Mods.Count == 2 && state.Mods[0].Name == "Beta" && File.ReadAllText(f.Engine.GamePath(file)) == "final","wrong migration winner");
            DurableFile.WriteJson(pending,plan); // Simulate shutdown after committing ownership, before retiring the plan.
            plan.Restore(f.Engine,null);
            ReplaceChecks.Require(!File.Exists(pending) && f.Engine.LoadState().Generation == state.Generation,"replayed a committed migration");
            f.Engine.UninstallForGood(state.Mods[0].Id,DriftChoice.Refuse,null);
            ReplaceChecks.Require(File.ReadAllText(f.Engine.GamePath(file)) == "first","lost overwritten layer");
            f.Engine.UninstallForGood(state.Mods[1].Id,DriftChoice.Refuse,null);
            ReplaceChecks.Require(File.ReadAllText(f.Engine.GamePath(file)) == "stock","lost original game file");
        }

        internal static void Compatibility(string root)
        {
            var f = ReplaceChecks.Create(Path.Combine(root,"blocked"),false,ReplaceMethods.Pak);
            string external = Path.Combine(f.Root,"External"), lib = Path.Combine(external,"Mods");
            string ini = Path.Combine(external,"installed.ini");
            f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {external}); };
            Action<string,string,string,string> blocked = delegate(string name,string file,string metadata,string error)
            {
                ReplaceChecks.Put(lib,name+"/modinfo.ini",Encoding.UTF8.GetBytes(metadata));
                ReplaceChecks.Put(lib,name+"/"+file,Encoding.UTF8.GetBytes("active"));
                ReplaceChecks.Put(f.Game,file,Encoding.UTF8.GetBytes("active"));
                string manifest = "["+name+"]\nfile="+file;
                File.WriteAllText(ini,manifest);
                var preview = ModMigration.Scan(f.Engine,Library.Scan(new[] {lib},null),null);
                ReplaceChecks.Refused(delegate { preview.SaveHandoff(f.Engine,null); },error);
                ReplaceChecks.Require(!File.Exists(ModMigration.Pending(f.Engine)) && File.ReadAllText(ini) == manifest &&
                    File.ReadAllText(f.Engine.GamePath(file)) == "active" && f.Engine.LoadState().Mods.Count == 0,"failed preview changed the active setup");
            };
            blocked("Patch",ReplaceChecks.P1,"name=Patch","patch PAK");
            blocked("Upstream",LoaderCostumePak.PluginPath,"name=Costume Slots Loader\nauthor=Wael\nversion=1.11.0","upstream");
            foreach (string method in new[] {ReplaceMethods.Loose,""})
            {
                var fw = ReplaceChecks.Create(Path.Combine(root,method == "" ? "automatic" : "loose"),true,method);
                string setup = Path.Combine(fw.Root,"External"), mods = Path.Combine(setup,"Mods");
                byte[] dll = Encoding.UTF8.GetBytes("external framework"), mesh = Encoding.UTF8.GetBytes("outfit mesh");
                ReplaceChecks.Put(mods,"Framework/modinfo.ini",Encoding.UTF8.GetBytes("name=Framework"));
                ReplaceChecks.Put(mods,"Framework/dinput8.dll",dll); ReplaceChecks.Put(fw.Game,"dinput8.dll",dll);
                ReplaceChecks.Put(mods,"Outfit/modinfo.ini",Encoding.UTF8.GetBytes("name=Outfit"));
                ReplaceChecks.Put(mods,"Outfit/"+ReplaceChecks.V5,mesh); ReplaceChecks.Put(fw.Game,ReplaceChecks.V5,mesh);
                File.WriteAllText(Path.Combine(setup,"installed.ini"),"[Outfit]\nfile="+ReplaceChecks.V5+"\n[Framework]\nfile=dinput8.dll");
                fw.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {setup}); };
                var preview = ModMigration.Scan(fw.Engine,Library.Scan(new[] {mods},null),null);
                if (method == ReplaceMethods.Loose) ReplaceChecks.Refused(delegate { preview.SaveHandoff(fw.Engine,null); },"Enable the loose");
                File.WriteAllText(LooseLoader.ConfigPath(fw.Game),LooseLoader.EnabledKey+"=true");
                preview.SaveHandoff(fw.Engine,null);
                File.Delete(Path.Combine(setup,"installed.ini")); File.Delete(fw.Engine.GamePath("dinput8.dll")); File.Delete(fw.Engine.GamePath(ReplaceChecks.V5));
                var plan = ReplaceEngine.ReadJsonShared<ModMigration>(ModMigration.Pending(fw.Engine));
                plan.Restore(fw.Engine,null);
                var state = fw.Engine.LoadState();
                ReplaceChecks.Require(state.Method == ReplaceMethods.Loose && state.Deployed.All(x => x.Zeroed.Count == 0) &&
                    state.Mods.Count == 2 && File.ReadAllBytes(fw.Engine.GamePath("dinput8.dll")).SequenceEqual(dll) &&
                    File.ReadAllBytes(fw.Engine.GamePath(ReplaceChecks.V5)).SequenceEqual(mesh),"failed to restore the framework and outfit together with the loose method");
            }
        }

        // 17 Dec 2026: the other manager lists one entry per option. A download's options come over as one ordinary record
        // (Options tab ticks them, switching options works) unless another mod between them would lose or win a file by it.
        internal static void Joined(string root)
        {
            const string main = "natives/stm/product/ui/joined_main.user.2", skin = "natives/stm/product/ui/joined_skin.user.2",
                shoes = "natives/stm/product/ui/joined_shoes.user.2", other = "natives/stm/product/ui/joined_other.user.2";
            foreach (bool apart in new[] { false, true })
            {
                var f = ReplaceChecks.Create(Path.Combine(root,apart ? "apart" : "joined"),true,ReplaceMethods.Loose);
                File.WriteAllText(LooseLoader.ConfigPath(f.Game),LooseLoader.EnabledKey+"=true");
                string setup = Path.Combine(f.Root,"External"), lib = Path.Combine(setup,"Mods"), ini = Path.Combine(setup,"installed.ini");
                f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {setup}); };
                Action<string,string> put = (path,text) => ReplaceChecks.Put(lib,path,Encoding.UTF8.GetBytes(text));
                put("Pack/Main files/modinfo.ini","name=Main files"); put("Pack/Main files/"+main,"main"); put("Pack/Main files/"+skin,"plain skin");
                put("Pack/Oily skin/modinfo.ini","name=Oily skin"); put("Pack/Oily skin/"+skin,"oily skin");
                put("Pack/Shoes/modinfo.ini","name=Shoes"); put("Pack/Shoes/"+shoes,"shoes");
                put("Other/modinfo.ini","name=Other"); put("Other/"+other,"other");
                if (apart) put("Other/"+skin,"other skin");
                // Install order: Main files, Other, Oily skin, Shoes; apart: Other sits above Oily skin and wins its skin.
                var order = apart ? new[] { "Main files", "Oily skin", "Other", "Shoes" } : new[] { "Main files", "Other", "Oily skin", "Shoes" };
                var listed = new Dictionary<string,string[]> { { "Main files", new[] { main, skin } }, { "Oily skin", new[] { skin } }, { "Shoes", new[] { shoes } },
                    { "Other", apart ? new[] { other, skin } : new[] { other } } };
                File.WriteAllText(ini,String.Concat(order.Select(s => "[" + s + "]\r\nModName=" + s + "\r\ninstalltype=normal\r\n" + String.Concat(listed[s].Select(p => "file=" + p + "\r\n")))));
                var won = new Dictionary<string,string> { { main, "main" }, { skin, apart ? "other skin" : "oily skin" }, { shoes, "shoes" }, { other, "other" } };
                foreach (var w in won) ReplaceChecks.Put(f.Game,w.Key,Encoding.UTF8.GetBytes(w.Value));
                var preview = ModMigration.Scan(f.Engine,Library.Scan(new[] {lib},null),null);
                ReplaceChecks.Require(preview.Rows.Count == 4 && preview.Rows.All(r => r.Problem == null),"joined fixture rows: " + String.Join(" | ",preview.Rows.Select(r => r.Name + ": " + r.Problem)));
                preview.SaveHandoff(f.Engine,null);
                File.Delete(ini); foreach (string path in won.Keys) File.Delete(f.Engine.GamePath(path));
                ReplaceEngine.ReadJsonShared<ModMigration>(ModMigration.Pending(f.Engine)).Restore(f.Engine,null);
                var state = f.Engine.LoadState();
                Func<string,string> game = path => File.ReadAllText(f.Engine.GamePath(path));
                ReplaceChecks.Require(won.All(w => game(w.Key) == w.Value),(apart ? "apart" : "joined") + ": a file changed winner: " + String.Join(", ",won.Select(w => game(w.Key))));
                var pack = state.Mods.Where(m => m.SourcePath.EndsWith("Pack")).ToList();
                if (apart)
                {
                    ReplaceChecks.Require(state.Mods.Count == 4 && pack.Count == 3 && pack.All(m => m.PresetLayer && m.SelectedIds.Count == 1),"options were joined though a mod between them wins a file: " +
                        String.Join(", ",state.Mods.Select(m => m.Name + (m.PresetLayer ? " (layer)" : ""))));
                    continue;
                }
                ReplaceChecks.Require(state.Mods.Count == 2 && pack.Count == 1 && !pack[0].PresetLayer && state.Mods[0] == pack[0] && pack[0].Name == PresetInstaller.CleanName(PackageReader.Load(pack[0].SourcePath,null).Name) &&
                    new HashSet<string>(pack[0].SelectedIds).SetEquals(new[] { "Main files", "Oily skin", "Shoes" }) && !state.Mods[1].PresetLayer,
                    "a download's options did not come over as one ordinary record on top: " + String.Join(", ",state.Mods.Select(m => m.Name + " [" + String.Join("+",m.SelectedIds) + "]" + (m.PresetLayer ? " (layer)" : ""))));
                // The Mod library can now switch its options (Oily skin off): no ordered-preset block, the plain skin returns.
                ModPackage package = PackageReader.Load(pack[0].SourcePath,null);
                CompositionPlan plain = Composer.Plan(package,new[] { "Main files", "Shoes" },true);
                ReplaceChecks.Require(ReplacePlanner.OrderedPresetBlock(state,plain,pack[0].Id) == null,"switching a joined record's options is still blocked");
                ReplacePlan replaced;
                ReplacePlanner.PrepareAndInstall(plain,null,f.Engine,"Pack",false,pack[0].Id,out replaced);
                state = f.Engine.LoadState();
                ReplaceChecks.Require(game(skin) == "plain skin" && game(shoes) == "shoes" && state.Mods.Count == 2 &&
                    new HashSet<string>(state.Mods.Single(m => m.SourcePath.EndsWith("Pack")).SelectedIds).SetEquals(new[] { "Main files", "Shoes" }),"switching the joined record's options: " + game(skin));
            }
            // Review (17 Dec 2026): two options ship one texture under its current and its old ending. The installer keeps one
            // copy of such a pair (Main files'), but the other manager put Alt skin's on top: these options stay apart.
            {
                var f = ReplaceChecks.Create(Path.Combine(root,"suffix"),true,ReplaceMethods.Loose);
                File.WriteAllText(LooseLoader.ConfigPath(f.Game),LooseLoader.EnabledKey+"=true");
                string setup = Path.Combine(f.Root,"External"), lib = Path.Combine(setup,"Mods"), ini = Path.Combine(setup,"installed.ini");
                f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {setup}); };
                string current = ReplaceChecks.V2, old = ReplaceChecks.V2.Replace(".tex.241101895",".tex.143230113");
                byte[] mainTex = ReplaceChecks.Tex(128), altTex = ReplaceChecks.Tex(128);
                altTex[altTex.Length - 1] ^= 0x5A;
                ReplaceChecks.Put(lib,"Pack/Main files/modinfo.ini",Encoding.UTF8.GetBytes("name=Main files")); ReplaceChecks.Put(lib,"Pack/Main files/"+current,mainTex);
                ReplaceChecks.Put(lib,"Pack/Alt skin/modinfo.ini",Encoding.UTF8.GetBytes("name=Alt skin")); ReplaceChecks.Put(lib,"Pack/Alt skin/"+old,altTex);
                File.WriteAllText(ini,"[Main files]\r\nModName=Main files\r\ninstalltype=normal\r\nfile="+current+"\r\n[Alt skin]\r\nModName=Alt skin\r\ninstalltype=normal\r\nfile="+current+"\r\n");
                ReplaceChecks.Put(f.Game,current,altTex);
                var preview = ModMigration.Scan(f.Engine,Library.Scan(new[] {lib},null),null);
                ReplaceChecks.Require(preview.Rows.Count == 2 && preview.Rows.All(r => r.Problem == null),"suffix fixture rows: " + String.Join(" | ",preview.Rows.Select(r => r.Name + ": " + r.Problem)));
                preview.SaveHandoff(f.Engine,null);
                File.Delete(ini); File.Delete(f.Engine.GamePath(current));
                ReplaceEngine.ReadJsonShared<ModMigration>(ModMigration.Pending(f.Engine)).Restore(f.Engine,null);
                var mods = f.Engine.LoadState().Mods;
                ReplaceChecks.Require(mods.Count == 2 && mods.All(m => m.PresetLayer) && !File.ReadAllBytes(f.Engine.GamePath(current)).SequenceEqual(mainTex),
                    "options with one texture under two endings were joined, or Main files' copy replaced the winner: " + String.Join(", ",mods.Select(m => m.Name + (m.PresetLayer ? " (layer)" : ""))));
            }
            // The user's test (17 Dec 2026, Marisa C1 Edits): the other manager installed two alternatives of a download (one
            // mesh each), "Edit" then "Edit - No wraps". The game showed only the last: one record with that option.
            {
                var f = ReplaceChecks.Create(Path.Combine(root,"alternatives"),true,ReplaceMethods.Loose);
                File.WriteAllText(LooseLoader.ConfigPath(f.Game),LooseLoader.EnabledKey+"=true");
                string setup = Path.Combine(f.Root,"External"), lib = Path.Combine(setup,"Mods"), ini = Path.Combine(setup,"installed.ini");
                f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {setup}); };
                string mesh = ReplaceChecks.V5;
                foreach (string option in new[] { "Edit", "Edit - No wraps", "Edit - No foot wraps" })
                {
                    // NameAsBundle, as in the user's download: one bundle of alternatives, guessed as a choose-one group.
                    ReplaceChecks.Put(lib,"Edits/" + option + "/modinfo.ini",Encoding.UTF8.GetBytes("name=" + option + "\r\nNameAsBundle=Edits"));
                    ReplaceChecks.Put(lib,"Edits/" + option + "/" + mesh,Encoding.UTF8.GetBytes(option + " mesh"));
                }
                File.WriteAllText(ini,"[Edit]\r\nModName=Edit\r\ninstalltype=invalidate\r\nfile="+mesh+"\r\n[Edit - No wraps]\r\nModName=Edit - No wraps\r\ninstalltype=invalidate\r\nfile="+mesh+"\r\n");
                ReplaceChecks.Put(f.Game,mesh,Encoding.UTF8.GetBytes("Edit - No wraps mesh"));
                var preview = ModMigration.Scan(f.Engine,Library.Scan(new[] {lib},null),null);
                ReplaceChecks.Require(preview.Rows.Count == 2 && preview.Rows.All(r => r.Problem == null),"alternatives fixture rows: " + String.Join(" | ",preview.Rows.Select(r => r.Name + ": " + r.Problem)));
                preview.SaveHandoff(f.Engine,null);
                File.Delete(ini); File.Delete(f.Engine.GamePath(mesh));
                ReplaceEngine.ReadJsonShared<ModMigration>(ModMigration.Pending(f.Engine)).Restore(f.Engine,null);
                var mods = f.Engine.LoadState().Mods;
                ReplaceChecks.Require(mods.Count == 1 && !mods[0].PresetLayer && mods[0].SelectedIds.SequenceEqual(new[] { "Edit - No wraps" }) &&
                    File.ReadAllText(f.Engine.GamePath(mesh)) == "Edit - No wraps mesh","alternatives the other manager installed together did not come over as the last one: " +
                    String.Join(", ",mods.Select(m => m.Name + " [" + String.Join("+",m.SelectedIds) + "]" + (m.PresetLayer ? " (layer)" : ""))) + " · " + File.ReadAllText(f.Engine.GamePath(mesh)));
            }
        }

        // 1.0.15 review: the other manager lists old suffixes under their current names and may have repaired a
        // file the way this Manager does; a path this Manager had let go of ("Keep current file") is taken back.
        internal static void Recorded(string root)
        {
            var reference = ReplaceChecks.Create(Path.Combine(root,"reference"),false,ReplaceMethods.Pak);
            var repaired = ReplaceChecks.Install(reference,"modA","Reference");
            var f = ReplaceChecks.Create(Path.Combine(root,"renamed"),false,ReplaceMethods.Pak);
            string setup = Path.Combine(f.Root,"External"), lib = Path.Combine(setup,"Mods"), ini = Path.Combine(setup,"installed.ini");
            f.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {setup}); };
            string source = f.Mod("modA");
            var listed = new List<string>();
            foreach (string file in Directory.GetFiles(source,"*",SearchOption.AllDirectories))
            {
                string rel = file.Substring(source.Length + 1).Replace('\\','/');
                ReplaceChecks.Put(lib,"Colors/" + rel,File.ReadAllBytes(file));
                if (rel.StartsWith("natives/",StringComparison.OrdinalIgnoreCase)) listed.Add(rel.Replace(".tex.143230113",".tex.241101895"));
            }
            bool changed = false;
            foreach (string rel in listed)
            {
                ModFile ours = repaired.Files.Single(x => String.Equals(x.Path,rel,StringComparison.OrdinalIgnoreCase));
                byte[] bytes = File.ReadAllBytes(reference.Engine.GamePath(ours.Path));
                ReplaceChecks.Put(f.Game,rel,bytes);
                string raw = Path.Combine(source,rel.Replace(".tex.241101895",".tex.143230113").Replace('/','\\'));
                if (!File.Exists(raw)) raw = Path.Combine(source,rel.Replace('/','\\'));
                changed |= !File.ReadAllBytes(raw).SequenceEqual(bytes);
            }
            ReplaceChecks.Require(changed && listed.Any(p => p.EndsWith(".tex.241101895") && p.Contains("_albd")),"fixture: no renamed or repaired file to compare");
            File.WriteAllText(ini,"[Colors]\r\ninstalltype=normal\r\n" + String.Concat(listed.Select(p => "file=" + p.Replace('/','\\') + "\r\n")));
            var preview = ModMigration.Scan(f.Engine,Library.Scan(new[] {lib},null),null);
            ReplaceChecks.Require(preview.Rows.Count == 1 && preview.Rows[0].Problem == null,"renamed suffixes did not match their download: " + preview.Rows[0].Problem);
            preview.SaveHandoff(f.Engine,null);
            File.Delete(ini); foreach (string rel in listed) File.Delete(f.Engine.GamePath(rel));
            ReplaceEngine.ReadJsonShared<ModMigration>(ModMigration.Pending(f.Engine)).Restore(f.Engine,null);
            ReplaceChecks.Require(f.Engine.LoadState().Mods.Count == 1 && listed.All(rel => File.Exists(f.Engine.GamePath(rel))),"repaired download not migrated");

            // A kept path: the Manager's Upper over Lower, then the other manager's Outside over both, then Upper uninstalled
            // with "Keep current file". Outside wins the path in the other manager, so it must win it after migration too.
            var k = ReplaceChecks.Create(Path.Combine(root,"kept"),false,ReplaceMethods.Pak);
            string kept = "reframework/autorun/kept.lua", keptSetup = Path.Combine(k.Root,"External"), keptLib = Path.Combine(keptSetup,"Mods");
            k.Engine.FluffyProvider = delegate { return FluffyInstalls.Load(new[] {keptSetup}); };
            ReplaceChecks.Put(k.Mods,"Lower/"+kept,Encoding.UTF8.GetBytes("lower")); ReplaceChecks.Put(k.Mods,"Upper/"+kept,Encoding.UTF8.GetBytes("upper"));
            ReplaceChecks.Install(k,"Lower","Lower"); var upper = ReplaceChecks.Install(k,"Upper","Upper");
            ReplaceChecks.Put(keptSetup,"Backup/"+kept,Encoding.UTF8.GetBytes("upper"));
            ReplaceChecks.Put(keptLib,"Outside/modinfo.ini",Encoding.UTF8.GetBytes("name=Outside")); ReplaceChecks.Put(keptLib,"Outside/"+kept,Encoding.UTF8.GetBytes("outside"));
            ReplaceChecks.Put(k.Game,kept,Encoding.UTF8.GetBytes("outside"));
            File.WriteAllText(Path.Combine(keptSetup,"installed.ini"),"[Outside]\nfile="+kept);
            k.Engine.Uninstall(upper.Id,DriftChoice.KeepCurrent);
            ReplaceChecks.Require(k.Engine.LoadState().Released.Any(r => r.Path == kept),"fixture: the path was not kept");
            ModMigration.Scan(k.Engine,Library.Scan(new[] {keptLib},null),null).SaveHandoff(k.Engine,null);
            File.Delete(Path.Combine(keptSetup,"installed.ini")); ReplaceChecks.Put(k.Game,kept,Encoding.UTF8.GetBytes("upper"));   // its uninstall puts back its backup
            ReplaceEngine.ReadJsonShared<ModMigration>(ModMigration.Pending(k.Engine)).Restore(k.Engine,null);
            var state = k.Engine.LoadState();
            ReplaceChecks.Require(File.ReadAllText(k.Engine.GamePath(kept)) == "outside" && state.Mods[0].Name == "Outside" && !state.Released.Any(r => r.Path == kept),
                "the other manager's winner stayed hidden under a kept file: " + File.ReadAllText(k.Engine.GamePath(kept)));
            k.Engine.UninstallForGood(state.Mods[0].Id,DriftChoice.Refuse,null);
            ReplaceChecks.Require(File.ReadAllText(k.Engine.GamePath(kept)) == "lower","the Manager's own layer lost the path after the migrated one left");
        }
    }
}
