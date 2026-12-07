using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;

namespace SlotsInstaller
{
    // 7 Dec 2026 (the user: Bosch Over Luke, a 2023 mod, showed red skin and glossy black cloth): outdated material files.
    // A material (.mdf2.31) names a master shader and stores that shader's settings at fixed offsets; the game reads them
    // by position. When Capcom adds, removes or moves a setting (2024: Emit_BaseEmissiveRate in the character shaders),
    // every material saved before reads shifted and shows wrong colours. The repair rebuilds such a material on the layout
    // the game's own materials of that shader use now, keeping every value the mod set (by name). A setting the shader
    // gained gets the value of the game material the mod was copied from (it shares at least half the mod's textures),
    // else the value most game materials of that shader use. Texture slots follow the same way; the shader LOD table and
    // GPU buffer list follow the game material (one fixed table per shader in the game).
    //
    // Game materials: assets\material-references.txt lists, per shader, up to 8 game material files that use it (written
    // from the whole game by the workspace's material tool). They are read live from the game, so a later layout change is
    // picked up without a new list. The source of a mod's material is looked for next to the game textures it uses
    // (<folder>/<name prefix>(_v00).mdf2.31) and at the mod's own path. Checked on 27 outdated mods of a 669-mod library and
    // the Bosch mods: byte-identical to the workspace tool, which reads every material of the game.
    //
    // Regression guard: a rebuilt file is compared with the mod's: material names, flags, every value and texture path the
    // mod set must come out unchanged; only settings or texture slots the shader gained or lost, the LOD table and buffer
    // list may differ. Otherwise the file is left as it is. A material whose shader the mod ships is left as it is.
    internal static class MaterialUpdate
    {
        internal const string Suffix = ".mdf2.31";
        internal static bool IsMaterial(string path) { return path != null && path.EndsWith(Suffix, StringComparison.OrdinalIgnoreCase) && path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase); }

