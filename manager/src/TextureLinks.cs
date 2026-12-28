using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 28 Dec 2026 (the user: "Build the swaps"): robhal's swaps, such as "Mai C1 Curvy swap to Ryu C1", ship models and materials only.
    // The materials name their textures in a folder the game never had (Product/Model/esf/esf028/C01/01/esf028_000_01_Body_ALBD.tex); his
    // pack "Mai C1 OriginalTextureFiles" puts copies of the game's textures there. Without the pack the links lead nowhere, and Replace
    // original needed it. The file name says where the game keeps the same picture (esf028/000/01/), so a link that leads nowhere is
    // pointed there; the same for the face's wrinkle data (FacialBlend_UV.gpbf), which the packs hold too. In the user's 20 packs 862 of 864
    // textures and all 16 .gpbf are the game's own files byte for byte. A link that finds its texture, the mod's own or an installed pack's, is never touched. Extra outfits are not:
    // Slotsloader fills the textures in there (fill_missing_textures, loader_core.cpp), and the reference has no InGame.
    internal static class TextureLinks
    {
        private static readonly Regex Folder = new Regex(@"^natives/stm/product/model/esf/esf\d{3}/c0*\d{1,2}/", RegexOptions.CultureInvariant);
        private static readonly Regex OwnName = new Regex(@"^(esf\d{3})_(\d{3})_(\d{2})_.+\.(?:tex|gpbf)$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        internal const string Kind = "texturelink";

        // "@Product\Model/esf//esf028/x_ALBD.tex" -> "natives/stm/product/model/esf/esf028/x_albd.tex", as the game reads it
        internal static string Key(string link) { return "natives/stm/" + Regex.Replace(link.Replace('\\', '/').TrimStart('@', '/', ' ').ToLowerInvariant(), "/+", "/"); }
        internal static string Bare(string path) { return Regex.Replace(ModFixes.NormalizeNativePath(path), @"\.\d+$", "").Replace("natives/stm/streaming/", "natives/stm/"); }
        internal static bool InPackFolder(string path) { return Folder.IsMatch(Bare(path)); }

        // The game's own place of a texture named in such a folder, by its file name; null when the name is not one of the game's
        internal static string OwnPlace(string link)
        {
            if (!Folder.IsMatch(Key(link))) return null;
            string name = link.Substring(link.LastIndexOfAny(new[] { '/', '\\' }) + 1); Match m = OwnName.Match(name);
            return m.Success ? "Product/Model/esf/" + m.Groups[1].Value.ToLowerInvariant() + "/" + m.Groups[2].Value + "/" + m.Groups[3].Value + "/" + name : null;
        }
        // Where a link that leads nowhere goes now; null when it is left as it is. own: the mod's textures, bare.
        internal static string Target(string link, ICollection<string> own, Func<string, bool> inGame)
        {
            string place = OwnPlace(link);
            return place != null && !own.Contains(Key(link)) && !inGame(Key(link)) && (own.Contains(Key(place)) || inGame(Key(place))) ? place : null;
        }

        internal static FixResult Repair(ref byte[] data, GameReference reference)
        {
            if (reference == null || reference.InGame == null) return null;
            List<MdfLink> links = Mdf2File.Links(data);
            if (links == null || !links.Any(l => OwnPlace(l.Path) != null)) return null;
            var own = new HashSet<string>((reference.ModPaths ?? new string[0]).Select(Bare), StringComparer.OrdinalIgnoreCase);
            var written = new Dictionary<string, long>(StringComparer.Ordinal); var added = new List<byte>(); var moved = new List<KeyValuePair<string, string>>(); int count = 0; byte[] fresh = null;
            foreach (MdfLink link in links)
            {
                string place = Target(link.Path, own, reference.InGame);
                if (place == null) continue;
                if (fresh == null) { fresh = (byte[])data.Clone(); if (data.Length % 2 != 0) added.Add(0); }
                long at;   // the new path goes to the end of the file and the link points at it: every other byte stays the mod's (as the loader's mdf2_rebind_textures)
                if (!written.TryGetValue(place, out at)) { written[place] = at = data.Length + added.Count; added.AddRange(Encoding.Unicode.GetBytes(place + "\0")); }
                BitConverter.GetBytes(at).CopyTo(fresh, link.At); count++; moved.Add(new KeyValuePair<string, string>(Key(link.Path), Key(place)));
            }
            if (count == 0) return null;
            data = fresh.Concat(added).ToArray();
            return new FixResult { Kind = Kind, Count = count, Changed = true, Moved = moved, Message = String.Format(count == 1 ? "1 link of a material led nowhere: it uses the game's own file now" : "{0} links of a material led nowhere: they use the game's own files now", count) };
        }
        // 28 Dec 2026 (the user: "warn only when an installed mod replaced the textures"): a link now uses the game's own texture, and
        // where another installed mod replaced that one, the swap shows the mod's picture; the pack holds the original. One line for
        // each pack and mod. replacedBy: the installed mod that replaced a bare path, or null. Only a warning: Install stays available.
        internal static List<string> ReplacedNotes(IEnumerable<FixResult> fixes, IEnumerable<string> modPaths, Func<string, string> replacedBy)
        {
            var own = new HashSet<string>(modPaths.Select(Bare), StringComparer.OrdinalIgnoreCase); var notes = new List<string>();
            foreach (var link in fixes.Where(f => f.Moved != null).SelectMany(f => f.Moved).Distinct().OrderBy(l => l.Key, StringComparer.Ordinal))
            {
                Match pack = Regex.Match(link.Key, @"/esf(\d{3})/c0*(\d{1,2})/"); string mod = pack.Success && !own.Contains(link.Value) ? replacedBy(link.Value) : null, fighter;
                if (mod == null) continue;
                if (!Characters.ByCode.TryGetValue(pack.Groups[1].Value, out fighter)) fighter = "esf" + pack.Groups[1].Value;
                string note = String.Format("This swap uses {0} Outfit {1}'s textures, which '{2}' has replaced. Install the {0} C{1} texture pack first to keep the original look.", fighter, pack.Groups[2].Value, mod);
                if (!notes.Contains(note)) notes.Add(note);
            }
            return notes;
        }
        internal static bool IsNote(string text) { return text.StartsWith("This swap uses ", StringComparison.Ordinal); }
        // What the cached check of an open mod depends on: the pack folders in the game folder, with when each last changed
        internal static string State(string gameRoot)
        {
            string esf = Path.Combine(gameRoot, @"natives\stm\product\model\esf"); if (!Directory.Exists(esf)) return "";
            return String.Join(",", Directory.GetDirectories(esf).SelectMany(d => Directory.GetDirectories(d, "c*")).SelectMany(d => new[] { d }.Concat(Directory.GetDirectories(d))).Select(d => d.Substring(esf.Length) + ":" + Directory.GetLastWriteTimeUtc(d).Ticks).OrderBy(x => x, StringComparer.OrdinalIgnoreCase));
        }
        // An installed replacement whose links lead nowhere: installed before this repair, or its pack is gone since
        internal static string InstalledNote(string gameRoot, IEnumerable<string> placed, IEnumerable<string> all)
        {
            var reference = new GameReference { ModPaths = all.ToList() }; reference.UseLinks(gameRoot, null); int links = 0;
            FitCheck.Safely(delegate
            {
                foreach (string file in placed.Where(MaterialUpdate.IsMaterial).Select(p => Safety.Under(gameRoot, p)).Where(p => File.Exists(p) && new FileInfo(p).Length <= 64 * 1024 * 1024))
                { byte[] data = File.ReadAllBytes(file); FixResult fix = Repair(ref data, reference); if (fix != null) links += fix.Count; }
                return null;
            });
            return links == 0 ? null : "Textures missing: this mod needs a texture pack that is not installed. Install the mod again: it uses the game's own textures then.";
        }
    }
    internal sealed class MdfLink { internal string Material = "", Path = ""; internal int At; }   // At: where the file keeps the path's offset
}
