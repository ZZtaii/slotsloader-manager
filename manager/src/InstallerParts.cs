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
            var other = new SortedSet<string>(StringComparer.Ordinal); var shared = new List<string>(); SharedOutfitParts.Wear sharedWear = null;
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
                if (m.Groups[2].Value != "000") { other.Add(m.Groups[2].Value); continue; }
                Match part = Regex.Match(p.Replace('\\', '/'), @"/000/(\d{2})/", RegexOptions.IgnoreCase);
                if (part.Success) { shared.Add(part.Groups[1].Value); sharedWear = sharedWear ?? list.FirstOrDefault(); }
            }
            var texts = new List<string>();
            if (other.Count > 0) texts.Add(SlotText(other));
            if (shared.Count > 0) texts.Add(SharedOutfitParts.SharedText(shared, sharedWear));
            return texts.Count == 0 ? null : String.Join(" and ", texts);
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
            var codes = SelectionCodes(selection);
            if (codes.Any(c => c != code)) throw new IOException("These files belong to " + String.Join(", ", codes.Where(c => c != code).Select(c => Characters.ByCode.ContainsKey(c) ? Characters.ByCode[c] : "esf" + c)) + ", not " + m.Character + "; the Manager can't retarget mods.");
            List<string> folders = OutfitFolders(outfit);
            string mismatch = SlotMismatch(selection.Files.Keys, folders, SceneOn(outfit.Folder));
            if (mismatch != null) throw new IOException("Can't add to " + m.Name + ": these files are made for " + mismatch + (folders.Count == 0 ? "" : " and it is built on " + SlotText(folders)) + ". Materials point at their own outfit slot's files.");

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
                CopyTree(outfit.Folder, stage);
                // 3 Dec 2026: options that ship a same file go on as one part each (SplitOverlaps), so the game offers them as
                // one choice of the outfit's costume options (ManagerParts); the last one ticked is the one worn.
                var whole = new PartGraft { SourcePath = selection.Package.SourcePath, SelectedIds = selection.Layers.Select(c => c.Id).ToList(), Parts = (selection.OnlyParts ?? new List<string>()).ToList() };
                var grafts = (m.Parts ?? new List<PartGraft>()).Where(g => !SamePart(g, whole)).ToList();   // added before as one part
                PartGraft graft = null; int fileCount = 0;
                foreach (CompositionPlan piece in SplitOverlaps(selection))
                {
                    graft = new PartGraft { SourcePath = piece.Package.SourcePath, Mod = piece.Package.Name ?? "", AddedUtc = DateTime.UtcNow.ToString("o"), SelectedIds = piece.Layers.Select(c => c.Id).ToList(), Options = piece.Layers.Select(c => c.Name).ToList(), Parts = (piece.OnlyParts ?? new List<string>()).ToList() };
                    ApplyGraft(stage, hashes, graft, transaction, sevenZipPath, piece);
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
                return new InstallResult { Folder = outfit.Folder, FileCount = fileCount, Message = "Added " + OptionText(selection) + " from " + graft.Mod + " to " + m.Name + " · " + ReplacePlanner.N(fileCount, "file") + ". Restart SF6 to load it." };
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
            foreach (CompositionPlan selection in selections)
            {
                OperationContext.ThrowIfCancellationRequested();
                string from = Path.GetFileName(selection.Package.SourcePath ?? "");
                if (selection.Files.Count == 0 || selection.Errors.Count > 0) throw new IOException(from + ": " + String.Join(" ", selection.Errors.DefaultIfEmpty("Tick the options to add.")));
                var codes = SelectionCodes(selection);
                if (codes.Any(c => c != code)) throw new IOException(from + ": these files belong to " + String.Join(", ", codes.Where(c => c != code).Select(c => Characters.ByCode.ContainsKey(c) ? Characters.ByCode[c] : "esf" + c)) + "; the Manager can't retarget mods.");
                string mismatch = SlotMismatch(selection.Files.Keys, folders, SceneOn(stage));
                if (mismatch != null) throw new IOException("Can't add " + OptionText(selection) + " from " + from + ": these files are made for " + mismatch + (folders.Count == 0 ? "" : " and the outfit is built on " + SlotText(folders)) + ". Materials point at their own outfit slot's files.");
                foreach (CompositionPlan piece in SplitOverlaps(selection))   // 3 Dec 2026: one part per option that ships a same file
                {
                    var graft = new PartGraft { SourcePath = piece.Package.SourcePath, Mod = piece.Package.Name ?? "", AddedUtc = DateTime.UtcNow.ToString("o"), SelectedIds = piece.Layers.Select(c => c.Id).ToList(), Options = piece.Layers.Select(c => c.Name).ToList(), Parts = (piece.OnlyParts ?? new List<string>()).ToList() };
                    ApplyGraft(stage, hashes, graft, transaction, sevenZipPath, piece);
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
        private static void ApplyGraft(string stage, Dictionary<string, string> hashes, PartGraft graft, string transaction, string sevenZipPath, CompositionPlan opened)
        {
            using (var reader = new SourceReader(graft.SourcePath, sevenZipPath))
            {
                ModPackage fresh = PackageReader.Load(graft.SourcePath, reader, false);
                CompositionPlan current = SelectionFiles(fresh, graft.SelectedIds);
                if (current.Errors.Count == 0 && graft.Parts != null && graft.Parts.Count > 0) OutfitParts.Keep(current, graft.Parts, reader);   // 1.0.18
                if (current.Errors.Count > 0) throw new IOException(String.Join(" ", current.Errors));
                if (opened != null && (current.Files.Count != opened.Files.Count || current.Files.Any(k => !opened.Files.ContainsKey(k.Key) || opened.Files[k.Key].Asset.Size != k.Value.Asset.Size || opened.Files[k.Key].Asset.EntryPath != k.Value.Asset.EntryPath)))
                    throw new IOException("The mod changed after it was opened. Reload it and try again.");
                foreach (string path in current.Files.Keys) { string file = Safety.Under(stage, path); if (File.Exists(file)) File.Delete(file); }
                string scratch = Safety.NewFolder(transaction, "a");
                Dictionary<string, string> copied = reader.CopyFiles(current.Files.Values, stage, scratch);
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
                    string mismatch = SlotMismatch(graft.Files ?? new List<string>(), folders, SceneOn(stage));
                    if (mismatch != null) throw new IOException("made for " + mismatch);
                    ApplyGraft(stage, hashes, graft, transaction, sevenZipPath, null);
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
                File.Copy(file, Path.Combine(to, file.Substring(from.Length).TrimStart('\\')));
            }
        }
    }
}
