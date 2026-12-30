using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: the Installed page's side of presets: right-click → Add to preset, and what follows when the Presets window closes.
    internal sealed partial class MainForm
    {
        private bool presetEditUndo;   // the Undo on offer puts back an edited preset (its kept version goes with the next edit)

        private void ShowPresetsWindow()
        {
            using (var form = new OutfitSetsForm(config.CostumeRoot, Engine, EnsureLooseLoader, delegate { return library; }))   // 1.0.10: manual drops find their library twin
            {
                form.ShowDialog(this);
                AfterPresets(form);
            }
        }
        internal void AfterPresets(OutfitSetsForm form)
        {
            if (form.Edited && presetEditUndo) ClearUndo();
            if (!form.Changed || (!form.OutfitsChanged && !form.ReplacementsChanged)) return;
            PresetSwitchUndo undo = form.SwitchUndo;
            if (undo != null)
            {
                string done = OutfitSetsForm.SwitchedText(undo.Name), root = config.CostumeRoot;
                OfferUndo(done, delegate
                {
                    ReplaceEngine engine = undo.Mods == null ? null : Engine(); IRecycleBin bin = RecycleBin.Current;
                    Work("Undoing…", delegate { return OutfitSetStore.UndoSwitch(root, undo, engine, bin); }, delegate(string left) { RefreshInstalled("✓ Undone: " + done + "." + (left.Length > 0 ? " " + left : "")); });
                }, delegate { return undo.Mods != null && GameProcesses.Probe.IsGameRunning() ? "Close SF6 to undo the switch." : null; });
            }
            else ClearUndo();
            RefreshInstalled("✓ " + form.LastChange);
        }

        // ---- Right-click on Installed rows: Add to preset ▸ the presets, or a new one.
        private void AttachInstalledMenu()
        {
            var menu = new ContextMenuStrip { BackColor = Palette.Surface, ForeColor = Palette.Text, ShowImageMargin = false, Font = Palette.Normal, Renderer = new ToolStripProfessionalRenderer(new DarkMenuColors()) };
            var add = new ToolStripMenuItem("Add to preset") { ForeColor = Palette.Text }; menu.Items.Add(add); ((ToolStripDropDownMenu)add.DropDown).ShowImageMargin = false;
            menu.Opening += delegate(object s, System.ComponentModel.CancelEventArgs e) { e.Cancel = busy || !FillPresetMenu(add); };
            installedList.ContextMenuStrip = menu; installedList.Disposed += delegate { menu.Dispose(); };
        }
        internal bool FillPresetMenu(ToolStripMenuItem add)
        {
            PresetEdit picked = SelectedForPreset();
            if (picked.Outfits.Count + picked.Mods.Count == 0) return false;
            foreach (ToolStripItem old in add.DropDownItems.Cast<ToolStripItem>().ToList()) { add.DropDownItems.Remove(old); old.Dispose(); }
            List<KeyValuePair<string, string>> presets = OutfitSetStore.PresetNames(config.CostumeRoot);
            Lang.Keep(presets.Select(p => p.Value));
            foreach (KeyValuePair<string, string> preset in presets)
            {
                string id = preset.Key;
                add.DropDownItems.Add(new ToolStripMenuItem(preset.Value.Replace("&", "&&"), null, delegate { AddSelectionToPreset(id); }) { ForeColor = Palette.Text });
            }
            if (presets.Count > 0) add.DropDownItems.Add(new ToolStripSeparator());
            add.DropDownItems.Add(new ToolStripMenuItem("New preset…", null, delegate { NewPresetFromSelection(null); }) { ForeColor = Palette.Text });
            return true;
        }
        private PresetEdit SelectedForPreset()
        {
            var edit = new PresetEdit();
            edit.Outfits.AddRange(GetInstalledSelections().Distinct());
            edit.Mods.AddRange(SelectedGameRows().Where(r => r.Mod != null && !LoaderCostumePak.IsLoaderMod(r.Mod)).Select(r => r.Mod.Id));
            return edit;
        }
        internal void AddSelectionToPreset(string id)
        {
            PresetEdit edit = SelectedForPreset(); int count = edit.Outfits.Count + edit.Mods.Count;
            if (busy || count == 0) return;
            string root = config.CostumeRoot; ReplaceEngine engine = edit.Mods.Count > 0 ? Engine() : null; List<LibraryMod> mods = PresetLibrary(); PresetEditUndo undo = null;
            Work("Saving the preset…", delegate
            {
                OutfitSetInfo preset = OutfitSetStore.List(root).Entries.FirstOrDefault(e => e.Kind == OutfitSetKind.Preset && e.Id == id);
                if (preset == null) throw new IOException("That preset is gone.");
                return OutfitSetStore.Edit(root, preset, edit, engine, mods, out undo);
            }, delegate(OutfitSetInfo made)
            {
                string done = OutfitSetsForm.AddedText(count, made.Name);
                OfferUndo(done.TrimEnd('.'), delegate { Work("Undoing…", delegate { OutfitSetStore.UndoEdit(root, undo); return true; }, delegate(bool ok) { SetPageStatus(installedPage, "✓ Undone: " + done, Palette.Muted); }); });
                presetEditUndo = true; SetPageStatus(installedPage, "✓ " + done, Palette.Muted);
            });
        }
        // `name`: checks; null asks for it.
        internal void NewPresetFromSelection(string name)
        {
            PresetEdit edit = SelectedForPreset();
            if (busy || edit.Outfits.Count + edit.Mods.Count == 0) return;
            if (name == null)
            {
                if (Program.Headless) return;
                using (var form = new PresetNameForm()) { if (form.ShowDialog(this) != DialogResult.OK) return; name = form.Field.Text.Trim(); }
            }
            string root = config.CostumeRoot; ReplaceEngine engine = edit.Mods.Count > 0 ? Engine() : null; List<LibraryMod> mods = PresetLibrary();
            Work("Saving the preset…", delegate { return OutfitSetStore.CreateFrom(root, name, edit, engine, mods); }, delegate(OutfitSetInfo made) { SetPageStatus(installedPage, "✓ " + OutfitSetsForm.SaveSummary(made), Palette.Muted); });
        }
#if CHECKS
        // Page "presets": the window (normal, minimum, wide), the switch's question, Add mods and the row menu, beside the shot.
        private void CapturePresets()
        {
            string to = Path.ChangeExtension(screenshotFile, null), root = config.CostumeRoot; ReplaceEngine engine = Engine();
            Action<Control, string> shoot = delegate(Control c, string name) { using (var shot = new Bitmap(c.Width, c.Height)) { c.DrawToBitmap(shot, new Rectangle(Point.Empty, c.Size)); shot.Save(to + "-" + name + ".png", System.Drawing.Imaging.ImageFormat.Png); } };
            Action<Form> show = delegate(Form f) { f.StartPosition = FormStartPosition.Manual; f.Location = new Point(-32000, -32000); f.Show(); Application.DoEvents(); };
            if (new FileInfo(Path.Combine(config.GameRoot, "StreetFighter6.exe")).Length < 100 && OutfitSetStore.PresetNames(root).Count == 0)   // a sandbox only
            {
                List<InstalledOutfit> outfits = Installer.ListInstalled(root); List<ReplaceMod> mods = engine.LoadState().Mods.Where(m => !LoaderCostumePak.IsLoaderMod(m)).ToList(); List<LibraryMod> lib = PresetLibrary();
                OutfitSetStore.CreatePreset(root, "Everything", PresetScope.Both, engine, lib);
                var some = new PresetEdit(); some.Outfits.AddRange(outfits.Skip(1)); some.Mods.AddRange(mods.Take(2).Select(m => m.Id)); OutfitSetStore.CreateFrom(root, "Barefoot night", some, engine, lib);
                some = new PresetEdit(); some.Outfits.Add(outfits[0]); OutfitSetStore.CreateFrom(root, "Cammy only", some, engine, lib);
            }
            using (var form = new OutfitSetsForm(root, Engine, null, delegate { return library; }))
            {
                show(form); form.CaptureForTest("Barefoot night"); shoot(form, "window");
                form.Size = form.MinimumSize; Application.DoEvents(); shoot(form, "min"); form.ClientSize = new Size(Px(1250), Px(760)); Application.DoEvents(); shoot(form, "wide");
                form.ClientSize = new Size(Px(920), Px(600)); form.CaptureForTest("Barefoot night"); form.RenameForTest(); shoot(form, "rename");
                OutfitSetInfo preset = OutfitSetStore.List(root).Entries.Single(e => e.Name == "Barefoot night");
                using (var ask = new PresetSwitchForm(OutfitSetStore.PlanSwitch(root, preset, PresetScope.Both, engine))) { show(ask); shoot(ask, "switch"); ask.ToolsOff = true; ask.Size = ask.MinimumSize; Application.DoEvents(); shoot(ask, "switch-min"); ask.Close(); }
                List<InstalledOutfit> free; List<ReplaceMod> freeMods; OutfitSetStore.Addable(root, preset, engine, out free, out freeMods);
                using (var add = new PresetAddForm(preset.Name, free, freeMods)) { show(add); add.Toggle(add.ListForTest.Items[1]); shoot(add, "add"); add.Close(); }
                using (var name = new PresetNameForm()) { show(name); shoot(name, "name"); name.Close(); }
                if (new FileInfo(Path.Combine(config.GameRoot, "StreetFighter6.exe")).Length < 100)   // a sandbox: a real switch, one mod gone from the library
                {
                    string gone = library.Where(e => e.SourcePath.EndsWith("Cammy C3 Barefoot.zip", StringComparison.OrdinalIgnoreCase)).Select(e => e.SourcePath).First();
                    OutfitSetStore.UninstallOutfits(root, Installer.ListInstalled(root).Where(o => o.SourcePath == gone), new CheckRecycleBin()); File.Move(gone, gone + ".away");
                    OutfitSetsForm.SwitchAnswer = delegate(PresetSwitchForm ask) { show(ask); shoot(ask, "switch-full"); return true; };
                    try { form.CaptureForTest("Cammy only"); form.ActForTest("switch"); form.CaptureForTest("Cammy only"); shoot(form, "switched"); form.CaptureForTest("Barefoot night"); form.ActForTest("switch"); form.CaptureForTest("Barefoot night"); shoot(form, "switched2"); }
                    finally { OutfitSetsForm.SwitchAnswer = null; File.Move(gone + ".away", gone); }
                }
                form.Close();
            }
            ShowPage(installedPage); installedList.Items[0].Selected = true; ShowInstalledSelection(); Application.DoEvents();
            var menu = (ToolStripMenuItem)installedList.ContextMenuStrip.Items[0]; if (FillPresetMenu(menu)) { menu.DropDown.Show(new Point(-32000, -32000)); Application.DoEvents(); shoot(menu.DropDown, "menu"); menu.DropDown.Close(); }
        }
#endif
    }
}
