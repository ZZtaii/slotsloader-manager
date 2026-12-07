using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace SlotsInstaller
{
    // 7 Dec 2026 (--material-check, test.ps1 suite "material"; --material-real-check, "material-real"): the outdated-material
    // repair (MaterialUpdate.cs, Mdf2.cs) on generated material files, and on the real game's own materials.
    internal static class MaterialChecks
    {
        private const string Shader = "Product/MasterMaterial/Test/Fixture.mmtr";
        private const string Albedo = "Product/Model/esf/esf032/001/01/fixture_ALBD.tex";
        private const string Mesh = "natives/stm/product/model/esf/esf032/001/01/esf032_001_01.mesh.230110883";
        private const string Material = "natives/stm/product/model/esf/esf032/001/01/esf032_001_01_v00.mdf2.31";
        private static readonly string[] GameFiles = { "natives/stm/product/model/esf/esf032/001/01/esf032_001_01_v00.mdf2.31", "natives/stm/product/model/test/b.mdf2.31", "natives/stm/product/model/test/c.mdf2.31" };

        internal static int Run(string output)
        {
            string root = Path.Combine(Path.GetFullPath(output), "material-" + Guid.NewGuid().ToString("N").Substring(0, 8));
            Directory.CreateDirectory(root);
            var report = new List<string>(); int failures = 0;
            Action<string, Action> check = delegate(string name, Action action)
            {
                try { action(); report.Add("PASS " + name); }
                catch (Exception ex) { failures++; report.Add("FAIL " + name + ": " + ex); }
            };
            try
            {
                check("material file round trip: written, read and written again byte-identical; values, textures, LOD table, buffers and flags kept; a repeated shader path points at its first copy", RoundTrip);
                check("repair from the source: an older layout is rebuilt on the game's (order, offsets, gaps), the mod's values kept by name, the setting the shader gained takes the value of the game material sharing the mod's textures", FromSource);
                check("repair without a source: the setting the shader gained takes the value most game materials of the shader use", CommonValue);
                check("left as it is: a material already on the current layout (the same bytes come back), a shader the mod ships itself, a shader no listed game material uses that the game has", LeftAlone);
                check("a shader the game no longer has: a warning, the file unchanged", GoneShader);
                check("regression guard: a changed value, texture or flag is reported; the repair's own result passes", Guard);
                check("Extra outfit install: the outdated material of the outfit's own mod is rebuilt in the staged copy; the manifest records it (RebuiltMaterials) and the health check lists it as applied; the result counts it", delegate { InstallFlow(Path.Combine(root, "install")); });
                check("review fixes: a guess that misses a listed file does not hide its turned-off row; a moved shader is rebuilt on its game materials; a repeated texture slot keeps its last path and passes the guard", ReviewFixes);
                check("health report wording: a material repair is the Manager's at install (fixed by Reinstall, on install), not the loader's at slot build", HealthWording);
                check("costume options switched in the game: every option's outdated material is rebuilt (the worn one in the outfit, the others in manager_parts), each keeping its own values; a second sync changes nothing", delegate { InGameOptions(Path.Combine(root, "ingame")); });
            }
            finally { MaterialUpdate.TableOverride = null; Installer.MaterialReference = null; }
            report.Add(failures == 0 ? "ALL PASS" : failures + " FAILED");
            File.WriteAllLines(Path.Combine(root, "material-check.txt"), report);
            Console.WriteLine(String.Join(Environment.NewLine, report));
            return failures == 0 ? 0 : 1;
        }

        // Every listed game material (assets\material-references.txt): read and written back byte-identical, and the repair
        // changes none of them (the game's own materials are current by definition).
        internal static int RunReal(string output, string game)
        {
            Directory.CreateDirectory(Path.GetFullPath(output));
            var report = new List<string>();
            GamePaks paks = GamePaks.Load(game);
            GameReference reference = GameReference.Load(game, paks.Base, paks.Dlc);
            int files = 0, materials = 0, missing = 0; var bad = new List<string>();
            foreach (string path in MaterialUpdate.Table.Values.SelectMany(l => l).Distinct(StringComparer.Ordinal).OrderBy(p => p, StringComparer.Ordinal))
            {
                byte[] data = reference.ReadGameFile(path) ?? reference.TurnedOffGameFile(path);
                if (data == null) { missing++; continue; }
                files++;
                try
                {
                    Mdf2File f = Mdf2File.Parse(data); materials += f.Materials.Count;
                    if (!f.Write().SequenceEqual(data)) bad.Add("round trip differs: " + path);
                    byte[] copy = (byte[])data.Clone();
                    reference.ModPaths = new[] { path };
                    List<FixResult> fixes = MaterialUpdate.Repair(ref copy, reference, path, reference.ModPaths);
                    if (fixes.Any(x => x.Changed) || !copy.SequenceEqual(data)) bad.Add("the repair changed a game material: " + path + " (" + String.Join("; ", fixes.Select(x => x.Message)) + ")");
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; bad.Add("not read: " + path + ": " + ex.Message); }
            }
            report.Add(files + " game material files (" + materials + " materials) read; " + missing + " listed files not in this game");
            report.AddRange(bad.Take(50));
            report.Add(bad.Count == 0 && files > 0 ? "ALL PASS" : bad.Count + " FAILED");
            File.WriteAllLines(Path.Combine(Path.GetFullPath(output), "material-real-check.txt"), report);
            Console.WriteLine(String.Join(Environment.NewLine, report));
            return bad.Count == 0 && files > 0 ? 0 : 1;
        }

        // ---- fixtures
        private static void HealthWording()
        {
            var r = new OutfitPatchReport();
            r.Patches.Add(new OutfitPatchReport.Patch("material", Material, "older shader layout", 2));
            r.Patches.Add(new OutfitPatchReport.Patch("crc", "natives/stm/product/model/esf/esf032/001/01/x.user.3", "colour signature", 1));
            string installed = MainForm.PatchCounts(r, true), library = MainForm.PatchCounts(r, false);
            Require(installed == "1 file patched by Slotsloader · 1 file fixed by Reinstall", "installed outfit: " + installed);
            Require(library == "2 files to patch", "Mod library: " + library);
            Require(MainForm.ManagerPatch("material") && MainForm.ManagerPatch("swatch") && !MainForm.ManagerPatch("crc"), "ManagerPatch kinds");
        }
        private static void Require(bool condition, string message) { if (!condition) throw new InvalidOperationException(message); }
        private static MdfProperty P(string name, int padding, params float[] values) { return new MdfProperty { Name = name, Values = values, Padding = padding }; }
        private static MdfMaterial M(string name, string shader, MdfProperty[] props, params string[] textures)
        {
            var m = new MdfMaterial { Name = name, Shader = shader, Flags = 0x1234, FlagsB = 7 };
            m.Properties.AddRange(props);
            for (int i = 0; i + 1 < textures.Length; i += 2) m.Textures.Add(new MdfTexture { Type = textures[i], Path = textures[i + 1] });
            return m;
        }
        // The game's layout: BaseColor, Emit_New, Roughness (and a gap of 8 bytes after it). The older one has no Emit_New.
        private static MdfMaterial GameMaterial(string name, float emit, string albedo)
        {
            return M(name, Shader, new[] { P("BaseColor", 0, 1, 1, 1, 1), P("Emit_New", 0, emit), P("Roughness", 8, 0.5f) }, "BaseDielectricMap", albedo, "NormalRoughnessMap", "systems/rendering/NullNormalRoughness.tex");
        }
        private static MdfMaterial OldMaterial(string name, string albedo)
        {
            return M(name, Shader, new[] { P("BaseColor", 0, 0.2f, 0.3f, 0.4f, 1), P("Roughness", 12, 0.7f) }, "BaseDielectricMap", albedo, "NormalRoughnessMap", "systems/rendering/NullNormalRoughness.tex");
        }
        private static byte[] One(MdfMaterial m) { var f = new Mdf2File { Version = 1 }; f.Materials.Add(m); return f.Write(); }

        // A game with three listed materials of the fixture shader (Emit_New 1, 2, 2), the first sharing the mod's albedo.
        private static GameReference Game(Dictionary<string, byte[]> extra = null)
        {
            var files = new Dictionary<string, byte[]>(StringComparer.Ordinal);
            files[GameFiles[0]] = One(GameMaterial("esf_Body00", 1, Albedo));
            files[GameFiles[1]] = One(GameMaterial("other_B", 2, "Product/Model/test/b_ALBD.tex"));
            files[GameFiles[2]] = One(GameMaterial("other_C", 2, "Product/Model/test/c_ALBD.tex"));
            if (extra != null) foreach (var kv in extra) files[kv.Key] = kv.Value;
            MaterialUpdate.TableOverride = new Dictionary<string, List<string>>(StringComparer.Ordinal) { { Shader.ToLowerInvariant(), GameFiles.ToList() } };
            var r = new GameReference();
            r.GameFile = delegate(string p) { byte[] b; return files.TryGetValue(p, out b) ? b : null; };
            r.HasGameFile = delegate(string p) { return files.ContainsKey(p); };
            r.TurnedOffGameFile = delegate(string p) { return null; };
            return r;
        }

        private static void RoundTrip()
        {
            MdfMaterial a = OldMaterial("a", Albedo), b = GameMaterial("b", 3, Albedo);
            b.Properties[0].FrontPadding = 16; b.ShaderLodNum = 4; b.BakeTextureArraySize = 2; b.ShaderType = 5;
            b.ShaderLods = new List<List<uint>> { new List<uint> { 0, 1, 2 }, new List<uint>(), new List<uint> { 0, 1, 2 }, new List<uint>(), new List<uint> { 3 }, new List<uint>(), new List<uint> { 3 }, new List<uint>() };
            b.Buffers.Add(new MdfBuffer { Name = "Buffer0", Path = "Product/Test/buffer.gpbf", PathHash16 = 0xDEADBEEF, PathHash8 = 0x01020304 });
            var f = new Mdf2File { Version = 1, HeaderFlags = 0x55 }; f.Materials.Add(a); f.Materials.Add(b);
            byte[] first = f.Write();
            Mdf2File read = Mdf2File.Parse(first);
            Require(read.Write().SequenceEqual(first), "A written file did not come back byte-identical.");
            MdfMaterial rb = read.Materials[1];
            Require(read.HeaderFlags == 0x55 && read.Materials.Count == 2 && rb.Name == "b" && rb.Shader == Shader && rb.Flags == 0x1234 && rb.FlagsB == 7, "Header or material fields changed.");
            Require(rb.Properties.Select(p => p.Name).SequenceEqual(new[] { "BaseColor", "Emit_New", "Roughness" }) && rb.Properties[0].FrontPadding == 16 && rb.Properties[2].Padding == 8 && rb.Properties[1].Values[0] == 3, "Settings, gaps or values changed.");
            Require(rb.ShaderLodNum == 4 && rb.BakeTextureArraySize == 2 && rb.ShaderType == 5 && rb.ShaderLods.Count == 8 && rb.ShaderLods[4].SequenceEqual(new uint[] { 3 }), "The LOD table changed.");
            Require(rb.Buffers.Count == 1 && rb.Buffers[0].Path == "Product/Test/buffer.gpbf" && rb.Buffers[0].PathHash16 == 0xDEADBEEF, "The buffer list changed.");
            Require(rb.Textures[0].Path == Albedo && rb.Textures[1].Type == "NormalRoughnessMap", "Textures changed.");
            Require(BitConverter.ToUInt64(first, 16 + 84) == BitConverter.ToUInt64(first, 16 + 100 + 84), "A repeated shader path got its own offset.");
            Require(BitConverter.ToUInt32(first, 16 + 8) == Mdf2File.Hash16("a"), "The material name hash is not murmur3 of its UTF-16 name.");
        }

        private static MdfMaterial Repaired(byte[] mod, GameReference game, out List<FixResult> fixes)
        {
            byte[] data = (byte[])mod.Clone();
            fixes = MaterialUpdate.Repair(ref data, game, Material, new[] { Material });
            Require(fixes.Count(x => x.Changed) == 1 && fixes.First(x => x.Changed).Kind == "material", "No material repair reported: " + String.Join("; ", fixes.Select(x => x.Message)));
            Require(MaterialUpdate.Unexpected(mod, data) == null, "The repair's own result failed the guard.");
            return Mdf2File.Parse(data).Materials[0];
        }

        private static void FromSource()
        {
            List<FixResult> fixes;
            MdfMaterial m = Repaired(One(OldMaterial("npc_Body00", Albedo)), Game(), out fixes);
            MdfMaterial g = Mdf2File.Parse(One(GameMaterial("x", 1, Albedo))).Materials[0];
            Require(Mdf2File.Layout(m) == Mdf2File.Layout(g), "The rebuilt layout is not the game's: " + Mdf2File.Layout(m));
            Require(m.Properties[0].Values.SequenceEqual(new[] { 0.2f, 0.3f, 0.4f, 1f }) && m.Properties[2].Values[0] == 0.7f, "The mod's values were not kept.");
            Require(m.Properties[1].Values[0] == 1, "The new setting did not take the source's value (1).");
            Require(m.Name == "npc_Body00" && m.Flags == 0x1234 && m.Textures[0].Path == Albedo, "Name, flags or textures changed.");
            Require(fixes.First(x => x.Changed).Message.Contains("added Emit_New"), "The message does not name the added setting.");
        }

        private static void CommonValue()
        {
            List<FixResult> fixes;
            MdfMaterial m = Repaired(One(OldMaterial("custom", "Product/Model/mod/own_ALBD.tex")), Game(), out fixes);
            Require(m.Properties[1].Values[0] == 2, "The new setting did not take the common value (2), it is " + m.Properties[1].Values[0] + ".");
        }

        private static void LeftAlone()
        {
            GameReference game = Game();
            byte[] current = One(GameMaterial("already", 5, Albedo)), data = current;
            Require(MaterialUpdate.Repair(ref data, game, Material, null).Count == 0 && Object.ReferenceEquals(data, current), "A current material was touched.");
            byte[] old = One(OldMaterial("own", Albedo)); data = old;
            Require(MaterialUpdate.Repair(ref data, game, Material, new[] { Material, "natives/stm/" + Shader + ".250109895" }).Count == 0 && Object.ReferenceEquals(data, old), "A material with the mod's own shader was touched.");
            var unlisted = M("unlisted", "Product/MasterMaterial/Test/Unlisted.mmtr", new[] { P("A", 0, 1) });
            byte[] u = One(unlisted); data = u;
            GameReference withShader = Game(new Dictionary<string, byte[]> { { "natives/stm/product/mastermaterial/test/unlisted.mmtr.250109895", new byte[4] } });
            Require(MaterialUpdate.Repair(ref data, withShader, Material, null).Count == 0 && Object.ReferenceEquals(data, u), "A material of an unlisted shader the game has was touched.");
        }

        private static void GoneShader()
        {
            byte[] old = One(M("gone", "Product/MasterMaterial/Test/Gone.mmtr", new[] { P("A", 0, 1) })), data = old;
            List<FixResult> fixes = MaterialUpdate.Repair(ref data, Game(), Material, null);
            Require(fixes.Count == 1 && fixes[0].Warning && !fixes[0].Changed && Object.ReferenceEquals(data, old), "A shader the game no longer has did not warn and leave the file.");
        }

        private static void Guard()
        {
            byte[] old = One(OldMaterial("g", Albedo));
            MdfMaterial changed = OldMaterial("g", Albedo); changed.Properties[1].Values[0] = 0.9f;
            Require(MaterialUpdate.Unexpected(old, One(changed)) != null, "A changed value passed the guard.");
            changed = OldMaterial("g", Albedo); changed.Textures[0].Path = "Product/Model/other_ALBD.tex";
            Require(MaterialUpdate.Unexpected(old, One(changed)) != null, "A changed texture passed the guard.");
            changed = OldMaterial("g", Albedo); changed.Flags = 1;
            Require(MaterialUpdate.Unexpected(old, One(changed)) != null, "Changed flags passed the guard.");
        }

        private static void ReviewFixes()
        {
            // A listed game file P turned off by another manager (only its turned-off row has it), Emit_New 7 and the mod's
            // albedo; two more listed files with 3. A first material file guesses P and misses it; the second must still
            // find P as the source (7), not fall back to the common value (3).
            const string PFile = "natives/stm/product/model/test/p.mdf2.31", PAlbedo = "Product/Model/test/p_ALBD.tex";
            var files = new Dictionary<string, byte[]>(StringComparer.Ordinal) {
                { GameFiles[1], One(GameMaterial("q", 3, "Product/Model/test/q_ALBD.tex")) }, { GameFiles[2], One(GameMaterial("r", 3, "Product/Model/test/r_ALBD.tex")) } };
            byte[] turnedOff = One(GameMaterial("p", 7, PAlbedo));
            MaterialUpdate.TableOverride = new Dictionary<string, List<string>>(StringComparer.Ordinal) { { Shader.ToLowerInvariant(), new List<string> { PFile, GameFiles[1], GameFiles[2] } } };
            var game = new GameReference();
            game.GameFile = delegate(string p) { byte[] b; return files.TryGetValue(p, out b) ? b : null; };
            game.HasGameFile = delegate(string p) { return files.ContainsKey(p); };
            game.TurnedOffGameFile = delegate(string p) { return p == PFile ? turnedOff : null; };
            byte[] first = One(M("hair", "Product/MasterMaterial/Test/Other.mmtr", new[] { P("A", 0, 1) }, "BaseDielectricMap", PAlbedo));
            MaterialUpdate.Repair(ref first, game, "natives/stm/product/model/esf/esf032/001/02/hair.mdf2.31", null);
            List<FixResult> fixes;
            MdfMaterial m = Repaired(One(OldMaterial("body", PAlbedo)), game, out fixes);
            Require(m.Properties[1].Values[0] == 7, "The turned-off source was hidden by the earlier guess: Emit_New is " + m.Properties[1].Values[0]);

            // A shader the game moved (the same file name in another folder): rebuilt on the game's materials of the new path.
            byte[] moved = One(M("moved", "Product/MasterMaterial/Old/Fixture.mmtr", OldMaterial("x", Albedo).Properties.ToArray(), "BaseDielectricMap", Albedo, "NormalRoughnessMap", "systems/rendering/NullNormalRoughness.tex"));
            byte[] data = (byte[])moved.Clone();
            fixes = MaterialUpdate.Repair(ref data, Game(), Material, null);
            Require(fixes.Any(x => x.Changed) && Mdf2File.Parse(data).Materials[0].Shader == Shader && Mdf2File.Parse(data).Materials[0].Properties.Count == 3, "A moved shader was not rebuilt: " + String.Join("; ", fixes.Select(x => x.Message)));

            // Two texture entries of one slot type: the last path stays, and the guard passes.
            MdfMaterial twice = OldMaterial("twice", Albedo);
            twice.Textures.Insert(0, new MdfTexture { Type = "BaseDielectricMap", Path = "Product/Model/test/first_ALBD.tex" });
            twice.Textures.Add(new MdfTexture { Type = "AlphaMap", Path = "Product/Model/test/extra_ALBD.tex" });   // a slot the shader does not have: the list is rebuilt
            MdfMaterial r = Repaired(One(twice), Game(), out fixes);
            Require(r.Textures.Single(t => t.Type == "BaseDielectricMap").Path == Albedo, "A repeated slot did not keep its last path.");
        }

        private static void InGameOptions(string root)
        {
            string game = Path.Combine(root, "game"), costumes = Path.Combine(game, "reframework", "costume_mods"), mod = Path.Combine(root, "IG Mat");
            Directory.CreateDirectory(costumes); Directory.CreateDirectory(ManagerInstalls.Folder(game));
            Action<string, byte[]> put = delegate(string rel, byte[] bytes) { string f = Safety.Under(mod, rel); Directory.CreateDirectory(Path.GetDirectoryName(f)); File.WriteAllBytes(f, bytes); };
            put("Main Files/modinfo.ini", Encoding.UTF8.GetBytes("name=Main Files\r\n")); put("Main Files/" + Mesh, new byte[] { 1, 2, 3, 4 });
            MdfMaterial red = OldMaterial("esf_Body00", Albedo), blue = OldMaterial("esf_Body00", Albedo);
            red.Properties[0].Values = new[] { 0.9f, 0.1f, 0.1f, 1f }; blue.Properties[0].Values = new[] { 0.1f, 0.1f, 0.9f, 1f };
            put("Red/modinfo.ini", Encoding.UTF8.GetBytes("name=Red\r\n")); put("Red/" + Material, One(red));
            put("Blue/modinfo.ini", Encoding.UTF8.GetBytes("name=Blue\r\n")); put("Blue/" + Material, One(blue));
            GameReference reference = Game();
            Installer.MaterialReference = delegate(string costumeRoot) { return reference; };
            ModPackage package = PackageReader.Load(mod, "");
            CompositionPlan plan = Composer.Plan(package, package.Components.Where(x => !x.IsDummy).Select(x => x.Id));
            Require(InGameChoices.Of(plan).Any, "The fixture has no in-game choice: " + (InGameChoices.Of(plan).Why ?? ""));
            InstallResult result = Installer.Install(plan, costumes, "Ingrid", "IG Mat", "", false);
            Func<byte[], MdfMaterial> read = delegate(byte[] b) { return Mdf2File.Parse(b).Materials[0]; };
            MdfMaterial worn = read(File.ReadAllBytes(Safety.Under(result.Folder, Material)));
            string last = plan.Layers.Last(x => x.Name == "Red" || x.Name == "Blue").Name;
            Require(worn.Properties.Count == 3, "The worn option (" + last + ", the last) is not rebuilt in the outfit: " + worn.Properties.Count + " settings; install: " + result.Message);
            Require(last == "Blue" ? worn.Properties[0].Values[2] == 0.9f : worn.Properties[0].Values[0] == 0.9f, "The worn option did not keep its own values.");
            Require(ManagerParts.Apply(game, true), "The parts list was not written.");
            ManagerPartsChecks.Entry e = ManagerPartsChecks.Loader(game).Single();
            Func<string, MdfMaterial> part = delegate(string name)
            {
                string dir = e.Parts.Single(x => x.Name == name).Dir;
                return read(File.ReadAllBytes(Path.Combine(ManagerInstalls.Folder(game), dir.Replace('/', '\\'), Material.Replace('/', '\\'))));
            };
            MdfMaterial r = part("Red"), b2 = part("Blue");
            Require(r.Properties.Count == 3 && r.Properties[0].Values[0] == 0.9f && r.Properties[1].Values[0] == 1, "The Red option's material in manager_parts is not rebuilt with its own values.");
            Require(b2.Properties.Count == 3 && b2.Properties[0].Values[2] == 0.9f, "The Blue option's material in manager_parts is not rebuilt with its own values.");
            Require(!ManagerParts.Apply(game, true), "A second sync wrote something.");
        }

        private static void InstallFlow(string root)
        {
            string mod = Path.Combine(root, "mod"), costumes = Path.Combine(root, "game", "reframework", "costume_mods");
            Directory.CreateDirectory(costumes);
            Action<string, byte[]> put = delegate(string rel, byte[] bytes) { string f = Safety.Under(mod, rel); Directory.CreateDirectory(Path.GetDirectoryName(f)); File.WriteAllBytes(f, bytes); };
            put("modinfo.ini", Encoding.UTF8.GetBytes("name=Old material fixture\n"));
            put(Mesh, new byte[] { 1, 2, 3, 4 });
            byte[] old = One(OldMaterial("esf_Body00", Albedo));
            put(Material, old);
            GameReference game = Game();
            Installer.MaterialReference = delegate(string costumeRoot) { return game; };
            ModPackage package = PackageReader.Load(mod, "");
            CompositionPlan plan = Composer.Plan(package, Composer.DefaultSelection(package));
            Require(plan.CanInstall, "The fixture mod does not compose: " + String.Join(" | ", plan.Errors));
            InstallResult result = Installer.Install(plan, costumes, "Ingrid", "Old material", "", false);
            Require(result.MaterialFixes == 1 && result.Message.Contains("outdated materials updated"), "The install did not count the material repair: " + result.Message);
            string installed = Safety.Under(result.Folder, Material);
            Require(!File.ReadAllBytes(installed).SequenceEqual(old) && Mdf2File.Parse(File.ReadAllBytes(installed)).Materials[0].Properties.Count == 3, "The installed material is not the rebuilt one.");
            Require(File.ReadAllBytes(Path.Combine(mod, Material.Replace('/', Path.DirectorySeparatorChar))).SequenceEqual(old), "The source mod was changed.");
            InstallManifest manifest = Json.Read<InstallManifest>(Path.Combine(result.Folder, ".slots-installer.json"));
            Require(manifest.RebuiltMaterials != null && manifest.RebuiltMaterials.ContainsKey(Material) && manifest.RebuiltMaterials[Material] == manifest.Sha256[Material], "The manifest does not record the rebuilt material.");
            InstalledOutfit row = Installer.ListInstalled(costumes).Single(o => o.Name == "Old material");
            OutfitPatchReport health = Installer.CheckInstalledHealth(row, costumes);
            Require(health.Applied.Any(a => a.StartsWith(Material) && a.Contains("material layout")), "The health check does not list the rebuilt material: " + String.Join(" | ", health.Applied));
            Require(!health.Errors.Any(e => e.Contains("Changed")), "The rebuilt material counts as changed: " + String.Join(" | ", health.Errors));
        }
    }
}
