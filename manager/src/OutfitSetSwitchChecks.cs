#if CHECKS
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace SlotsInstaller
{
    // 1.8: switching to a preset, its Undo, and editing presets (OutfitSetSwitch.cs, ReplaceSwitch.cs, OutfitSetEdit.cs).
    internal static partial class OutfitSetChecks
    {
        private sealed class Was { internal Dictionary<string,string> Game,Outfits; internal string Mods; }
        private static string ModsText(ScopeFixture s) { return String.Join("|",s.Engine.LoadState().Mods.Select(m=>(m.Enabled ? "+" : "-")+m.Name+"#"+m.Id)); }
        private static string On(ScopeFixture s) { return String.Join("|",s.Engine.LoadState().Mods.Where(m=>m.Enabled).Select(m=>m.Name)); }
        private static string OutfitsOn(ScopeFixture s) { return String.Join("|",Installer.ListInstalled(s.CostumeRoot).Where(o=>o.Enabled).Select(o=>o.Name).OrderBy(n=>n,StringComparer.Ordinal)); }
        private static Was Now(ScopeFixture s) { return new Was {Game=GameFiles(s),Outfits=Outfits(s),Mods=ModsText(s)}; }
        private static void Same(Was before,ScopeFixture s,string context)
        {
            Require(before.Mods==ModsText(s),context+": mods or order differ.\n"+before.Mods+"\n"+ModsText(s));
            SameGame(before.Game,GameFiles(s),context); Equal(before.Outfits,Outfits(s),context+": outfits differ.");
        }
        private static string Names(IEnumerable<SwitchLine> lines) { return String.Join("|",lines.Select(l=>l.Name)); }
        private static string PlanText(PresetSwitchPlan p) { return "on "+Names(p.TurnsOn)+"; off "+Names(p.TurnsOff)+"; in "+Names(p.Installs)+"; missing "+Names(p.Missing)+"; stays "+Names(p.StaysOn)+"; tools "+Names(p.ToolsOn)+(p.Reorders ? "; order" : "")+(p.Blocker==null ? "" : "; "+p.Blocker); }
        private static string InUseNames(ScopeFixture s) { List<OutfitSetInfo> all=OutfitSetStore.List(s.CostumeRoot).Entries.ToList(); HashSet<string> ids=OutfitSetStore.InUse(s.CostumeRoot,all,s.Engine); return String.Join("|",all.Where(e=>ids.Contains(e.Id)).Select(e=>e.Name).OrderBy(n=>n,StringComparer.Ordinal)); }
        private static InstalledOutfit Outfit(ScopeFixture s,string name) { return Installer.ListInstalled(s.CostumeRoot).Single(o=>o.Name==name); }
        private static void PutOutfit(ScopeFixture s,string source,string character,string name,params string[] options)
        {
            ModPackage package=PackageReader.Load(source,"");
            HashSet<string> picked=options.Length==0 ? new HashSet<string>(Composer.DefaultSelection(package)) : new HashSet<string>(package.Components.Where(c=>options.Contains(c.Name)).Select(c=>c.Id));
            Installer.Install(Composer.Plan(package,picked),s.CostumeRoot,character,name,"",false);
        }
        // One: Managed A + Colors. Two: Managed B + Alt. Two is on; both hold the manual zip; Script Pack is on and in neither.
        private static ScopeFixture TwoPresets(string root,bool copies,out OutfitSetInfo one,out OutfitSetInfo two)
        {
            ScopeFixture s=CreateScope(root);
            Func<string,OutfitSetInfo> save=name=>copies ? OutfitSetStore.CreateCopyPreset(s.CostumeRoot,name,PresetScope.Both,s.Engine) : OutfitSetStore.CreatePreset(s.CostumeRoot,name,PresetScope.Both,s.Engine);
            s.Engine.SetEnabled(s.B.Id,false); s.Engine.SetEnabled(s.Script.Id,false); one=save("One");
            s.Engine.SetEnabled(s.A.Id,false); s.Engine.SetEnabled(s.B.Id,true); Installer.SetEnabled(Outfit(s,"Managed A"),s.CostumeRoot,false);
            PutOutfit(s,Path.Combine(root,"outfit-source"),"Ingrid","Managed B"); two=save("Two");
            s.Engine.SetEnabled(s.Script.Id,true);
            return s;
        }

        private static void CancelAt(string stage,Action action)
        {
            bool seen=false;
            using(var cts=new System.Threading.CancellationTokenSource())
            using(OperationContext.Begin(cts.Token,delegate(OperationProgress p) { if(p.CanCancel && p.Stage.StartsWith(stage,StringComparison.Ordinal)) {seen=true;cts.Cancel();} })) Cancelled(action);
            Require(seen,"The switch never reached "+stage+".");
        }
        private static void SwitchBoth(string root)
        {
            foreach(bool copies in new[]{false,true})
            {
                OutfitSetInfo one,two; ScopeFixture s=TwoPresets(root+(copies ? "c" : "l"),copies,out one,out two); Was before=Now(s);
                Require(InUseNames(s)=="Two","In use before: "+InUseNames(s));   // the tool mod that is on besides doesn't count
                PresetSwitchPlan plan=OutfitSetStore.PlanSwitch(s.CostumeRoot,one,PresetScope.Both,s.Engine);
                Require(PlanText(plan)=="on Ingrid · Managed A|Cammy Colors; off Ingrid · Managed B|Cammy Alt; in ; missing ; stays ; tools Script Pack","Plan: "+PlanText(plan));
                Same(before,s,"Planning a switch");
                int history=HistoryStore.Default.Events().Count;
                PresetSwitchResult r=OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Both,s.Engine,false);
                Require(On(s)=="Slotsloader|Script Pack|Cammy Colors" && OutfitsOn(s)=="Managed A|Manual zip.zip" && r.On==2 && r.Off==2 && r.Installed==0 && r.Missing.Count==0 && r.Notes.Count==0,"After the switch: "+On(s)+" / "+OutfitsOn(s)+" "+r.On+"/"+r.Off+"/"+r.Installed+" "+String.Join(" ",r.Notes));
                Require(InUseNames(s)=="One" && Installer.ListInstalled(s.CostumeRoot).Count==3 && s.Engine.LoadState().Mods.Count==4,"Something left with the switch, or One isn't in use: "+InUseNames(s));
                List<HistoryEvent> events=HistoryStore.Default.Events().Skip(history).ToList();
                Require(events.Count(e=>e.Kind==HistoryKinds.PresetSwitch && e.Name=="One")==1 && events.All(e=>e.Kind==HistoryKinds.PresetSwitch || e.Via==HistoryKinds.PresetSwitch),"History of a switch: "+String.Join(", ",events.Select(e=>e.Kind+" "+e.Name+" "+e.Via)));
                Require(OutfitSetStore.UndoSwitch(s.CostumeRoot,r.Undo,s.Engine,new CheckRecycleBin())=="","Undo left something.");
                Same(before,s,"Undo of a switch");
                // The tick: tool mods too, never Slotsloader.
                r=OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Both,s.Engine,true);
                Require(On(s)=="Slotsloader|Cammy Colors","Tool mods off: "+On(s));
                OutfitSetStore.UndoSwitch(s.CostumeRoot,r.Undo,s.Engine,new CheckRecycleBin()); Same(before,s,"Undo with tool mods");
                // Only a part of it.
                r=OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.ExtraOutfits,s.Engine,false);
                Require(ModsText(s)==before.Mods && OutfitsOn(s)=="Managed A|Manual zip.zip" && r.Undo.Mods==null,"Only the extra outfits: "+On(s)+" / "+OutfitsOn(s));
                OutfitSetStore.UndoSwitch(s.CostumeRoot,r.Undo,null,new CheckRecycleBin()); Same(before,s,"Undo of the outfits part");
                r=OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Replacements,s.Engine,false);
                Require(On(s)=="Slotsloader|Script Pack|Cammy Colors" && OutfitsOn(s)=="Managed B|Manual zip.zip","Only the replacements: "+On(s)+" / "+OutfitsOn(s));
                OutfitSetStore.UndoSwitch(s.CostumeRoot,r.Undo,s.Engine,new CheckRecycleBin()); Same(before,s,"Undo of the replacements part");
            }
        }
        private static void SwitchOrder(string root)
        {
            ScopeFixture s=CreateScope(root); OutfitSetInfo set=OutfitSetStore.CreatePreset(s.CostumeRoot,"Order",PresetScope.Replacements,s.Engine);
            File.WriteAllBytes(Safety.Under(s.CostumeRoot,"Juri/Another.zip"),new byte[] {80,75,3,4,9});
            s.Engine.Move(s.A.Id,-2); Was before=Now(s); Require(On(s)=="Slotsloader|Cammy Colors|Script Pack|Cammy Alt","Fixture order: "+On(s));
            PresetSwitchPlan plan=OutfitSetStore.PlanSwitch(s.CostumeRoot,set,PresetScope.Both,s.Engine);
            Require(PlanText(plan)=="on ; off ; in ; missing ; stays ; tools ; order" && InUseNames(s)=="","A changed order: "+PlanText(plan));   // no word of outfits: it holds none
            PresetSwitchResult r=OutfitSetStore.Switch(s.CostumeRoot,set,PresetScope.Both,s.Engine,false);
            Require(On(s)=="Slotsloader|Script Pack|Cammy Alt|Cammy Colors" && InUseNames(s)=="Order","Saved order: "+On(s));
            OutfitSetStore.UndoSwitch(s.CostumeRoot,r.Undo,s.Engine,new CheckRecycleBin()); Same(before,s,"Undo of an order change");
        }
        private static void SwitchInstalls(string root)
        {
            foreach(bool copies in new[]{false,true})
            {
                OutfitSetInfo one,two; ScopeFixture s=TwoPresets(root+(copies ? "c" : "l"),copies,out one,out two);
                UninstallAll(s,"Cammy Colors"); OutfitSetStore.UninstallOutfits(s.CostumeRoot,new[]{Outfit(s,"Managed A")},new CheckRecycleBin()); File.Delete(Safety.Under(s.CostumeRoot,"Juri/Manual zip.zip"));
                File.WriteAllBytes(Safety.Under(s.CostumeRoot,"Juri/Dropped in.zip"),new byte[] {80,75,3,4,7,7});
                Was before=Now(s); PresetSwitchPlan plan=OutfitSetStore.PlanSwitch(s.CostumeRoot,one,PresetScope.Both,s.Engine);
                Require(Names(plan.Installs).Split('|').OrderBy(n=>n,StringComparer.Ordinal).SequenceEqual(new[]{"Cammy Colors","Ingrid · Managed A","Juri · Manual zip.zip"}) && Names(plan.StaysOn)=="Juri · Dropped in.zip" && plan.StaysOn[0].Why==OutfitSetStore.ManualWhy && Names(plan.TurnsOff)=="Ingrid · Managed B|Cammy Alt","Plan with installs: "+PlanText(plan));
                PresetSwitchResult r=OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Both,s.Engine,false);
                Require(On(s)=="Cammy Colors|Slotsloader|Script Pack" && OutfitsOn(s)=="Dropped in.zip|Managed A|Manual zip.zip" && r.Installed==3 && r.Missing.Count==0,"Installed by the switch: "+On(s)+" / "+OutfitsOn(s)+" "+r.Installed+" "+String.Join(" ",r.Notes));
                Require(OutfitSetStore.UndoSwitch(s.CostumeRoot,r.Undo,s.Engine,new CheckRecycleBin())=="","Undo of installs left something."); Same(before,s,"Undo of installs");
                // Cancelled while it prepares, and a damaged copy in the middle: everything is as before.
                if(!copies) { CancelAt("Preparing ",delegate { OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Both,s.Engine,false); }); Same(before,s,"A cancelled switch"); }
                else
                {
                    string file=Directory.EnumerateFiles(Path.Combine(one.Folder,"replacements"),"*",SearchOption.AllDirectories).First(p=>new FileInfo(p).Length>0); byte[] bytes=File.ReadAllBytes(file); bytes[0]^=0x55; File.WriteAllBytes(file,bytes);
                    Refused(delegate { OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Both,s.Engine,false); }); Same(before,s,"A failed switch");
                }
            }
            // Mods gone from the library: they are named, the rest happens.
            OutfitSetInfo a,b; ScopeFixture m=TwoPresets(root+"m",false,out a,out b);
            UninstallAll(m,"Cammy Colors"); OutfitSetStore.UninstallOutfits(m.CostumeRoot,new[]{Outfit(m,"Managed A")},new CheckRecycleBin());
            Directory.Move(m.R.Mod("modA"),m.R.Mod("modA")+" gone"); Directory.Move(Path.Combine(m.R.Root,"outfit-source"),Path.Combine(m.R.Root,"outfit-gone"));
            Was was=Now(m); PresetSwitchPlan missing=OutfitSetStore.PlanSwitch(m.CostumeRoot,a,PresetScope.Both,m.Engine);
            Require(Names(missing.Missing)=="Ingrid · Managed A|Cammy Colors" && missing.Missing.All(l=>l.Why==OutfitSetStore.NoSourceWhy),"Missing: "+PlanText(missing));
            PresetSwitchResult left=OutfitSetStore.Switch(m.CostumeRoot,a,PresetScope.Both,m.Engine,false);
            Require(left.Missing.SequenceEqual(new[]{"Ingrid · Managed A","Cammy Colors"}) && On(m)=="Slotsloader|Script Pack" && OutfitsOn(m)=="Manual zip.zip","The rest of the switch: "+On(m)+" / "+OutfitsOn(m)+" "+String.Join("|",left.Missing));
            Require(OutfitSetsForm.SwitchSummary("One",left)=="Switched to “One”. Restart SF6. Not on: Ingrid · Managed A, Cammy Colors."+(left.Message.Length>0 ? " "+left.Message : ""),"Result line: "+OutfitSetsForm.SwitchSummary("One",left));
            OutfitSetStore.UndoSwitch(m.CostumeRoot,left.Undo,m.Engine,new CheckRecycleBin()); Same(was,m,"Undo with missing mods");
        }
        // The same mod with other options: the preset's goes in beside it, the other is only turned off.
        private static void SwitchOptions(string root)
        {
            ScopeFixture s=CreateScope(root); string mod=Path.Combine(root,"options"),mesh2=Mesh;
            foreach(string n in new[]{"One","Two"}) { Put(mod,n+"/modinfo.ini","name="+n+"\nNameAsBundle=Options\n"); Put(mod,n+"/"+mesh2,"mesh of "+n); }
            PutOutfit(s,mod,"Ingrid","Choice","One"); OutfitSetInfo set=OutfitSetStore.CreatePreset(s.CostumeRoot,"With One",PresetScope.ExtraOutfits,s.Engine);
            OutfitSetStore.UninstallOutfits(s.CostumeRoot,new[]{Outfit(s,"Choice")},new CheckRecycleBin()); PutOutfit(s,mod,"Ingrid","Choice","Two"); Was before=Now(s);
            PresetSwitchPlan plan=OutfitSetStore.PlanSwitch(s.CostumeRoot,set,PresetScope.Both,s.Engine);
            Require(Names(plan.Installs)=="Ingrid · Choice" && Names(plan.TurnsOff)=="Ingrid · Choice","Other options: "+PlanText(plan));
            PresetSwitchResult r=OutfitSetStore.Switch(s.CostumeRoot,set,PresetScope.Both,s.Engine,false);
            List<InstalledOutfit> both=Installer.ListInstalled(s.CostumeRoot).Where(o=>o.Name=="Choice").ToList();
            Require(both.Count==2 && File.ReadAllText(Safety.Under(both.Single(o=>o.Enabled).Folder,Mesh))=="mesh of One" && File.ReadAllText(Safety.Under(both.Single(o=>!o.Enabled).Folder,Mesh))=="mesh of Two" && InUseNames(s)=="With One","Both versions must be kept, the preset's on: "+both.Count+" "+String.Join(" ",r.Notes));
            OutfitSetStore.UndoSwitch(s.CostumeRoot,r.Undo,null,new CheckRecycleBin()); Same(before,s,"Undo of other options");
            // Its mod is gone: the version that is on stays on, and says so.
            Directory.Move(mod,mod+" gone"); plan=OutfitSetStore.PlanSwitch(s.CostumeRoot,set,PresetScope.Both,s.Engine);
            Require(Names(plan.StaysOn)=="Ingrid · Choice" && plan.StaysOn[0].Why==OutfitSetStore.KeptWhy && !plan.InUse && plan.TurnsOff.Count==0,"Other options without the mod: "+PlanText(plan));
            OutfitSetStore.Switch(s.CostumeRoot,set,PresetScope.Both,s.Engine,false); Require(OutfitsOn(s).Contains("Choice"),"The present version was lost.");
        }
        // A full copy names its outfit by id; the installed one keeps the id through Edit options and Add to outfit.
        private static void SwitchOtherVersion(string root)
        {
            ScopeFixture s=CreateScope(root); string mod=Path.Combine(root,"options"),part=Path.Combine(root,"part");
            foreach(string n in new[]{"One","Two"}) { Put(mod,n+"/modinfo.ini","name="+n+"\nNameAsBundle=Options\n"); Put(mod,n+"/"+Mesh,"mesh of "+n); }
            Put(part,"modinfo.ini","name=Part\n"); Put(part,Mesh.Replace(".mesh.230110883","_part_albd.tex.241101895"),"part");
            Action<string> options=n=> { ModPackage p=PackageReader.Load(mod,""); Installer.Install(Composer.Plan(p,p.Components.Where(c=>c.Name==n).Select(c=>c.Id)),s.CostumeRoot,"Ingrid","Choice","",true); };
            PutOutfit(s,mod,"Ingrid","Choice","One"); OutfitSetInfo set=OutfitSetStore.CreateCopyPreset(s.CostumeRoot,"Copy",PresetScope.ExtraOutfits,s.Engine);
            Func<PresetSwitchPlan> plan=()=>OutfitSetStore.PlanSwitch(s.CostumeRoot,set,PresetScope.ExtraOutfits,s.Engine); Require(plan().InUse && InUseNames(s)=="Copy","The saved version: "+PlanText(plan()));
            options("Two"); PresetSwitchPlan other=plan();
            Require(!other.InUse && InUseNames(s)=="" && Names(other.StaysOn)=="Ingrid \u00B7 Choice" && other.StaysOn[0].Why==OutfitSetStore.OtherWhy && !other.Changes,"Other options: "+PlanText(other));
            Was before=Now(s); PresetSwitchResult r=OutfitSetStore.Switch(s.CostumeRoot,set,PresetScope.ExtraOutfits,s.Engine,false); Same(before,s,"A switch with the outfit in another version");
            Require(String.Join("|",r.Notes)=="Ingrid \u00B7 Choice: "+OutfitSetStore.OtherWhy+"." && r.On+r.Off+r.Installed==0,"Notes: "+String.Join("|",r.Notes));
            // Off: neither turned on as the saved one nor put in beside it (both would have one id).
            Installer.SetEnabled(Outfit(s,"Choice"),s.CostumeRoot,false); before=Now(s); other=plan(); Require(Names(other.Missing)=="Ingrid \u00B7 Choice" && !other.InUse && !other.Changes,"Off, other options: "+PlanText(other));
            OutfitSetStore.Switch(s.CostumeRoot,set,PresetScope.ExtraOutfits,s.Engine,false); Same(before,s,"A switch with another version off");
            OutfitSetRestoreResult add=OutfitSetStore.Restore(s.CostumeRoot,set,PresetScope.ExtraOutfits,s.Engine); Same(before,s,"Add with another version off");
            Require(add.Restored==0 && add.Skipped==2 && String.Join("|",add.Notes)=="Ingrid \u00B7 Choice: "+OutfitSetStore.OtherWhy+".","Add: "+add.Restored+" "+String.Join("|",add.Notes));
            // The saved options again: it is the saved one, also under a library name that changed; an added part makes it another.
            Installer.SetEnabled(Outfit(s,"Choice"),s.CostumeRoot,true); options("One"); Require(plan().InUse,"The saved options again: "+PlanText(plan()));
            Directory.Move(mod,mod+" renamed"); mod+=" renamed"; options("One"); Require(plan().InUse,"The same mod under another name: "+PlanText(plan()));
            ModPackage extra=PackageReader.Load(part,""); Installer.AddToOutfit(Outfit(s,"Choice"),s.CostumeRoot,Installer.SelectionFiles(extra,extra.Components.Select(c=>c.Id)),""); Require(!plan().InUse && Names(plan().StaysOn)=="Ingrid \u00B7 Choice","With an added part: "+PlanText(plan()));
        }
        private static void SwitchConverted(string root)
        {
            ScopeFixture s=CreateScope(root); string rar=Path.Combine(root,"Looks.7z"),zip=Path.Combine(root,"Looks.zip"); File.WriteAllBytes(rar,new byte[] {1,2,3}); File.WriteAllBytes(zip,new byte[] {80,75,5,6});
            ArchiveInstalls.Install(rar,s.CostumeRoot,"Juri","Looks"); OutfitSetInfo set=OutfitSetStore.CreatePreset(s.CostumeRoot,"All looks",PresetScope.ExtraOutfits,s.Engine);
            OutfitSetStore.UninstallOutfits(s.CostumeRoot,new[]{Installer.ListInstalled(s.CostumeRoot).Single(o=>o.WholeArchive)},new CheckRecycleBin()); File.Delete(rar);
            OutfitSetStore.ConvertSource(s.CostumeRoot,rar,zip,null,null,null,0); set=Fresh(s,set); Was before=Now(s);
            PresetSwitchResult r=OutfitSetStore.Switch(s.CostumeRoot,set,PresetScope.ExtraOutfits,s.Engine,false); Require(r.Installed==1 && File.Exists(Safety.Under(s.CostumeRoot,"Juri/Looks.zip")),"The converted archive: "+r.Installed+" "+String.Join(" ",r.Notes));
            Require(OutfitSetStore.UndoSwitch(s.CostumeRoot,r.Undo,s.Engine,new CheckRecycleBin())=="","Undo left something."); Same(before,s,"Undo of a converted archive");
        }
        private static void AddPakMod(string root)
        {
            foreach(bool copies in new[]{false,true})
            {
                ScopeFixture s=CreateScope(root+(copies ? "c" : "l")); ReplaceMod pak=ReplaceChecks.Install(s.R,"badPak","Numbered PAK"); byte[] foreign={9,9,9},own=File.ReadAllBytes(s.Engine.GamePath(pak.Files.Single().Path));
                OutfitSetInfo set=copies ? OutfitSetStore.CreateCopyPreset(s.CostumeRoot,"PAK",PresetScope.Both,s.Engine) : OutfitSetStore.CreatePreset(s.CostumeRoot,"PAK",PresetScope.Both,s.Engine);
                Func<ReplaceMod> now=()=>s.Engine.LoadState().Find(pak.Id);
                Action off=delegate { s.Engine.SetEnabled(new[]{pak.Id,s.A.Id},false); Installer.SetEnabled(Outfit(s,"Managed A"),s.CostumeRoot,false); File.WriteAllBytes(s.Engine.GamePath(now().Files.Single().Path),foreign); };
                string first=pak.Files.Single().Path; off();
                OutfitSetRestoreResult r=OutfitSetStore.Restore(s.CostumeRoot,set,PresetScope.Both,s.Engine);
                Require(r.ReplacementsRestored==2 && r.Restored==1 && r.Notes.Count==0 && now().Enabled && now().Files.Single().Path!=first && File.ReadAllBytes(s.Engine.GamePath(now().Files.Single().Path)).SequenceEqual(own) && File.ReadAllBytes(s.Engine.GamePath(first)).SequenceEqual(foreign),"A taken number: "+r.ReplacementsRestored+"/"+r.Restored+" "+String.Join("|",r.Notes));
                // Its stored copy is gone: it stays off and is named; the other mod and the outfit go on.
                off(); File.Delete(s.Engine.StoreFile(s.Engine.LoadState(),now(),now().Files.Single())); int skipped=r.ReplacementsSkipped;
                r=OutfitSetStore.Restore(s.CostumeRoot,set,PresetScope.Both,s.Engine);
                Require(!now().Enabled && s.Engine.LoadState().Find(s.A.Id).Enabled && Outfit(s,"Managed A").Enabled && r.ReplacementsRestored==1 && r.ReplacementsSkipped==skipped && r.Restored==1 && r.Notes.Count==1 && r.Notes[0].StartsWith("Numbered PAK: not restored. ",StringComparison.Ordinal),"One that can't go on: "+r.ReplacementsRestored+"/"+r.ReplacementsSkipped+"/"+r.Restored+" "+String.Join("|",r.Notes));
            }
        }
        private static void SwitchRefused(string root,FakeProcessProbe probe)
        {
            OutfitSetInfo one,two; ScopeFixture s=TwoPresets(root,false,out one,out two); Was before=Now(s);
            probe.Game=true;
            try
            {
                Require(OutfitSetStore.PlanSwitch(s.CostumeRoot,one,PresetScope.Both,s.Engine).Blocker=="Close SF6 to switch presets." && OutfitSetStore.PlanSwitch(s.CostumeRoot,one,PresetScope.ExtraOutfits,s.Engine).Blocker==null && OutfitSetStore.PlanSwitch(s.CostumeRoot,two,PresetScope.Both,s.Engine).Blocker==null,"Blocker while SF6 runs.");
                Refused(delegate { OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Both,s.Engine,false); }); Same(before,s,"A refused switch");
            }
            finally { probe.Game=false; }
            // An interrupted change and Turn outfit mods off are refused the same way.
            File.WriteAllText(s.Engine.JournalPath,"{}");
            Require((OutfitSetStore.PlanSwitch(s.CostumeRoot,one,PresetScope.Both,s.Engine).Blocker ?? "").StartsWith("An interrupted game-file change"),"Blocker with a journal."); Refused(delegate { OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Both,s.Engine,false); });
            File.Delete(s.Engine.JournalPath); Same(before,s,"A switch refused for a journal");
            s.Engine.SetModsOff(true); Was off=Now(s); Require(OutfitSetStore.PlanSwitch(s.CostumeRoot,one,PresetScope.Both,s.Engine).Blocker=="Outfit mods are turned off. Turn them back on first.","Blocker with outfit mods off.");
            Refused(delegate { OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Both,s.Engine,false); }); Same(off,s,"A switch refused while mods are off"); s.Engine.SetModsOff(false); Same(before,s,"Mods on again");
            string manifest=Path.Combine(one.Folder,"set.json"); File.AppendAllText(manifest," ");
            Refused(delegate { OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Both,s.Engine,false); }); Same(before,s,"A preset that changed meanwhile");
            // Add stays additive: what is on stays, what is only off comes on.
            OutfitSetRestoreResult r=OutfitSetStore.Restore(s.CostumeRoot,Fresh(s,one),PresetScope.Both,s.Engine);
            Require(r.Restored==1 && r.ReplacementsRestored==1 && On(s)=="Slotsloader|Script Pack|Cammy Alt|Cammy Colors" && OutfitsOn(s)=="Managed A|Managed B|Manual zip.zip" && Installer.ListInstalled(s.CostumeRoot).Count==3,"Add: "+On(s)+" / "+OutfitsOn(s));
        }

        private static PresetItem Item(OutfitSetInfo set,string name) { return set.Items.Single(i=>i.Name==name); }
        private static void SameSet(Dictionary<string,string> before,OutfitSetInfo now,string context) { Equal(before,Inventory(now.Folder),context); }
        private static OutfitSetInfo Changed(ScopeFixture s,OutfitSetInfo set,PresetEdit edit,out PresetEditUndo undo)
        {
            Was before=Now(s); OutfitSetInfo made=OutfitSetStore.Edit(s.CostumeRoot,set,edit,s.Engine,null,out undo); Same(before,s,"Editing a preset");
            Require(!Directory.Exists(set.Folder) && OutfitSetStore.List(s.CostumeRoot).Entries.Count(e=>e.Name==made.Name)==1,"An edit left two presets.");
            OutfitSetStore.VerifyForTest(s.CostumeRoot,made); return Fresh(s,made);
        }
        private static void Editing(string root)
        {
            OutfitSetInfo one,two; ScopeFixture s=TwoPresets(root+"l",false,out one,out two); PresetEditUndo undo;
            Require(RowText(one)=="[Extra outfits]|Managed A (Ingrid)|Manual zip.zip (Juri · copy · "+Utilities.FriendlyBytes(7)+" · added by hand)|[Replacements and tool mods]|Cammy Colors|","Items: "+RowText(one));
            var files=Inventory(one.Folder); OutfitSetInfo start=one;
            one=Changed(s,one,new PresetEdit {Name="  First  "},out undo);
            Require(one.Name=="First" && one.CreatedUtc==start.CreatedUtc && RowText(one)==RowText(start),"Rename: "+one.Name+" "+RowText(one));
            OutfitSetStore.UndoEdit(s.CostumeRoot,undo); one=Fresh(s,start); SameSet(files,one,"Undo of a rename");
            foreach(string bad in new[]{"two","  ","a\nb"}) Refused(delegate { OutfitSetStore.Edit(s.CostumeRoot,one,new PresetEdit {Name=bad},s.Engine,null,out undo); }); SameSet(files,Fresh(s,one),"A refused name");
            // Add an outfit that is off and replacements that are on and off; they keep the load order.
            List<InstalledOutfit> outfits; List<ReplaceMod> mods; OutfitSetStore.Addable(s.CostumeRoot,one,s.Engine,out outfits,out mods);
            Require(outfits.Select(o=>o.Name).SequenceEqual(new[]{"Managed B"}) && String.Join("|",mods.Select(m=>m.Name))=="Script Pack|Cammy Alt","Offered to add: "+String.Join("|",outfits.Select(o=>o.Name))+" / "+String.Join("|",mods.Select(m=>m.Name)));
            Installer.SetEnabled(outfits[0],s.CostumeRoot,false); s.Engine.SetEnabled(s.Script.Id,false); OutfitSetStore.Addable(s.CostumeRoot,one,s.Engine,out outfits,out mods);
            var add=new PresetEdit(); add.Outfits.AddRange(outfits); add.Mods.AddRange(mods.Select(m=>m.Id)); one=Changed(s,one,add,out undo);
            Require(RowText(one).StartsWith("[Extra outfits]|Managed A (Ingrid)|Managed B (Ingrid)|Manual zip.zip (") && RowText(one).EndsWith("|[Replacements and tool mods]|Script Pack|Cammy Alt|Cammy Colors|"),"Added: "+RowText(one));
            OutfitSetStore.Addable(s.CostumeRoot,one,s.Engine,out outfits,out mods); Require(outfits.Count+mods.Count==0,"Still offered: "+outfits.Count+"/"+mods.Count);
            OutfitSetStore.Switch(s.CostumeRoot,one,PresetScope.Both,s.Engine,false); Require(On(s)=="Slotsloader|Script Pack|Cammy Alt|Cammy Colors" && OutfitsOn(s)=="Managed A|Managed B|Manual zip.zip" && InUseNames(s)=="One","Switch to the edited preset: "+On(s)+" / "+OutfitsOn(s)+" "+InUseNames(s));
            // Remove one of each kind, a copy among them: only the preset loses it.
            var remove=new PresetEdit(); remove.Remove.Add(Item(one,"Manual zip.zip")); remove.Remove.Add(Item(one,"Cammy Alt")); one=Changed(s,one,remove,out undo);
            Require(RowText(one)=="[Extra outfits]|Managed A (Ingrid)|Managed B (Ingrid)|[Replacements and tool mods]|Script Pack|Cammy Colors|" && !Directory.EnumerateFileSystemEntries(Path.Combine(one.Folder,"payload")).Any() && File.Exists(Safety.Under(s.CostumeRoot,"Juri/Manual zip.zip")),"Removed: "+RowText(one));
            var all=new PresetEdit(); all.Remove.AddRange(one.Items); files=Inventory(one.Folder); Refused(delegate { OutfitSetStore.Edit(s.CostumeRoot,one,all,s.Engine,null,out undo); }); SameSet(files,Fresh(s,one),"Emptying a preset");
            // Every replacement out: it holds extra outfits only, and a switch to it leaves replacements alone.
            var none=new PresetEdit(); none.Remove.AddRange(one.Items.Where(i=>i.Replacement)); one=Changed(s,one,none,out undo); Require(one.Scope==PresetScope.ExtraOutfits && one.ReplacementCount==0,"Scope after removing: "+one.Scope);
            // Update to what's on now: the kinds it holds, the same name.
            Installer.SetEnabled(Outfit(s,"Managed B"),s.CostumeRoot,false); Was now=Now(s); one=Fresh(s,OutfitSetStore.UpdateToNow(s.CostumeRoot,one,s.Engine,null,out undo)); Same(now,s,"Updating a preset");
            Require(one.Name=="One" && one.Scope==PresetScope.ExtraOutfits && RowText(one).StartsWith("[Extra outfits]|Managed A (Ingrid)|Manual zip.zip ("),"Updated: "+RowText(one));
            OutfitSetStore.UndoEdit(s.CostumeRoot,undo); Require(OutfitSetStore.List(s.CostumeRoot).Entries.Count(e=>e.Name=="One")==1,"Undo of an update.");
            // Another version of a saved mod takes its place; a new preset of chosen mods.
            OutfitSetInfo chosen=OutfitSetStore.CreateFrom(s.CostumeRoot,"Chosen",new PresetEdit {Mods={s.A.Id,s.Script.Id}},s.Engine,null);
            Require(RowText(chosen)=="[Replacements and tool mods]|Script Pack|Cammy Colors|","New preset of chosen mods: "+RowText(chosen));
            Refused(delegate { OutfitSetStore.CreateFrom(s.CostumeRoot,"chosen",new PresetEdit {Mods={s.A.Id}},s.Engine,null); }); Refused(delegate { OutfitSetStore.CreateFrom(s.CostumeRoot,"Loader",new PresetEdit {Mods={s.Loader.Id}},s.Engine,null); });
            OutfitSetStore.DropReplaced(s.CostumeRoot); Require(!Directory.Exists(Path.Combine(s.R.Game,"reframework",".slotsloader-installer-set-staging")) || !Directory.EnumerateFileSystemEntries(Path.Combine(s.R.Game,"reframework",".slotsloader-installer-set-staging")).Any(),"Replaced versions were left behind.");
        }
        // Full copies (before 1.0.8): removing keeps the format, adding makes a list of it; a write that fails leaves the old one.
        private static void EditingOld(string root)
        {
            OutfitSetInfo one,two; ScopeFixture s=TwoPresets(root,true,out one,out two); PresetEditUndo undo; Func<OutfitSetInfo,string> format=e=>(string)Manifest(e)["Format"];
            var files=Inventory(two.Folder); OutfitSetInfo old=two;
            var remove=new PresetEdit(); remove.Remove.Add(Item(two,"Manual zip.zip")); two=Changed(s,two,remove,out undo);
            Require(format(two)=="sf6-slotsloader-outfit-set-v2" && RowText(two)=="[Extra outfits]|Managed B (Ingrid)|[Replacements and tool mods]|Cammy Alt|","A full copy with one mod less: "+format(two)+" "+RowText(two));
            OutfitSetStore.UndoEdit(s.CostumeRoot,undo); two=Fresh(s,old); SameSet(files,two,"Undo on a full copy");
            remove=new PresetEdit(); remove.Remove.Add(Item(two,"Cammy Alt")); two=Changed(s,two,remove,out undo); Require(format(two)=="sf6-slotsloader-outfit-set-v1" && two.Scope==PresetScope.ExtraOutfits,"A full copy without replacements: "+format(two));
            two=Changed(s,two,new PresetEdit {Mods={s.Script.Id}},out undo); Require(format(two)=="sf6-slotsloader-outfit-set-v3" && RowText(two).EndsWith("|[Replacements and tool mods]|Script Pack|"),"A full copy with a mod added: "+format(two)+" "+RowText(two));
            // The copies still go in after the edits (they are links to the same files).
            OutfitSetStore.UninstallOutfits(s.CostumeRoot,Installer.ListInstalled(s.CostumeRoot),new CheckRecycleBin());
            PresetSwitchResult r=OutfitSetStore.Switch(s.CostumeRoot,two,PresetScope.Both,s.Engine,false); Require(OutfitsOn(s)=="Managed B|Manual zip.zip" && r.Installed==2 && r.Missing.Count==0,"Copies of an edited preset: "+OutfitsOn(s)+" "+String.Join(" ",r.Notes));
            files=Inventory(one.Folder); string lost=Directory.EnumerateFiles(Path.Combine(one.Folder,"payload"),"*",SearchOption.AllDirectories).First(); File.Delete(lost);
            Refused(delegate { OutfitSetStore.Edit(s.CostumeRoot,one,new PresetEdit {Name="Damaged"},s.Engine,null,out undo); }); Require(Directory.Exists(one.Folder) && !OutfitSetStore.List(s.CostumeRoot).Entries.Any(e=>e.Name=="Damaged"),"A failed edit replaced the preset.");
        }
    }
}
#endif
