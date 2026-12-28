using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Text;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 28 Dec 2026 (the study of 819 mods): "The mod has no body material" was shown for 183 mods and wrong for 177, whose model
    // is made for the game's own material file, while "Cow girl Cammy C2" (default ticks without its body) got "Ready to install".
    // Now the files say it: a model names the materials it needs, its material file (X.mesh, X_v00.mdf2) the ones it has. The
    // side the mod does not bring is read from the game as it is, so an addon over its installed main mod fits. The other way
    // round (materials the model does not use) is no fault to judge from files. A note, never a refusal.
    internal static class FitCheck
    {
        internal const string Marker = "Parts don't fit together", TextureMarker = "Textures missing";
        private const int Largest = 128 * 1024 * 1024;
        private static readonly Regex Part = new Regex(@"^(natives/stm/product/model/esf/esf\d{3}/\d{3}/(\d{2})/[^/]+?)(?:\.mesh|(?:_v\d+)?\.mdf2)\.\d+$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        // The material names of a model or a material file; of a material file also the textures each one uses
        internal sealed class Names { internal Dictionary<string, List<string>> Of = new Dictionary<string, List<string>>(StringComparer.Ordinal); }
        // What each file of an open mod names, read once (the review runs again at every tick).
        private static readonly ConditionalWeakTable<ModPackage, Dictionary<string, Names>> read = new ConditionalWeakTable<ModPackage, Dictionary<string, Names>>();

        // The notes for this selection; empty when all fits, or when a file can't be read. Replace original gives state (whose file is
        // in the game) and replaced (the records this install takes the place of: their files count as gone).
        internal static List<string> Notes(CompositionPlan plan, string sevenZip, string gameRoot, ReplaceState state = null, IEnumerable<ReplaceMod> replaced = null)
        {
            return plan == null || plan.Package == null || !plan.CanInstall ? new List<string>() : Safely(delegate { return Judge(plan, sevenZip, gameRoot, state, replaced); });
        }
        private static List<string> Judge(CompositionPlan plan, string sevenZip, string gameRoot, ReplaceState state, IEnumerable<ReplaceMod> replaced)
        {
            var notes = new List<string>();
            Dictionary<string, NativeAsset> mod = ByPath(plan.Files.Values.Select(f => f.Asset));
            List<string> stems = mod.Keys.Select(p => Part.Match(p)).Where(m => m.Success).Select(m => m.Groups[1].Value).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
            if (stems.Count == 0) return notes;
            GameReference tables = GameReference.Tables(gameRoot);
            Func<string, string> model = stem => stem + ".mesh." + tables.Suffixes["mesh"];
            Func<string, string[]> materials = stem => new[] { stem + "_v00.mdf2." + tables.Suffixes["mdf2"], stem + ".mdf2." + tables.Suffixes["mdf2"] };
            using (var files = new Files(plan.Package, sevenZip, gameRoot, !plan.ReplaceMode, replaced))
            {
                files.Read(stems.SelectMany(s => materials(s).Concat(new[] { model(s) })).Where(mod.ContainsKey).Select(p => mod[p]));
                var unfit = new Dictionary<string, List<string>>(); var used = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                var left = plan.Package.Components.Where(c => !c.IsDummy && c.HasFiles(plan.ReplaceMode) && !plan.Layers.Contains(c)).ToList();
                foreach (string stem in stems)
                {
                    string mesh = model(stem), file = materials(stem).FirstOrDefault(mod.ContainsKey);
                    if (file == null && !mod.ContainsKey(mesh)) continue;
                    if (plan.MaterialModels.Contains(mesh)) continue;   // the note about the left-out group says it already
                    Names needs = files.Get(mod, mesh), has = file != null ? files.Get(mod, file) : materials(stem).Select(p => files.Get(mod, p)).FirstOrDefault(n => n != null);
                    if (needs == null || has == null) continue;   // not readable: nothing is said
                    if (file != null) used.UnionWith(needs.Of.Keys.Where(has.Of.ContainsKey).SelectMany(n => has.Of[n]));
                    if (Fits(needs, has)) continue;
                    var fitting = new List<string>();
                    foreach (ModComponent option in left)
                    {
                        Dictionary<string, NativeAsset> own = ByPath(plan.ReplaceMode ? option.Assets.Concat(option.RootAssets) : option.Assets);
                        string brings = materials(stem).FirstOrDefault(own.ContainsKey);
                        if (brings == null && !own.ContainsKey(mesh)) continue;
                        files.Read(new[] { brings, mesh }.Where(p => p != null && own.ContainsKey(p)).Select(p => own[p]));
                        if (Fits(own.ContainsKey(mesh) ? files.Get(own, mesh) : needs, brings != null ? files.Get(own, brings) : has)) fitting.Add(option.Name);
                    }
                    bool both = file != null && mod.ContainsKey(mesh); string installed = both ? null : files.InstalledOver(file != null ? new[] { mesh } : materials(stem));
                    // Over an installed mod that has the other half, while the game's own half fits
                    Names stock = installed == null ? null : file != null ? files.Own(mesh) : materials(stem).Select(files.Own).FirstOrDefault(n => n != null);
                    DeployedFile placed = stock == null || state == null ? null : state.Deployment(installed); ReplaceMod owner = placed == null ? null : state.Find(placed.Owner);
                    bool withOwn = stock != null && (file != null ? Fits(stock, has) : Fits(needs, stock));
                    string advice = withOwn ? (owner == null ? "Another installed mod has the other part of this outfit: uninstall it first." : String.Format("The installed mod '{0}' has the other part of this outfit: uninstall it first.", owner.Name))
                        : fitting.Count > 0 ? String.Format("These options have the files that fit: {0}.", Few(fitting.Distinct().Select(n => "'" + n + "'").ToList()))
                        : both ? "Both files are the mod's own, so this may be a fault in the mod." : "It may be an addon that needs its main mod.";
                    List<string> parts; if (!unfit.TryGetValue(advice, out parts)) unfit[advice] = parts = new List<string>();
                    string part = Lang.T(OutfitParts.Label(OutfitParts.Of(mesh))) + " (" + stem.Substring(stem.LastIndexOf('/') + 1) + ")"; if (!parts.Contains(part)) parts.Add(part);
                }
                foreach (var note in unfit) notes.Add(String.Format("Parts don't fit together: {0}. The model needs materials that its material file doesn't have, so it may look wrong or be missing in the game.", Few(note.Value)) + " " + note.Key);
                // Textures nobody has. A current Slotsloader fills them in for an extra outfit (FillsMark); Replace original points the links into
                // a pack's folder at the game's own (TextureLinks), so only the rest is missing there.
                var brought = new HashSet<string>(mod.Keys.Select(TextureLinks.Bare), StringComparer.OrdinalIgnoreCase);
                List<string> missing = used.Where(t => !brought.Contains(TextureLinks.Key(t))).ToList();
                if (missing.Count > 0 && !plan.ReplaceMode && OutfitEffects.LoaderHas(gameRoot, OutfitEffects.FillsMark) == true) missing.Clear();
                if (missing.Count > 0) missing = files.NotInGame(missing, plan.ReplaceMode);
                if (missing.Count > 0)
                {
                    string names = Few(missing.Select(t => t.Substring(t.LastIndexOfAny(new[] { '/', '\\' }) + 1)).Distinct(StringComparer.OrdinalIgnoreCase).ToList());
                    List<string> bring = left.Where(c => { var own = new HashSet<string>(c.Assets.Select(a => TextureLinks.Bare(a.DestinationPath)), StringComparer.OrdinalIgnoreCase); return missing.All(t => own.Contains(TextureLinks.Key(t))); }).Select(c => c.Name).Distinct().ToList();
                    notes.Add(String.Format("Textures missing: neither the mod's selection nor the game has {0}. Parts of the outfit may look wrong in the game.", names)
                        + " " + (bring.Count > 0 ? String.Format("These options have them: {0}.", Few(bring.Select(n => "'" + n + "'").ToList()))
                            : plan.ReplaceMode ? "It may be an addon that needs its main mod." : "The current Slotsloader fills them in: install or update it."));
                }
            }
            return notes;
        }
        // A note is never a reason an install or a check fails: only a cancel goes on (review: 7-Zip blocked by Windows is a
        // Win32Exception, which stopped the install).
        internal static List<string> Safely(Func<List<string>> work)
        {
            try { return work(); }
            catch (Exception ex)
            {
                if (ex is OutOfMemoryException || ex is OperationCanceledException) throw;
                Program.LogLine("Fit of the parts not checked (" + ex.GetType().Name + ": " + ex.Message + ").");
                return new List<string>();
            }
        }
        private static bool Fits(Names needs, Names has) { return needs != null && has != null && needs.Of.Keys.All(has.Of.ContainsKey); }
        private static string Few(List<string> names) { return String.Join(", ", names.Take(3)) + (names.Count > 3 ? " +" + (names.Count - 3) : ""); }
        private static Dictionary<string, NativeAsset> ByPath(IEnumerable<NativeAsset> assets)
        {
            var found = new Dictionary<string, NativeAsset>(StringComparer.OrdinalIgnoreCase);
            foreach (NativeAsset a in assets) found[ModFixes.NormalizeNativePath(a.DestinationPath)] = a;
            return found;
        }
        // For one line of the window; the Report has the notes
        internal static string SeeReport(List<string> notes) { return notes.Count == 0 ? "" : notes[0].StartsWith(Marker, StringComparison.Ordinal) ? "Parts don't fit together · see Report" : "Textures missing · see Report"; }
        internal static bool IsNote(string text) { return text.StartsWith(Marker, StringComparison.Ordinal) || text.StartsWith(TextureMarker, StringComparison.Ordinal); }

        // The mod's files (names kept per mod) and the game's
        private sealed class Files : IDisposable
        {
            private readonly ModPackage package; private readonly string sevenZip, gameRoot; private readonly bool extra; private readonly HashSet<string> replaced;
            private readonly Dictionary<string, Names> known, game = new Dictionary<string, Names>(StringComparer.OrdinalIgnoreCase);
            private SourceReader reader; private GamePaks paks; private bool noGame;
            internal Files(ModPackage package, string sevenZip, string gameRoot, bool extra, IEnumerable<ReplaceMod> replaced)
            {
                this.package = package; this.sevenZip = sevenZip; this.gameRoot = gameRoot; this.extra = extra; known = read.GetOrCreateValue(package);
                this.replaced = new HashSet<string>((replaced ?? new ReplaceMod[0]).SelectMany(m => m.Files).Select(f => ModFixes.NormalizeNativePath(f.Path)), StringComparer.OrdinalIgnoreCase);
            }
            internal void Read(IEnumerable<NativeAsset> assets)
            {
                lock (known)
                {
                    List<NativeAsset> unread = assets.Where(a => a.Size <= Largest && !known.ContainsKey(a.EntryPath)).ToList();
                    if (unread.Count == 0) return;
                    if (reader == null) reader = new SourceReader(package.SourcePath, sevenZip, package.PreviewEntries, package.PreviewSourceStamp);
                    if (reader.UsesSevenZip && unread.Sum(a => a.Size) > 64L * 1024 * 1024) return;   // a RAR or 7Z would be unpacked once per file: not for a note
                    if (reader.UsesSevenZip) foreach (var file in MaterialCheck.ReadAll(reader, unread.Select(a => a.EntryPath), Largest)) known[file.Key] = Parse(file.Value);
                    else foreach (NativeAsset a in unread) known[a.EntryPath] = Parse(reader.ReadBytes(a.EntryPath, Largest));
                }
            }
            internal Names Get(Dictionary<string, NativeAsset> mod, string path)
            {
                NativeAsset asset; Names names;
                if (mod.TryGetValue(path, out asset)) { lock (known) return known.TryGetValue(asset.EntryPath, out names) ? names : null; }
                if (!game.TryGetValue(path, out names)) game[path] = names = Parse(FromGame(path));
                return names;
            }
            private bool Game()
            {
                if (paks == null && !noGame)
                {
                    if (String.IsNullOrWhiteSpace(gameRoot) || !File.Exists(Path.Combine(gameRoot, "re_chunk_000.pak"))) noGame = true;
                    else { paks = GamePaks.Load(gameRoot); noGame = paks.Base == null; }
                }
                return !noGame;
            }
            // What the outfit gets at a path the mod has no file for. Replace original: an installed mod's file in the game folder first.
            // An extra outfit: the game's own file, never an installed mod's (as Slotsloader builds it).
            private byte[] FromGame(string path)
            {
                if (!Game()) return null;
                return Placed(path) ? File.ReadAllBytes(Loose(path)) : FromPaks(path);
            }
            private string Loose(string path) { return Path.Combine(gameRoot, path.Replace('/', Path.DirectorySeparatorChar)); }
            private bool Placed(string path) { return !extra && !replaced.Contains(path) && File.Exists(Loose(path)); }
            internal string InstalledOver(IEnumerable<string> paths) { return Game() ? paths.FirstOrDefault(Placed) : null; }
            internal Names Own(string path) { return Parse(FromPaks(path)); }
            private byte[] FromPaks(string path)
            {
                foreach (PakIndex p in Enumerable.Reverse(paks.Patches).Concat(paks.Writable)) { byte[] found = p.ReadByPath(path); if (found != null) return found; }
                var reference = new GameReference(); reference.UsePaks(paks.Base, paks.Dlc);   // under a row another mod turned off
                return reference.TurnedOffGameFile(path);
            }
            // The links nobody has a texture for; repaired: a link TextureLinks points at the game's own counts as there
            internal List<string> NotInGame(List<string> links, bool repaired)
            {
                Func<string, bool> has = Game() ? MaterialCheck.GameLookup(gameRoot, paks) : null; if (has == null) return new List<string>();
                string version = "." + GameReference.Tables(gameRoot).TexVersion;   // a turned-off row that can have been it: not called missing
                Func<string, bool> there = t => has(t) || paks.Writable.Any(p => p.TurnedOffCandidates(PakHash.PathHash(t + version)).Count > 0);
                return links.Where(l => !there(TextureLinks.Key(l)) && !(repaired && TextureLinks.OwnPlace(l) != null && there(TextureLinks.Key(TextureLinks.OwnPlace(l))))).ToList();
            }
            public void Dispose() { if (reader != null) reader.Dispose(); }
        }

        // ---- the two formats, names only: a file with a fault elsewhere is still read (Mdf2File refuses it whole). Null: not readable.
        internal static Names Parse(byte[] b)
        {
            if (b == null || b.Length < 16) return null;
            try { return b[0] == 'M' && b[1] == 'E' && b[2] == 'S' && b[3] == 'H' ? Model(b) : Material(b); }
            catch (Exception ex) { if (ex is ArgumentException || ex is IndexOutOfRangeException || ex is OverflowException) return null; throw; }
        }
        // As the loader's mesh_materials: the names the first level of detail lists
        private static Names Model(byte[] b)
        {
            var names = new Names(); int count = BitConverter.ToInt16(b, 20);
            long lods = BitConverter.ToInt64(b, 32), list = BitConverter.ToInt64(b, 112), offsets = BitConverter.ToInt64(b, 144);
            if (count <= 0 || lods <= 0 || list <= 0 || offsets <= 0) return null;
            for (int k = 0; k < b[checked((int)lods + 1)]; k++)
            {
                int name = BitConverter.ToInt16(b, checked((int)list + 2 * k)); if (name < 0 || name >= count) return null;
                int at = checked((int)BitConverter.ToInt64(b, checked((int)offsets + 8 * name))), end = Array.IndexOf(b, (byte)0, at); if (at <= 0 || end < 0) return null;
                names.Of[Encoding.UTF8.GetString(b, at, end - at)] = null;
            }
            return names;
        }
        private static Names Material(byte[] b)
        {
            List<MdfLink> links = Mdf2File.Links(b); if (links == null) return null;
            var names = new Names();
            foreach (MdfLink l in links)
            {
                List<string> textures; if (!names.Of.TryGetValue(l.Material, out textures)) names.Of[l.Material] = textures = new List<string>();
                if (l.Path.EndsWith(".tex", StringComparison.OrdinalIgnoreCase)) textures.Add(l.Path);
            }
            return names;
        }
    }
}
