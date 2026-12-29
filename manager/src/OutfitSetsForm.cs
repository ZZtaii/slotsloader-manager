using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    internal sealed class OutfitSetsForm : Form
    {
        private readonly string costumeRoot;
        private readonly Func<ReplaceEngine> engineFactory;
        private readonly Func<ReplaceEngine,bool,bool> ensureLooseLoader;
        private readonly Func<IEnumerable<LibraryEntry>> libraryEntries;   // 1.0.10: the Mod library's list (read on the UI thread at Save)
        private readonly BufferedModList sets,contents;   // 1.8: the presets, and the selected one's mods
        private readonly PaddedTextField nameInput,renameInput;
        private readonly SegmentedChoice scope,restoreScope;   // what to save; which part of a preset holding both kinds is shown and used
        private readonly FlatButton save,switchTo,restore,addMods,update,rename,delete,close,cancel,undo;
        private readonly Label status,title;
        private readonly TextBox notes;   // what the last switch or Add couldn't do
        private readonly TableLayoutPanel detail;
        private readonly FlowLayoutPanel tools;
        private readonly ProgressBar progress;
        private readonly ImageList rows;
        private bool busy,closeRequested,fittingList,renaming;
        private HashSet<string> inUse=new HashSet<string>();
        private List<string> restoreNotes=new List<string>(); private string restoreNotesId;   // 1.0.8: the last restore's notes
        private CancellationTokenSource cancellation;
        private Action undoStep; private PresetEditUndo editUndo;
        internal bool Changed {get;private set;}
        // 2.4.1: a restore installed replacements (the main window refreshes its replacement list).
        internal bool ReplacementsChanged {get;private set;}
        internal bool OutfitsChanged {get;private set;}
        internal bool Edited {get;private set;}
        internal string LastChange="";   // what the last change to what's on said (the main window repeats it)
        // 1.8: the last switch, while nothing else changed what's on: the main window offers its Undo too.
        internal PresetSwitchUndo SwitchUndo {get;private set;}
        // Tests: answers the switch's question (null = the dialog; headless without it = Cancel).
        internal static Func<PresetSwitchForm,bool> SwitchAnswer;
        internal static Func<PresetAddForm,bool> AddAnswer;

        internal const string HelpText="Turn on the mods you like, then save them as a preset under a name.";

        internal static bool ShowPresets(IWin32Window owner,string costumeRoot) {return ShowPresets(owner,costumeRoot,null,null);}
        // 2.4.1: engine = the main window's replace engine (Fluffy roots included); ensureLooseLoader = its loose file
        // loader question (MainForm.EnsureLooseLoader). Without them the window builds an engine from the settings
        // and refuses natives replacements while the loader is off unless "Don't ask again" was chosen.
        internal static bool ShowPresets(IWin32Window owner,string costumeRoot,Func<ReplaceEngine> engine,Func<ReplaceEngine,bool,bool> ensureLooseLoader)
        {
            using(var form=new OutfitSetsForm(costumeRoot,engine,ensureLooseLoader)) {form.ShowDialog(owner);return form.Changed;}
        }
        internal OutfitSetsForm(string costumeRoot):this(costumeRoot,null,null) {}
        internal OutfitSetsForm(string costumeRoot,Func<ReplaceEngine> engineFactory,Func<ReplaceEngine,bool,bool> ensureLooseLoader):this(costumeRoot,engineFactory,ensureLooseLoader,null) {}
        // 1.0.10: library = the Mod library's listed mods, so a manual drop identical to a library archive is listed, not copied.
        internal OutfitSetsForm(string costumeRoot,Func<ReplaceEngine> engineFactory,Func<ReplaceEngine,bool,bool> ensureLooseLoader,Func<IEnumerable<LibraryEntry>> library)
        {
            this.costumeRoot=costumeRoot;this.engineFactory=engineFactory;this.ensureLooseLoader=ensureLooseLoader;libraryEntries=library;SuspendLayout();
            AutoScaleDimensions=new SizeF(96F,96F);AutoScaleMode=AutoScaleMode.Dpi;Name="presetsForm";
            Text="Presets";ClientSize=new Size(920,600);StartPosition=FormStartPosition.CenterParent;
            Font=Palette.Normal;BackColor=Palette.Background;ForeColor=Palette.Text;ShowInTaskbar=false;MinimizeBox=false;AppBranding.Apply(this);
            var layout=new TableLayoutPanel {Dock=DockStyle.Fill,ColumnCount=2,RowCount=3,Padding=new Padding(18),Margin=Padding.Empty};
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,38));layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,62));
            // save row · presets and the selected one's mods · status and buttons in one row (1.8: no empty strip between them)
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute,32+Rhythm.AfterAction));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute,32+Rhythm.AfterAction));
            var naming=new TableLayoutPanel {Dock=DockStyle.Fill,ColumnCount=3,RowCount=1,Margin=new Padding(0,0,0,Rhythm.AfterAction)};
            naming.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));naming.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,330));naming.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,80));
            naming.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            nameInput=new PaddedTextField {Dock=DockStyle.Fill,Margin=new Padding(0,0,8,0),PlaceholderText="Save what's on now as…",AccessibleName="New preset name"};
            scope=new SegmentedChoice(PresetScopes.Labels) {Dock=DockStyle.Fill,Margin=new Padding(0,0,8,0),AccessibleName="Include"};
            scope.Descriptions[0]="Enabled extra outfits in costume_mods.";
            scope.Descriptions[1]="Enabled replacements and tool mods, with their order and options. Slotsloader is left out (updates manage it).";
            scope.Descriptions[2]="Extra outfits and replacements.";
            scope.SelectedIndex=(int)PresetScopes.LastSaveScope();
            scope.SelectionChanged+=delegate {PresetScopes.RememberSaveScope((PresetScope)scope.SelectedIndex);};
            save=ActionButton("Save",80,SavePreset);save.Dock=DockStyle.Fill;save.Margin=Padding.Empty;
            naming.Controls.Add(nameInput,0,0);naming.Controls.Add(scope,1,0);naming.Controls.Add(save,2,0);layout.Controls.Add(naming,0,0);layout.SetColumnSpan(naming,2);
            rows=new ImageList {ImageSize=new Size(1,54),ColorDepth=ColorDepth.Depth32Bit};rows.Images.Add(new Bitmap(1,54));
            sets=new BufferedModList {Dock=DockStyle.Fill,LogicalRowHeight=54,RepaintAfterScroll=true,BackColor=Palette.Surface,ForeColor=Palette.Text,BorderStyle=BorderStyle.None,View=View.Details,HeaderStyle=ColumnHeaderStyle.None,FullRowSelect=true,HideSelection=false,MultiSelect=false,OwnerDraw=true,SmallImageList=rows,Margin=new Padding(0,0,12,0),AccessibleName="Presets"};
            sets.Columns.Add(Lang.T("Presets"),300);sets.DrawItem+=delegate(object sender,DrawListViewItemEventArgs e){if(sets.View!=View.Details)e.DrawDefault=true;};
            sets.DrawSubItem+=DrawSet;sets.SelectedIndexChanged+=delegate {EndRename();UpdateSelection();};sets.Resize+=delegate {FitList();};layout.Controls.Add(sets,0,1);
            sets.ItemActivate+=delegate {SwitchSet();};   // double-click or Enter: the switch's question
            // The selected preset: its name, which part, its mods, what the last switch left out, and what can be done to it.
            detail=new TableLayoutPanel {Dock=DockStyle.Fill,ColumnCount=1,RowCount=5,Margin=Padding.Empty};
            detail.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            detail.RowStyles.Add(new RowStyle(SizeType.Absolute,34));detail.RowStyles.Add(new RowStyle(SizeType.Absolute,0));detail.RowStyles.Add(new RowStyle(SizeType.Percent,100));detail.RowStyles.Add(new RowStyle(SizeType.Absolute,0));detail.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            var head=new Panel {Dock=DockStyle.Fill,Margin=Padding.Empty,Padding=new Padding(0,0,0,2)};
            title=new Label {UseMnemonic=false,Dock=DockStyle.Fill,Font=Palette.Strong,ForeColor=Palette.Text,AutoEllipsis=true,TextAlign=ContentAlignment.MiddleLeft};
            renameInput=new PaddedTextField {Dock=DockStyle.Fill,Visible=false,AccessibleName="Preset name"};
            head.Controls.Add(title);head.Controls.Add(renameInput);detail.Controls.Add(head,0,0);
            restoreScope=new SegmentedChoice(PresetScopes.Labels) {Dock=DockStyle.Fill,Margin=new Padding(0,0,0,Rhythm.Related),AccessibleName="Use",Visible=false,SelectedIndex=(int)PresetScope.Both};
            restoreScope.Descriptions[0]="Only the extra outfits.";restoreScope.Descriptions[1]="Only the replacements.";restoreScope.Descriptions[2]="Everything the preset holds.";
            restoreScope.SelectionChanged+=delegate {UpdateSelection();};detail.Controls.Add(restoreScope,0,1);
            contents=PresetRows.Create("Preset contents",false,()=>CanEdit);
            contents.BeforePointerSelection=ClickedCross;contents.KeyDown+=delegate(object sender,KeyEventArgs e) {if(e.KeyCode==Keys.Delete){e.Handled=true;RemoveItems(PresetRows.Selected(contents));}};
            detail.Controls.Add(contents,0,2);
            notes=new TextBox {Dock=DockStyle.Fill,AutoSize=false,Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,BorderStyle=BorderStyle.None,BackColor=Palette.Background,ForeColor=Palette.Accent,Font=Palette.Small,Margin=new Padding(0,Rhythm.Related,0,0),AccessibleName="Not done",Visible=false};
            NativeDpiFont.Attach(notes);detail.Controls.Add(notes,0,3);
            tools=new FlowLayoutPanel {Dock=DockStyle.Fill,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,WrapContents=true,Margin=new Padding(0,Rhythm.Related,0,0)};
            addMods=ActionButton("Add mods…",90,AddMods);update=ActionButton("Update to what's on now",160,UpdateToNow);rename=ActionButton("Rename",72,StartRename);delete=ActionButton("Delete",72,DeleteSet);
            foreach(FlatButton tool in new[]{addMods,update,rename,delete}){tool.Margin=new Padding(0,0,8,6);tools.Controls.Add(tool);}
            detail.Controls.Add(tools,0,4);layout.Controls.Add(detail,1,1);
            var statusRow=new Panel {Dock=DockStyle.Fill,Margin=Padding.Empty,Padding=new Padding(0,Rhythm.AfterAction,0,0)};
            status=new Label {UseMnemonic=false,Dock=DockStyle.Fill,ForeColor=Palette.Muted,AutoEllipsis=true,TextAlign=ContentAlignment.MiddleLeft,Font=Palette.Small};
            progress=new ProgressBar {Dock=DockStyle.Right,Width=125,Visible=false};
            cancel=ActionButton("Cancel",78,delegate {if(cancellation!=null){cancellation.Cancel();cancel.Enabled=false;status.Text="Cancelling after the current step…";}});cancel.Dock=DockStyle.Right;cancel.Visible=false;
            undo=ActionButton("Undo",64,RunUndo);undo.Dock=DockStyle.Right;undo.Visible=false;
            statusRow.Controls.Add(status);statusRow.Controls.Add(undo);statusRow.Controls.Add(progress);statusRow.Controls.Add(cancel);
            var actions=new FlowLayoutPanel {Dock=DockStyle.Fill,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,FlowDirection=FlowDirection.RightToLeft,WrapContents=false,Margin=Padding.Empty,Padding=new Padding(0,Rhythm.AfterAction,0,0)};
            close=ActionButton("Close",72,Close);restore=ActionButton(AddText,120,RestoreSet);switchTo=ActionButton("Switch to it",110,SwitchSet);switchTo.Primary=true;switchTo.Font=Palette.Small;
            foreach(Control action in new Control[]{close,restore,switchTo})actions.Controls.Add(action);
            var bottom=new TableLayoutPanel {Dock=DockStyle.Fill,ColumnCount=2,RowCount=1,Margin=Padding.Empty};
            bottom.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));bottom.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));bottom.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            bottom.Controls.Add(statusRow,0,0);bottom.Controls.Add(actions,1,0);layout.Controls.Add(bottom,0,2);layout.SetColumnSpan(bottom,2);Controls.Add(layout);
            nameInput.TextChanged+=delegate {UpdateSelection();};
            Shown+=delegate {ApplyDpiMetrics();RefreshSets(null);};
            DpiChanged+=delegate {BeginInvoke((MethodInvoker)delegate {ApplyDpiMetrics();});};
            FormClosing+=delegate(object sender,FormClosingEventArgs e) {if(busy){e.Cancel=true;closeRequested=true;if(cancellation!=null)cancellation.Cancel();status.Text="Finishing the current step, then closing…";}};
            FormClosed+=delegate {if(editUndo!=null)OutfitSetStore.DropReplaced(this.costumeRoot);};
            Disposed+=delegate {rows.Dispose();};DarkTheme.Apply(this);ResumeLayout(true);PerformAutoScale();ApplyDpiMetrics();RememberedSize.Attach(this,new Size(740,440));UpdateSelection();
        }
        protected override bool ProcessCmdKey(ref Message message,Keys key)
        {
            if(renaming && key==Keys.Escape) {EndRename();return true;}
            if(renaming && key==Keys.Enter) {StartRename();return true;}
            if(key==Keys.Enter && nameInput.Focused) {SavePreset();return true;}
            if(key==Keys.F2 && rename.Enabled && rename.Visible) {StartRename();return true;}
            if(key==Keys.F5) {RefreshSets(null);return true;}
            if(key==Keys.Escape) {Close();return true;}
            return base.ProcessCmdKey(ref message,key);
        }
        internal const string AddText="Add to what's on";
        // Compact buttons (height 32, small text), as in Settings.
        private static FlatButton ActionButton(string text,int width,Action action)
        {
            var button=new FlatButton(text,false) {Width=width,Height=32,Font=Palette.Small,Margin=new Padding(8,0,0,0),AccessibleName=text};button.Click+=delegate {action();};return button;
        }
        private void FitList()
        {
            if(fittingList)return;fittingList=true;
            try {Size rowSize=new Size(DpiMetrics.Px(this,1),DpiMetrics.Px(this,54));if(rows.ImageSize!=rowSize)rows.ImageSize=rowSize;sets.FitSingleColumn(true);}
            finally {fittingList=false;}
        }
        private void ApplyDpiMetrics()
        {
            PresetRows.Least(this,740,440);
            foreach(FlatButton b in new[]{switchTo,restore,close,addMods,update,rename,delete,undo,cancel})PresetRows.FitButton(b,64);
            FitList();PresetRows.Fit(contents);nameInput.LayoutEditor();renameInput.LayoutEditor();
        }

        // "12 extra outfits · 3 replacements" (an empty kind is left out; an empty preset says 0 extra outfits).
        internal static string Counts(OutfitSetInfo e)
        {
            var parts=new List<string>();
            if(e.OutfitCount>0 || e.ReplacementCount==0)parts.Add(ReplacePlanner.N(e.OutfitCount,"extra outfit"));
            if(e.ReplacementCount>0)parts.Add(ReplacePlanner.N(e.ReplacementCount,"replacement"));
            return String.Join(" · ",parts);
        }
        // The list's second line: "12 extra outfits · 3 replacements · 2026-10-15 14:02"; 1.0.8: a list preset says how
        // many entries it copied ("2 copied · 140 MB"), an older one "full copy · 4.3 GB".
        internal static string Subtitle(OutfitSetInfo e)
        {
            return (e.Kind==OutfitSetKind.Removed ? "Removed selection · " : "")+Counts(e)+" · "+SizeText(e)+e.CreatedUtc.ToLocalTime().ToString("yyyy-MM-dd HH:mm");
        }
        internal static string SizeText(OutfitSetInfo e)
        {
            if(e.Pointers) return e.Copied>0 ? e.Copied+" copied · "+Utilities.FriendlyBytes(e.Bytes)+" · " : "";
            return (e.Kind==OutfitSetKind.Preset ? "full copy · " : "")+Utilities.FriendlyBytes(e.Bytes)+" · ";
        }
        internal const string InUseText="In use";
        private void DrawSet(object sender,DrawListViewSubItemEventArgs e)
        {
            var entry=e.Item.Tag as OutfitSetInfo;if(entry==null)return;
            using(var fill=new SolidBrush(e.Item.Selected ? Palette.Selected : Palette.Surface))e.Graphics.FillRectangle(fill,e.Bounds);
            int inset=DpiMetrics.Px(this,10);var title=new Rectangle(e.Bounds.Left+inset,e.Bounds.Top+DpiMetrics.Px(this,5),Math.Max(1,e.Bounds.Width-inset*2),DpiMetrics.Px(this,23));
            int whole=title.Width;
            if(inUse.Contains(entry.Id))
            {
                int mark=Math.Min(whole/2,TextRenderer.MeasureText(e.Graphics,InUseText,Palette.Small,new Size(Int32.MaxValue,title.Height),TextFormatFlags.SingleLine|TextFormatFlags.NoPrefix).Width);
                TextRenderer.DrawText(e.Graphics,InUseText,Palette.Small,new Rectangle(title.Right-mark,title.Top,mark,title.Height),Palette.Green,TextFormatFlags.SingleLine|TextFormatFlags.EndEllipsis|TextFormatFlags.NoPrefix|TextFormatFlags.Right);
                title.Width-=mark+inset;
            }
            TextRenderer.DrawText(e.Graphics,entry.Name,Palette.Strong,title,Palette.Text,TextFormatFlags.SingleLine|TextFormatFlags.EndEllipsis|TextFormatFlags.NoPrefix);
            title.Width=whole;title.Y=e.Bounds.Top+DpiMetrics.Px(this,29);title.Height=DpiMetrics.Px(this,20);
            TextRenderer.DrawText(e.Graphics,Subtitle(entry),Palette.Small,title,Palette.Muted,TextFormatFlags.SingleLine|TextFormatFlags.EndEllipsis|TextFormatFlags.NoPrefix);
        }
        // The status after Save: "Saved “Weekend” · 12 extra outfits · 3 replacements · 3 copied (51 MB)."
        internal static string SaveSummary(OutfitSetInfo saved)
        {
            string text="Saved “"+saved.Name+"” · "+Counts(saved);
            if(saved.Pointers && saved.Copies.Count>0)text+=" · "+saved.Copies.Count+" copied ("+Utilities.FriendlyBytes(saved.Copies.Sum(c=>c.Bytes))+")";
            return text+".";
        }
        private OutfitSetInfo Selected() {return sets.SelectedItems.Count==1 ? sets.SelectedItems[0].Tag as OutfitSetInfo : null;}
        private bool CanEdit {get {var e=Selected();return !busy && e!=null && e.Kind==OutfitSetKind.Preset;}}
        private void UpdateSelection()
        {
            var selected=Selected();bool preset=selected!=null && selected.Kind==OutfitSetKind.Preset,both=selected!=null && Holds(selected)==PresetScope.Both;
            save.Enabled=!busy && !String.IsNullOrWhiteSpace(nameInput.Text);restore.Enabled=delete.Enabled=!busy && selected!=null;switchTo.Enabled=addMods.Enabled=update.Enabled=rename.Enabled=CanEdit;
            nameInput.Enabled=!busy;scope.Locked=busy;sets.InputLocked=contents.InputLocked=busy;undo.Visible=!busy && undoStep!=null;
            string add=selected==null || preset ? AddText : "Restore";if(restore.AccessibleName!=add) {restore.Text=restore.AccessibleName=add;PresetRows.FitButton(restore,64);}   // a removed selection comes back
            title.Text=selected==null ? "" : selected.Name;tools.Visible=selected!=null;foreach(FlatButton b in new[]{addMods,update,rename})b.Visible=preset;switchTo.Visible=selected==null || preset;
            restoreScope.Locked=busy;restoreScope.Visible=both;detail.RowStyles[1].Height=both ? DpiMetrics.Px(this,32+Rhythm.Related) : 0;
            bool said=selected!=null && restoreNotesId==selected.Id && restoreNotes.Count>0;notes.Visible=said;detail.RowStyles[3].Height=said ? DpiMetrics.Px(this,70) : 0;
            if(said)notes.Text=String.Join("\r\n",restoreNotes);
            if(busy)contents.Invalidate();else PresetRows.Fill(contents,selected==null ? HelpRows() : ItemRows(selected,RestoreScope));
        }
        private IEnumerable<PresetRow> HelpRows() {return sets.Items.Count>0 ? new PresetRow[0] : new[]{new PresetRow {Header=true,Text=HelpText}};}
        // The chosen part's mods: outfits by fighter, replacements in their order (the first wins shared files).
        internal static List<PresetRow> ItemRows(OutfitSetInfo e,PresetScope part)
        {
            var list=new List<PresetRow>();
            foreach(bool replacement in new[]{false,true})
            {
                List<PresetItem> items=e.Items.Where(i=>i.Replacement==replacement).ToList();
                if(items.Count==0 || !(replacement ? PresetScopes.Replacements(part) : PresetScopes.Outfits(part)))continue;
                list.Add(new PresetRow {Header=true,Text=replacement ? "Replacements and tool mods" : "Extra outfits"});
                foreach(PresetItem i in items)
                {
                    // 1.0.10 (the user: a preset was 723 MB with no explanation): a mod it had to copy says so, how big and why
                    string copy=e.Pointers && !i.Listed ? "copy · "+Utilities.FriendlyBytes(i.Bytes)+(i.Reason==OutfitSetStore.ManualDrop ? " · added by hand" : i.Reason.Length>0 ? " · mod not found" : "") : "";
                    list.Add(new PresetRow {Tag=i,Text=i.Name,Note=i.Character.Length==0 ? copy : copy.Length==0 ? i.Character : i.Character+" · "+copy});
                }
            }
            return list;
        }
        private void RefreshSets(string completion) {RefreshSets(completion,null);}
        // `selectId`: the preset to select afterwards (1.0.10: the one just saved, so its mods show).
        private void RefreshSets(string completion,string selectId,bool warn=false)
        {
            if(closeRequested)return;
            ReplaceEngine engine=null;try {engine=Engine();} catch(Exception ex) {if(ex is OutOfMemoryException)throw;Program.Log(ex);}
            var now=new HashSet<string>();
            Run("Reading presets…",delegate
            {
                OutfitSetListing listing=OutfitSetStore.List(costumeRoot);
                try {now=OutfitSetStore.InUse(costumeRoot,listing.Entries,engine);} catch(IOException ex) {Program.Log(ex);}
                return listing;
            },delegate(OutfitSetListing listing)
            {
                string selectedId=selectId ?? (Selected()==null ? null : Selected().Id);inUse=now;
                List<OutfitSetInfo> shown=listing.Entries.OrderByDescending(entry=>entry.CreatedUtc).ToList();
                if(!shown.Any(entry=>entry.Id==selectedId))selectedId=shown.Select(entry=>entry.Id).FirstOrDefault(id=>now.Contains(id)) ?? shown.Select(entry=>entry.Id).FirstOrDefault();
                Lang.Keep(shown.Select(entry=>entry.Name).Concat(shown.SelectMany(entry=>entry.Items.Select(i=>i.Name))));
                sets.BeginUpdate();try {sets.Items.Clear();foreach(var entry in shown) {var row=new ListViewItem(entry.Name) {Tag=entry};sets.Items.Add(row);row.Selected=row.Focused=entry.Id==selectedId;}}
                finally {sets.EndUpdate();FitList();}
                if(sets.SelectedItems.Count==1)sets.SelectedItems[0].EnsureVisible();
                status.Text=completion ?? "";status.ForeColor=warn ? Palette.Accent : Palette.Muted;
                if(listing.Warnings.Count>0)status.Text=((completion ?? "")+" "+String.Format(listing.Warnings.Count==1 ? "{0} saved preset can't be read." : "{0} saved presets can't be read.",listing.Warnings.Count)).Trim();
                UpdateSelection();
            });
        }
        // The main window's engine, or one built from the settings for this game folder.
        private ReplaceEngine Engine()
        {
            if(engineFactory!=null)return engineFactory();
            string game=Path.GetDirectoryName(Path.GetDirectoryName(Path.GetFullPath(costumeRoot).TrimEnd(Path.DirectorySeparatorChar)));
            AppConfig config=null;
            try {config=AppConfig.Load();} catch(Exception ex) {if(ex is OutOfMemoryException)throw;Program.Log(ex);}
            if(config==null || String.IsNullOrWhiteSpace(config.GameRoot) || !String.Equals(Path.GetFullPath(config.GameRoot).TrimEnd(Path.DirectorySeparatorChar),game,StringComparison.OrdinalIgnoreCase))
                config=new AppConfig {GameRoot=game,Libraries=new List<string>()};
            if(config.Libraries==null)config.Libraries=new List<string>();
            return ReplaceEngine.ForConfig(config);
        }
        internal PresetScope SaveScope {get {return (PresetScope)scope.SelectedIndex;}}
        private void SavePreset()
        {
            if(busy || String.IsNullOrWhiteSpace(nameInput.Text))return;string name=nameInput.Text.Trim();PresetScope chosen=SaveScope;
            ReplaceEngine engine=null;
            if(PresetScopes.Replacements(chosen)) {try {engine=Engine();} catch(Exception ex) {if(ex is OutOfMemoryException)throw;ShowError(ex.Message);return;}}
            // 1.0.10: the library as listed now (no disk scan), for renamed sources and manual drops identical to a library archive.
            List<LibraryMod> library=Library();
            Run("Saving…",delegate {return OutfitSetStore.CreatePreset(costumeRoot,name,chosen,engine,library);},delegate(OutfitSetInfo saved) {nameInput.Clear();RefreshSets(SaveSummary(saved),saved.Id);});
        }
        private List<LibraryMod> Library()
        {
            if(libraryEntries==null)return null;
            try {return OutfitSetStore.LibraryMods(libraryEntries());} catch(Exception ex) {if(ex is OutOfMemoryException)throw;Program.Log(ex);return null;}
        }

        // The part of a preset to restore: the inline choice when it holds both kinds, else what it holds.
        internal static PresetScope[] RestoreChoices(PresetScope holds)
        {
            return holds==PresetScope.Both ? new[]{PresetScope.ExtraOutfits,PresetScope.Replacements,PresetScope.Both} : new[]{holds};
        }
        private static PresetScope Holds(OutfitSetInfo e) {return e.Kind==OutfitSetKind.Removed ? PresetScope.ExtraOutfits : e.Scope;}
        internal PresetScope RestoreScope
        {
            get {var selected=Selected();if(selected==null)return PresetScope.ExtraOutfits;PresetScope holds=Holds(selected);return holds==PresetScope.Both ? (PresetScope)restoreScope.SelectedIndex : holds;}
        }
        // "Add to what's on". 2.4.1: no confirmation (the click is the consent): restore acts and reports inline. The only question left
        // is MainForm's loose file loader one, when natives replacements would be ignored without it.
        private void RestoreSet()
        {
            var selected=Selected();if(busy || selected==null)return;
            PresetScope chosen=RestoreScope;
            ReplaceEngine engine=null;
            if(PresetScopes.Replacements(chosen)) {try {engine=Engine();} catch(Exception ex) {if(ex is OutOfMemoryException)throw;ShowError(ex.Message);return;}}
            Run("Adding…",delegate {return PresetScopes.Replacements(chosen) ? OutfitSetStore.Preview(costumeRoot,selected,chosen,engine) : null;},delegate(OutfitSetPreview preview)
            {
                if(preview!=null && preview.AddReplacements.Count>0 && preview.InstallsNatives && !LooseLoaderReady(engine)) {if(status.ForeColor!=Palette.Red)status.Text="Nothing changed.";return;}
                Run("Adding…",delegate {return OutfitSetStore.Restore(costumeRoot,selected,chosen,engine);},delegate(OutfitSetRestoreResult result)
                {
                    Changed=true;if(result.ReplacementsRestored>0)ReplacementsChanged=true;if(result.Restored>0)OutfitsChanged=true;
                    if(result.Restored+result.ReplacementsRestored>0) {SwitchUndo=null;SetUndo(null,null);}
                    restoreNotes=result.Notes;restoreNotesId=selected.Id;   // 1.0.8: shown above the preset's contents
                    RefreshSets(LastChange=RestoreSummary(result,chosen),null,result.Notes.Count+result.ReplacementConflicts.Count>0);
                });
            });
        }

        // 1.8 (the user: "if one wants, they can switch to x preset instead of presets being additive"): what's on becomes this
        // preset, after one question that lists what changes. Nothing is uninstalled; Undo here and in the main window.
        private void SwitchSet()
        {
            var selected=Selected();if(!CanEdit)return;PresetScope chosen=RestoreScope;ReplaceEngine engine;
            if(!NeededEngine(PresetScopes.Replacements(chosen),out engine))return;
            Run("Comparing with what's on…",delegate {return OutfitSetStore.PlanSwitch(costumeRoot,selected,chosen,engine);},delegate(PresetSwitchPlan plan)
            {
                if(plan.Blocker!=null) {ShowError(plan.Blocker);return;}
                if(!plan.Changes && plan.ToolsOn.Count==0) {ShowStatus(String.Format(plan.Missing.Count==0 ? "“{0}” is already on." : "The rest of “{0}” is already on.",plan.Name)+NotOn(plan.Missing.Select(m=>m.Name)),plan.Missing.Count>0);return;}
                bool toolsOff;if(!AskSwitch(this,plan,out toolsOff)) {ShowStatus("",false);return;}
                if(plan.Natives && !LooseLoaderReady(engine)) {if(status.ForeColor!=Palette.Red)ShowStatus("Nothing changed.",false);return;}
                Run("Switching…",delegate {return OutfitSetStore.Switch(costumeRoot,selected,chosen,engine,toolsOff);},delegate(PresetSwitchResult result)
                {
                    Changed=true;ReplacementsChanged|=result.ReplacementsChanged;OutfitsChanged|=result.OutfitsChanged;SwitchUndo=result.Undo;
                    restoreNotes=result.Notes;restoreNotesId=selected.Id;
                    SetUndo(delegate
                    {
                        ReplaceEngine undoEngine;if(!NeededEngine(result.Undo.Mods!=null,out undoEngine))return;IRecycleBin bin=RecycleBin.Current;
                        Run("Undoing…",delegate {return OutfitSetStore.UndoSwitch(costumeRoot,result.Undo,undoEngine,bin);},delegate(string left)
                        {
                            History.Record(null,new HistoryEvent {Kind=HistoryKinds.Undo,Name=SwitchedText(selected.Name),Detail="Undo: "+SwitchedText(selected.Name)});
                            SwitchUndo=null;SetUndo(null,null);restoreNotesId=null;RefreshSets(LastChange=left.Length>0 ? left : "What was on before is on again. Restart SF6.",null,left.Length>0);
                        });
                    },null);
                    RefreshSets(LastChange=SwitchSummary(selected.Name,result),selected.Id,result.Missing.Count>0);
                });
            });
        }
        internal static string SwitchedText(string name) {return String.Format("Switched to “{0}”",name);}
        internal static string SwitchSummary(string name,PresetSwitchResult r)
        {
            return SwitchedText(name)+". Restart SF6."+NotOn(r.Missing)+(String.IsNullOrEmpty(r.Message) ? "" : " "+r.Message);
        }
        private static string NotOn(IEnumerable<string> names) {List<string> all=names.Distinct().ToList();return all.Count==0 ? "" : " "+String.Format("Not on: {0}.",String.Join(", ",all));}
        private static bool AskSwitch(IWin32Window owner,PresetSwitchPlan plan,out bool toolsOff)
        {
            toolsOff=false;if(Program.Headless && SwitchAnswer==null)return false;
            using(var form=new PresetSwitchForm(plan)) {bool yes=SwitchAnswer!=null ? SwitchAnswer(form) : form.ShowDialog(owner)==DialogResult.OK;toolsOff=form.ToolsOff;return yes;}
        }
        // False (with the reason shown) when the engine is needed and can't be had.
        private bool NeededEngine(bool needed,out ReplaceEngine engine)
        {
            engine=null;if(!needed)return true;
            try {engine=Engine();return true;} catch(Exception ex) {if(ex is OutOfMemoryException)throw;ShowError(ex.Message);return false;}
        }
        // One Undo at a time: the last switch or edit. `edit`: its kept earlier version (dropped when the window closes).
        private void SetUndo(Action step,PresetEditUndo edit) {undoStep=step;editUndo=edit;undo.Visible=!busy && undoStep!=null;}
        private void RunUndo() {if(!busy && undoStep!=null)undoStep();}

        // ---- 1.8 (the user: "we should also support editing presets to add or remove mods to it"). An edit is saved at once, with Undo.
        private void Edit(string label,Func<ReplaceEngine,List<LibraryMod>,KeyValuePair<OutfitSetInfo,PresetEditUndo>> edit,bool needsEngine,Func<OutfitSetInfo,string> done)
        {
            var selected=Selected();if(!CanEdit)return;ReplaceEngine engine;if(!NeededEngine(needsEngine,out engine))return;List<LibraryMod> library=Library();
            Run(label,delegate {return edit(engine,library);},delegate(KeyValuePair<OutfitSetInfo,PresetEditUndo> made)
            {
                Edited=true;if(restoreNotesId==selected.Id)restoreNotesId=null;PresetEditUndo back=made.Value;
                SetUndo(delegate {Run("Undoing…",delegate {OutfitSetStore.UndoEdit(costumeRoot,back);return true;},delegate(bool ok) {SetUndo(null,null);RefreshSets("",back.PreviousId);});},back);
                RefreshSets(done(made.Key),made.Key.Id);
            });
        }
        private KeyValuePair<OutfitSetInfo,PresetEditUndo> Save(OutfitSetInfo preset,PresetEdit change,ReplaceEngine engine,List<LibraryMod> library) {PresetEditUndo back;OutfitSetInfo made=OutfitSetStore.Edit(costumeRoot,preset,change,engine,library,out back);return new KeyValuePair<OutfitSetInfo,PresetEditUndo>(made,back);}
        private void RemoveItems(List<PresetRow> picked)
        {
            var selected=Selected();if(!CanEdit || picked.Count==0)return;
            if(picked.Count>=selected.Items.Count) {ShowStatus("A preset needs at least one mod. Delete the preset instead.",true);return;}
            var change=new PresetEdit();change.Remove.AddRange(picked.Select(r=>(PresetItem)r.Tag));
            Edit("Saving…",(engine,library)=>Save(selected,change,engine,library),false,made=>picked.Count==1 ? String.Format("Removed {0} from the preset.",picked[0].Text) : String.Format("Removed {0} mods from the preset.",picked.Count));
        }
        // A click on a row's ×: that mod leaves (the whole selection with it when the row is part of one).
        private bool ClickedCross(Point at)
        {
            if(!CanEdit)return false;ListViewItem item=contents.GetItemAt(at.X,at.Y);PresetRow row=PresetRows.Of(item);
            if(row==null || row.Header || !PresetRows.CrossBounds(contents,item.Bounds).Contains(at))return false;
            List<PresetRow> picked=PresetRows.Selected(contents);if(!picked.Contains(row))picked=new List<PresetRow>{row};
            BeginInvoke((MethodInvoker)delegate {RemoveItems(picked);});return true;
        }
        private void AddMods()
        {
            var selected=Selected();if(!CanEdit)return;ReplaceEngine engine=null;
            try {engine=Engine();} catch(Exception ex) {if(ex is OutOfMemoryException)throw;Program.Log(ex);}   // extra outfits only then
            List<InstalledOutfit> outfits=null;List<ReplaceMod> mods=null;
            Run("Reading installed mods…",delegate {OutfitSetStore.Addable(costumeRoot,selected,engine,out outfits,out mods);return true;},delegate(bool ok)
            {
                if(outfits.Count+mods.Count==0) {ShowStatus("Every installed mod is already in it.",false);return;}
                var change=new PresetEdit();
                if(Program.Headless && AddAnswer==null)return;
                using(var form=new PresetAddForm(selected.Name,outfits,mods))
                {
                    if(!(AddAnswer!=null ? AddAnswer(form) : form.ShowDialog(this)==DialogResult.OK)) {ShowStatus("",false);return;}
                    change.Outfits.AddRange(form.Outfits);change.Mods.AddRange(form.Mods);
                }
                int count=change.Outfits.Count+change.Mods.Count;if(count==0)return;
                Edit("Saving…",(e,library)=>Save(selected,change,e,library),change.Mods.Count>0,made=>AddedText(count,made.Name));
            });
        }
        internal static string AddedText(int count,string preset) {return String.Format(count==1 ? "Added {0} mod to “{1}”." : "Added {0} mods to “{1}”.",count,preset);}
        private void UpdateToNow()
        {
            var selected=Selected();if(!CanEdit)return;
            Edit("Saving…",delegate(ReplaceEngine engine,List<LibraryMod> library) {PresetEditUndo back;OutfitSetInfo made=OutfitSetStore.UpdateToNow(costumeRoot,selected,engine,library,out back);return new KeyValuePair<OutfitSetInfo,PresetEditUndo>(made,back);},PresetScopes.Replacements(selected.Scope),made=>SaveSummary(made));
        }
        private void StartRename()
        {
            var selected=Selected();if(!CanEdit)return;
            if(!renaming) {renaming=true;rename.Text="Save name";PresetRows.FitButton(rename,64);renameInput.Text=selected.Name;title.Visible=false;renameInput.Visible=true;renameInput.BringToFront();renameInput.LayoutEditor();renameInput.Focus();renameInput.Editor.SelectAll();return;}
            string name=renameInput.Text.Trim();
            if(name.Length==0 || name==selected.Name) {EndRename();return;}
            Edit("Saving…",(engine,library)=>Save(selected,new PresetEdit {Name=name},engine,library),false,made=>"");
            EndRename();
        }
        private void EndRename() {if(!renaming)return;renaming=false;rename.Text="Rename";PresetRows.FitButton(rename,64);renameInput.Visible=false;title.Visible=true;contents.Focus();}
