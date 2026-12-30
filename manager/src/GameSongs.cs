using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 1.8 (the user, SiRN Training Room's "Choose Stage BGM": "is it possible to play these music too?"): an option can bring no song
    // but a small container file that points the stage at one of the game's own. Its name for the package is the song's name:
    // snd_pac_bgm_battle_esf030.user -> bgm_battle_esf030.spck, read from the game's files (never written anywhere).
    internal static class GameSongs
    {
        private const int ContainerLimit = 64 * 1024;
        private static readonly Regex Container = new Regex(@"/product/sound/resource/snd_container/cnt_bgm/(?:[^/]+/)*snd_cnt_bgm_[^/]*\.user\.\d+$", RegexOptions.IgnoreCase);
        private static readonly Regex Package = new Regex(@"snd_pac_(bgm_[a-z0-9_]+)\.user", RegexOptions.IgnoreCase);

        internal static NativeAsset ContainerOf(ModComponent c) { return c == null || c.IsDummy ? null : c.Assets.FirstOrDefault(a => a.Size > 0 && a.Size <= ContainerLimit && Container.IsMatch(a.DestinationPath.Replace('\\', '/'))); }
        internal static byte[] ReadContainer(SourceReader reader, NativeAsset a) { return reader.ReadBytes(a.EntryPath, ContainerLimit); }
        // The game's songs a container names, "bgm_battle_esf030", in its order
        internal static List<string> Names(byte[] container)
        {
            var names = new List<string>(); if (container == null) return names;
            for (int odd = 0; odd < 2; odd++)
                if (container.Length > odd) foreach (Match m in Package.Matches(Encoding.Unicode.GetString(container, odd, (container.Length - odd) & ~1))) names.Add(m.Groups[1].Value.ToLowerInvariant());
            return names.Distinct().ToList();
        }
        // The streamed package first: the other one can hold a beginning only
        private static IEnumerable<string> Paths(string name) { return new[] { "natives/stm/streaming/product/sound/wwise/", "natives/stm/product/sound/wwise/" }.Select(folder => folder + name + ".spck.1.x64"); }

        internal static bool Has(string gameRoot, byte[] container)
        {
            List<string> names = Names(container); if (names.Count == 0 || !Directory.Exists(gameRoot ?? "")) return false;
            GamePaks paks = null;
            foreach (string path in names.SelectMany(Paths))
            {
                if (File.Exists(Loose(gameRoot, path))) return true;
                if (paks == null) paks = GamePaks.Load(gameRoot);
                ulong hash = PakHash.PathHash(path); if (paks.Patches.Concat(paks.Writable).Any(p => p.Contains(hash))) return true;
            }
            return false;
        }
        // The song as the game would play it: a replacement's loose file, else the newest pak that has it
        internal static byte[] Read(string gameRoot, byte[] container)
        {
            GamePaks paks = null; InvalidDataException bad = null;
            foreach (string path in Names(container).SelectMany(Paths))
            {
                byte[] song = null; string loose = Loose(gameRoot, path);
                if (File.Exists(loose)) { if (new FileInfo(loose).Length <= WwiseAudio.FileLimit) song = File.ReadAllBytes(loose); }
                else
                {
                    if (paks == null) paks = GamePaks.Load(gameRoot);
                    ulong hash = PakHash.PathHash(path);
                    foreach (PakIndex p in Enumerable.Reverse(paks.Patches).Concat(paks.Writable)) { List<int> at = p.Find(hash); if (at.Count == 0) continue; PakEntry e = p.Entry(at[0]); if (e.DecompressedSize <= WwiseAudio.FileLimit) song = p.Read(e); break; }
                }
                if (song == null) continue;
                try { WwiseAudio.Open(song); return song; } catch (InvalidDataException ex) { bad = ex; }
            }
            throw bad ?? new InvalidDataException("The game has no song of that name.");
        }
        private static string Loose(string gameRoot, string path) { return Path.Combine(gameRoot ?? "", path.Replace('/', Path.DirectorySeparatorChar)); }
    }
}
