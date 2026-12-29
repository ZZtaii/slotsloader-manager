using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 19 Dec 2026 (player report, "Sirn Bison and Akuma Round Win Announcement": one clip stays silent). A Wwise media
    // bank (DIDX and DATA chunks) holds the sounds; an event bank (HIRC) says how each one plays, its codec included.
    // A sound saved in another codec than the one its event bank declares (PCM where the bank says Vorbis) plays silent
    // whichever way it is installed, because the game decodes it with the declared codec. Replace original warns, and
    // never refuses: the bank, the sound's codec and the declared one are named. The declarations read are the mod's
    // own event banks and, for a media bank the mod ships alone, the game's event bank of the same name (name_m ->
    // name_es or name_e). Only codecs both sides name for sure are compared (PCM, ADPCM, Vorbis); anything else is
    // left alone, as are banks of another layout than bank version 113 and later.
    internal static class SoundBanks
    {
        private const int ReadLimit = 64 * 1024 * 1024;

        internal static bool IsBank(string path) { return Regex.IsMatch(path ?? "", @"\.sbnk\.\d+\.x64$", RegexOptions.IgnoreCase); }

        // The event banks the game may pair with a media bank: name_m.sbnk.1.x64 -> name_es, name_e.
        internal static List<string> PartnerBanks(string mediaPath)
        {
            var result = new List<string>();
            Match m = Regex.Match(mediaPath ?? "", @"^(.*)_m(\.sbnk\.\d+\.x64)$", RegexOptions.IgnoreCase);
            if (m.Success) { result.Add(m.Groups[1].Value + "_es" + m.Groups[2].Value); result.Add(m.Groups[1].Value + "_e" + m.Groups[2].Value); }
            return result;
        }

        private static string PluginCodec(uint plugin)
        {
            switch (plugin) { case 0x00010001: return "PCM"; case 0x00020001: return "ADPCM"; case 0x00040001: return "Vorbis"; }
            return null;
        }
        private static string WemCodec(int tag)
        {
            switch (tag) { case 0x0001: case 0xFFFE: return "PCM"; case 0x0002: return "ADPCM"; case 0xFFFF: return "Vorbis"; }
            return null;
        }
        private static uint U32(byte[] b, long at) { return BitConverter.ToUInt32(b, (int)at); }
        private static bool FourCC(byte[] b, long at, string tag) { return at + 4 <= b.Length && Encoding.ASCII.GetString(b, (int)at, 4) == tag; }

        // The bank's chunks (tag, data offset, size), stopping at one that runs past the end; none without BKHD first.
        // cutData: only the bank's beginning is there, so its DATA chunk counts although it runs past the end.
        private static List<KeyValuePair<string, long[]>> Chunks(byte[] b, bool cutData = false)
        {
            var result = new List<KeyValuePair<string, long[]>>();
            if (b == null || b.Length < 12 || !FourCC(b, 0, "BKHD")) return result;
            long at = 0;
            while (at + 8 <= b.Length)
            {
                long size = U32(b, at + 4);
                if (at + 8 + size > b.Length && !(cutData && FourCC(b, at, "DATA"))) break;
                result.Add(new KeyValuePair<string, long[]>(Encoding.ASCII.GetString(b, (int)at, 4), new[] { at + 8, size }));
                at += 8 + size;
            }
            return result;
        }
        private static bool KnownLayout(byte[] b) { return b != null && b.Length >= 12 && FourCC(b, 0, "BKHD") && U32(b, 8) >= 113 && U32(b, 8) < 1000; }

        // Media id -> the codec its sound object declares (CAkSound: id, plugin, stream type, source id ...).
        internal static Dictionary<uint, string> Declared(byte[] bank)
        {
            var result = new Dictionary<uint, string>();
            if (!KnownLayout(bank)) return result;
            foreach (var chunk in Chunks(bank).Where(c => c.Key == "HIRC"))
            {
                long at = chunk.Value[0], end = chunk.Value[0] + chunk.Value[1];
                if (at + 4 > end) continue;
                uint count = U32(bank, at); at += 4;
                for (uint i = 0; i < count && at + 5 <= end; i++)
                {
                    byte type = bank[at]; long size = U32(bank, at + 1), data = at + 5;
                    if (data + size > end) break;
                    if (type == 2 && size >= 17)
                    {
                        string codec = PluginCodec(U32(bank, data + 4));
                        uint source = U32(bank, data + 9);
                        if (codec != null && !result.ContainsKey(source)) result[source] = codec;
                    }
                    at = data + size;
                }
            }
            return result;
        }

        // Where each sound a media bank holds is in it: offset and size (WwiseAudio.cs, which may have only its beginning).
        internal static List<long[]> MediaRanges(byte[] bank)
        {
            var result = new List<long[]>();
            if (!KnownLayout(bank)) return result;
            var chunks = Chunks(bank, true);
            var didx = chunks.FirstOrDefault(c => c.Key == "DIDX"); var data = chunks.FirstOrDefault(c => c.Key == "DATA");
            if (didx.Value == null || data.Value == null) return result;
            for (long e = didx.Value[0]; e + 12 <= didx.Value[0] + didx.Value[1]; e += 12) result.Add(new[] { data.Value[0] + U32(bank, e + 4), (long)U32(bank, e + 8) });
            return result;
        }

        // Media id -> the codec of each sound a media bank holds (its WEM's format tag).
        internal static Dictionary<uint, string> Media(byte[] bank)
        {
            var result = new Dictionary<uint, string>();
            if (!KnownLayout(bank)) return result;
            var chunks = Chunks(bank);
            var didx = chunks.FirstOrDefault(c => c.Key == "DIDX"); var data = chunks.FirstOrDefault(c => c.Key == "DATA");
            if (didx.Value == null || data.Value == null) return result;
            for (long e = didx.Value[0]; e + 12 <= didx.Value[0] + didx.Value[1]; e += 12)
            {
                uint id = U32(bank, e); long start = data.Value[0] + U32(bank, e + 4), size = U32(bank, e + 8);
                if (start + size > data.Value[0] + data.Value[1] || size < 20 || !FourCC(bank, start, "RIFF") || !FourCC(bank, start + 8, "WAVE")) continue;
                for (long at = start + 12; at + 8 <= start + size; )
                {
                    long length = U32(bank, at + 4);
                    if (FourCC(bank, at, "fmt ")) { if (length >= 2 && at + 10 <= start + size) { string codec = WemCodec(BitConverter.ToUInt16(bank, (int)at + 8)); if (codec != null) result[id] = codec; } break; }
                    at += 8 + length + (length & 1);
                }
            }
            return result;
        }

        // 19 Dec 2026 (review): the plan is checked again on every tick, so what a bank declares and holds is kept per file
        // (path, size and date) and per game bank (the game build's stamp): a check again reads no bank twice.
        private sealed class Parsed { internal Dictionary<uint, string> Declared, Media; }
        private static readonly object CacheLock = new object();
        private static readonly Dictionary<string, Parsed> FileCache = new Dictionary<string, Parsed>(StringComparer.OrdinalIgnoreCase);
        private static readonly Dictionary<string, Dictionary<uint, string>> GameCache = new Dictionary<string, Dictionary<uint, string>>(StringComparer.OrdinalIgnoreCase);
        private static Parsed ParseFile(string file)
        {
            var info = new FileInfo(file);
            string key = info.FullName + "|" + info.Length + "|" + info.LastWriteTimeUtc.Ticks;
            lock (CacheLock) { Parsed known; if (FileCache.TryGetValue(key, out known)) return known; }
            byte[] b = info.Length <= ReadLimit ? File.ReadAllBytes(file) : null;
            var parsed = new Parsed { Declared = Declared(b), Media = Media(b) };
            lock (CacheLock) { if (FileCache.Count >= 256) FileCache.Clear(); FileCache[key] = parsed; }
            return parsed;
        }
        private static Dictionary<uint, string> GameDeclared(Func<string, byte[]> gameFile, string gameKey, string path)
        {
            string key = String.IsNullOrEmpty(gameKey) ? null : gameKey + "|" + path;
            if (key != null) lock (CacheLock) { Dictionary<uint, string> known; if (GameCache.TryGetValue(key, out known)) return known; }
            byte[] game = null;
            try { game = gameFile(path); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return new Dictionary<uint, string>(); }
            Dictionary<uint, string> declared = Declared(game);
            if (key != null) lock (CacheLock) { if (GameCache.Count >= 256) GameCache.Clear(); GameCache[key] = declared; }
            return declared;
        }

        // The warnings for a mod's banks: `files` maps each bank's natives path (lower case, as NormalizeNativePath
        // gives) to the file to read; `gameFile` reads a game file by that path (null: none is read), `gameKey` names
        // the game build for the cache (null: game banks are not kept).
        internal static List<string> Mismatches(IDictionary<string, string> files, Func<string, byte[]> gameFile, string gameKey = null)
        {
            var lines = new List<string>();
            if (files == null || files.Count == 0) return lines;
            var parsed = new Dictionary<string, Parsed>(StringComparer.OrdinalIgnoreCase);
            foreach (string path in files.Keys) parsed[path] = ParseFile(files[path]);
            var declared = new Dictionary<uint, string>();
            foreach (string path in files.Keys.OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
                foreach (var pair in parsed[path].Declared) if (!declared.ContainsKey(pair.Key)) declared[pair.Key] = pair.Value;
            foreach (string path in files.Keys.OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
            {
                OperationContext.ThrowIfCancellationRequested();
                Dictionary<uint, string> media = parsed[path].Media;
                if (media.Count == 0) continue;
                var known = new Dictionary<uint, string>(declared);
                if (gameFile != null)
                    foreach (string partner in PartnerBanks(path).Where(p => !files.ContainsKey(p)))
                        foreach (var pair in GameDeclared(gameFile, gameKey, partner)) if (!known.ContainsKey(pair.Key)) known[pair.Key] = pair.Value;
                string name = Path.GetFileName(path);
                foreach (var group in media.Where(m => known.ContainsKey(m.Key) && known[m.Key] != m.Value).GroupBy(m => m.Value + "|" + known[m.Key]))
                {
                    string[] codecs = group.Key.Split('|'); int n = group.Count();
                    lines.Add(String.Format(n == 1 ? "{0}: 1 sound is {1} where its event bank expects {2}; the game may play it silent." : "{0}: {3} sounds are {1} where their event bank expects {2}; the game may play them silent.", name, codecs[0], codecs[1], n));
                }
            }
            return lines;
        }
    }
}
