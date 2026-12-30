using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 1.0.6: options of another mod added to a managed extra outfit (manifest Parts). SourcePath + SelectedIds give the
    // files again; Files are the installed paths they wrote.
    public sealed class PartGraft
    {
        public string SourcePath = "", Mod = "", AddedUtc = "";
        public List<string> SelectedIds = new List<string>();
        public List<string> Options = new List<string>();
        public List<string> Files = new List<string>();
        // 1.0.18: only these parts of the options were taken (OutfitParts: "hair", "body" ...); empty = all of them.
        public List<string> Parts = new List<string>();
        // 1.0.18: where a part that is turned off was among the added parts (0 = applied first), so it goes back there.
        public int Place = -1;
        // 21 Dec 2026: the part was cut for an outfit built on these costume folders ("003"): its files for other
        // outfits' own folders are left out (Installer.FitToOutfit). Empty = all of its files.
        public List<string> ForSlots = new List<string>();
    }

    // 1.0.6 (the user): Add to outfit copies exactly the options ticked in the Mod library into an extra outfit the
    // Manager installed: their natives files, later options winning, overwrite the outfit's files of the same path;
    // nothing else is added or removed. The selection needs no main files (a bundle's hair option alone is fine).
    // Materials name their textures by path, so files made for another outfit slot are refused: every model file must be
    // in a costume folder the outfit is built on, or the shared 000 folder, or (1.0.25) be a part or texture of another
    // outfit's folder that the game's outfit wears (SharedOutfitParts).
    public static partial class Installer
    {
        private static readonly Regex ModelFolder = new Regex(@"^natives/stm/(?:streaming/)?product/model/esf/esf(\d{3})/(\d{3})/", RegexOptions.IgnoreCase);
        private static readonly Regex BodyMesh = new Regex(@"^natives/stm/product/model/esf/esf(\d{3})/(\d{3})/01/[^/]+\.mesh\.\d+$", RegexOptions.IgnoreCase);

        // The natives files of these options, in selection order (a later option wins a shared path). Dummies and options
        // without natives files add nothing; no main-file, parent or choose-one rule applies.
        internal static CompositionPlan SelectionFiles(ModPackage package, IEnumerable<string> ids)
        {
            var plan = new CompositionPlan { Package = package };
            foreach (string id in (ids ?? new string[0]).Distinct(StringComparer.OrdinalIgnoreCase))
            {
                ModComponent c = package.Find(id);
                if (c == null) { plan.Errors.Add("An option no longer exists in this mod. Reload it."); continue; }
                if (c.IsDummy || c.Assets.Count == 0) continue;
                plan.Layers.Add(c);
                foreach (NativeAsset f in c.Assets) plan.Files[f.DestinationPath] = new PlannedFile { Asset = f, Component = c };
            }
            if (plan.Files.Count == 0 && plan.Errors.Count == 0) plan.Errors.Add("Tick the options to add; they need files under natives.");
            return plan;
        }

        // 1.0.18: the same, keeping only these parts of the files (OutfitParts.Keep; none named = all of them).
        internal static CompositionPlan SelectionFiles(ModPackage package, IEnumerable<string> ids, IList<string> parts, string sevenZipPath)
        {
            CompositionPlan plan = SelectionFiles(package, ids);
            if (parts == null || parts.Count == 0 || plan.Errors.Count > 0) return plan;
            using (var reader = new SourceReader(package.SourcePath, sevenZipPath)) OutfitParts.Keep(plan, parts, reader);
            return plan;
        }
        // 3 Dec 2026 (the user: conflicting options "via the menu that appears in matchmaking"): a selection whose options
        // ship a same file goes on as one part per option, in selection order (the last one still wins each file), so the
        // game offers them as one choice (ManagerParts); any other selection is one part, as before. A selection cut to
        // some parts of its files (OnlyParts) stays one part.
        internal static List<CompositionPlan> SplitOverlaps(CompositionPlan selection)
        {
            var one = new List<CompositionPlan> { selection };
            if (selection == null || selection.Layers.Count < 2 || (selection.OnlyParts != null && selection.OnlyParts.Count > 0)) return one;
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase); bool overlap = false;
            foreach (ModComponent c in selection.Layers)
            {
                var mine = new HashSet<string>(c.Assets.Select(a => a.DestinationPath), StringComparer.OrdinalIgnoreCase);
                if (mine.Overlaps(seen)) { overlap = true; break; }
                seen.UnionWith(mine);
            }
            if (!overlap) return one;
            return selection.Layers.Select(c => SelectionFiles(selection.Package, new[] { c.Id })).ToList();
        }
        private static bool SameParts(IEnumerable<string> a, IEnumerable<string> b) { return new HashSet<string>(a ?? new string[0], StringComparer.OrdinalIgnoreCase).SetEquals(b ?? new string[0]); }

        // Fighter codes and costume folders ("001", "000") the files' model paths use.
        internal static HashSet<string> SelectionCodes(CompositionPlan plan)
        {
            return new HashSet<string>(plan.Files.Keys.SelectMany(p => Regex.Matches(p, @"/esf/esf(\d{3})/", RegexOptions.IgnoreCase).Cast<Match>().Select(m => m.Groups[1].Value)), StringComparer.Ordinal);
        }
        // 28 Dec 2026 (the user: VFX mods with Add to outfit): the fighters' effects, natives/stm/product/vfx/character/fgm/esfNNN/. An outfit's
        // own effects are shown by a Slotsloader with OutfitEffects.LoaderMark: its costume scene names private copies of them.
        internal static bool IsEffect(string path) { return (path ?? "").Replace('\\', '/').IndexOf("/product/vfx/", StringComparison.OrdinalIgnoreCase) >= 0; }
        // An effect, or a file only effects can use here: a texture, material, mesh or curve outside the models (Sauron as JP's reflection map,
        // product/light/localcubemap/) that is not named for an outfit. As vfx_mods::is_resource_path.
        private static readonly Regex EffectResource = new Regex(@"^natives/stm/product/(?!model/).*\.(?:tex|mdf2|mesh|uvs|ucurve)\.\d+$", RegexOptions.IgnoreCase);
        internal static bool ForEffects(string path) { return IsEffect(path) || (EffectResource.IsMatch((path ?? "").Replace('\\', '/')) && !Composer.OutfitFile(path)); }
        internal static HashSet<string> EffectCodes(CompositionPlan plan)
        {
            return new HashSet<string>(plan.Files.Keys.Select(p => Regex.Match(p.Replace('\\', '/'), @"/product/vfx/character/fgm/esf(\d{3})/", RegexOptions.IgnoreCase)).Where(m => m.Success).Select(m => m.Groups[1].Value), StringComparer.Ordinal);
        }
        // The fighters these files are for: the models' and colours', else (effects alone) the effects'.
        internal static HashSet<string> FighterCodes(CompositionPlan plan) { HashSet<string> codes = SelectionCodes(plan); return codes.Count > 0 ? codes : EffectCodes(plan); }
        // Those that keep the files off this fighter's outfit. Effects may hold another fighter's too (a shared fireball): only a
        // mod with none of this fighter's is refused.
        private static List<string> WrongFighters(CompositionPlan plan, string code)
        {
            HashSet<string> codes = SelectionCodes(plan);
            if (codes.Count > 0) return codes.Where(c => c != code).ToList();
            codes = EffectCodes(plan);
            return codes.Contains(code) ? new List<string>() : codes.ToList();
        }
        // Effects every fighter shares (hit sparks) belong to no outfit: only the game's own copy is ever shown.
        internal const string SharedEffectsHint = "These VFX are shared by all fighters, so one outfit can't have its own. Use Replace original instead.";
        internal static bool SharedEffectsOnly(CompositionPlan plan) { return plan.Files.Count > 0 && plan.Files.Keys.All(IsEffect) && EffectCodes(plan).Count == 0; }
        internal static HashSet<string> SelectionFolders(CompositionPlan plan)
        {
            return new HashSet<string>(plan.Files.Keys.Select(p => ModelFolder.Match(p)).Where(m => m.Success).Select(m => m.Groups[2].Value), StringComparer.Ordinal);
        }

        // Costume folders (FFF, not 000) an installed outfit has a body for.
        internal static List<string> OutfitFolders(InstalledOutfit outfit)
        {
            var folders = new SortedSet<string>(StringComparer.Ordinal);
            try
            {
                string esf = Path.Combine(outfit.Folder, "natives", "stm", "product", "model", "esf");
                if (Directory.Exists(esf))
                    foreach (string file in Directory.EnumerateFiles(esf, "*.mesh.*", SearchOption.AllDirectories))
                    {
                        Match m = BodyMesh.Match("natives/stm/product/model/esf/" + file.Substring(esf.Length).TrimStart('\\').Replace('\\', '/'));
                        if (m.Success && m.Groups[2].Value != "000") folders.Add(m.Groups[2].Value);
                    }
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            return folders.ToList();
        }
        // The outfit slots ("Outfit 1") the files are made for that an outfit built on `outfitFolders` doesn't have, or null.
        internal static string FolderMismatch(IEnumerable<string> fileFolders, IList<string> outfitFolders)
        {
            var other = fileFolders.Where(f => f != "000" && !outfitFolders.Contains(f)).Distinct().OrderBy(f => f, StringComparer.Ordinal).ToList();
            return other.Count == 0 ? null : SlotText(other);
        }
        // 1.0.25: the same per file, as the outfit wears its parts (SharedOutfitParts): a file of another outfit's folder
        // fits when the outfit takes that part or texture from there (Ingrid Outfit 5 takes Outfit 2's head and hair), a
        // shared (000) head or hair only when the outfit wears the shared one. `sceneOf`: an outfit's own costume scene
        // (its parts per folder) when its mod ships one, else null; without it the game's outfit counts. Returns the
        // text that follows "these files are made for", or null.
        internal static string SlotMismatch(IEnumerable<string> paths, IList<string> outfitFolders, Func<string, Dictionary<string, List<string>>> sceneOf = null)
        {
            var other = new SortedSet<string>(StringComparer.Ordinal); var shared = new List<string>(); SharedOutfitParts.Wear sharedWear;
            foreach (string p in Misfits(paths, outfitFolders, sceneOf, out sharedWear))
            {
                Match m = ModelFolder.Match(p.Replace('\\', '/'));
                if (m.Groups[2].Value != "000") { other.Add(m.Groups[2].Value); continue; }
                Match part = Regex.Match(p.Replace('\\', '/'), @"/000/(\d{2})/", RegexOptions.IgnoreCase);
                if (part.Success) shared.Add(part.Groups[1].Value);
            }
            var texts = new List<string>();
            if (other.Count > 0) texts.Add(SlotText(other));
            if (shared.Count > 0) texts.Add(SharedOutfitParts.SharedText(shared, sharedWear));
            return texts.Count == 0 ? null : String.Join(" and ", texts);
        }
        // The model files an outfit built on `outfitFolders` does not wear (SlotMismatch's rule, per file). sharedWear: how
        // the outfit wears its parts, for the first shared (000) file that does not fit.
        private static List<string> Misfits(IEnumerable<string> paths, IList<string> outfitFolders, Func<string, Dictionary<string, List<string>>> sceneOf, out SharedOutfitParts.Wear sharedWear)
        {
            var misfits = new List<string>(); sharedWear = null;
            var wears = new Dictionary<string, SharedOutfitParts.Wear>(StringComparer.Ordinal);
            foreach (string p in paths ?? new string[0])
            {
                Match m = ModelFolder.Match(p.Replace('\\', '/'));
                if (!m.Success || outfitFolders.Contains(m.Groups[2].Value)) continue;
                string code = m.Groups[1].Value;
                List<SharedOutfitParts.Wear> list = outfitFolders.Select(o =>
                {
                    SharedOutfitParts.Wear w;
                    if (!wears.TryGetValue(code + "/" + o, out w)) wears[code + "/" + o] = w = new SharedOutfitParts.Wear(code, o, sceneOf == null ? null : sceneOf(o));
                    return w;
                }).ToList();
                if (list.Count == 0 ? m.Groups[2].Value == "000" : list.Any(w => SharedOutfitParts.Takes(w, p))) continue;
                misfits.Add(p);
                if (m.Groups[2].Value == "000" && Regex.IsMatch(p.Replace('\\', '/'), @"/000/\d{2}/", RegexOptions.IgnoreCase)) sharedWear = sharedWear ?? list.FirstOrDefault();
            }
            return misfits;
        }

        // 21 Dec 2026 (a player, about "Ingrid Less Subtle Jiggle", one body chain each for Outfits 1, 2, 3 and 5: Add to
        // outfit refused every Ingrid outfit; the user: "only move the relevant files to relevant folders"): a selection
        // with files for several outfit slots goes into an outfit with only the files that outfit wears. A file of
        // another outfit's folder stays when a material that goes in names it (Lily Barefoot C2's Outfit 2 material uses
        // its Outfit 1 sole texture; a test of 47 multi-slot mods in the user's libraries found 15 such). Allowed when
        // every file left out is in another game outfit's own folder (never a shared 000 part the outfit doesn't wear,
        // never a mod's own folder such as 900 or 119) and at least one file is in a folder the outfit is built on, so a
        // mod made for another slot alone is still refused. texturesOf: the textures a material file names (bare
        // natives paths, MaterialCheck.Textures), null when they can't be read (then nothing is left out). Returns the
        // paths to add (all of them when nothing is left out) or null; leftOut: the slots left out ("Outfit 1, Outfit 2"),
        // null when nothing is.
        internal static List<string> FitPaths(IEnumerable<string> paths, IList<string> outfitFolders, Func<string, Dictionary<string, List<string>>> sceneOf, Func<string, IEnumerable<string>> texturesOf, out string leftOut)
        {
            leftOut = null;
            List<string> all = (paths ?? new string[0]).ToList();
            bool shared, custom;
            List<string> other = OtherSlotFiles(all, outfitFolders, sceneOf, texturesOf, out shared, out custom);
            if (shared || custom) return null;
            if (other == null) return all;   // every file fits
            if (other.Count == 0) return all;
            var bad = new HashSet<string>(other, StringComparer.OrdinalIgnoreCase);
            List<string> kept = all.Where(p => !bad.Contains(p)).ToList();
            if (!kept.Any(p => { Match m = ModelFolder.Match(p.Replace('\\', '/')); return m.Success && outfitFolders.Contains(m.Groups[2].Value); })) return null;
            // A mod with a file for each outfit has the same kinds of file in each outfit's folder (a chain each, a
            // mesh each): each folder left out may only have kinds the outfit gets too. A mod for one outfit that ships
            // a few files in another outfit's folder (Lily Barefoot C2: its Outfit 2 body, and Outfit 1's sole
            // texture) would otherwise go onto an Outfit 1 outfit as that texture alone; it is refused as before.
            var ownKinds = new HashSet<string>(kept.Where(p => { Match m = ModelFolder.Match(p.Replace('\\', '/')); return m.Success && outfitFolders.Contains(m.Groups[2].Value); }).Select(FileKind), StringComparer.OrdinalIgnoreCase);
            if (other.GroupBy(p => ModelFolder.Match(p.Replace('\\', '/')).Groups[2].Value).Any(g => !g.Select(FileKind).All(ownKinds.Contains))) return null;
            // And each folder left out has a file named as that outfit's own ("esf005_002_..."): one with only other
            // names (Manon Bodysuit C1 Swap: other fighters' textures kept in 002 for its C1 material) is no outfit's
            // copy of the mod.
            if (other.GroupBy(p => { Match m = ModelFolder.Match(p.Replace('\\', '/')); return "esf" + m.Groups[1].Value + "_" + m.Groups[2].Value + "_"; })
                .Any(g => !g.Any(p => Path.GetFileName(p.Replace('/', '\\')).StartsWith(g.Key, StringComparison.OrdinalIgnoreCase)))) return null;
            leftOut = SlotText(new SortedSet<string>(other.Select(p => ModelFolder.Match(p.Replace('\\', '/')).Groups[2].Value), StringComparer.Ordinal));
            return kept;
        }
        // The files FitPaths leaves out: misfits in other game outfits' own folders that no material going in names.
        // Null when every file fits. shared: a 000 file the outfit doesn't wear is among the misfits; custom: a file of
        // a folder that is no game outfit; a texture of either that a material going in names is not counted.
        private static List<string> OtherSlotFiles(IList<string> all, IList<string> outfitFolders, Func<string, Dictionary<string, List<string>>> sceneOf, Func<string, IEnumerable<string>> texturesOf, out bool shared, out bool custom)
        {
            shared = custom = false;
            SharedOutfitParts.Wear sharedWear;
            List<string> misfits = Misfits(all, outfitFolders, sceneOf, out sharedWear);
            if (misfits.Count == 0) return null;
            var bad = new HashSet<string>(misfits, StringComparer.OrdinalIgnoreCase);
            // What the materials that go in name: those files go in too.
            var named = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            if (texturesOf == null) { custom = true; return new List<string>(); }
            foreach (string p in all.Where(p => !bad.Contains(p) && MaterialName.IsMatch(p)))
                foreach (string t in texturesOf(p) ?? new string[0]) named.Add(BareNative(t));
            var other = new List<string>();
            foreach (string p in misfits)
            {
                if (named.Contains(BareNative(p))) continue;
                Match m = ModelFolder.Match(p.Replace('\\', '/'));
                string code = m.Groups[1].Value, folder = m.Groups[2].Value;
                if (folder == "000") shared = true;
                else if (!SharedOutfitParts.IsGameOutfit(code, folder)) custom = true;
                else other.Add(p);
            }
            return other;
        }
        private static readonly Regex MaterialName = new Regex(@"\.mdf2\.\d+$", RegexOptions.IgnoreCase);
        // "x_albd.tex.241101895" -> "tex", "esf032_001_01_chain.chain.52" -> "chain".
        private static string FileKind(string path)
        {
            string name = Regex.Replace(Path.GetFileName((path ?? "").Replace('/', '\\')), @"\.\d+$", "");
            int dot = name.LastIndexOf('.');
            return dot < 0 ? "" : name.Substring(dot + 1).ToLowerInvariant();
        }
        // "natives/STM/streaming/product/.../x.tex.241101895" -> "natives/stm/product/.../x.tex": one name for a texture
        // and its streaming copy, without the version, as material files name them.
        internal static string BareNative(string path)
        {
            string p = (path ?? "").Replace('\\', '/').ToLowerInvariant();
            p = Regex.Replace(p, @"\.\d+$", "");
            return Regex.Replace(p, @"^natives/stm/streaming/", "natives/stm/");
        }
        // The textures each material file of the plan names, read once from its mod (MaterialCheck.Textures), when one is asked for.
        internal static Func<string, IEnumerable<string>> TexturesIn(CompositionPlan plan, SourceReader reader)
        {
            var cache = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
            return delegate(string path)
            {
                List<string> found;
                if (cache.TryGetValue(path, out found)) return found;
                PlannedFile file;
                found = new List<string>();
                if (plan.Files.TryGetValue(path, out file) && file.Asset.Size <= 64 * 1024 * 1024)
                    try { found = MaterialCheck.Textures(reader.ReadBytes(file.Asset.EntryPath, 64 * 1024 * 1024)); }
                    catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); found = null; }
                if (found == null) throw new IOException("Couldn't read " + Path.GetFileName(path) + " in " + Path.GetFileName(plan.Package.SourcePath ?? "") + ".");
                cache[path] = found;
                return found;
            };
        }
        // The same, read now into memory, for a window that must not open the mod again; null when a material can't be
        // read. Only a selection with files in two or more outfit folders is read (nothing else can be cut).
        internal static Func<string, IEnumerable<string>> ReadTextures(CompositionPlan plan, string sevenZipPath)
        {
            var map = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
            if (SelectionFolders(plan).Count(f => f != "000") >= 2)
                try
                {
                    using (var reader = new SourceReader(plan.Package.SourcePath, sevenZipPath))
                    {
                        List<KeyValuePair<string, PlannedFile>> materials = plan.Files.Where(f => MaterialName.IsMatch(f.Key)).ToList();
                        Dictionary<string, byte[]> bytes = MaterialCheck.ReadAll(reader, materials.Where(f => f.Value.Asset.Size <= 64 * 1024 * 1024).Select(f => f.Value.Asset.EntryPath), 64 * 1024 * 1024);
                        foreach (var f in materials) { byte[] b; map[f.Key] = bytes.TryGetValue(f.Value.Asset.EntryPath, out b) ? MaterialCheck.Textures(b) : new List<string>(); }
                    }
                }
                catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); return null; }
            return p => { List<string> t; return map.TryGetValue(p, out t) ? t : new List<string>(); };
        }
        // The selection cut to FitPaths' files: the same plan when nothing is left out, null when it can't go on this outfit.
        internal static CompositionPlan FitToOutfit(CompositionPlan selection, IList<string> outfitFolders, Func<string, Dictionary<string, List<string>>> sceneOf, Func<string, IEnumerable<string>> texturesOf, out string leftOut)
        {
            List<string> kept = FitPaths(selection.Files.Keys, outfitFolders, sceneOf, texturesOf, out leftOut);
            if (kept == null || leftOut == null) return kept == null ? null : selection;
            return OnlyFiles(selection, kept);
        }
        // 1.8: of a mod for several fighters, this one's files and the shared ones (a mod with none of this fighter's stays as it
        // is: the caller says whose it is).
        internal static CompositionPlan ForFighter(CompositionPlan plan, string code)
        {
            HashSet<string> others = plan == null ? null : FighterSplit.Others(plan.Layers, code);
            if (others == null) return plan;
            List<ModComponent> own = FighterSplit.Layers(plan.Layers, code);   // another fighter's option goes with the shared files it has
            var cut = new CompositionPlan { Package = plan.Package, ReplaceMode = plan.ReplaceMode, OnlyParts = plan.OnlyParts };
            foreach (var kv in plan.Files)
            {
                if (FighterSplit.Foreign(kv.Key, code, others)) continue;
                if (own.Contains(kv.Value.Component)) { cut.Files[kv.Key] = kv.Value; continue; }
                foreach (ModComponent c in own) foreach (NativeAsset a in c.Assets) if (String.Equals(a.DestinationPath, kv.Key, StringComparison.OrdinalIgnoreCase)) cut.Files[kv.Key] = new PlannedFile { Asset = a, Component = c };
            }
            cut.Layers = own.Where(c => c.Assets.Any(a => cut.Files.ContainsKey(a.DestinationPath))).ToList();
            return cut;
        }
        // A copy of the plan with only these files; options left with no file drop out.
        private static CompositionPlan OnlyFiles(CompositionPlan plan, ICollection<string> keep)
        {
            var only = new HashSet<string>(keep, StringComparer.OrdinalIgnoreCase);
            var cut = new CompositionPlan { Package = plan.Package, ReplaceMode = plan.ReplaceMode, OnlyParts = plan.OnlyParts };
            foreach (var kv in plan.Files) if (only.Contains(kv.Key)) cut.Files[kv.Key] = kv.Value;
            cut.Layers = plan.Layers.Where(c => c.Assets.Any(a => cut.Files.ContainsKey(a.DestinationPath))).ToList();
            return cut;
        }
        // An added part cut for an outfit (PartGraft.ForSlots): the files FitPaths left out are left out again whenever
        // its mod is read (a reinstall, Edit options), so it stays the same files. had: the files it was added with; they
        // stay (a texture that a material of another option of the same addition names, SplitOverlaps).
        internal static CompositionPlan WithoutOtherSlots(CompositionPlan plan, IList<string> forSlots, Func<string, Dictionary<string, List<string>>> sceneOf, Func<string, IEnumerable<string>> texturesOf, IEnumerable<string> had)
        {
            if (forSlots == null || forSlots.Count == 0) return plan;
            bool shared, custom;
            List<string> other = OtherSlotFiles(plan.Files.Keys.ToList(), forSlots, sceneOf, texturesOf, out shared, out custom);
            if (other == null || other.Count == 0) return plan;
            var bad = new HashSet<string>(other.Except(had ?? new string[0], StringComparer.OrdinalIgnoreCase), StringComparer.OrdinalIgnoreCase);
            return OnlyFiles(plan, plan.Files.Keys.Where(p => !bad.Contains(p)).ToList());
        }
        // The costume scene of an installed (or staged) outfit, when its mod ships one: what SlotMismatch reads.
        internal static Func<string, Dictionary<string, List<string>>> SceneOn(string folder) { return o => SharedOutfitParts.OwnScene(folder, o); }
        internal static string SlotText(IEnumerable<string> folders) { return String.Join(", ", folders.Select(f => "Outfit " + Int32.Parse(f))); }
        internal static string OptionText(CompositionPlan plan) { return String.Join(" + ", plan.Layers.Select(c => c.Name)); }

        // ---- Add the selection to an installed managed outfit -----------------------------------------------------------
        public static InstallResult AddToOutfit(InstalledOutfit outfit, string costumeRoot, CompositionPlan selection, string sevenZipPath)
        {
            using (AcquireMutation(costumeRoot)) return AddToOutfitLocked(outfit, costumeRoot, selection, sevenZipPath);
        }
        private static InstallResult AddToOutfitLocked(InstalledOutfit outfit, string costumeRoot, CompositionPlan selection, string sevenZipPath)
        {
            if (selection == null || selection.Files.Count == 0 || selection.Errors.Count > 0) throw new IOException(selection == null ? "Open a mod first." : String.Join(" ", selection.Errors.DefaultIfEmpty("Tick the options to add.")));
            string root = ValidateRoot(costumeRoot); InstallManifest m = ValidateOutfit(outfit, root);
            string code = Characters.ByCode.First(k => k.Value == m.Character).Key;
            selection = ForFighter(selection, code);
            if (SharedEffectsOnly(selection)) throw new IOException(SharedEffectsHint);
            List<string> wrong = WrongFighters(selection, code);
            if (wrong.Count > 0) throw new IOException("These files belong to " + String.Join(", ", wrong.Select(c => Characters.ByCode.ContainsKey(c) ? Characters.ByCode[c] : "esf" + c)) + ", not " + m.Character + "; the Manager can't retarget mods.");
            List<string> folders = OutfitFolders(outfit);
            Func<string, IEnumerable<string>> textures = ReadTextures(selection, sevenZipPath);
            string leftOut; CompositionPlan fitted = FitToOutfit(selection, folders, SceneOn(outfit.Folder), textures, out leftOut);
            if (fitted == null) throw new IOException("Can't add to " + m.Name + ": these files are made for " + SlotMismatch(selection.Files.Keys, folders, SceneOn(outfit.Folder)) + (folders.Count == 0 ? "" : " and it is built on " + SlotText(folders)) + ". Materials point at their own outfit slot's files.");
            // Also kept when nothing is left out but an option doesn't fit without the ones ticked with it (SplitOverlaps makes
            // each a part of its own, 22 Dec 2026 review).
            string alone; List<CompositionPlan> pieces = SplitOverlaps(fitted);
            bool together = pieces.Count > 1 && pieces.Any(p => FitPaths(p.Files.Keys, folders, SceneOn(outfit.Folder), textures, out alone) == null || alone != null);
            List<string> forSlots = leftOut == null && !together ? new List<string>() : folders.ToList();
            var fittedFiles = new HashSet<string>(fitted.Files.Keys, StringComparer.OrdinalIgnoreCase);
            selection = fitted;

            string parent = Path.GetDirectoryName(root);
            string transactionRoot = Path.Combine(parent, ".slotsloader-installer-staging"); Safety.NoReparseChain(transactionRoot); Directory.CreateDirectory(transactionRoot);
            string transaction = Safety.NewFolder(transactionRoot, "");
            string stage = Path.Combine(transaction, "outfit");
            string reviewedManifest = File.ReadAllText(Path.Combine(outfit.Folder, ManifestName));
            string backup = null; bool committed = false;
            try
            {
                // The outfit as installed (its own source may be gone), then the selection on top.
                var hashes = new Dictionary<string, string>(m.Sha256, StringComparer.OrdinalIgnoreCase);
                using (OutfitLinks.PaksLock.For(outfit.Folder))   // 25 Dec 2026: an outfit with added parts keeps all its files
                {
                    OutfitLinks.MakeWhole(outfit.Folder, sevenZipPath);
                    CopyTree(outfit.Folder, stage);
                }
                // 3 Dec 2026: options that ship a same file go on as one part each (SplitOverlaps), so the game offers them as
                // one choice of the outfit's costume options (ManagerParts); the last one ticked is the one worn.
                var whole = new PartGraft { SourcePath = selection.Package.SourcePath, SelectedIds = selection.Layers.Select(c => c.Id).ToList(), Parts = (selection.OnlyParts ?? new List<string>()).ToList() };
                var grafts = (m.Parts ?? new List<PartGraft>()).Where(g => !SamePart(g, whole)).ToList();   // added before as one part
                PartGraft graft = null; int fileCount = 0;
                foreach (CompositionPlan whole2 in pieces)
                {
                    // A piece SplitOverlaps read again from the mod is cut like the selection (FitToOutfit).
                    CompositionPlan piece = ForFighter(forSlots.Count == 0 ? whole2 : OnlyFiles(whole2, whole2.Files.Keys.Where(fittedFiles.Contains).ToList()), code);
                    if (piece.Files.Count == 0) continue;
                    graft = new PartGraft { SourcePath = piece.Package.SourcePath, Mod = piece.Package.Name ?? "", AddedUtc = DateTime.UtcNow.ToString("o"), SelectedIds = piece.Layers.Select(c => c.Id).ToList(), Options = piece.Layers.Select(c => c.Name).ToList(), Parts = (piece.OnlyParts ?? new List<string>()).ToList(), ForSlots = forSlots.ToList() };
                    ApplyGraft(stage, hashes, graft, transaction, sevenZipPath, piece, code);
                    // The same options of the same mod added again replace that entry.
                    PartGraft added = graft;
                    grafts.RemoveAll(g => SamePart(g, added));   // 1.0.18: the same options with other parts are another addition
                    grafts.Add(graft); fileCount += graft.Files.Count;
                }
                var manifest = new InstallManifest { Id = m.Id, Name = m.Name, Character = m.Character, SourcePath = m.SourcePath, CreatedUtc = m.CreatedUtc, SelectedIds = m.SelectedIds, Sha256 = hashes, Parts = grafts, OffParts = m.OffParts, RecipeId = m.RecipeId, RebuiltSwatches = m.RebuiltSwatches, RebuiltMaterials = m.RebuiltMaterials, MenuIds = m.MenuIds, EveryOptionInGame = m.EveryOptionInGame, GameName = m.GameName };
                Json.Write(Path.Combine(stage, ManifestName), manifest);
                OperationContext.ThrowIfCancellationRequested();
                using (OperationContext.NonCancellable())
                {
                    InstallManifest now = ManagedManifest(outfit.Folder, m.Character);
                    if (now == null || now.Id != m.Id || File.ReadAllText(Path.Combine(outfit.Folder, ManifestName)) != reviewedManifest) throw new IOException("The outfit changed while adding. Refresh and try again.");
                    string backups = Path.Combine(parent, ".slotsloader-installer-backups"); Safety.NoReparseChain(backups); Directory.CreateDirectory(backups);
                    backup = Safety.Under(backups, Guid.NewGuid().ToString("N")); MoveDirectory(outfit.Folder, backup);
                    try { MoveDirectory(stage, outfit.Folder); committed = true; }
                    catch { if (!Directory.Exists(outfit.Folder)) MoveDirectory(backup, outfit.Folder); throw; }
                }
                OutfitHistory.Changed(HistoryKinds.Update, outfit, "Added " + OptionText(selection) + " from " + graft.Mod);
                if (backup != null) { try { Safety.DeleteGenerated(backup, Path.GetDirectoryName(backup)); backup = null; } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); } }
                return new InstallResult { Folder = outfit.Folder, FileCount = fileCount, Message = "Added " + OptionText(selection) + " from " + graft.Mod + " to " + m.Name + " · " + ReplacePlanner.N(fileCount, "file") + ". Restart SF6 to load it." + (selection.Files.Keys.Any(IsEffect) ? OutfitEffects.Note(costumeRoot) : "") };
            }
            finally
            {
                try { Safety.DeleteGenerated(transaction, transactionRoot); } catch { }
                if (!committed && backup != null && !Directory.Exists(outfit.Folder) && Directory.Exists(backup)) MoveDirectory(backup, outfit.Folder);
            }
        }

        // 1.0.16 (PR #22 review, F2): Install's addParts, applied to its stage like AddToOutfit (same checks: the outfit's
        // fighter and outfit slots; the selection must still match the mod). The same options of the same mod already kept
        // are replaced. Throws before the install commits.
        private static List<PartGraft> AddPartsLocked(IList<CompositionPlan> selections, string stage, Dictionary<string, string> hashes, string transaction, string sevenZipPath, string code, List<PartGraft> kept)
        {
            var added = new List<PartGraft>();
            if (selections == null || selections.Count == 0) return added;
            List<string> folders = BodyFolders(hashes.Keys);
            foreach (CompositionPlan ticked in selections)
            {
                CompositionPlan selection = ForFighter(ticked, code);
                OperationContext.ThrowIfCancellationRequested();
                string from = Path.GetFileName(selection.Package.SourcePath ?? "");
                if (selection.Files.Count == 0 || selection.Errors.Count > 0) throw new IOException(from + ": " + String.Join(" ", selection.Errors.DefaultIfEmpty("Tick the options to add.")));
                if (SharedEffectsOnly(selection)) throw new IOException(from + ": " + SharedEffectsHint);
                List<string> wrong = WrongFighters(selection, code);
                if (wrong.Count > 0) throw new IOException(from + ": these files belong to " + String.Join(", ", wrong.Select(c => Characters.ByCode.ContainsKey(c) ? Characters.ByCode[c] : "esf" + c)) + "; the Manager can't retarget mods.");
                string mismatch = SlotMismatch(selection.Files.Keys, folders, SceneOn(stage));
                if (mismatch != null) throw new IOException("Can't add " + OptionText(selection) + " from " + from + ": these files are made for " + mismatch + (folders.Count == 0 ? "" : " and the outfit is built on " + SlotText(folders)) + ". Materials point at their own outfit slot's files.");
                foreach (CompositionPlan piece in SplitOverlaps(selection).Select(p => ForFighter(p, code)))   // 3 Dec 2026: one part per option that ships a same file
                {
                    var graft = new PartGraft { SourcePath = piece.Package.SourcePath, Mod = piece.Package.Name ?? "", AddedUtc = DateTime.UtcNow.ToString("o"), SelectedIds = piece.Layers.Select(c => c.Id).ToList(), Options = piece.Layers.Select(c => c.Name).ToList(), Parts = (piece.OnlyParts ?? new List<string>()).ToList() };
                    ApplyGraft(stage, hashes, graft, transaction, sevenZipPath, piece, code);
                    kept.RemoveAll(g => SamePart(g, graft));
                    added.Add(graft);
                }
            }
            return added;
        }
        // Costume folders (FFF, not 000) the body meshes among these installed paths are in.
        private static List<string> BodyFolders(IEnumerable<string> paths)
        {
            var folders = new List<string>();
            foreach (string path in paths) { Match body = BodyMesh.Match(path); if (body.Success && body.Groups[2].Value != "000" && !folders.Contains(body.Groups[2].Value)) folders.Add(body.Groups[2].Value); }
            return folders;
        }

        // Copies the graft's options from its mod into `stage`, overwriting files of the same path. `hashes` and
        // graft.Files follow. `opened` (the selection the user saw) must still match the mod; null = a reinstall.
        // checkFolders (a reinstall): the outfit's costume folders; a part that doesn't fit them is refused (FitPaths, so
        // a texture of another outfit's folder that its material names still fits, as when it was added).
        private static void ApplyGraft(string stage, Dictionary<string, string> hashes, PartGraft graft, string transaction, string sevenZipPath, CompositionPlan opened, string code, IList<string> checkFolders = null)
        {
            using (var reader = new SourceReader(graft.SourcePath, sevenZipPath))
            {
                ModPackage fresh = PackageReader.Load(graft.SourcePath, reader, false);
                CompositionPlan current = SelectionFiles(fresh, graft.SelectedIds);
                if (current.Errors.Count == 0 && graft.Parts != null && graft.Parts.Count > 0) OutfitParts.Keep(current, graft.Parts, reader);   // 1.0.18
                if (current.Errors.Count > 0) throw new IOException(String.Join(" ", current.Errors));
                current = ForFighter(current, code);
                bool cut = graft.ForSlots != null && graft.ForSlots.Count > 0;
                var had = new HashSet<string>(opened != null ? opened.Files.Keys : (IEnumerable<string>)graft.Files ?? new string[0], StringComparer.OrdinalIgnoreCase);
                current = WithoutOtherSlots(current, graft.ForSlots, SceneOn(stage), TexturesIn(current, reader), had);   // 21 Dec 2026
                if (cut && opened != null) current = OnlyFiles(current, current.Files.Keys.Where(had.Contains).ToList());   // 22 Dec 2026: decided for all options together, not for this one alone
                if (current.Files.Count == 0) throw new IOException("none of its files are for this outfit any more");
                if (checkFolders != null)
                {
                    // On the same outfit folders the files it was added with fit, also a texture another part's material names.
                    bool same = cut && new HashSet<string>(graft.ForSlots, StringComparer.Ordinal).SetEquals(checkFolders);
                    string leftOut; List<string> fit = FitPaths(current.Files.Keys.Where(p => !same || !had.Contains(p)), checkFolders, SceneOn(stage), TexturesIn(current, reader), out leftOut);
                    if (fit == null || leftOut != null) throw new IOException("made for " + (SlotMismatch(current.Files.Keys, checkFolders, SceneOn(stage)) ?? "another outfit"));
                }
                if (opened != null && (current.Files.Count != opened.Files.Count || current.Files.Any(k => !opened.Files.ContainsKey(k.Key) || opened.Files[k.Key].Asset.Size != k.Value.Asset.Size || opened.Files[k.Key].Asset.EntryPath != k.Value.Asset.EntryPath)))
                    throw new IOException("The mod changed after it was opened. Reload it and try again.");
                // The files it goes over are set aside until all of its own are there: a mod that can't be read leaves the outfit as it was.
                string scratch = Safety.NewFolder(transaction, "a"), aside = Path.Combine(scratch, "o"); Directory.CreateDirectory(aside);
                List<string> files = current.Files.Keys.Select(p => Safety.Under(stage, p)).ToList(), there = files.Where(File.Exists).ToList(); var under = new List<KeyValuePair<string, string>>();
                Dictionary<string, string> copied;
                try
                {
                    foreach (string file in there) { string to = Path.Combine(aside, under.Count.ToString()); File.Move(file, to); under.Add(new KeyValuePair<string, string>(file, to)); }
                    copied = reader.CopyFiles(current.Files.Values, stage, scratch);
                }
                catch
                {
                    foreach (string file in files.Except(there).Concat(under.Select(kv => kv.Key)).Where(File.Exists)) File.Delete(file);
                    foreach (var kv in under) File.Move(kv.Value, kv.Key);
                    throw;
                }
                foreach (var kv in copied) hashes[kv.Key] = kv.Value;
                graft.Files = copied.Keys.OrderBy(k => k, StringComparer.OrdinalIgnoreCase).ToList();
                graft.Options = current.Layers.Select(c => c.Name).ToList();
                if (String.IsNullOrEmpty(graft.Mod)) graft.Mod = fresh.Name ?? "";
            }
        }
        // 1.0.18: the same addition (its mod and exactly these options), as AddToOutfit tells them apart.
        internal static bool SamePart(PartGraft a, PartGraft b)
        {
            return a != null && b != null && String.Equals(a.SourcePath, b.SourcePath, StringComparison.OrdinalIgnoreCase)
                && new HashSet<string>(a.SelectedIds ?? new List<string>(), StringComparer.OrdinalIgnoreCase).SetEquals(b.SelectedIds ?? new List<string>()) && SameParts(a.Parts, b.Parts);
        }
        // 1.0.18 (user request): takes one added part off an outfit. Its files replaced the outfit's own or were new, so
        // the outfit is put together again from its mod (`plan`: the options it was installed with) and every other added
        // part goes back on top, in the order they were added. Nothing changes when the rebuild fails.
        internal static InstallResult RemovePart(InstalledOutfit outfit, string costumeRoot, CompositionPlan plan, PartGraft part, string sevenZipPath)
        {
            if (outfit == null || !outfit.Managed || part == null) throw new IOException("Select an outfit the Manager installed.");
            if (outfit.Parts == null || !outfit.Parts.Any(g => SamePart(g, part))) throw new IOException("That part is no longer on the outfit. Refresh and try again.");
            InstallResult result = Install(plan, costumeRoot, outfit.Character, outfit.Name, sevenZipPath, true, null, null, g => SamePart(g, part));
            result.Message = "Removed " + GraftText(part) + " from " + outfit.Name + result.PartsNote + ". Restart SF6 to load it.";
            return result;
        }
        // 1.0.18 (user request): the Added parts window's Save. The outfit is put together again from its mod (`plan`)
        // with exactly these parts on top, applied in this order, so the last one wins a file two of them share. A part
        // whose mod is gone or changed is left out and named in the result, as on any reinstall.
        internal static InstallResult SetParts(InstalledOutfit outfit, string costumeRoot, CompositionPlan plan, IList<PartGraft> parts, string sevenZipPath)
        {
            if (outfit == null || !outfit.Managed) throw new IOException("Select an outfit the Manager installed.");
            InstallResult result = Install(plan, costumeRoot, outfit.Character, outfit.Name, sevenZipPath, true, null, null, null, parts ?? new List<PartGraft>());
            result.Message = "Saved the added parts of " + outfit.Name + result.PartsNote.Replace(" · kept ", " · on it: ") + ". Restart SF6 to load it.";
            return result;
        }
        // 1.0.18: the added parts that are turned off (the record only: their files are not in the outfit). Written
        // into the outfit's install record; the outfit's files and its other fields are not touched.
        internal static void SetOffParts(InstalledOutfit outfit, string costumeRoot, IList<PartGraft> off)
        {
            using (AcquireMutation(costumeRoot))
            {
                string root = ValidateRoot(costumeRoot); InstallManifest m = ValidateOutfit(outfit, root);
                m.OffParts = off == null || off.Count == 0 ? null : off.Where(g => g != null).ToList();
                Json.Write(Path.Combine(outfit.Folder, ManifestName), m);
            }
        }
        // 1.0.18: marks the outfit as installed from this recipe (null: from none). Only the install record changes.
        internal static void SetRecipeId(InstalledOutfit outfit, string costumeRoot, string recipeId)
        {
            using (AcquireMutation(costumeRoot))
            {
                string root = ValidateRoot(costumeRoot); InstallManifest m = ValidateOutfit(outfit, root);
                m.RecipeId = String.IsNullOrEmpty(recipeId) ? null : recipeId;
                Json.Write(Path.Combine(outfit.Folder, ManifestName), m);
            }
        }
        internal static string GraftText(PartGraft g)
        {
            string options = g.Options != null && g.Options.Count > 0 ? String.Join(" + ", g.Options) : "options";
            return options + " from " + (String.IsNullOrEmpty(g.Mod) ? Path.GetFileName(g.SourcePath ?? "") : g.Mod);
        }

        // Puts the added options back on a reinstalled outfit (Edit options, a changed source), in the order they were
        // added. One whose mod is gone, changed or made for another outfit slot is left out and named in `dropped`.
        private static List<PartGraft> ReapplyParts(InstallManifest previous, string stage, Dictionary<string, string> hashes, string transaction, string sevenZipPath, List<string> dropped)
        {
            var kept = new List<PartGraft>();
            if (previous == null || previous.Parts == null) return kept;
            List<string> folders = BodyFolders(hashes.Keys);
            foreach (PartGraft graft in previous.Parts)
            {
                OperationContext.ThrowIfCancellationRequested();
                try
                {
                    if (!File.Exists(graft.SourcePath) && !Directory.Exists(graft.SourcePath)) throw new IOException("its mod is gone");
                    ApplyGraft(stage, hashes, graft, transaction, sevenZipPath, null, FighterSplit.CodeOf(previous.Character), folders);   // 21 Dec 2026: the slot check is FitPaths there
                    kept.Add(graft);
                }
                catch (OperationCanceledException) { throw; }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); dropped.Add(GraftText(graft) + " (" + ex.Message.TrimEnd('.') + ")"); }
            }
            return kept;
        }

        private static void CopyTree(string from, string to)
        {
            Safety.NoReparseChain(from);
            Directory.CreateDirectory(to);
            foreach (string directory in Directory.EnumerateDirectories(from, "*", SearchOption.AllDirectories))
            {
                if ((File.GetAttributes(directory) & FileAttributes.ReparsePoint) != 0) throw new IOException("The outfit folder contains a link; the Manager won't copy it.");
                Directory.CreateDirectory(Path.Combine(to, directory.Substring(from.Length).TrimStart('\\')));
            }
            foreach (string file in Directory.EnumerateFiles(from, "*", SearchOption.AllDirectories))
            {
                OperationContext.ThrowIfCancellationRequested();
                string relative = file.Substring(from.Length).TrimStart('\\');
                if (OutfitLinks.IsList(relative)) continue;
                File.Copy(file, Path.Combine(to, relative));
            }
        }
    }
}