        // ---- the shipped list: shader -> game material files (full natives paths, lower case)
        private static Dictionary<string, List<string>> table;
        internal static Dictionary<string, List<string>> Table
        {
            get
            {
                if (table != null) return table;
                var t = new Dictionary<string, List<string>>(StringComparer.Ordinal);
                try
                {
                    using (Stream s = Assembly.GetExecutingAssembly().GetManifestResourceStream("SlotsInstaller.MaterialReferences.txt"))
                    using (var r = new StreamReader(s, Encoding.UTF8))
                    {
                        string line;
                        while ((line = r.ReadLine()) != null)
                        {
                            if (line.Length == 0 || line[0] == '#') continue;
                            string[] f = line.Split('\t');
                            t[f[0]] = f.Skip(1).Select(p => "natives/stm/" + p + Suffix).ToList();
                        }
                    }
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
                return table = t;
            }
        }
        internal static Dictionary<string, List<string>> TableOverride { set { table = value; } }   // tests

        private sealed class Row { internal string File; internal MdfMaterial Material; }
        private sealed class Current
        {
            internal string Layout;
            internal Dictionary<string, float[]> Common = new Dictionary<string, float[]>(StringComparer.Ordinal);
            internal Dictionary<string, string> CommonTexture = new Dictionary<string, string>(StringComparer.Ordinal);
        }

        // The game's material file at a natives path, parsed (cached per game reference); null when absent or unreadable.
        private static Mdf2File Game(GameReference reference, string path)
        {
            Mdf2File parsed;
            lock (reference.Materials) if (reference.Materials.TryGetValue(path, out parsed)) return parsed;
            byte[] data = reference.ReadGameFile(path);
            if (data == null && reference.TurnedOffGameFile != null)
                try { data = reference.TurnedOffGameFile(path); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            parsed = null;
            if (data != null) try { parsed = Mdf2File.Parse(data); } catch (InvalidDataException) { parsed = null; } catch (ArgumentException) { parsed = null; }
            lock (reference.Materials) reference.Materials[path] = parsed;
            return parsed;
        }
        private static Mdf2File Guess(GameReference reference, string path)
        {
            // A guessed path is only read when the game has it as is (an unknown path is never matched to a turned-off row).
            // Its own cache key: a listed read of the same path may come from a turned-off row, a guess never does.
            Mdf2File parsed; string key = "?" + path;
            lock (reference.Materials) if (reference.Materials.TryGetValue(key, out parsed)) return parsed;
            byte[] data = reference.ReadGameFile(path);
            parsed = null;
            if (data != null) try { parsed = Mdf2File.Parse(data); } catch (InvalidDataException) { } catch (ArgumentException) { }
            lock (reference.Materials) reference.Materials[key] = parsed;
            return parsed;
        }

        private static List<Row> Rows(GameReference reference, IEnumerable<string> files, Func<GameReference, string, Mdf2File> read)
        {
            var rows = new List<Row>();
            foreach (string f in files.Distinct(StringComparer.Ordinal).OrderBy(x => x, StringComparer.Ordinal))
            {
                Mdf2File m = read(reference, f);
                if (m != null) foreach (MdfMaterial mat in m.Materials) rows.Add(new Row { File = f, Material = mat });
            }
            return rows;
        }

        private static string ValueKey(float[] v) { return String.Join(",", v.Select(x => Math.Round((double)x, 6).ToString("R", CultureInfo.InvariantCulture))); }

        // The current layout of each shader among the listed game materials: most fighter (esf) materials, then most
        // settings, then most materials; the common value of each setting and texture slot of that layout.
        private static Dictionary<string, Current> Layouts(List<Row> rows)
        {
            var order = new List<string>(); var count = new Dictionary<string, int>(); var esf = new Dictionary<string, int>(); var props = new Dictionary<string, int>();
            foreach (Row r in rows)
            {
                string key = r.Material.Shader.ToLowerInvariant() + "\n" + Mdf2File.Layout(r.Material);
                if (!count.ContainsKey(key)) { order.Add(key); count[key] = 0; esf[key] = 0; props[key] = r.Material.Properties.Count; }
                count[key]++;
                if (r.File.Contains("/model/esf/")) esf[key]++;
            }
            var best = new Dictionary<string, string>(StringComparer.Ordinal);
            foreach (string key in order)
            {
                string shader = key.Substring(0, key.IndexOf('\n')); string have;
                if (!best.TryGetValue(shader, out have)) { best[shader] = key; continue; }
                int c = esf[key].CompareTo(esf[have]); if (c == 0) c = props[key].CompareTo(props[have]); if (c == 0) c = count[key].CompareTo(count[have]);
                if (c > 0) best[shader] = key;
            }
            var result = new Dictionary<string, Current>(StringComparer.Ordinal);
            foreach (var kv in best)
            {
                var cur = new Current { Layout = kv.Value.Substring(kv.Value.IndexOf('\n') + 1) };
                var values = new Dictionary<string, List<KeyValuePair<string, float[]>>>(StringComparer.Ordinal);
                var textures = new Dictionary<string, List<string>>(StringComparer.Ordinal);
                foreach (Row r in rows.Where(r => r.Material.Shader.ToLowerInvariant() + "\n" + Mdf2File.Layout(r.Material) == kv.Value))
                {
                    foreach (MdfProperty p in r.Material.Properties)
                    {
                        List<KeyValuePair<string, float[]>> list; if (!values.TryGetValue(p.Name, out list)) values[p.Name] = list = new List<KeyValuePair<string, float[]>>();
                        list.Add(new KeyValuePair<string, float[]>(ValueKey(p.Values), p.Values.Select(x => (float)Math.Round((double)x, 6)).ToArray()));
                    }
                    foreach (MdfTexture t in r.Material.Textures)
                    {
                        List<string> list; if (!textures.TryGetValue(t.Type, out list)) textures[t.Type] = list = new List<string>();
                        list.Add(t.Path);
                    }
                }
                // The most frequent; on a tie the first seen (as Python's Counter.most_common).
                foreach (var v in values) cur.Common[v.Key] = v.Value.GroupBy(x => x.Key).OrderByDescending(g => g.Count()).First().First().Value;
                foreach (var t in textures) cur.CommonTexture[t.Key] = t.Value.GroupBy(x => x, StringComparer.Ordinal).OrderByDescending(g => g.Count()).First().Key;
                result[kv.Key] = cur;
            }
            return result;
        }

        private static bool IsNull(string path) { string p = path.ToLowerInvariant(); return p.Contains("/null") || p.StartsWith("systems/rendering/"); }

        // Material files next to the game textures a material uses: <folder>/<first 1..6 name parts>(_v00).mdf2.31.
        private static IEnumerable<string> Guesses(IEnumerable<string> textures)
        {
            var seen = new HashSet<string>(StringComparer.Ordinal);
            foreach (string raw in textures)
            {
                string t = raw.Replace('\\', '/').ToLowerInvariant();
                int slash = t.LastIndexOf('/'); if (slash < 0) continue;
                string dir = t.Substring(0, slash), name = t.Substring(slash + 1);
                if (name.EndsWith(".tex")) name = name.Substring(0, name.Length - 4);
                string[] tokens = name.Split('_');
                for (int k = 1; k <= Math.Min(tokens.Length, 6); k++)
                {
                    string stem = String.Join("_", tokens.Take(k));
                    foreach (string suf in new[] { "", "_v00" })
                    {
                        string p = "natives/stm/" + dir + "/" + stem + suf + Suffix;
                        if (seen.Add(p)) yield return p;
                    }
                }
            }
        }

        // The repair of one material file. `path` is its natives path; `modPaths` the mod's other natives paths (or null).
        internal static List<FixResult> Repair(ref byte[] data, GameReference reference, string path, ICollection<string> modPaths)
        {
            var results = new List<FixResult>();
            if (reference == null || reference.GameFile == null || data == null) return results;
            Mdf2File mod;
            try { mod = Mdf2File.Parse(data); }
            catch (InvalidDataException ex) { Program.LogLine(path + ": material file not read (" + ex.Message + ")"); return results; }
            catch (ArgumentException ex) { Program.LogLine(path + ": material file not read (" + ex.Message + ")"); return results; }
            Dictionary<string, List<string>> list = Table;
            var shaders = mod.Materials.Select(m => m.Shader.ToLowerInvariant()).Distinct().ToList();
            var tableFiles = shaders.SelectMany(s => { List<string> l; return list.TryGetValue(s, out l) ? l : new List<string>(); }).ToList();
            List<Row> tableRows = Rows(reference, tableFiles, Game);
            Dictionary<string, Current> current = Layouts(tableRows);
            string own = ModFixes.NormalizeNativePath(path);
            // Candidates: the listed game materials, the guesses next to the textures and the game file at the mod's path,
            // each file once, in path order (materials in file order). Only listed files may come from a turned-off row.
            var listed = new HashSet<string>(tableFiles, StringComparer.Ordinal);
            var candidateFiles = tableFiles.Concat(Guesses(mod.Materials.SelectMany(m => m.Textures.Select(t => t.Path)).Where(p => p.Length > 0))).Concat(new[] { own });
            List<Row> candidates = Rows(reference, candidateFiles, delegate(GameReference r, string f) { return listed.Contains(f) ? Game(r, f) : Guess(r, f); });
            var shipped = new HashSet<string>((modPaths ?? new string[0]).Select(p => StripVersion(ModFixes.NormalizeNativePath(p))), StringComparer.Ordinal);
            int rebuilt = 0; var added = new SortedSet<string>(StringComparer.Ordinal); var removed = new SortedSet<string>(StringComparer.Ordinal);
            foreach (MdfMaterial mat in mod.Materials)
            {
                string shader = mat.Shader.ToLowerInvariant();
                if (shipped.Contains("natives/stm/" + shader)) continue;   // the mod's own shader: its layout is the mod's
                bool moved = false;
                if (!current.ContainsKey(shader))
                {
                    if (ShaderInGame(reference, shader)) continue;   // a shader no listed game material uses: left as it is
                    string name = shader.Substring(shader.LastIndexOf('/') + 1);
                    var same = list.Keys.Where(k => k.Substring(k.LastIndexOf('/') + 1) == name).ToList();
                    if (same.Count != 1 || !current.ContainsKey(same[0]) && !LoadOne(reference, same[0], current, candidates))
                    {
                        results.Add(new FixResult { Kind = "material-stale", Warning = true, Message = "Material '" + mat.Name + "' uses a shader the game no longer has (" + mat.Shader + "); left as it is" });
                        continue;
                    }
                    shader = same[0]; moved = true;
                }
                Current cur = current[shader];
                if (!moved && Mdf2File.Layout(mat) == cur.Layout) continue;
                // The game material to rebuild on: most shared textures (a copy's source shares them), then the same name.
                var modTex = new HashSet<string>(mat.Textures.Select(t => t.Path.ToLowerInvariant()).Where(t => !IsNull(t)), StringComparer.Ordinal);
                Row best = null; int bestShared = -1, bestName = -1;
                foreach (Row r in candidates)
                {
                    if (r.Material.Shader.ToLowerInvariant() != shader || Mdf2File.Layout(r.Material) != cur.Layout) continue;
                    int shared = r.Material.Textures.Select(t => t.Path.ToLowerInvariant()).Where(t => !IsNull(t)).Distinct().Count(modTex.Contains);
                    int sameName = r.Material.Name == mat.Name ? 1 : 0;
                    if (shared > bestShared || (shared == bestShared && sameName > bestName)) { best = r; bestShared = shared; bestName = sameName; }
                }
                if (best == null) { results.Add(new FixResult { Kind = "material-stale", Warning = true, Message = "Material '" + mat.Name + "' uses an older layout of " + mat.Shader + ", but no game material of it could be read; left as it is" }); continue; }
                MdfMaterial game = best.Material;
                bool source = modTex.Count > 0 && bestShared * 2 >= modTex.Count;
                var mine = mat.Properties.GroupBy(p => p.Name, StringComparer.Ordinal).ToDictionary(g => g.Key, g => g.Last(), StringComparer.Ordinal);   // a repeated name: the last (as file_re_mdf)
                var props = new List<MdfProperty>();
                for (int i = 0; i < game.Properties.Count; i++)
                {
                    MdfProperty g = game.Properties[i]; MdfProperty had;
                    var p = new MdfProperty { Name = g.Name, Flag = g.Flag, Padding = g.Padding, FrontPadding = i == 0 ? g.FrontPadding : 0 };
                    if (mine.TryGetValue(g.Name, out had) && had.Values.Length == g.Values.Length) p.Values = (float[])had.Values.Clone();
                    else
                    {
                        float[] common;
                        p.Values = source || !cur.Common.TryGetValue(g.Name, out common) ? (float[])g.Values.Clone() : (float[])common.Clone();
                        if (had == null) added.Add(g.Name);
                    }
                    props.Add(p);
                }
                foreach (string n in mine.Keys) if (!game.Properties.Any(p => p.Name == n)) removed.Add(n);
                mat.Properties = props;
                mat.Shader = game.Shader;
                mat.ShaderLodNum = game.ShaderLodNum; mat.BakeTextureArraySize = game.BakeTextureArraySize; mat.ShaderType = game.ShaderType;
                mat.ShaderLods = game.ShaderLods == null ? null : game.ShaderLods.Select(l => new List<uint>(l)).ToList();
                if (!mat.Buffers.Select(x => x.Name + "\n" + x.Path).SequenceEqual(game.Buffers.Select(x => x.Name + "\n" + x.Path)))
                    mat.Buffers = game.Buffers.Select(x => new MdfBuffer { Name = x.Name, Path = x.Path, PathHash16 = x.PathHash16, PathHash8 = x.PathHash8 }).ToList();
                if (!mat.Textures.Select(t => t.Type).SequenceEqual(game.Textures.Select(t => t.Type)))
                {
                    var have = mat.Textures.GroupBy(t => t.Type).ToDictionary(g => g.Key, g => g.Last().Path);   // a repeated slot: the last (as file_re_mdf)
                    mat.Textures = game.Textures.Select(t =>
                    {
                        string p, common;
                        if (have.TryGetValue(t.Type, out p)) return new MdfTexture { Type = t.Type, Path = p };
                        return new MdfTexture { Type = t.Type, Path = source || !cur.CommonTexture.TryGetValue(t.Type, out common) ? t.Path : common };
                    }).ToList();
                }
                rebuilt++;
            }
            if (rebuilt == 0) return results;
            byte[] repaired;
            try { repaired = mod.Write(); }
            catch (InvalidDataException ex) { results.Add(new FixResult { Kind = "material-stale", Warning = true, Message = "Outdated material file left as it is (" + ex.Message + ")" }); return results; }
            string unexpected = Unexpected(data, repaired);
            if (unexpected != null)
            {
                Program.LogLine(path + ": material repair refused: " + unexpected);
                results.Add(new FixResult { Kind = "material-stale", Warning = true, Message = "Outdated material file left as it is (the repair would have changed " + unexpected + ")" });
                return results;
            }
            data = repaired;
            results.Add(new FixResult
            {
                Kind = "material", Count = rebuilt, Changed = true,
                Message = "Outdated material file updated for the current game (" + ReplacePlanner.N(rebuilt, "material") + " moved to the current shader layout, the mod's settings kept" +
                    (added.Count > 0 ? "; added " + String.Join(", ", added) : "") + (removed.Count > 0 ? "; removed " + String.Join(", ", removed) : "") + ")"
            });
            return results;
        }

        private static string StripVersion(string p) { int dot = p.LastIndexOf('.'); return dot > 0 && p.Substring(dot + 1).All(Char.IsDigit) ? p.Substring(0, dot) : p; }

        private static bool ShaderInGame(GameReference reference, string shader)
        {
            string kind = shader.EndsWith(".mmtrs") ? "mmtrs" : "mmtr", version;
            if (!reference.Suffixes.TryGetValue(kind, out version)) version = kind == "mmtr" ? "250109895" : null;
            return version != null && reference.HasGameFile != null && reference.HasGameFile("natives/stm/" + shader + "." + version);
        }
        // A moved shader's listed game materials: its current layout, and its rows among the candidates (in path order).
        private static bool LoadOne(GameReference reference, string shader, Dictionary<string, Current> current, List<Row> candidates)
        {
            List<string> files; if (!Table.TryGetValue(shader, out files)) return false;
            List<Row> rows = Rows(reference, files, Game);
            foreach (var kv in Layouts(rows)) current[kv.Key] = kv.Value;
            var have = new HashSet<string>(candidates.Select(x => x.File), StringComparer.Ordinal);
            var sorted = candidates.Concat(rows.Where(x => !have.Contains(x.File))).OrderBy(x => x.File, StringComparer.Ordinal).ToList();
            candidates.Clear(); candidates.AddRange(sorted);
            return current.ContainsKey(shader);
        }

        // Null when the rebuilt file keeps everything the mod set; else what changed.
        internal static string Unexpected(byte[] before, byte[] after)
        {
            Mdf2File a, b;
            try { a = Mdf2File.Parse(before); b = Mdf2File.Parse(after); }
            catch (InvalidDataException) { return "a file that no longer reads"; }
            if (!a.Materials.Select(m => m.Name).SequenceEqual(b.Materials.Select(m => m.Name))) return "the material list";
            for (int i = 0; i < a.Materials.Count; i++)
            {
                MdfMaterial x = a.Materials[i], y = b.Materials[i];
                if (x.Flags != y.Flags || x.FlagsB != y.FlagsB) return "the flags of '" + x.Name + "'";
                // Per name and per slot type the last entry (a repeated one, as file_re_mdf and the workspace tool read them).
                var after_ = y.Properties.GroupBy(p => p.Name).ToDictionary(g => g.Key, g => g.Last());
                foreach (MdfProperty p in x.Properties.GroupBy(p => p.Name).Select(g => g.Last()))
                {
                    MdfProperty q;
                    if (after_.TryGetValue(p.Name, out q) && q.Values.Length == p.Values.Length && !q.Values.SequenceEqual(p.Values)) return "the value of " + p.Name + " in '" + x.Name + "'";
                }
                var tex = y.Textures.GroupBy(t => t.Type).ToDictionary(g => g.Key, g => g.Last().Path);
                foreach (var t in x.Textures.GroupBy(t => t.Type).ToDictionary(g => g.Key, g => g.Last().Path))
                {
                    string q;
                    if (tex.TryGetValue(t.Key, out q) && q != t.Value) return "the " + t.Key + " texture of '" + x.Name + "'";
                }
            }
            return null;
        }
    }
}
