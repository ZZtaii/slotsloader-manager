using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    internal static class InstalledSetUiChecks
    {
        private const BindingFlags PrivateInstance=BindingFlags.Instance|BindingFlags.NonPublic;
        [DllImport("user32.dll")] private static extern bool PostMessage(IntPtr window,int message,IntPtr wParam,IntPtr lParam);
        [DllImport("user32.dll")] private static extern int GetWindowLong(IntPtr window,int index);
        internal static int Run(string outputDirectory)
        {
            string output=Path.Combine(Path.GetFullPath(outputDirectory),"ui-"+Guid.NewGuid().ToString("N"));
            Safety.NoReparseChain(output);Directory.CreateDirectory(output);
            var report=new List<string>(); bool previous=Program.Headless;Program.Headless=true;
            try
            {
                var config=new AppConfig {GameRoot=Path.Combine(output,"fixture-game"),Libraries=new List<string>()};
                string character=Path.Combine(config.CostumeRoot,"Juri");Directory.CreateDirectory(character);
                File.WriteAllText(Path.Combine(character,"A Manual archive.zip"),"opaque archive fixture");
                Directory.CreateDirectory(Path.Combine(character,"B Manual folder","natives"));
                File.WriteAllText(Path.Combine(character,"B Manual folder","natives","fixture.bin"),"manual bytes");
                File.WriteAllText(Path.Combine(character,"D Manual archive.7z"),"opaque second archive fixture");
                CreateManaged(Path.Combine(character,"C Managed outfit"),"C Managed outfit",Guid.NewGuid().ToString("N"));
                string disabledId=Guid.NewGuid().ToString("N");
                CreateManaged(Path.Combine(Path.GetDirectoryName(config.CostumeRoot),".slotsloader-installer-disabled",disabledId),"E Disabled outfit",disabledId);
                Console.WriteLine("Constructing hidden fixture window.");
                using(var form=new MainForm(config))
                {
                    Set(form,"firstLoad",false);form.ShowInTaskbar=false;form.Opacity=0;form.Show();Application.DoEvents();
                    Set(form,"installed",Installer.ListInstalled(config.CostumeRoot));Call(form,"FillInstalled");
                    Call(form,"ShowPage",Get<Panel>(form,"installedPage"));
                    var list=Get<ListView>(form,"installedList");
                    ToolbarChecks.Installed(form,report);
                    Console.WriteLine("Fixture window ready; exercising native selection.");
                    Require(list.MultiSelect && list.Items.Count==5,"Installed list did not enable native multiselect or fixture discovery.");
                    ClickRow(list,0,0);ClickRow(list,2,8);
                    Require(list.SelectedItems.Count==2,"Ctrl-click did not retain both selections.");
                    Call(form,"ShowInstalledSelection");
                    Require(Get<Label>(form,"installedTitle").Text.Contains("2"),"Aggregate title lost selection count.");
                    Require(Get<Button>(form,"removeInstalledButton").Enabled,"Mixed manual/managed removal is unavailable.");
                    Require(!Get<Button>(form,"editInstalledButton").Enabled && !Get<Button>(form,"toggleInstalledButton").Enabled,"Single-outfit action remained enabled for multiple selections.");
                    report.Add("PASS: native Ctrl-click selects separate rows, aggregate details show count, mixed manual/managed uninstall enabled, single-edit actions gated.");
                    ClickRow(list,0,0);ClickRow(list,3,4);
                    Require(list.SelectedItems.Count==4,"Shift-click range selection failed.");
                    report.Add("PASS: native Shift-click selects the contiguous range.");
                    Save(form,output,"installed-multiselect");
                    Get<Button>(form,"clearInstalledSelectionButton").PerformClick();
                    Require(list.SelectedItems.Count==0 && !Get<Button>(form,"removeInstalledButton").Enabled,"Clear left stale removal targets.");
                    // 2.5.4: Clear also puts the character/outfit/type filters back to All; with only a filter set it is enabled.
                    {
                        // 1.0.1: the character filter is the portrait picker (a set of names), the type filter a segmented toggle.
                        var stateFilter=Get<SegmentedChoice>(form,"installedState");var kindFilter=Get<SegmentedChoice>(form,"installedKind");var clear=Get<Button>(form,"clearInstalledSelectionButton");int all=list.Items.Count;
                        Func<int> characters=delegate { return ((System.Collections.Generic.IEnumerable<string>)typeof(MainForm).GetProperty("InstalledCharacterFilter",System.Reflection.BindingFlags.Instance|System.Reflection.BindingFlags.NonPublic).GetValue(form,null)).Count(); };
                        Require(!clear.Enabled,"Clear enabled with nothing to clear.");
                        Call(form,"SetInstalledCharacters",(object)new[]{"Juri"});stateFilter.Choose(1);kindFilter.Choose(1);Application.DoEvents();
                        Require(clear.Enabled && list.SelectedItems.Count==0,"Clear not enabled for set filters.");
                        var picker=Get<PickerButton>(form,"installedCharacterButton");Require(picker.Active && picker.Text=="Extra · Enabled · Juri","The Filters button does not say what is chosen: "+picker.Text);
                        clear.PerformClick();Application.DoEvents();
                        Require(characters()==0 && stateFilter.SelectedIndex==0 && kindFilter.SelectedIndex==0 && picker.Text=="Filters" && !picker.Active && list.Items.Count==all && !clear.Enabled,"Clear did not reset the filters: "+picker.Text+" "+characters()+"/"+stateFilter.SelectedIndex+"/"+kindFilter.SelectedIndex+", rows "+list.Items.Count+" of "+all);
                        report.Add("PASS: Clear also resets the character, outfit and type filters (2.5.4).");
                    }
                    var search=Get<PaddedTextField>(form,"installedSearch");search.Text="A Manual";Application.DoEvents();
                    Require(list.Items.Count==1,"Fixture search did not narrow the list.");
                    Get<Button>(form,"selectAllInstalledButton").PerformClick();
                    Require(list.SelectedItems.Count==1 && list.SelectedItems[0].Text=="A Manual archive.zip","Select all selected a hidden outfit.");
                    Require(Get<Button>(form,"removeInstalledButton").Visible && Get<Button>(form,"removeInstalledButton").Enabled,"Manual archive cannot be explicitly uninstalled.");
                    search.Clear();Application.DoEvents();Get<Button>(form,"selectAllInstalledButton").PerformClick();
                    Require(list.SelectedItems.Count==5,"Select all missed an outfit.");
                    Call(form,"SetBusy",true,"Fixture busy");
                    Require(!Get<Button>(form,"removeInstalledButton").Enabled && !Get<Button>(form,"presetsButton").Enabled,"Busy state permits another mutation.");
                    Call(form,"SetBusy",false,"Ready");
                    report.Add("PASS: Clear removes targets; Select all is limited to visible search results; manual archive action and busy gating work.");
                    foreach(int width in new[]{1232,1110})
                    {
                        form.MinimumSize=Size.Empty;form.ClientSize=new Size(DpiMetrics.Px(form,width),DpiMetrics.Px(form,610));Application.DoEvents();
                        foreach(string field in new[]{"selectAllInstalledButton","clearInstalledSelectionButton","presetsButton","removeInstalledButton"}) CheckFits(Get<Control>(form,field),field);
                        Require(list.Height>=DpiMetrics.Px(form,190),"Selection toolbar crowded the installed list.");
                        Require((GetWindowLong(list.Handle,-16)&0x100000)==0,"Installed list retains an unnecessary horizontal scrollbar after resize.");
                        report.Add("PASS: installed selection controls fit "+width+" logical client at "+form.DeviceDpi+" DPI.");
                    }
                    Save(form,output,"installed-minimum");
                    // 1 Dec 2026 (the user: a "juri" search said 7 visible and drew 3 under an empty band): scrolled down, a
                    // search that leaves fewer rows must show them from the top, not keep the old scroll offset.
                    {
                        form.ClientSize=new Size(DpiMetrics.Px(form,1110),DpiMetrics.Px(form,430));Application.DoEvents();
                        int rowHeight=list.GetItemRect(0).Height;                        Require(rowHeight>0 && list.Items.Count*rowHeight>list.ClientSize.Height,"Scroll fixture: the installed rows fit without scrolling ("+list.Items.Count+" x "+rowHeight+" in "+list.ClientSize.Height+").");
                        list.EnsureVisible(list.Items.Count-1);Application.DoEvents();                        Require(list.TopItem!=null && list.TopItem.Index>0,"Scroll fixture: the list did not scroll down.");
                        search.Text="A Manual";Application.DoEvents();
                        Require(list.Items.Count==1 && list.TopItem!=null && list.TopItem.Index==0 && list.GetItemRect(0).Top>=0 && list.GetItemRect(0).Bottom<=list.ClientSize.Height,"A search from a scrolled list left its match out of view: top "+(list.TopItem==null?-1:list.TopItem.Index)+", row at "+list.GetItemRect(0).Top);
                        search.Clear();Application.DoEvents();
                        Require(list.Items.Count==5 && list.TopItem!=null && list.TopItem.Index==0,"Clearing the search did not start at the first row.");
                        Save(form,output,"installed-search-scrolled");
                        report.Add("PASS: a search from a scrolled Installed list shows its matches from the top; clearing it starts at the first row (1 Dec 2026).");
                    }
                    form.Close();
                }
                OutfitSetInfo preset=OutfitSetStore.CreatePreset(config.CostumeRoot,"Weekend & favourites");
                Require(preset.OutfitCount==4,"Preset unexpectedly included disabled outfit.");
                using(var manager=new OutfitSetsForm(config.CostumeRoot))
                {
                    manager.ShowInTaskbar=false;manager.Opacity=0;manager.Show();WaitIdle(manager);
                    var sets=Get<ListView>(manager,"sets");Require(sets.Items.Count==1,"Preset manager did not load saved fixture.");
                    sets.Items[0].Selected=true;Application.DoEvents();
                    Require(Get<Button>(manager,"restore").Enabled && Get<Button>(manager,"delete").Enabled,"Selected preset actions are unavailable.");
                    Require(Rows(manager).Contains("|A Manual archive.zip (Juri)|"),"Preset details omit saved outfits.");
                    var name=Get<PaddedTextField>(manager,"nameInput");name.Text="Another preset";name.LayoutEditor();
                    Require(Math.Abs(name.Editor.Top-(name.Height-name.Editor.Bottom))<=1,"Preset name field is not centered.");
                    Save(manager,output,"presets");
                    manager.Size=manager.MinimumSize;Application.DoEvents();
                    foreach(string field in new[]{"save","switchTo","restore","addMods","update","rename","delete","close","cancel"}) {var control=Get<Control>(manager,field);if(control.Visible)CheckFits(control,field);}
                    Save(manager,output,"presets-minimum");
                    Require(sets.Height>DpiMetrics.Px(manager,100),"Preset list collapses at minimum size: size="+manager.Size+" minimum="+manager.MinimumSize+" client="+manager.ClientSize+" list="+sets.Size);
                    report.Add("PASS: preset manager loads complete named set, lists manual archive, enables selected actions, centers native name field and fits minimum geometry at "+manager.DeviceDpi+" DPI.");
                    manager.Close();
                }
                ScopedPresets(output,report);
                string explanation="Restore “"+new string('W',100)+"”? Missing outfits will be added and identical copies skipped. Different files at an existing name stop the restore. Other installed outfits stay unchanged.";
                using(var confirmation=OutfitSetsForm.CreateConfirmation("Restore saved outfits",explanation,Enumerable.Range(1,80).Select(i=>"Juri / Saved outfit "+i),"Restore outfits",false))
                {
                    confirmation.ShowInTaskbar=false;confirmation.Opacity=0;confirmation.Show();confirmation.Size=confirmation.MinimumSize;Application.DoEvents();
                    var summary=(TextBox)confirmation.Controls.Find("confirmationSummary",true).Single();
                    var names=(TextBox)confirmation.Controls.Find("confirmationOutfits",true).Single();
                    Require(summary.Text==explanation && summary.ScrollBars==ScrollBars.Vertical,"Long confirmation loses scrollable explanation.");
                    Require(names.Lines.Length==80 && names.ScrollBars==ScrollBars.Vertical && names.Height>DpiMetrics.Px(confirmation,65),"Confirmation loses full scrollable outfit list.");
                    Save(confirmation,output,"confirmation-minimum");confirmation.Close();
                    report.Add("PASS: confirmation retains full long preset name and 80 outfit names in separate scrollable areas at minimum geometry.");
                }
                report.Add("All images are hidden native-control renders of generated fixtures, not live desktop captures. No real app Data, game or libraries changed.");
                File.WriteAllLines(Path.Combine(output,"set-ui-checks.txt"),report);Console.WriteLine(String.Join(Environment.NewLine,report));Console.WriteLine("UI fixtures: "+output);return 0;
            }
            catch(Exception error) {report.Add("FAIL: "+error);File.WriteAllLines(Path.Combine(output,"set-ui-checks.txt"),report);Console.WriteLine(String.Join(Environment.NewLine,report));throw;}
            finally {Program.Headless=previous;}
        }
        // 2.4.1: one preset of each scope on a generated game (synthetic PAKs, PAK method) with extra outfits and
        // replacements; the window lists scope and counts, shows the restore choice only for a Both preset, and fits.
        private static void ScopedPresets(string output,List<string> report)
        {
            IProcessProbe previousProbe=GameProcesses.Probe;GameProcesses.Probe=new FakeProcessProbe();
            // 1.0.10: Save reports progress through the window's BackgroundWorker, which needs the UI context (as in the other window checks).
            SynchronizationContext previousContext=SynchronizationContext.Current;bool previousAutoInstall=WindowsFormsSynchronizationContext.AutoInstall;WindowsFormsSynchronizationContext.AutoInstall=false;
            using(var uiContext=new WindowsFormsSynchronizationContext())
            try
            {
                SynchronizationContext.SetSynchronizationContext(uiContext);
                ReplaceChecks.Fixture f=ReplaceChecks.Create(Path.Combine(output,"scope-game"),false,ReplaceMethods.Pak);
                string costumeRoot=Path.Combine(f.Game,"reframework","costume_mods"),character=Path.Combine(costumeRoot,"Juri");
                Directory.CreateDirectory(Path.Combine(character,"Goth Juri","natives"));File.WriteAllText(Path.Combine(character,"Goth Juri","natives","fixture.bin"),"manual bytes");
                File.WriteAllText(Path.Combine(character,"Juri Summer.zip"),"opaque archive fixture");
                ReplaceChecks.Install(f,"modA","Cammy Colors");ReplaceChecks.Install(f,"modB","Cammy Alt");
                OutfitSetStore.CreatePreset(costumeRoot,"Weekend outfits",PresetScope.ExtraOutfits,f.Engine);
                OutfitSetStore.CreatePreset(costumeRoot,"Replacements only",PresetScope.Replacements,f.Engine);
                OutfitSetInfo both=OutfitSetStore.CreatePreset(costumeRoot,"Everything",PresetScope.Both,f.Engine);
                // 1.0.10: the library the window is given holds a twin of the manual archive (another name, same bytes).
                string twin=Path.Combine(output,"scope-library","Summer twin.zip");Directory.CreateDirectory(Path.GetDirectoryName(twin));File.Copy(Path.Combine(character,"Juri Summer.zip"),twin);
                var listed=new List<LibraryEntry>{new LibraryEntry{SourcePath=twin,Size=new FileInfo(twin).Length,Kind="ZIP"}};
                using(var manager=new OutfitSetsForm(costumeRoot,delegate {return f.Engine;},null,delegate {return listed;}))
                {
                    manager.ShowInTaskbar=false;manager.Opacity=0;manager.Show();WaitIdle(manager);
                    var sets=Get<ListView>(manager,"sets");Require(sets.Items.Count==3,"Scoped presets did not load.");
                    var subtitles=sets.Items.Cast<ListViewItem>().Select(i=>OutfitSetsForm.Subtitle((OutfitSetInfo)i.Tag)).ToList();
                    Require(subtitles.Any(t=>t.StartsWith("2 extra outfits · 2 replacements · ")) && subtitles.Any(t=>t.StartsWith("2 replacements · ")) && subtitles.Any(t=>t.StartsWith("2 extra outfits · ") && !t.Contains("replacement")),"Scoped subtitles: "+String.Join(" | ",subtitles));
                    var restoreScope=Get<SegmentedChoice>(manager,"restoreScope");
                    sets.Items.Cast<ListViewItem>().Single(i=>((OutfitSetInfo)i.Tag).Name=="Weekend outfits").Selected=true;Application.DoEvents();
                    Require(!restoreScope.Visible,"The restore choice shows for a preset holding one kind.");
                    foreach(ListViewItem item in sets.Items)item.Selected=false;
                    sets.Items.Cast<ListViewItem>().Single(i=>((OutfitSetInfo)i.Tag).Id==both.Id).Selected=true;Application.DoEvents();
                    Require(restoreScope.Visible && restoreScope.SelectedIndex==(int)PresetScope.Both && Rows(manager).Contains("|[Replacements and tool mods]|Cammy Alt|Cammy Colors|"),"The Both preset lacks its restore choice or contents.");
                    var scope=Get<SegmentedChoice>(manager,"scope");
                    Require(scope.Options.SequenceEqual(new[]{"Extra outfits","Replacements","Both"}) && scope.LabelsFit() && restoreScope.LabelsFit(),"Scope labels are clipped.");
                    foreach(string field in new[]{"save","switchTo","restore","addMods","update","rename","delete","close"}) {var b=Get<Button>(manager,field);Require(b.AccessibleName==b.Text && b.Height==DpiMetrics.Px(manager,32),field+" is not a compact button with a matching accessible name.");}
                    Get<PaddedTextField>(manager,"nameInput").Text="Friday night";
                    Save(manager,output,"presets-scopes");
                    manager.Size=manager.MinimumSize;Application.DoEvents();
                    foreach(string field in new[]{"nameInput","scope","save","switchTo","restore","restoreScope","addMods","update","rename","delete","close"}) CheckFits(Get<Control>(manager,field),field);
                    Require(scope.LabelsFit() && restoreScope.LabelsFit(),"Scope labels are clipped at the minimum size.");
                    Save(manager,output,"presets-scopes-minimum");
                    report.Add("PASS: one preset of each scope lists its counts (\"2 extra outfits · 2 replacements · …\"), the restore choice shows only for a Both preset, compact buttons with matching accessible names, everything fits at the minimum size at "+manager.DeviceDpi+" DPI.");
                    // 1.0.10: Save lists the manual archive's library twin and says what it still copies (the manual folder), with
                    // the size; the new preset is selected so its details list the copy.
                    Require(Rows(manager).Contains("|Goth Juri (Juri · copy · ") && Rows(manager).Contains("|Juri Summer.zip (Juri · copy · "),"The Both preset doesn't mark its copies: "+Rows(manager));
                    manager.Size=new Size(DpiMetrics.Px(manager,840),DpiMetrics.Px(manager,600));Application.DoEvents();
                    Get<PaddedTextField>(manager,"nameInput").Text="Friday night";Get<SegmentedChoice>(manager,"scope").SelectedIndex=(int)PresetScope.Both;Application.DoEvents();
                    Get<Button>(manager,"save").PerformClick();WaitIdle(manager);
                    Require(sets.Items.Count==4 && sets.SelectedItems.Count==1 && ((OutfitSetInfo)sets.SelectedItems[0].Tag).Name=="Friday night","The saved preset is not selected after Save.");
                    var saved=(OutfitSetInfo)sets.SelectedItems[0].Tag;string status=Get<Label>(manager,"status").Text,details=Rows(manager),size=Utilities.FriendlyBytes(saved.Copies.Sum(c=>c.Bytes));
                    Require(saved.Copies.Count==1 && saved.Copies[0].Name=="Juri/Goth Juri" && saved.Outfits.Contains("Juri/Juri Summer.zip"),"Save copied the archive that has a library twin: "+String.Join(", ",saved.Outfits));
                    Require(status=="Saved “Friday night” · 2 extra outfits · 2 replacements · 1 copied ("+size+").","Save status: "+status);
                    Require(details.Contains("|Goth Juri (Juri · copy · "+size+" · added by hand)|"),"Saved preset details: "+details);
                    Save(manager,output,"presets-saved");
                    report.Add("PASS: Save in the window lists a manual archive identical to a library archive instead of copying it, says \"1 copied ("+size+")\" and selects the new preset, whose details list the copy with its size and reason.");
                    SwitchAndEdit(manager,sets,f,costumeRoot,output,report);
                    manager.Close();
                }
                InstalledMenu(output,report);   // here: a thread has one UI context, and disposing it ends them all
            }
            finally {GameProcesses.Probe=previousProbe;SynchronizationContext.SetSynchronizationContext(previousContext);WindowsFormsSynchronizationContext.AutoInstall=previousAutoInstall;}
        }
        // 1.8: the switch's question, its result, Undo, and every edit, in the window.
        private static void SwitchAndEdit(OutfitSetsForm manager,ListView sets,ReplaceChecks.Fixture f,string costumeRoot,string output,List<string> report)
        {
            Func<string> status=()=>Get<Label>(manager,"status").Text,on=()=>String.Join("|",f.Engine.LoadState().Mods.Where(m=>m.Enabled).Select(m=>m.Name));Func<string> names=()=>String.Join("|",sets.Items.Cast<ListViewItem>().Select(i=>i.Text).OrderBy(n=>n,StringComparer.Ordinal));
            Action<string,string[]> act=delegate(string what,string[] with) {manager.ActForTest(what,with);WaitIdle(manager);};Action<string> pick=delegate(string name) {manager.CaptureForTest(name);};string[] no=new string[0];var undo=Get<Button>(manager,"undo");
            int asked=0;string seen="";bool answer=false;OutfitSetsForm.SwitchAnswer=delegate(PresetSwitchForm ask) {asked++;ask.ShowInTaskbar=false;ask.Opacity=0;ask.Show();Application.DoEvents();seen=String.Join("|",ask.ListForTest.Items.Cast<ListViewItem>().Select(i=>i.Text));Require(ask.CanApply,"Switch is disabled.");Save(ask,output,"preset-switch");return answer;};
            OutfitSetsForm.AddAnswer=delegate(PresetAddForm add) {add.ShowInTaskbar=false;add.Opacity=0;add.Show();Application.DoEvents();add.SearchForTest.Text="alt";Application.DoEvents();Require(add.ListForTest.Items.Count==2,"The search in Add mods: "+add.ListForTest.Items.Count);add.Toggle(add.ListForTest.Items[1]);add.SearchForTest.Text="";Save(add,output,"preset-add");return true;};
            try
            {
                f.Engine.SetEnabled(f.Engine.LoadState().Mods.Single(m=>m.Name=="Cammy Alt").Id,false);act("update",no);   // "Friday night" now lacks Cammy Alt
                Require(((OutfitSetInfo)sets.SelectedItems[0].Tag).ReplacementCount==1 && status().StartsWith("Saved “Friday night” · ") && undo.Visible && names()=="Everything|Friday night|Replacements only|Weekend outfits","Update to what's on now: "+status()+" "+names());
                pick("Replacements only");act("switch",no);Require(asked==1 && seen=="Turns on (1)|Cammy Alt" && on()=="Cammy Colors" && status()=="","Cancel of the question: "+seen+" / "+on()+" / "+status());
                Require(undo.Visible,"Cancelling a switch dropped the edit's Undo.");
                answer=true;act("switch",no);Require(on()=="Cammy Alt|Cammy Colors" && status().StartsWith("Switched to “Replacements only”. Restart SF6.") && manager.SwitchUndo!=null && manager.ReplacementsChanged,"Switch: "+on()+" / "+status());
                act("switch",no);Require(asked==2 && status()=="“Replacements only” is already on.","Switch to what is on: "+asked+" "+status());
                act("undo",no);Require(on()=="Cammy Colors" && manager.SwitchUndo==null && !undo.Visible,"Undo of the switch: "+on());
                pick("Friday night");act("switch",no);Require(asked==2,"In use after Undo: "+status());
                pick("Friday night");act("rename",new[]{"Saturday"});Require(names()=="Everything|Replacements only|Saturday|Weekend outfits" && sets.SelectedItems[0].Text=="Saturday","Rename: "+names());
                act("add",no);Require(Rows(manager).EndsWith("|[Replacements and tool mods]|Cammy Alt|Cammy Colors|") && status()=="Added 1 mod to “Saturday”.","Add mods: "+Rows(manager)+" "+status());
                act("remove",new[]{"Cammy Colors","Goth Juri"});Require(Rows(manager).EndsWith("|[Replacements and tool mods]|Cammy Alt|") && !Rows(manager).Contains("Goth Juri") && status()=="Removed 2 mods from the preset.","Remove: "+Rows(manager)+" "+status());
                act("undo",no);Require(Rows(manager).Contains("|Goth Juri (") && Rows(manager).EndsWith("|Cammy Alt|Cammy Colors|"),"Undo of a removal: "+Rows(manager));
                List<string> blinks=HoverChecks.Findings(manager).Where(x=>x.EndsWith("nothing changes")).ToList();Require(blinks.Count==0,"the presets window flickers under the mouse: "+String.Join("; ",blinks));   // the user, 1.8
                var contents=Get<BufferedModList>(manager,"contents");Rectangle cross=PresetRows.CrossBounds(contents,contents.Items[contents.Items.Count-1].Bounds);int at=((cross.Top+cross.Height/2)<<16)|(cross.Left+cross.Width/2);
                contents.EnsureVisible(contents.Items.Count-1);PostMessage(contents.Handle,0x201,new IntPtr(1),new IntPtr(at));PostMessage(contents.Handle,0x202,IntPtr.Zero,new IntPtr(at));Application.DoEvents();WaitIdle(manager);
                Require(Rows(manager).EndsWith("|[Replacements and tool mods]|Cammy Alt|"),"The row's × : "+Rows(manager));
                var all=contents.Items.Cast<ListViewItem>().Where(i=>!((PresetRow)i.Tag).Header).Select(i=>i.Text).ToArray();act("remove",all);Require(status()=="A preset needs at least one mod. Delete the preset instead." && names().Contains("Saturday"),"Emptying: "+status());
                report.Add("PASS: 1.8 the window asks before a switch (Cancel changes nothing), switches, says when a preset is already on, undoes it; update, rename, add with search, remove (also by the row's ×) and Undo of an edit work; an emptied preset is refused.");
            }
            finally {OutfitSetsForm.SwitchAnswer=null;OutfitSetsForm.AddAnswer=null;}
        }
        // 1.8: the Installed page's Add to preset, and the main window's Undo of a switch made in the Presets window.
        private static void InstalledMenu(string output,List<string> report)
        {
            var config=new AppConfig {GameRoot=Path.Combine(output,"menu-game"),Libraries=new List<string>()};string character=Path.Combine(config.CostumeRoot,"Juri"),offId=Guid.NewGuid().ToString("N");
            Directory.CreateDirectory(character);File.WriteAllText(Path.Combine(character,"A Manual archive.zip"),"opaque archive fixture");CreateManaged(Path.Combine(character,"C Managed outfit"),"C Managed outfit",Guid.NewGuid().ToString("N"));
            CreateManaged(Path.Combine(Path.GetDirectoryName(config.CostumeRoot),".slotsloader-installer-disabled",offId),"E Disabled outfit",offId);
            try
            {
                OutfitSetsForm.SwitchAnswer=delegate {return true;};
                using(var form=new MainForm(config))
                {
                    Action idle=delegate {for(int i=0;i<1000 && (i<3 || Get<bool>(form,"busy"));i++){Application.DoEvents();Thread.Sleep(10);}Require(!Get<bool>(form,"busy"),"The main window stayed busy: "+Get<Label>(form,"statusText").Text);};
                    Set(form,"firstLoad",false);form.ShowInTaskbar=false;form.Opacity=0;form.Show();Application.DoEvents();Set(form,"installed",Installer.ListInstalled(config.CostumeRoot));Call(form,"FillInstalled");Call(form,"ShowPage",Get<Panel>(form,"installedPage"));
                    var list=Get<ListView>(form,"installedList");Action<string> pick=delegate(string name) {foreach(ListViewItem item in list.Items)item.Selected=item.Text==name;Application.DoEvents();Require(list.SelectedItems.Count==1,"No row "+name);};
                    pick("A Manual archive.zip");form.NewPresetFromSelection("Picked");idle();
                    var made=OutfitSetStore.PresetNames(config.CostumeRoot);Require(made.Count==1 && made[0].Value=="Picked","New preset from the selection: "+made.Count);
                    pick("E Disabled outfit");var addMenu=(ToolStripMenuItem)list.ContextMenuStrip.Items[0];Require(form.FillPresetMenu(addMenu) && addMenu.DropDownItems.Count==3 && addMenu.DropDownItems[0].Text=="Picked","The Add to preset menu.");
                    form.AddSelectionToPreset(made[0].Key);idle();OutfitSetInfo picked=OutfitSetStore.List(config.CostumeRoot).Entries.Single();Require(picked.OutfitCount==2 && form.UndoLabel=="Added 1 mod to “Picked”","Add to preset: "+picked.OutfitCount+" "+form.UndoLabel);
                    form.PerformUndo();idle();Require(OutfitSetStore.List(config.CostumeRoot).Entries.Single().OutfitCount==1,"Undo of Add to preset.");
                    pick("E Disabled outfit");form.AddSelectionToPreset(OutfitSetStore.PresetNames(config.CostumeRoot)[0].Key);idle();
                    Func<string> state=()=>String.Join("|",Installer.ListInstalled(config.CostumeRoot).Select(o=>(o.Enabled ? "+" : "-")+o.Name).OrderBy(n=>n,StringComparer.Ordinal));string wasOn=state();
                    using(var presets=new OutfitSetsForm(config.CostumeRoot)) {presets.ShowInTaskbar=false;presets.Opacity=0;presets.Show();WaitIdle(presets);presets.CaptureForTest("Picked");presets.ActForTest("switch");WaitIdle(presets);presets.Close();form.AfterPresets(presets);}
                    idle();Require(state()=="+A Manual archive.zip|+E Disabled outfit|-C Managed outfit" && form.UndoLabel=="Switched to “Picked”","After the Presets window: "+state()+" "+form.UndoLabel);
                    form.PerformUndo();idle();Require(state()==wasOn && form.UndoLabel=="","The main window's Undo of a switch: "+state());
                    form.Close();
                }
                report.Add("PASS: 1.8 Installed rows (on or off) go into a new or an existing preset from their menu, with Undo; a switch made in the Presets window can be undone in the main window.");
            }
            finally {OutfitSetsForm.SwitchAnswer=null;}
        }
        private static void CreateManaged(string folder,string name,string id)
        {
            Directory.CreateDirectory(Path.Combine(folder,"natives"));File.WriteAllText(Path.Combine(folder,"natives","fixture.bin"),"managed bytes");
            Json.Write(Path.Combine(folder,".slots-installer.json"),new InstallManifest {Id=id,Character="Juri",Name=name,SourcePath="fixture-source-"+id+".zip",CreatedUtc=DateTime.UtcNow.ToString("o"),SelectedIds=new List<string>{"main"},Sha256=new Dictionary<string,string>{{"natives/fixture.bin",new string('a',64)}}});
        }
        private static void ClickRow(ListView list,int index,int modifiers)
        {
            list.Items[index].EnsureVisible();Rectangle row=list.Items[index].Bounds;int point=((row.Top+row.Height/2)<<16)|(Math.Min(row.Right-5,row.Left+70)&0xffff);
            // Native ListView may enter its drag-detection message loop on down;
            // queue both messages so that loop can consume the matching release.
            PostMessage(list.Handle,0x201,new IntPtr(modifiers|1),new IntPtr(point));PostMessage(list.Handle,0x202,new IntPtr(modifiers),new IntPtr(point));Application.DoEvents();
        }
        private static string Rows(Form manager) {return "|"+String.Join("|",Get<ListView>(manager,"contents").Items.Cast<ListViewItem>().Select(i=>(PresetRow)i.Tag).Select(r=>r.Header ? "["+r.Text+"]" : r.Text+(r.Note.Length>0 ? " ("+r.Note+")" : "")))+"|";}
        private static void WaitIdle(Form form)
        {
            DateTime deadline=DateTime.UtcNow.AddSeconds(15);do {Application.DoEvents();Thread.Sleep(10);if(!Get<bool>(form,"busy"))return;}while(DateTime.UtcNow<deadline);
            throw new InvalidOperationException("Preset UI worker did not finish.");
        }
        private static void CheckFits(Control c,string name)
        {
            Require(c.Visible && c.Width>0 && c.Height>0,name+" is missing.");
            Control parent=c.Parent;Rectangle inside=new Rectangle(parent.Padding.Left,parent.Padding.Top,parent.ClientSize.Width-parent.Padding.Horizontal,parent.ClientSize.Height-parent.Padding.Vertical);
            Require(inside.Contains(c.Bounds),name+" is clipped: "+c.Bounds+" parent="+inside);
        }
        private static T Get<T>(object o,string name) {return (T)o.GetType().GetField(name,PrivateInstance).GetValue(o);}
        private static void Set(object o,string name,object value) {o.GetType().GetField(name,PrivateInstance).SetValue(o,value);}
        private static object Call(object o,string name,params object[] args) {return o.GetType().GetMethod(name,PrivateInstance).Invoke(o,args);}
        // Review PNGs only (nothing reads them back): test.ps1 -Full or SLOTSLOADER_RENDER=1.
        private static void Save(Control c,string path,string name) {if(!TestTier.Render) return;using(var bitmap=new Bitmap(c.Width,c.Height)){c.DrawToBitmap(bitmap,new Rectangle(Point.Empty,bitmap.Size));bitmap.Save(Path.Combine(path,name+"-"+c.DeviceDpi+".png"),ImageFormat.Png);}}
        private static void Require(bool value,string message) {if(!value)throw new InvalidOperationException(message);}
    }
}