#if CHECKS
        internal void CaptureForTest(string preset)
        {
            while(busy)Application.DoEvents();
            foreach(ListViewItem i in sets.Items)i.Selected=i.Text==preset;Application.DoEvents();
        }
        internal void RenameForTest() {StartRename();Application.DoEvents();}
        internal void ActForTest(string what,params string[] names)
        {
            if(what=="switch")SwitchSet();else if(what=="undo")RunUndo();else if(what=="add")AddMods();else if(what=="update")UpdateToNow();
            else if(what=="remove")RemoveItems(contents.Items.Cast<ListViewItem>().Select(PresetRows.Of).Where(r=>!r.Header && names.Contains(r.Text)).ToList());
            else if(what=="rename") {StartRename();renameInput.Text=names[0];StartRename();}
        }
#endif
        private void ShowStatus(string text,bool warn) {status.Text=text;status.ForeColor=warn ? Palette.Accent : Palette.Muted;}
        // MainForm's question (Turn on / Not now / Don't ask again); without it, natives replacements wait for the loader.
        private bool LooseLoaderReady(ReplaceEngine engine)
        {
            if(ensureLooseLoader!=null)return ensureLooseLoader(engine,true);
            if(!engine.LooseLoaderOffFor(true) || engine.Settings.SkipLooseLoaderPrompt)return true;
            ShowError("REFramework's loose file loader is off, so SF6 would ignore these replacements. Turn it on in Settings, or choose the PAK method there.");
            return false;
        }
        internal static string RestoreSummary(OutfitSetRestoreResult r,PresetScope chosen)
        {
            var parts=new List<string>();
            if(r.Restored>0)parts.Add(ReplacePlanner.N(r.Restored,"extra outfit"));
            if(r.ReplacementsRestored>0)parts.Add(ReplacePlanner.N(r.ReplacementsRestored,"replacement"));
            string text=parts.Count>0 ? "Added "+String.Join(" · ",parts)+". Restart SF6." : r.Notes.Count+r.ReplacementConflicts.Count==0 ? "Everything in it is already on." : "Nothing added.";
            if(r.ReplacementConflicts.Count>0)text+=" "+String.Format("Another version is on: {0}.",String.Join(", ",r.ReplacementConflicts));
            if(!String.IsNullOrEmpty(r.ReplaceMessage))text+=" "+r.ReplaceMessage;
            return text;
        }
        private void DeleteSet()
        {
            var selected=Selected();if(busy || selected==null)return;
            var names=(selected.Outfits ?? new List<string>()).Concat(selected.Replacements ?? new List<string>());
            if(!Confirm(this,"Delete preset",String.Format("Delete “{0}”? This can't be undone. Your installed mods stay.",selected.Name),names,"Delete",true))return;
            Run("Deleting…",delegate {OutfitSetStore.Delete(costumeRoot,selected);return true;},delegate(bool done) {if(editUndo!=null)SetUndo(null,null);RefreshSets(String.Format("Deleted “{0}”.",selected.Name));});
        }
        // 2.4.1: errors are reported in the status line (no message box); the window can always continue.
        private void ShowError(string message) {status.Text=message;status.ForeColor=Palette.Red;}
        private void Run<T>(string message,Func<T> action,Action<T> completed)
        {
            if(busy)return;busy=true;status.Text=message;status.ForeColor=Palette.Muted;progress.Visible=cancel.Visible=true;progress.Style=ProgressBarStyle.Marquee;cancel.Enabled=true;UpdateSelection();
            var token=new CancellationTokenSource();cancellation=token;var worker=new BackgroundWorker {WorkerReportsProgress=true};
            worker.DoWork+=delegate(object sender,DoWorkEventArgs e) {try {using(OperationContext.Begin(token.Token,value=>worker.ReportProgress(0,value)))e.Result=action();}catch(OperationCanceledException){e.Cancel=true;}};
            worker.ProgressChanged+=delegate(object sender,ProgressChangedEventArgs e)
            {
                if(IsDisposed)return;var value=(OperationProgress)e.UserState;cancel.Enabled=value.CanCancel && !token.IsCancellationRequested;
                progress.Style=value.Total>0 ? ProgressBarStyle.Continuous : ProgressBarStyle.Marquee;
                if(value.Total>0)progress.Value=(int)Math.Max(0,Math.Min(100,value.Completed*100.0/value.Total));
                status.Text=token.IsCancellationRequested && value.CanCancel ? "Cancelling after the current step…" : value.Stage+(value.Total>0 ? " · "+progress.Value+"%" : "…");
            };
            worker.RunWorkerCompleted+=delegate(object sender,RunWorkerCompletedEventArgs e)
            {
                busy=false;cancellation=null;token.Dispose();worker.Dispose();if(IsDisposed)return;
                progress.Visible=cancel.Visible=false;UpdateSelection();
                if(e.Error!=null)ShowError(e.Error.Message);
                else if(e.Cancelled)ShowStatus("Cancelled. Nothing changed.",false);
                else completed((T)e.Result);
                if(closeRequested)Close();
            };
            worker.RunWorkerAsync();
        }
        private static bool Confirm(IWin32Window owner,string title,string explanation,IEnumerable<string> names,string action,bool permanent)
        {
            using(var dialog=CreateConfirmation(title,explanation,names,action,permanent))return dialog.ShowDialog(owner)==DialogResult.OK;
        }
        internal static Form CreateConfirmation(string title,string explanation,IEnumerable<string> names,string action,bool permanent)
        {
            var dialog=new Form();
            dialog.SuspendLayout();dialog.AutoScaleDimensions=new SizeF(96F,96F);dialog.AutoScaleMode=AutoScaleMode.Dpi;dialog.Text=title;dialog.ClientSize=new Size(600,420);dialog.MinimumSize=new Size(500,330);dialog.StartPosition=FormStartPosition.CenterParent;dialog.ShowInTaskbar=false;dialog.BackColor=Palette.Surface;dialog.ForeColor=Palette.Text;dialog.Font=Palette.Normal;dialog.Padding=new Padding(18);AppBranding.Apply(dialog);
            var summary=new TextBox {Name="confirmationSummary",AccessibleName="Action details",Dock=DockStyle.Top,Height=108,AutoSize=false,Multiline=true,ReadOnly=true,BorderStyle=BorderStyle.None,BackColor=Palette.Surface,Text=explanation,ForeColor=permanent ? Palette.Red : Palette.Text,ScrollBars=ScrollBars.Vertical,Font=Palette.Normal};NativeDpiFont.Attach(summary);
            var list=new TextBox {Name="confirmationOutfits",AccessibleName="Selected outfits",Dock=DockStyle.Fill,AutoSize=false,Multiline=true,ReadOnly=true,BorderStyle=BorderStyle.None,BackColor=Palette.Surface,ForeColor=Palette.Muted,ScrollBars=ScrollBars.Vertical,Font=Palette.Normal,Text=String.Join(Environment.NewLine,names ?? Enumerable.Empty<string>())};NativeDpiFont.Attach(list);
            var actions=new FlowLayoutPanel {Dock=DockStyle.Bottom,Height=46,FlowDirection=FlowDirection.RightToLeft,WrapContents=false,Padding=new Padding(0,10,0,0)};
            var cancelButton=ActionButton("Cancel",100,delegate {dialog.DialogResult=DialogResult.Cancel;});var apply=ActionButton(action,140,delegate {dialog.DialogResult=DialogResult.OK;});
            actions.Controls.Add(cancelButton);actions.Controls.Add(apply);dialog.Controls.Add(list);dialog.Controls.Add(summary);dialog.Controls.Add(actions);dialog.CancelButton=cancelButton;
            Action sizeSummary=delegate
            {
                int availableWidth=Math.Max(1,dialog.ClientSize.Width-dialog.Padding.Horizontal-SystemInformation.VerticalScrollBarWidth);
                int measured;using(Graphics graphics=dialog.CreateGraphics())measured=TextRenderer.MeasureText(graphics,summary.Text,summary.Font,new Size(availableWidth,0),TextFormatFlags.WordBreak|TextFormatFlags.NoPrefix|TextFormatFlags.TextBoxControl).Height+DpiMetrics.Px(dialog,8);
                summary.Height=Math.Min(Math.Max(DpiMetrics.Px(dialog,68),measured),Math.Max(DpiMetrics.Px(dialog,68),(dialog.ClientSize.Height-dialog.Padding.Vertical)/3));
            };
            DarkTheme.Apply(dialog);dialog.ResumeLayout(true);dialog.PerformAutoScale();dialog.MinimumSize=new Size(DpiMetrics.Px(dialog,500),DpiMetrics.Px(dialog,330));
            dialog.Resize+=delegate {sizeSummary();};dialog.Shown+=delegate {sizeSummary();summary.Select(0,0);list.Select(0,0);dialog.ActiveControl=cancelButton;cancelButton.Focus();};dialog.DpiChanged+=delegate {dialog.MinimumSize=new Size(DpiMetrics.Px(dialog,500),DpiMetrics.Px(dialog,330));sizeSummary();};sizeSummary();
            return dialog;
        }
    }
}
