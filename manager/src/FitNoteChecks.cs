using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // FitCheck.cs: "Parts don't fit together" is said for the mods it is true for, and for no other.
    internal static class FitNoteChecks
    {
        private const string Folder = "natives/stm/product/model/esf/esf001/001/01/", Stem = Folder + "esf001_001_01", Model = Stem + ".mesh.230110883", Material = Stem + "_v00.mdf2.31";
        private static void Require(bool condition, string message) { if (!condition) throw new InvalidOperationException(message); }
        // The least a model and a material file need to be read; "Skin=a.tex" gives a material a texture
        internal static byte[] Mesh(params string[] materials)
        {
            var b = new byte[400 + 64 * materials.Length]; Encoding.ASCII.GetBytes("MESH").CopyTo(b, 0);
            BitConverter.GetBytes((short)materials.Length).CopyTo(b, 20); BitConverter.GetBytes(160L).CopyTo(b, 32); b[161] = (byte)materials.Length;
            BitConverter.GetBytes(170L).CopyTo(b, 112); BitConverter.GetBytes(240L).CopyTo(b, 144);
            for (int i = 0; i < materials.Length; i++) { BitConverter.GetBytes((short)i).CopyTo(b, 170 + 2 * i); BitConverter.GetBytes((long)(400 + 64 * i)).CopyTo(b, 240 + 8 * i); Encoding.ASCII.GetBytes(materials[i]).CopyTo(b, 400 + 64 * i); }
            return b;
        }
        internal static byte[] Mdf(params string[] materials)
        {
            int tables = 16 + 100 * materials.Length, text = tables + 32 * materials.Length; var b = new byte[text + 512 * materials.Length];
            BitConverter.GetBytes(Mdf2File.Magic).CopyTo(b, 0); BitConverter.GetBytes((ushort)materials.Length).CopyTo(b, 6);
            for (int i = 0; i < materials.Length; i++)
            {
                string[] part = materials[i].Split('='); int at = 16 + 100 * i, name = text + 512 * i;
                BitConverter.GetBytes((long)name).CopyTo(b, at); Encoding.Unicode.GetBytes(part[0]).CopyTo(b, name);
                if (part.Length < 2) continue;
                BitConverter.GetBytes(1).CopyTo(b, at + 20); BitConverter.GetBytes((long)(tables + 32 * i)).CopyTo(b, at + 60);
                BitConverter.GetBytes((long)(name + 128)).CopyTo(b, tables + 32 * i + 16); Encoding.Unicode.GetBytes(part[1]).CopyTo(b, name + 128);
            }
            return b;
        }

        internal static void Run(string root)
        {
            string game = Path.Combine(root, "game"), texture = "natives/stm/product/model/esf/esf001/001/01/own_albd.tex." + GameReference.Tables(game).TexVersion; Directory.CreateDirectory(game);
            PakWriter.WriteFixture(Path.Combine(game, "re_chunk_000.pak"), new List<KeyValuePair<string, byte[]>> { new KeyValuePair<string, byte[]>(Model, Mesh("Skin", "Cloth")), new KeyValuePair<string, byte[]>(Material, Mdf("Skin", "Cloth")), new KeyValuePair<string, byte[]>(texture, new byte[64]), new KeyValuePair<string, byte[]>(texture.Replace("own_albd", "esf001_001_01_own_albd"), new byte[64]) }, 0x12345678, 0);
            int made = 0;
            Func<object[], ModPackage> mod = files =>   // option name, path, bytes, ...
            {
                string folder = Path.Combine(root, "mod" + ++made);
                for (int i = 0; i < files.Length; i += 3) { string option = (string)files[i]; ReplaceChecks.Put(folder, option + "/modinfo.ini", Encoding.UTF8.GetBytes("name=" + option + "\r\n")); ReplaceChecks.Put(folder, option + "/" + (string)files[i + 1], (byte[])files[i + 2]); }
                return PackageReader.Load(folder, "");
            };
            ReplaceState state = null; ReplaceMod[] replaced = null;
            Func<ModPackage, bool, string[], string> notes = (p, replace, names) =>
            {
                CompositionPlan plan = Composer.Plan(p, p.Components.Where(c => names.Contains(c.Name)).Select(c => c.Id), replace);
                Require(plan.Files.Count > 0 && !plan.Warnings.Any(w => w.Contains("body material")), "the old guess is back: " + String.Join(" | ", plan.Warnings));
                return String.Join(" | ", FitCheck.Notes(plan, "", game, replace ? state : null, replace ? replaced : null));
            };
            const string Start = "Parts don't fit together: Body (esf001_001_01). The model needs materials that its material file doesn't have, so it may look wrong or be missing in the game. ";
            Action<string, string, string> same = (what, got, wanted) => Require(got == wanted, what + ": '" + got + "'");
            foreach (bool replace in new[] { true, false })
            {
                string mode = replace ? "Replace original, " : "extra outfit, ";
                same(mode + "a model made for the game's own material file", notes(mod(new object[] { "A", Model, Mesh("Cloth", "Skin") }), replace, new[] { "A" }), "");
                ModPackage coat = mod(new object[] { "A", Model, Mesh("Skin", "Coat"), "B, red", Material, Mdf("Skin", "Coat"), "C, wrong", Material, Mdf("Skin") });
                same(mode + "the option that fits is not ticked", notes(coat, replace, new[] { "A" }), Start + "These options have the files that fit: 'B, red'.");
                same(mode + "with it", notes(coat, replace, new[] { "A", "B, red" }), "");
                same(mode + "both from the mod", notes(mod(new object[] { "A", Model, Mesh("Skin", "Boots"), "A", Material, Mdf("Skin", "Boots ") }), replace, new[] { "A" }), Start + "Both files are the mod's own, so this may be a fault in the mod.");
                same(mode + "materials the model does not use are no fault", notes(mod(new object[] { "A", Model, Mesh("Skin"), "A", Material, Mdf("Skin", "Glow") }), replace, new[] { "A" }), "");
                same(mode + "a file that can't be read says nothing", notes(mod(new object[] { "A", Model, Encoding.ASCII.GetBytes("MESH"), "A", Material, Mdf("Skin") }), replace, new[] { "A" }), "");
                same(mode + "leftover copies under other names", notes(mod(new object[] { "A", Model, Mesh("Skin"), "A", Folder + "1 esf001_001_01.mesh.230110883", Mesh("Old") }), replace, new[] { "A" }), "");
                ModPackage painted = mod(new object[] { "A", Model, Mesh("Skin"), "A", Material, Mdf(@"Skin=@Product\Model/esf//esf001/swm/coat_ALBD.tex", "Unused=Product/nobody_ALBD.tex"), "B", "natives/stm/product/model/esf/esf001/swm/coat_albd.tex.241101895", new byte[8] });
                same(mode + "a texture nobody has", notes(painted, replace, new[] { "A" }), "Textures missing: neither the mod's selection nor the game has coat_ALBD.tex. Parts of the outfit may look wrong in the game. These options have them: 'B'.");
                same(mode + "with it", notes(painted, replace, new[] { "A", "B" }), "");
                same(mode + "a texture of the game", notes(mod(new object[] { "A", Model, Mesh("Skin"), "A", Material, Mdf("Skin=Product/Model/esf/esf001/001/01/own_ALBD.tex") }), replace, new[] { "A" }), "");
            }
            // A link into a texture pack nobody installed: Replace original uses the game's own, an older Slotsloader leaves an extra outfit without it
            ModPackage swap = mod(new object[] { "A", Model, Mesh("Skin"), "A", Material, Mdf("Skin=Product/Model/esf/esf001/C01/01/esf001_001_01_Own_ALBD.tex") });
            same("a pack's texture, Replace original", notes(swap, true, new[] { "A" }), "");
            same("a pack's texture, extra outfit", notes(swap, false, new[] { "A" }), "Textures missing: neither the mod's selection nor the game has esf001_001_01_Own_ALBD.tex. Parts of the outfit may look wrong in the game. The current Slotsloader fills them in: install or update it.");
            ModPackage skin = mod(new object[] { "A", Material, Mdf("Skin") }), nude = mod(new object[] { "A", Model, Mesh("Skin") });
            same("a material file for another model", notes(skin, true, new[] { "A" }), Start + "It may be an addon that needs its main mod.");
            // An installed mod over the outfit: Replace original mixes with its files, an extra outfit does not
            ReplaceChecks.Put(game, Model, Mesh("Skin")); ReplaceChecks.Put(game, Material, Mdf("Silk"));
            same("an addon over its installed main mod", notes(skin, true, new[] { "A" }), "");
            same("over another mod, not the Manager's", notes(nude, true, new[] { "A" }), Start + "Another installed mod has the other part of this outfit: uninstall it first.");
            state = new ReplaceState(); var other = new ReplaceMod { Id = "o", Name = "Silk Dress", Files = new List<ModFile> { new ModFile { Path = Material } } }; state.Mods.Add(other); state.Deployed.Add(new DeployedFile { Path = Material, Owner = "o" });
            same("over another mod", notes(nude, true, new[] { "A" }), Start + "The installed mod 'Silk Dress' has the other part of this outfit: uninstall it first.");
            replaced = new[] { other }; same("the record this install replaces", notes(nude, true, new[] { "A" }), ""); replaced = null;
            same("an extra outfit takes the game's own file", notes(nude, false, new[] { "A" }), "");
            // Without a game folder only what the mod brings itself is judged; a cancel stops the read
            string kept = game; game = Path.Combine(root, "none"); ModPackage broken = mod(new object[] { "A", Model, Mesh("Skin", "Coat"), "A", Material, Mdf("Skin") });
            Require(notes(nude, false, new[] { "A" }) == "" && notes(broken, false, new[] { "A" }).StartsWith(FitCheck.Marker), "without a game folder"); game = kept;
            using (var cancel = new CancellationTokenSource())
            using (OperationContext.Begin(cancel.Token, null)) { cancel.Cancel(); bool stopped = false; try { notes(mod(new object[] { "A", Model, Mesh("Skin", "Coat") }), true, new[] { "A" }); } catch (OperationCanceledException) { stopped = true; } Require(stopped, "a cancel must stop the read"); }
            Require(FitCheck.Parse(null) == null && FitCheck.Parse(new byte[200]) == null && FitCheck.Parse(Mdf("Skin").Take(60).ToArray()) == null, "cut or other files");
        }
        // TextureLinks.cs
        internal static void Links(string root)
        {
            const string Pack = "Product/Model/esf/esf028/C01/01/", Name = "esf028_000_01_Body_ALBD.tex", Own = "Product/Model/esf/esf028/000/01/" + Name; string at = TextureLinks.Key(Pack + Name), own = TextureLinks.Key(Own);
            Require(at == "natives/stm/product/model/esf/esf028/c01/01/esf028_000_01_body_albd.tex" && TextureLinks.Key(@"@Product\Model//esf/x_ALBD.tex") == "natives/stm/product/model/esf/x_albd.tex", "a link as the game reads it: " + at);
            Func<string, string[], string[], string> target = (link, mine, has) => TextureLinks.Target(link, mine, t => has.Contains(t));
            Require(target(Pack + Name, new string[0], new[] { own }) == Own && target(@"@Product\Model\esf\esf028\C1\01\" + Name, new string[0], new[] { own }) == Own, "a dead link goes to the game's own file, its name as the mod writes it");
            Require(target(Pack + Name, new string[0], new[] { own, at }) == null, "the pack is installed: never touched");
            Require(target(Pack + Name, new[] { at }, new[] { own }) == null, "the mod brings it itself: never touched");
            Require(target(Pack + Name, new string[0], new string[0]) == null, "the game has none either");
            Require(target(Pack + "esf028_body_ALBD.tex", new string[0], new[] { own }) == null && target("Product/Model/esf/esf028/001/01/" + Name, new string[0], new[] { own }) == null && target("Product/Model/esf/esf028/goth/" + Name, new string[0], new[] { own }) == null, "only the packs' folders, only the game's names");
            // The file: a dead link twice, one that is found, a face's .gpbf; the rest of the file stays as it is, a second run finds nothing
            const string Stock = "Product/Model/esf/esf028/001/01/esf028_001_01_Cloth_ALBD.tex", Face = "Product/Model/esf/esf028/C01/00/esf028_000_00_FacialBlend_UV.gpbf"; byte[] file = Mdf("Skin=" + Pack + Name, "Cloth=" + Stock, "Arm=" + Pack + Name, "Face="); int buffer = file.Length, face = 16 + 3 * 100;
            file = file.Concat(new byte[32]).Concat(Encoding.Unicode.GetBytes(Face + "\0")).Concat(new byte[1]).ToArray(); BitConverter.GetBytes(1).CopyTo(file, face + 24); BitConverter.GetBytes((long)buffer).CopyTo(file, face + 68); BitConverter.GetBytes((long)(buffer - 2)).CopyTo(file, buffer); BitConverter.GetBytes((long)(buffer + 32)).CopyTo(file, buffer + 16); BitConverter.GetBytes(1).CopyTo(file, buffer + 28);
            var there = new HashSet<string> { own, TextureLinks.Key(Stock), "natives/stm/product/model/esf/esf028/000/00/esf028_000_00_facialblend_uv.gpbf" }; var reference = new GameReference { InGame = there.Contains };
            byte[] data = (byte[])file.Clone(); FixResult fix = TextureLinks.Repair(ref data, reference); List<MdfLink> before = Mdf2File.Links(file), after = Mdf2File.Links(data);
            Require(fix != null && fix.Count == 3 && fix.Changed && String.Join("|", after.Select(l => l.Material + "=" + l.Path)) == "Skin=" + Own + "|Cloth=" + Stock + "|Arm=" + Own + "|Face=|Face=" + Face.Replace("C01/00", "000/00"), "links: " + String.Join("|", after.Select(l => l.Material + "=" + l.Path)));
            var kept = new HashSet<int>(before.SelectMany(l => Enumerable.Range(l.At, 8))); Require(Enumerable.Range(0, file.Length).All(i => file[i] == data[i] || kept.Contains(i)) && after[0].At == before[0].At, "another byte of the file changed");
            Require(BitConverter.ToInt64(data, after[0].At) == BitConverter.ToInt64(data, after[2].At) && BitConverter.ToInt64(data, after[0].At) % 2 == 0, "one path is written once, at an even place");
            Require(TextureLinks.Repair(ref data, reference) == null, "a second run changed something");
            byte[] same = (byte[])file.Clone(); Require(TextureLinks.Repair(ref same, new GameReference()) == null && TextureLinks.Repair(ref same, null) == null && same.SequenceEqual(file), "an extra outfit's file (no InGame) was changed");
            // As Replace original and a game update call it; a material's own repair does not mind
            data = (byte[])file.Clone(); List<FixResult> all = ModFixes.UpgradeModFile(ref data, reference, "natives/stm/product/model/esf/esf001/001/01/x_v00.mdf2.31"); Require(all.Count(f => f.Kind == TextureLinks.Kind && f.Count == 3) == 1, "the install step: " + String.Join(", ", all.Select(f => f.Message)));
            // Another installed mod replaced the game's texture the link now uses: one line for each pack and mod
            Func<Func<string, string>, string[], string> said = (by, mine) => String.Join("|", TextureLinks.ReplacedNotes(new[] { fix, new FixResult { Kind = "crc" } }, mine, by));
            Require(fix.Moved.Count == 3 && fix.Moved[0].Key == at && fix.Moved[0].Value == own, "what moved where");
            string line = said(p => p == own ? "Goth" : null, new string[0]); Require(line == "This swap uses Mai Outfit 1's textures, which 'Goth' has replaced. Install the Mai C1 texture pack first to keep the original look." && TextureLinks.IsNote(line), "replaced by a mod: " + line);
            Require(said(p => null, new string[0]) == "" && said(p => p == own ? "Goth" : null, new[] { own + ".241101895" }) == "" && said(p => p.EndsWith(".gpbf") ? "Face" : "Goth", new string[0]).Split('|').Length == 2, "nobody replaced it, the mod brings it itself, two mods");
            string pic = Path.Combine(root, "pic.tex"); Directory.CreateDirectory(root); File.WriteAllBytes(pic, new byte[] { 1, 2, 3 }); Func<byte[], byte[], GameReference> stock = (now, off) => new GameReference { GameFile = p => now, TurnedOffGameFiles = p => off == null ? new byte[0][] : new[] { new byte[] { 9 }, off } };
            Require(ReplacePlanner.IsGamePicture(pic, "x", stock(new byte[] { 1, 2, 3 }, null)) && ReplacePlanner.IsGamePicture(pic, "x", stock(null, new byte[] { 1, 2, 3 })) && !ReplacePlanner.IsGamePicture(pic, "x", stock(new byte[] { 1, 2, 4 }, null)) && !ReplacePlanner.IsGamePicture(pic + "x", "x", stock(new byte[] { 1, 2, 3 }, null)), "a mod that ships the game's own picture replaced nothing");
            // The cached check of an open mod asks again when a pack comes or goes
            string game = Path.Combine(root, "game"); Directory.CreateDirectory(game); string none = TextureLinks.State(game); ReplaceChecks.Put(game, "natives/stm/product/model/esf/esf028/c01/01/a.tex.1", new byte[4]); string one = TextureLinks.State(game);
            Require(none == "" && one.Contains("c01") && TextureLinks.InPackFolder("natives/stm/streaming/product/model/esf/esf028/C01/01/a.tex.1") && !TextureLinks.InPackFolder("natives/stm/product/model/esf/esf028/001/01/a.tex.1"), "pack folders: " + one);
        }
        // The window: footer, Report, Install stays available; the note is not kept on the record
        internal static void Window(ReplaceChecks.Fixture f, Func<string> footer, Func<string> report, Action<bool> open, Func<bool> canInstall)
        {
            ReplaceChecks.Put(f.Mods, "fit/modinfo.ini", Encoding.UTF8.GetBytes("name=Half an outfit\r\n")); ReplaceChecks.Put(f.Mods, "fit/" + Model, Mesh("Skin", "Coat")); ReplaceChecks.Put(f.Mods, "fit/" + Material, Mdf("Skin"));
            open(false); Require(footer() == "Parts don't fit together · see Report" && canInstall() && report().Contains("Parts don't fit together: Body (esf001_001_01)."), "extra outfit: " + footer());
            open(true); Require(footer().Contains(" warnings · View report") && canInstall() && report().Contains("Parts don't fit together: Body (esf001_001_01)."), "Replace original: " + footer());
        }
    }
}
