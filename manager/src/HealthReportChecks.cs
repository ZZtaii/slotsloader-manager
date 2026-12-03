using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Windows.Forms;

namespace SlotsInstaller
{
    internal static class HealthReportChecks
    {
        // 4 Dec 2026 (the user: the health window "is different in the library and it's different in the install tab"):
        // the four reports (replacement / extra outfit, Mod library / installed) open the same window with the same parts
        // in the same order. Runs in VariantChecks' window (one MainForm per test process); saves a picture of each.
        internal static void Windows(MainForm form, string dir)
        {
            const BindingFlags any = BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.Static;
            Func<string, MethodInfo> method = delegate(string name) { MethodInfo m = typeof(MainForm).GetMethod(name, any); if (m == null) throw new MissingMethodException(name); return m; };
            Func<string, object, object[], Action<MainForm.HealthWriter>> draw = delegate(string name, object on, object[] args)
            {
                return delegate(MainForm.HealthWriter w) { var all = new List<object>(args) { w }; method(name).Invoke(on, all.ToArray()); };
            };
            string cammy = "natives/stm/product/model/esf/esf002/002/01/esf002_002_01";
            // A replacement in the Mod library
            var preview = new ReplacePlan { ModName = "Cammy Sleeveless", Kind = "Replacement", Method = ReplaceMethods.Loose, Bytes = 48000000, VanillaReplaced = 9, NewFiles = 3, Fixed = 2, Milliseconds = 420 };
            preview.Affects.Add("Cammy Outfit 2 (esf002/002)");
            for (int i = 0; i < 12; i++) preview.Files.Add(new PreparedFile { Path = cammy + "_part" + i + ".tex.241101895", Size = 4000000 });
            preview.Items.Add(new HealthItem("fix", "2 textures had an outdated type signature: updated."));
            preview.Items.Add(new HealthItem("info", "Installs with the loose file loader."));
            preview.ConflictList.Add(new ReplaceConflict { Kind = "slot", ModName = "Cammy Bunny", Enabled = true, NewWins = true, Shared = 2, Text = "'Cammy Bunny' (#2) is for the same outfit · 2 shared files", SharedPaths = new List<string> { cammy + ".mesh.230110883", cammy + "_v00.mdf2.31" } });
            // The same replacement installed
            var row = new GameModRow { Kind = "Replacement", Mod = new ReplaceMod { Name = "Cammy Sleeveless", Affects = "Cammy Outfit 2 (esf002/002)", Enabled = true } };
            var checkedRows = new List<HealthItem> { new HealthItem("heading", "Verified 12 of 12 installed files"), new HealthItem("info", "Supplied by 'Cammy Bunny' (higher on the Installed page) · 2 files · esf002_002_01.mesh.230110883, esf002_002_01_v00.mdf2.31"),
                new HealthItem("info", "Patched at install · 2 files · outdated type signature updated"), new HealthItem("info", "Installed with the loose file loader.") };
            // An extra outfit in the Mod library, and installed
            string viper = "natives/stm/product/model/esf/esf030/002/01/esf030_002_01";
            var main = new ModComponent { Id = "Main", Name = "Barefoot Viper Rumi C2" };
            var plan = new CompositionPlan { Package = new ModPackage { Name = "Barefoot Viper Rumi C2" } };
            plan.Layers.Add(main);
            for (int i = 0; i < 30; i++) plan.Files[viper + "_" + i + ".tex.241101895"] = new PlannedFile { Component = main, Asset = new NativeAsset { EntryPath = "x" + i, DestinationPath = viper + "_" + i + ".tex.241101895", Size = 1500000 } };
            plan.Warnings.Add("Uses the Outfit 2 body; the head stays the game's.");
            Func<OutfitPatchReport> patches = delegate
            {
                var r = new OutfitPatchReport();
                for (int i = 0; i < 3; i++) r.Patches.Add(new OutfitPatchReport.Patch("crc", viper + "_colour" + i + ".user.3", "colour signature updated", 2));
                r.Patches.Add(new OutfitPatchReport.Patch("swatch", "natives/stm/product/ui/esf030_swatch.tex.241101895", "select-screen swatch rebuilt", 1));
                for (int i = 0; i < 26; i++) r.Unchanged.Add(viper + "_" + i + ".tex.241101895");
                return r;
            };
            OutfitPatchReport outfitPreview = patches(), outfitInstalled = patches();
            outfitInstalled.Integrity = "Files matching the install record · 30 of 30";
            var outfit = new InstalledOutfit { Name = "Barefoot Viper Rumi C2", Character = "C. Viper", LoaderStatus = "Loaded", LoaderOutfitName = "Outfit XVIII", LoaderGenerated = "2026-12-03 23:17", Managed = true, Enabled = true };
            FieldInfo planField = typeof(MainForm).GetField("plan", any); object savedPlan = planField.GetValue(form);
            planField.SetValue(form, plan);
            try
            {
                var windows = new[] {
                    new { File = "health-library-replacement", Name = "Cammy Sleeveless", Draw = draw("DrawReplacementPreview", null, new object[] { preview }), State = "Ready to install" },
                    new { File = "health-installed-replacement", Name = "Cammy Sleeveless", Draw = draw("DrawInstalledReplacement", null, new object[] { row, checkedRows }), State = "Healthy" },
                    new { File = "health-library-outfit", Name = "Barefoot Viper Rumi C2", Draw = draw("DrawOutfitPreview", form, new object[] { plan, outfitPreview }), State = "Ready to install" },
                    new { File = "health-installed-outfit", Name = "Barefoot Viper Rumi C2", Draw = draw("DrawInstalledOutfit", null, new object[] { outfit, outfitInstalled }), State = "Healthy" } };
                string[] order = { MainForm.HealthProblems, MainForm.HealthShared, MainForm.HealthWarnings, MainForm.HealthFixed, MainForm.HealthNotes, MainForm.HealthDetails };
                foreach (var w in windows)
                {
                    using (var report = (Form)method("CreateHealthWindow").Invoke(form, new object[] { w.Name, w.Draw, (Action)delegate { } }))
                    {
                        report.Opacity = 0; report.ShowInTaskbar = false; report.Show(); Application.DoEvents();
                        List<Control> all = All(report);
                        List<string> labels = all.OfType<Label>().Select(l => l.Text).ToList();
                        List<string> headings = labels.Where(order.Contains).ToList();
                        if (report.Text != "Report · " + w.Name) throw new InvalidOperationException(w.File + ": title " + report.Text);
                        if (labels.FirstOrDefault() != w.State) throw new InvalidOperationException(w.File + ": state " + labels.FirstOrDefault());
                        if (!all.OfType<FlatButton>().Any(b => b.Text == "Close") || !all.OfType<FlatButton>().Any(b => b.Text == "Re-check")) throw new InvalidOperationException(w.File + ": Close/Re-check");
                        if (!headings.SequenceEqual(order.Where(headings.Contains))) throw new InvalidOperationException(w.File + ": parts out of order: " + String.Join(", ", headings));
                        if (headings.Count < 2) throw new InvalidOperationException(w.File + ": parts " + String.Join(", ", headings));
                        using (var image = (Bitmap)typeof(MainForm).GetMethod("CaptureWindowImage", any, null, new[] { typeof(Form) }, null).Invoke(form, new object[] { report })) image.Save(Path.Combine(dir, w.File + "-" + report.DeviceDpi + ".png"), ImageFormat.Png);
                        report.Close();
                    }
                }
            }
            finally { planField.SetValue(form, savedPlan); }
        }
        private static List<Control> All(Control root) { var list = new List<Control>(); foreach (Control c in root.Controls) { list.Add(c); list.AddRange(All(c)); } return list; }
    }
}
