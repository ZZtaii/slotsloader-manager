using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8 (--queue-check): the World Tour masters' choices (WorldTourMasters.cs) and their window, in a fixture game folder
    internal static class WorldTourMasterChecks
    {
        private static void Require(bool ok, string message) { if (!ok) throw new InvalidOperationException(message); }
        internal static void Run(string root)
        {
            string game = Path.Combine(root, "masters-game"), costumes = Path.Combine(game, "reframework", "costume_mods"), data = Path.Combine(game, OutfitOrder.DataRelative), list = WorldTourMasters.FilePath(game);
            Directory.CreateDirectory(data);
            string dotted = "Mod \u00B7 Bare";   // the loader writes this folder's name in the system's code page
            foreach (string d in new[] { "Chun-Li\\Desert", "Chun-Li\\" + dotted, "Juri\\Hat", "Juri\\Other Hat" }) Directory.CreateDirectory(Path.Combine(costumes, d));
            File.WriteAllText(Path.Combine(costumes, "Chun-Li", "Bundle.zip"), "zip");
            var utf8 = new UTF8Encoding(false); var bytes = new List<byte>();
            Func<string, int, string, string, string, string> row = (dir, no, name, label, source) => "{\"fighter\": 0, \"fighter_dir\": \"" + dir + "\", \"costume_no\": " + no + ", \"name\": \"" + name + "\", \"based_on\": 0, \"label\": \"" + label + "\", \"kind\": \"folder\", \"source\": \"" + source + "\"}";
            string text = "{\"outfits\": [" + String.Join(",", new[] {
                row("esf004", 8, "Outfit IV", "Bundle: Red", "Chun-Li/Bundle.zip"), row("esf004", 5, "Outfit I", "Desert", "Chun-Li/Desert"), row("esf004", 6, "Outfit II", dotted, "@"),
                row("esf016", 5, "Outfit I", "Hat", "Juri/Hat"), row("esf016", 6, "Outfit II", "Hat", "Juri/Other Hat") }) + "]}";
            int at = text.IndexOf('@'); bytes.AddRange(utf8.GetBytes(text.Substring(0, at))); bytes.AddRange(Encoding.Default.GetBytes("Chun-Li/" + dotted)); bytes.AddRange(utf8.GetBytes(text.Substring(at + 1)));
            File.WriteAllBytes(Path.Combine(data, "outfits.json"), bytes.ToArray());
            File.WriteAllText(Path.Combine(data, "variants.json"), "{\"archives\": [{\"source\": \"Chun-Li/Bundle.zip\", \"fighter_dir\": \"esf004\", \"variants\": [{\"label\": \"Chun-Li/Bundle.zip/Main - Red\", \"enabled\": true, \"slot\": \"Outfit IV\"}, {\"label\": \"Chun-Li/Bundle.zip/Main - Blue\", \"enabled\": false, \"slot\": null}]}]}", utf8);

            // What can be worn: in the game's order, by the names the game shows, each with the loader's own label; two of one name told apart
            Dictionary<string, List<MasterOutfit>> all = WorldTourMasters.Outfits(game, costumes);
            List<MasterOutfit> chun = all["esf004"], juri = all["esf016"];
            Require(all.Count == 2 && String.Join("|", chun.Select(o => o.Shown)) == "Desert|" + dotted + "|Bundle: Red" && chun[2].Label == "Chun-Li/Bundle.zip/Main - Red" && chun[1].Source == "Chun-Li/" + dotted
                && String.Join("|", juri.Select(o => o.Shown)) == "Hat (Outfit I)|Hat (Outfit II)", "the outfits: " + String.Join("|", all.Values.SelectMany(l => l).Select(o => o.Shown + " = " + o.Source + " / " + o.Label)));

            // No choice: no file. A choice is written as the loader reads it, once, and read back
            Require(!WorldTourMasters.Write(game, costumes, new MasterChoice[0]) && !File.Exists(list), "a file without a choice");
            var wants = new[] { new MasterChoice { FighterDir = "esf016", Source = juri[1].Source, Label = juri[1].Label }, new MasterChoice { FighterDir = "esf004", Source = chun[1].Source, Label = chun[1].Label } };
            Require(WorldTourMasters.Write(game, costumes, wants) && !WorldTourMasters.Write(game, costumes, wants), "the same choices were written twice");
            byte[] raw = File.ReadAllBytes(list); string json = Encoding.UTF8.GetString(raw);
            var doc = (Dictionary<string, object>)Json.Serializer().DeserializeObject(json); var masters = (object[])doc["masters"]; var first = (Dictionary<string, object>)masters[0];
            Require(raw[0] == (byte)'{' && (string)doc["format"] == "sf6-manager-masters-1" && masters.Length == 2 && (string)first["fighter_dir"] == "esf004" && (string)first["source"] == "Chun-Li/" + dotted && (string)first["outfit"] == dotted, "the file: " + json);
            Require(!Directory.EnumerateFiles(data, "*.tmp").Any() && WorldTourMasters.Read(game).Select(c => c.Key).OrderBy(k => k).SequenceEqual(wants.Select(c => c.Key).OrderBy(k => k)), "read back: " + json);
            string good = json; File.WriteAllText(list, "{\"format\": \"another\", \"masters\": []}"); Require(WorldTourMasters.Read(game).Count == 0, "another format was read");
            File.WriteAllText(list, "{ broken"); Require(WorldTourMasters.Read(game).Count == 0, "a damaged file was read"); File.WriteAllText(list, good, utf8);

            // One of the game's own outfits: by its number, whatever the account owns
            var own = new[] { new MasterChoice { FighterDir = "esf004", Costume = 3 }, new MasterChoice { FighterDir = "esf016", Costume = 4 }, new MasterChoice { FighterDir = "esf001" } };
            Require(WorldTourMasters.Write(game, costumes, own) && !WorldTourMasters.Write(game, costumes, own) && WorldTourMasters.Read(game).Select(c => c.Key).SequenceEqual(new[] { "esf004|3", "esf016|4" })
                && Json.Serializer().Serialize(Json.Serializer().DeserializeObject(File.ReadAllText(list))).Contains("{\"fighter_dir\":\"esf004\",\"costume\":3}"), "the game's own outfits: " + File.ReadAllText(list));
            File.WriteAllText(list, good, utf8);

            // The window: a row per World Tour fighter, on its choice; a mod that is gone keeps its place and its name; a fighter newer
            // than World Tour has no row; Outfit 1 takes a choice away; the wheel changes nothing
            Directory.Delete(Path.Combine(costumes, "Juri", "Other Hat"));
            var gone = new List<MasterChoice>(WorldTourMasters.Read(game)); gone[1] = new MasterChoice { FighterDir = "esf016", Source = "Juri/Gone", Label = "Gone Hat" };
            gone.Add(new MasterChoice { FighterDir = "esf099", Source = "New/One", Label = "One" }); WorldTourMasters.Write(game, costumes, gone);
            var fighters = new[] { new KeyValuePair<string, string>("001", "Ryu"), new KeyValuePair<string, string>("004", "Chun-Li"), new KeyValuePair<string, string>("016", "Juri"), new KeyValuePair<string, string>("032", "Ingrid"), new KeyValuePair<string, string>("033", "Yasmine") };
            const string official = "Outfit 1|Outfit 2|Outfit 3|Outfit 4|DriveTech|"; Func<MasterRow, string> items = r => String.Join("|", r.Choice.Items.Cast<object>());
            using (var form = new WorldTourMastersForm(game, costumes, fighters, null))
            {
                Require(String.Join("|", form.Rows.Select(r => r.FighterDir)) == "esf001|esf004|esf016|esf032" && form.Rows[1].Choice.Text == dotted && form.Rows[2].Choice.Text == "Gone Hat (not installed)" && form.Rows[0].Choice.Text == "Outfit 1"
                    && items(form.Rows[1]) == official + "Desert|" + dotted + "|Bundle: Red" && items(form.Rows[2]) == official + "Hat|Gone Hat (not installed)" && items(form.Rows[3]).StartsWith("Outfit 1|Outfit 2|Outfit 3"), "rows: " + String.Join("|", form.Rows.Select(r => r.FighterDir + " " + r.Choice.Text + ": " + items(r))));
                Require(form.NoteText == "Slotsloader isn't installed." && form.Choices.Count == 2 && !form.Choices.Any(c => c.FighterDir == "esf099"), "note or choices: " + form.NoteText);
                form.Rows[2].Choice.SelectedIndex = 0; form.Rows[1].Choice.SelectedIndex = 7; form.Rows[0].Choice.SelectedIndex = 3;   // (Ryu has no Outfit 4: DriveTech is the fourth)
                Require(form.Choices.Count == 2 && form.Choices[0].Key == "esf001|4" && form.Choices[1].Label == "Chun-Li/Bundle.zip/Main - Red", "after a change: " + String.Join("|", form.Choices.Select(c => c.Key)));
                form.StartPosition = FormStartPosition.Manual; form.Location = new Point(-4000, -4000); form.Show(); Application.DoEvents();
                Require(form.Rows[0].Top < form.Rows[1].Top && form.Rows.All(r => r.Choice.Left > 100 && r.Choice.Right <= r.ClientSize.Width), "the rows' places");
                form.Close();
            }
            // Installed after SF6's last start, or switched off: there, but not in the game now
            Directory.CreateDirectory(Path.Combine(costumes, "Juri", "New")); WorldTourMasters.Write(game, costumes, new[] { new MasterChoice { FighterDir = "esf016", Source = "Juri/New", Label = "New Hat" } });
            using (var form = new WorldTourMastersForm(game, costumes, fighters, null)) Require(form.Rows[2].Choice.Text == "New Hat (not in the game now)" && form.Choices.Count == 1, "an outfit not in the game yet: " + form.Rows[2].Choice.Text);
            // An outfit a Replace original mod replaces carries the mod's name; an official choice is found again
            WorldTourMasters.Write(game, costumes, own);
            var by = new Dictionary<string, Dictionary<int, string>> { { "esf004", new Dictionary<int, string> { { 0, "Red Dress" }, { 3, "Blue Dress" } } } };
            using (var form = new WorldTourMastersForm(game, costumes, fighters, null, by))
                Require(form.Rows[1].Choice.Text == "Outfit 4 (Blue Dress)" && items(form.Rows[1]).StartsWith("Outfit 1 (Red Dress)|Outfit 2|") && form.Rows[2].Choice.Text == "DriveTech" && form.Choices.Select(c => c.Key).SequenceEqual(new[] { "esf004|3", "esf016|4" }), "official outfits: " + String.Join("|", form.Rows.Select(r => r.Choice.Text)));
            // The portraits are the filter panel's of this moment: one that comes, changes or goes while the window is open is drawn as it is
            Bitmap now = null; int asked = 0;
            using (var form = new WorldTourMastersForm(game, costumes, fighters, code => { asked++; return code == "004" ? now : null; }))
            {
                form.StartPosition = FormStartPosition.Manual; form.Location = new Point(-4000, -4000); form.Show(); Application.DoEvents();
                Func<Color> face = delegate { MasterRow r = form.Rows[1]; r.LookAgain(); r.Update(); using (var b = new Bitmap(r.Width, r.Height)) { r.DrawToBitmap(b, new Rectangle(Point.Empty, r.Size)); return b.GetPixel(DpiMetrics.Px(r, 12), r.Height / 2 + DpiMetrics.Px(r, 12)); } };
                Color none = face(); now = new Bitmap(40, 60); using (Graphics g = Graphics.FromImage(now)) g.Clear(Color.Lime);
                Color green = face(); Bitmap old = now; now = new Bitmap(40, 60); using (Graphics g = Graphics.FromImage(now)) g.Clear(Color.Red); old.Dispose();
                Color red = face(); now.Dispose(); now = null; Color again = face();
                Require(asked > 0 && green.G > 200 && green.R < 60 && red.R > 200 && red.G < 60 && again == none, "portraits: " + none + green + red + again);
                form.Close();
            }
            // A label an update changed: a mod's only outfit is still the choice; one of several is not guessed
            Require(MasterOutfit.Find(chun, new MasterChoice { Source = "chun-li/desert", Label = "Old name" }) == 0 && MasterOutfit.Find(juri, new MasterChoice { Source = "Juri/None", Label = "Hat" }) == -1
                && MasterOutfit.Find(new List<MasterOutfit> { new MasterOutfit { Source = "A/B.zip", Label = "x" }, new MasterOutfit { Source = "A/B.zip", Label = "y" } }, new MasterChoice { Source = "A/B.zip", Label = "z" }) == -1, "a changed label");
            // The loader's support, by the text in its DLL
            File.WriteAllText(Path.Combine(game, OutfitLinks.LoaderDll), "x"); File.WriteAllText(Path.Combine(game, "amd_ags_x64_real.dll"), "x");
            using (var form = new WorldTourMastersForm(game, costumes, fighters, null)) Require(form.NoteText == "Needs a newer Slotsloader than yours.", "an older loader: " + form.NoteText);
            File.WriteAllText(Path.Combine(game, OutfitLinks.LoaderDll), "...." + WorldTourMasters.LoaderMark + "....");
            using (var form = new WorldTourMastersForm(game, costumes, fighters, null)) Require(form.NoteText.StartsWith("What each master wears"), "a loader that reads the choices: " + form.NoteText);
            Require(WorldTourMasters.Write(game, costumes, null) && !File.Exists(list), "no choice left, but the file stays");
        }
    }
}
