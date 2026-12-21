using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 3 Dec 2026 (the user, with Elena Christie Cosplay and Ingrid Shiori Novella: "if we can detect character swaps in
    // one more zip, then we can skip duplicate ones and just have it install once ... Same for the install all variants
    // option"). Authors often ship one look several times, once per costume of the fighter ("C1", "C2", "C3"), so it can
    // replace any of them. Installed as one extra outfit, each costume folder became an outfit of its own in the game, and
    // Install all variants built every one. Such a copy is told by its meshes and textures: every one of them in one
    // costume's options has the same name (the costume number aside), size and checksum as one of another costume's
    // options. Material files can't tell (they name their own costume's textures). The costume with the most meshes is
    // kept (then the lowest number); the copies are left out. Options for no costume folder (shared textures, only the
    // 000 folder) or for several are never copies.
    // Release review, 3 Dec 2026: a copy must ship the body mesh (part 01). A hairstyle, weapons or a body texture made for
    // each costume (Classic Ken hairstyle, Yasmine Weapons Collection, Ripped Female Fighters) sits on that costume's own
    // clothes in the game, so each is a look of its own; a recolor with the same mesh has other textures.
    internal static class CostumeSwaps
    {
        private static readonly Regex CostumeFolder = new Regex(@"(?:^|/)model/esf/(esf\d{3})/(\d{3})/", RegexOptions.IgnoreCase);
        private static readonly Regex Number = new Regex(@"(esf\d{3})([/_])\d{3}(?=[/_])", RegexOptions.IgnoreCase);
        internal static readonly Regex BodyMesh = new Regex(@"(?:^|/)model/esf/esf\d{3}/\d{3}/01/[^/]+\.mesh\.", RegexOptions.IgnoreCase);

        private sealed class Costume
        {
            internal string Key;                                   // "esf029/001"
            internal bool Body;                                    // ships the body mesh (part 01)
            internal List<ModComponent> Options = new List<ModComponent>();
            internal HashSet<string> Meshes = new HashSet<string>(StringComparer.Ordinal), Textures = new HashSet<string>(StringComparer.Ordinal);
        }

        // The costume folder ("esf029/001") an option's files are for, or null (none besides 000, or several)
        internal static string CostumeOf(ModComponent c)
        {
            var found = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (NativeAsset a in c.Assets)
            {
                Match m = CostumeFolder.Match((a.DestinationPath ?? "").Replace('\\', '/'));
                if (m.Success && m.Groups[2].Value != "000") found.Add(m.Groups[1].Value.ToLowerInvariant() + "/" + m.Groups[2].Value);
            }
            return found.Count == 1 ? found.First() : null;
        }
        private static string Shape(NativeAsset a)
        {
            return Number.Replace((a.DestinationPath ?? "").Replace('\\', '/').ToLowerInvariant(), "$1$2*") + "|" + a.Size + "|" + (a.Crc.HasValue ? a.Crc.Value.ToString() : "");
        }

        // The options of `options` (one mod's options with files) that only repeat another costume's look
        internal static List<ModComponent> Of(IEnumerable<ModComponent> options)
        {
            var costumes = new Dictionary<string, Costume>(StringComparer.OrdinalIgnoreCase);
            foreach (ModComponent c in (options ?? new ModComponent[0]).Where(c => c != null && !c.IsDummy && c.Assets.Count > 0))
            {
                string key = CostumeOf(c); if (key == null) continue;
                Costume k; if (!costumes.TryGetValue(key, out k)) costumes[key] = k = new Costume { Key = key };
                k.Options.Add(c);
                foreach (NativeAsset a in c.Assets)
                {
                    string path = (a.DestinationPath ?? "").Replace('\\', '/');
                    if (path.IndexOf(".mesh.", StringComparison.OrdinalIgnoreCase) >= 0) { k.Meshes.Add(Shape(a)); if (BodyMesh.IsMatch(path)) k.Body = true; }
                    else if (path.IndexOf(".tex.", StringComparison.OrdinalIgnoreCase) >= 0) k.Textures.Add(Shape(a));
                }
            }
            var copies = new List<ModComponent>();
            if (costumes.Count < 2) return copies;
            var kept = new List<Costume>();
            foreach (Costume k in costumes.Values.OrderByDescending(k => k.Meshes.Count).ThenBy(k => k.Key, StringComparer.Ordinal))
            {
                string fighter = k.Key.Substring(0, k.Key.IndexOf('/'));
                bool copy = k.Body && kept.Any(o => o.Key.StartsWith(fighter + "/", StringComparison.OrdinalIgnoreCase)
                    && k.Meshes.IsSubsetOf(o.Meshes) && k.Textures.IsSubsetOf(o.Textures));
                if (copy) copies.AddRange(k.Options); else kept.Add(k);
            }
            return copies;
        }

        // "Outfit 2 and 3": the costumes the copies were for
        internal static string Outfits(IEnumerable<ModComponent> copies)
        {
            List<int> numbers = copies.Select(CostumeOf).Where(k => k != null).Select(k => Int32.Parse(k.Substring(k.IndexOf('/') + 1))).Distinct().OrderBy(n => n).ToList();
            if (numbers.Count == 0) return "other outfits";
            return numbers.Count == 1 ? String.Format("Outfit {0}", numbers[0]) : String.Format("Outfits {0} and {1}", String.Join(Lang.ListComma, numbers.Take(numbers.Count - 1)), numbers[numbers.Count - 1]);
        }
        // One line for the install ways and the result: what is left out and why
        internal static string Note(IList<ModComponent> copies) { return Note(copies, false); }
        // `inList`: the form for a list of notes ("left out …", no full stop). Whole sentences, so each language words them.
        internal static string Note(IList<ModComponent> copies, bool inList)
        {
            if (copies == null || copies.Count == 0) return null;
            string format = copies.Count == 1
                ? (inList ? "left out 1 option that only repeats this look for {1}" : "Leaves out 1 option that only repeats this look for {1}.")
                : (inList ? "left out {0} options that only repeat this look for {1}" : "Leaves out {0} options that only repeat this look for {1}.");
            return String.Format(format, copies.Count, Outfits(copies));
        }
    }
}
