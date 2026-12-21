using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 22 Dec 2026 (the user: a warning for robhal's swaps when their base textures are not installed): a swap mod such as
    // "Mai C1 Curvy swap to Ryu C1" ships models and materials only. Its materials name textures in a folder the game does
    // not have (Product/Model/esf/esf028/C01/...); the pack "!BASE: Mai C1 ORIGINAL TEXTURE FILES", installed with Replace
    // original, brings them. Without it the outfit does not work in the game (the user). Judged by the files, not
    // by the author: a C01, C02... folder of a fighter named by a material, whose textures neither the mod nor the game
    // folder has. One of them found = the pack is there (a stray name alone says nothing). A note, never a refusal.
    internal static class BaseTextures
    {
        private static readonly Regex Folder = new Regex(@"^natives/stm/(?:streaming/)?product/model/esf/esf(\d{3})/c0*(\d{1,2})/", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        private static readonly Regex Material = new Regex(@"\.mdf2\.\d+$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant), Version = new Regex(@"\.\d+$", RegexOptions.CultureInvariant);
        private const int LargestMaterial = 64 * 1024 * 1024;
        // What each material file of an open mod names, read once (the review runs again at every tick).
        private static readonly ConditionalWeakTable<ModPackage, Dictionary<string, List<string>>> read = new ConditionalWeakTable<ModPackage, Dictionary<string, List<string>>>();

        // The packs the selection needs that are not installed ("Mai C1"); empty when none, or when the game can't be read.
        internal static List<string> Missing(CompositionPlan plan, string sevenZip, string gameRoot)
        {
            return plan == null || plan.Package == null ? new List<string>() : Missing(plan.Package, plan.Files.Values.Select(f => f.Asset).ToList(), sevenZip, gameRoot);
        }
        // Every option of a mod (Install all variants)
        internal static List<string> Missing(ModPackage package, string sevenZip, string gameRoot)
        {
            return package == null ? new List<string>() : Missing(package, package.Components.SelectMany(c => c.Assets).ToList(), sevenZip, gameRoot);
        }
        private static List<string> Missing(ModPackage package, List<NativeAsset> files, string sevenZip, string gameRoot)
        {
            return Judge(delegate
            {
                List<NativeAsset> materials = files.Where(a => Material.IsMatch(a.DestinationPath) && a.Size <= LargestMaterial).ToList();
                Dictionary<string, List<string>> known = read.GetOrCreateValue(package);
                lock (known)
                {
                    List<NativeAsset> unread = materials.Where(a => !known.ContainsKey(a.EntryPath)).ToList();
                    if (unread.Count > 0)
                        using (var reader = new SourceReader(package.SourcePath, sevenZip, package.PreviewEntries, package.PreviewSourceStamp))
                            foreach (NativeAsset a in unread)
                            {
                                OperationContext.ThrowIfCancellationRequested();
                                known[a.EntryPath] = Named(reader.ReadBytes(a.EntryPath, LargestMaterial));
                            }
                    return Missing(materials.SelectMany(a => known[a.EntryPath]), files.Select(a => a.DestinationPath), Lookup(gameRoot));
                }
            });
        }
        // An installed outfit's folder
        internal static List<string> MissingIn(string outfitFolder, IEnumerable<string> paths, string gameRoot)
        {
            return Judge(delegate
            {
                List<string> files = paths.ToList();
                var named = files.Where(p => Material.IsMatch(p)).Select(p => Safety.Under(outfitFolder, p)).Where(p => File.Exists(p) && new FileInfo(p).Length <= LargestMaterial).SelectMany(p => Named(File.ReadAllBytes(p))).ToList();
                return Missing(named, files, Lookup(gameRoot));
            });
        }
        private static List<string> Named(byte[] material) { return MaterialCheck.Textures(material).Where(t => Folder.IsMatch(t)).ToList(); }
        private static Func<Func<string, bool>> Lookup(string gameRoot) { return () => MaterialCheck.GameLookup(gameRoot); }
        // A note is never a reason an install or a check fails.
        private static List<string> Judge(Func<List<string>> work)
        {
            try { return work(); }
            catch (Exception ex)
            {
                if (!(ex is IOException || ex is InvalidDataException || ex is UnauthorizedAccessException || ex is ArgumentException)) throw;
                Program.LogLine("Base textures not checked (" + ex.GetType().Name + ": " + ex.Message + ").");
                return new List<string>();
            }
        }

        // named: textures the materials name; brought: the mod's own files. The game is read only when something is left.
        internal static List<string> Missing(IEnumerable<string> named, IEnumerable<string> brought, Func<Func<string, bool>> game)
        {
            var own = new HashSet<string>(brought.Select(p => Version.Replace(ModFixes.NormalizeNativePath(p), "")), StringComparer.OrdinalIgnoreCase);
            var packs = named.Distinct(StringComparer.OrdinalIgnoreCase).Where(t => Folder.IsMatch(t) && !own.Contains(t)).GroupBy(Pack).Where(g => g.Key != null).ToList();
            if (packs.Count == 0) return new List<string>();
            Func<string, bool> inGame = game();
            return inGame == null ? new List<string>() : packs.Where(g => !g.Any(inGame)).Select(g => g.Key).OrderBy(p => p, StringComparer.OrdinalIgnoreCase).ToList();
        }
        private static string Pack(string texture)
        {
            Match m = Folder.Match(texture); string fighter;
            return m.Success && Characters.ByCode.TryGetValue(m.Groups[1].Value, out fighter) ? fighter.Replace("A.K.I", "AKI") + " C" + m.Groups[2].Value : null;   // as the packs are named
        }

        internal const string Marker = "Base textures missing";
        internal static string Short(List<string> packs) { return String.Format("Base textures missing: {0}", String.Join(", ", packs)); }
        // For one line of the window; the Report has the whole note
        internal static string SeeReport(List<string> packs) { return packs.Count == 0 ? "" : String.Format("Base textures missing: {0} · see Report", String.Join(", ", packs)); }
        internal static string Note(List<string> packs)
        {
            return packs == null || packs.Count == 0 ? "" : packs.Count == 1
                ? String.Format("Base textures missing. Install “!BASE: {0} ORIGINAL TEXTURE FILES” (by robhal) with Replace original. Without it this outfit does not work in the game.", packs[0])
                : String.Format("Base textures missing: {0}. Install the “ORIGINAL TEXTURE FILES” pack of each (by robhal) with Replace original. Without them this outfit does not work in the game.", String.Join(", ", packs));
        }
    }
}
