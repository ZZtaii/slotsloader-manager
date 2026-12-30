using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: the empty states that took the place of the welcome and the tours (MainFormStart.cs), and the row under INSTALL AS
    // (MainFormModeNotice.cs): nothing while all is fine, a button while something is missing. Part of ui-polish.
    internal static class StartChecks
    {
        private const BindingFlags Any = BindingFlags.Instance | BindingFlags.NonPublic;
        private static T Get<T>(object o, string name) { return (T)o.GetType().GetField(name, Any).GetValue(o); }
        private static void Set(object o, string name, object value) { o.GetType().GetField(name, Any).SetValue(o, value); }
        private static object Call(object o, string name, params object[] args)
        {
            MethodInfo method = typeof(MainForm).GetMethods(Any).First(m => m.Name == name && m.GetParameters().Length == args.Length);
            try { return method.Invoke(o, args); } catch (TargetInvocationException ex) { throw new InvalidOperationException(name + ": " + ex.InnerException.Message, ex.InnerException); }
        }
        private static void Require(bool ok, string message) { if (!ok) throw new InvalidOperationException("Start states: " + message); }
        private static bool Shown(Control c) { return OverlayScroller.OwnVisible(c); }
        private static void Idle(MainForm form) { DateTime until = DateTime.UtcNow.AddSeconds(30); do { Application.DoEvents(); System.Threading.Thread.Sleep(10); } while (form.Working && DateTime.UtcNow < until); Application.DoEvents(); Require(!form.Working, "still busy"); }

        // The row under INSTALL AS as it reads: "[button]", the line, or "" when the row is closed.
        internal static string SetupRow(MainForm form)
        {
            var button = Get<FlatButton>(form, "modeSetup"); var line = Get<Label>(form, "modeNotice"); var row = Get<Panel>(form, "modeSetupRow");
            if (Shown(row) && Shown(line)) throw new InvalidOperationException("Both a line and a button under INSTALL AS: " + line.Text + " / " + button.Text);
            return Shown(row) ? "[" + button.Text + "]" : Shown(line) ? line.Text : "";
        }

        // A mod that is open, for checks of the parts that only show with one.
        internal static void OpenMod(MainForm form) { Set(form, "package", new ModPackage { SourcePath = @"C:\fixture\open.zip", Name = "Open mod" }); Call(form, "UpdateStart"); }

        private static string shots;
        private static void Shot(MainForm form, string name)
        {
            if (!TestTier.Render) return; Application.DoEvents();
            using (var b = new Bitmap(form.ClientSize.Width, form.ClientSize.Height)) { form.DrawToBitmap(b, new Rectangle(0, 0, b.Width, b.Height)); b.Save(Path.Combine(shots, name + "-" + form.DeviceDpi + ".png"), System.Drawing.Imaging.ImageFormat.Png); }
        }

        internal static void Run(string root, List<string> report)
        {
            shots = root;
            Preferences(root, report); GameFolder(root, report);
            bool waits = MainForm.ExtraWaitsForTools;
            try { MainForm.ExtraWaitsForTools = true; Window(root, report); }
            finally { MainForm.ExtraWaitsForTools = waits; }
        }

        private static void Preferences(string root, List<string> report)
        {
            string file = Path.Combine(root, "view-settings-1.7.json");
            File.WriteAllText(file, "{\"Format\":\"sf6-installer-view-v2\",\"Dpi\":96,\"Page\":\"Installed\",\"LibraryWidth\":333,\"WelcomeSeen\":true,\"ToursSeen\":[\"library\",\"installed\"],\"LibraryNames\":\"name\"}");
            ViewPreferences old = ViewPreferences.Load(file);
            Require(old.Page == "Installed" && old.LibraryWidth == 333 && old.LibraryNames == "name", "a 1.7 view-settings.json lost its values: " + old.Page + ", " + old.LibraryWidth + ", " + old.LibraryNames);
            old.Save(file); string saved = File.ReadAllText(file);
            Require(!saved.Contains("WelcomeSeen") && !saved.Contains("ToursSeen") && saved.Contains("333"), "the welcome and tour keys were written again");
            report.Add("PASS: a view-settings.json from 1.7 with WelcomeSeen and ToursSeen loads with its other values, and is saved without the two.");
        }

        private static void GameFolder(string root, List<string> report)
        {
            string steam = Path.Combine(root, "start steam"), game = Path.Combine(steam, "steamapps", "common", "Street Fighter 6"); Directory.CreateDirectory(Path.Combine(game, "natives", "stm"));
            File.WriteAllText(Path.Combine(game, "StreetFighter6.exe"), "x");
            foreach (string picked in new[] { game, Path.Combine(game, "natives", "stm"), Path.Combine(steam, "steamapps", "common"), Path.Combine(steam, "steamapps"), steam })
                Require(String.Equals(InstallDetection.GameFolderAt(picked), game, StringComparison.OrdinalIgnoreCase), "the game folder was not found from " + picked);
            Require(InstallDetection.GameFolderAt(Path.Combine(root, "nowhere")) == null, "a folder without the game was taken");
            report.Add("PASS: the game folder is found when it, a folder in it or the Steam library above it is chosen; any other folder is refused.");
        }

        private static void Window(string root, List<string> report)
        {
            string game = Path.Combine(root, "start game"), empty = Path.Combine(root, "start empty library"), lib = Path.Combine(root, "start library"), costumes = Path.Combine(game, "reframework", "costume_mods");
            Directory.CreateDirectory(game); File.WriteAllText(Path.Combine(game, "StreetFighter6.exe"), "x"); Directory.CreateDirectory(empty);
            string mod = Path.Combine(lib, "Start Mod"); Directory.CreateDirectory(mod); File.WriteAllText(Path.Combine(mod, "modinfo.ini"), "name=Start Mod\n");
            string mesh = Path.Combine(mod, @"natives\stm\product\model\esf\esf032\001\01"); Directory.CreateDirectory(mesh);
            File.WriteAllText(Path.Combine(mesh, "esf032_001_01.mesh.230110883"), "mesh"); File.WriteAllText(Path.Combine(mesh, "esf032_001_01.mdf2.40"), "material");
            var config = new AppConfig { GameRoot = "", Libraries = new List<string>(), SevenZipPath = "" };
            using (var form = new MainForm(config))
            {
                Set(form, "firstLoad", false); form.ShowInTaskbar = false; form.Opacity = 0; form.MinimumSize = Size.Empty; form.Show(); Application.DoEvents();
                form.ClientSize = new Size(DpiMetrics.Px(form, 1110), DpiMetrics.Px(form, 610)); Application.DoEvents();
                EmptyNote start = Get<EmptyNote>(form, "startNote"), none = Get<EmptyNote>(form, "installedEmpty"); Control split = Get<Control>(form, "librarySplit"), inspector = Get<Control>(form, "inspectorScroller"), footer = Get<Control>(form, "detailFooter");
                Action<string, string, string> step = delegate(string state, string title, string button)
                {
                    config.Libraries = state == "library" ? new List<string> { lib } : state == "empty" ? new List<string> { empty } : new List<string>();
                    config.GameRoot = state == "no game" ? "" : game; Call(form, "UpdateLocation");
                    Call(form, "ShowPage", Get<Panel>(form, "libraryPage")); Call(form, "RefreshLibrary", false); Idle(form);
                    Label status = Get<Label>(form, "statusText"); Require(status.ForeColor != Palette.Red, state + ": the first read failed: " + status.Text);
                    bool show = title != null; Require(Shown(start) == show && Shown(split) == !show, state + ": note " + Shown(start) + ", list " + Shown(split));
                    if (!show) return;
                    string[] words = Texts(start); Require(words.Contains(title), state + " says " + String.Join(" | ", words));
                    List<Button> buttons = Buttons(start); Require(buttons.Count(b => ((FlatButton)b).Primary) == 1 && buttons.First(b => ((FlatButton)b).Primary).Text == button, state + ": one next step expected: " + String.Join(" | ", buttons.Select(b => b.Text)));
                    foreach (Control c in start.Controls.Cast<Control>().Where(Shown)) Require(start.ClientRectangle.Contains(c.Bounds), state + ": cut off: " + c.Text + " " + c.Bounds);
                };
                step("no game", "Choose your SF6 folder", "Choose folder");
                step("no library", "Add your mods folder", "Add folder");
                step("empty", "No mods here yet", "Add another folder");
                // The two ways to install, below the step: the button for what extra outfits need, and where to move another manager's mods.
                List<GuideCard> cards = start.Cards; Require(cards.Count == 2 && cards.All(c => Shown(c)) && cards[0].Title.Text == "Extra outfit" && cards[1].Title.Text == "Replace original", "cards: " + cards.Count);
                foreach (GuideCard card in cards) foreach (Control c in card.Controls.Cast<Control>().Where(x => Shown(x) && x.Text.Length > 0)) Require(card.ClientRectangle.Contains(c.Bounds), "card text cut off: " + c.Text + " " + c.Bounds + " in " + card.ClientSize);
                Require(Shown(cards[0].Button) && cards[0].Button.Text.StartsWith("Install REFramework, Slotsloader") && cards[0].Note.Text == "Needs REFramework and Slotsloader", "extra card: " + cards[0].Button.Text + " / " + cards[0].Note.Text);
                foreach (GuideCard card in cards.Where(c => Shown(c.Button)))   // the user: "why aren't these buttons smooth": corners in the page's colour, not the card's
                    using (var b = new Bitmap(card.Button.Width, card.Button.Height)) { card.Button.DrawToBitmap(b, new Rectangle(0, 0, b.Width, b.Height)); Color corner = b.GetPixel(0, 0), end = b.GetPixel(b.Width - 1, b.Height - 1); Require(corner.ToArgb() == Palette.Raised.ToArgb() && end.ToArgb() == Palette.Raised.ToArgb(), "dark corners on " + card.Button.Text + ": " + corner + " / " + end); }
                Shot(form, "start-cards"); cards[1].Button.PerformClick(); Application.DoEvents(); Require(Get<Panel>(form, "settingsPage").Visible && Get<Panel>(form, "settingsReplacePanel").Visible && Get<Label>(form, "statusText").Text.Contains("mods folder"), "Migrate with nothing to migrate: " + Get<Label>(form, "statusText").Text);
                step("library", null, null);
                Require(!Shown(inspector) && !Shown(footer), "with no mod open, the parts of a mod are there");
                Require(Get<OptionTree>(form, "componentTree").EmptyText == MainForm.NoModHint, "no mod open: " + Get<OptionTree>(form, "componentTree").EmptyText);

                // The Installed page with nothing installed, then with an outfit a search hides.
                Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); Idle(form);
                Require(Shown(none) && Texts(none).Contains("Nothing installed yet") && Buttons(none).Single().Text == "Open Mod library", "nothing installed: " + String.Join(" | ", Texts(none)));
                Buttons(none).Single().PerformClick(); Application.DoEvents(); Require(Get<Panel>(form, "libraryPage").Visible, "its button did not open the Mod library");
                Directory.CreateDirectory(Path.Combine(costumes, "Juri", "Manual one", "natives"));
                Call(form, "ShowPage", Get<Panel>(form, "installedPage")); Call(form, "RefreshInstalled", (string)null); Idle(form);
                Require(!Shown(none) && Get<ListView>(form, "installedList").Items.Count == 1, "an installed outfit left the note: " + Get<ListView>(form, "installedList").Items.Count);
                Get<PaddedTextField>(form, "installedSearch").Text = "no such name"; Application.DoEvents();
                Require(Shown(none) && Texts(none).Contains("Nothing matches"), "a search with no match: " + String.Join(" | ", Texts(none)));
                Buttons(none).Single().PerformClick(); Application.DoEvents(); DateTime until = DateTime.UtcNow.AddSeconds(5); while (Shown(none) && DateTime.UtcNow < until) Application.DoEvents();
                Require(!Shown(none) && Get<PaddedTextField>(form, "installedSearch").Text == "", "Clear filters left the list hidden");
                report.Add("PASS: first run: no game folder, no mods folder and an empty mods folder each show one next step as a button, whole at 1110x610; with a library the list is back and nothing of a mod shows until one is open; Installed says where installs show up, and offers Clear filters when a search hides them all.");

                Row(form, game, lib, report);
                form.Close();
            }
        }

        // The row under INSTALL AS: a button while something is missing (Install waits for an extra outfit), nothing when fine.
        private static void Row(MainForm form, string game, string lib, List<string> report)
        {
            FlatButton install = Get<FlatButton>(form, "installButton"); Label summary = Get<Label>(form, "planSummary"); Panel mode = Get<Panel>(form, "modePanel");
            Call(form, "ShowPage", Get<Panel>(form, "libraryPage")); Call(form, "SetInstallMode", InstallModes.Slot, true);
            Call(form, "LoadPackage", new LibraryEntry { SourcePath = Path.Combine(lib, "Start Mod"), Name = "Start Mod" }); Idle(form);
            Require(Shown(Get<Control>(form, "inspectorScroller")) && Shown(Get<Control>(form, "detailFooter")), "an open mod has no inspector or footer");
            Action settle = delegate { Call(form, "SetInstallMode", InstallModes.Slot, true); DateTime until = DateTime.UtcNow.AddSeconds(20); do { Idle(form); } while (form.ReviewPending && DateTime.UtcNow < until); };
            settle();
            Require(SetupRow(form).StartsWith("[Install REFramework, Slotsloader") && !install.Enabled && summary.Text == "Needs REFramework and Slotsloader", "nothing installed: " + SetupRow(form) + " / " + install.Enabled + " / " + summary.Text);
            int open = mode.Height;
            Call(form, "SetInstallMode", InstallModes.Replace, true); Idle(form); Require(SetupRow(form) == "" && !summary.Text.StartsWith("Needs"), "Replace original needs neither: " + SetupRow(form) + " / " + summary.Text);
            // The queue of several mods waits the same way.
            FlatButton batchInstall = Get<FlatButton>(form, "batchInstallButton"), batchSetup = Get<FlatButton>(form, "batchSetup"); Call(form, "SetInstallMode", InstallModes.Slot, true); Idle(form);
            Call(form, "ShowBatch", new List<LibraryEntry> { new LibraryEntry { SourcePath = Path.Combine(lib, "Start Mod"), Name = "Start Mod" }, new LibraryEntry { SourcePath = Path.Combine(lib, "Other"), Name = "Other" } });
            Shot(form, "start-queue"); Require(Shown(batchSetup.Parent) && batchSetup.Text.StartsWith("Install REFramework, Slotsloader") && !batchInstall.Enabled, "several mods: " + Shown(batchSetup.Parent) + " / " + batchSetup.Text + " / " + batchInstall.Enabled);
            Get<SegmentedChoice>(form, "batchMode").SelectedIndex = 1; Call(form, "UpdateBatchUi"); Require(!Shown(batchSetup.Parent) && batchInstall.Enabled, "several mods as replacements wait for the tools");
            Call(form, "CloseBatch"); Idle(form);
            string plugins = Path.Combine(game, "reframework", "plugins"); Directory.CreateDirectory(plugins);
            File.WriteAllText(Path.Combine(game, "dinput8.dll"), "REFramework 13.10.2030"); settle();
            Require(SetupRow(form).StartsWith("[Install Slotsloader") && !install.Enabled && summary.Text == "Needs Slotsloader", "REFramework only: " + SetupRow(form) + " / " + summary.Text);
            Directory.CreateDirectory(Path.Combine(game, @"reframework\data\SF6_Costumes_Data\loader")); File.WriteAllBytes(Path.Combine(game, "amd_ags_x64.dll"), new byte[201 * 1024]); File.WriteAllText(Path.Combine(game, "amd_ags_x64_real.dll"), "x"); File.WriteAllText(Path.Combine(plugins, "SF6_CostumeSlotsNative.dll"), "x"); settle();
            ToolStatus tools = ToolStatus.Detect(game, null);
            Require(tools.SlotsLoader, "fixture: Slotsloader not seen: " + tools.SlotsLoaderDetail);
            Require(SetupRow(form) == "" && install.Enabled && summary.Text.StartsWith("Ready to install"), "all there: '" + SetupRow(form) + "' / " + install.Enabled + " / " + summary.Text + " / " + Get<Label>(form, "planDetails").Text);
            Require(mode.Height < open, "the empty row takes room: " + mode.Height + " of " + open);
            // What the two sides do is their hover text.
            var toggle = Get<SegmentedToggle>(form, "modeToggle");
            Require(toggle.Descriptions[0] == MainForm.ExtraAbout && toggle.Descriptions[1] == MainForm.ReplaceAbout, "hover texts of INSTALL AS: " + String.Join(" | ", toggle.Descriptions));
            report.Add("PASS: INSTALL AS: no line while everything is there; REFramework or Slotsloader missing is a button that installs them, with Install off (also in the queue of several mods) and the footer saying what it needs; Replace original waits for neither; the two sides explain themselves on hover.");
        }

        private static string[] Texts(Control c) { return c.Controls.Cast<Control>().Where(Shown).SelectMany(x => new[] { x.Text }.Concat(Texts(x))).Where(t => !String.IsNullOrEmpty(t)).ToArray(); }
        private static List<Button> Buttons(Control c) { return c.Controls.Cast<Control>().Where(Shown).SelectMany(x => (x is Button ? new[] { (Button)x } : new Button[0]).Concat(Buttons(x))).ToList(); }
    }
}
