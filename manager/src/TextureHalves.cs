using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace SlotsInstaller
{
    // The game keeps most of its fighters' textures in two halves: a small one at the texture's own path (bit 0 of header byte 28 set)
    // and a sharp one under natives/stm/streaming/. Tested in the game on 28 Dec 2026: the header at the texture's own path decides. A
    // mod's whole texture (bit 0 clear) is shown as it is, up close too, with the game's sharp half beside it; a small half alone
    // brings up the game's sharp one. So a whole texture needs no copy and no warning. One thing can be made sharper: a texture
    // that is the game's own picture, byte for byte, at a lower resolution (chun costume, Nexus 3174). It is installed as the game's
    // own small half, so SF6 shows its sharp one. Any other texture, edited copies too, stays as the mod made it. The Slotsloader
    // does the same for extra outfits (game_own_texture, loader_core.cpp).
    internal static class TextureHalves
    {
        internal const string Product = "natives/stm/product/", Streaming = "natives/stm/streaming/product/";
        private const int Smallest = 256;   // under it a mask or a blank: a flat one can equal the game's by chance

        internal static string HighOf(string path)
        {
            return path.StartsWith(Product, StringComparison.OrdinalIgnoreCase) && path.IndexOf(".tex.", StringComparison.OrdinalIgnoreCase) >= 0 ? Streaming + path.Substring(Product.Length) : null;
        }
        private static bool IsTexture(byte[] b) { return b != null && b.Length >= 56 && b[0] == 'T' && b[1] == 'E' && b[2] == 'X' && b[3] == 0; }
        private static bool Whole(byte[] b) { return IsTexture(b) && (b[28] & 1) == 0; }
        private static byte[] Head(string file)   // zeros where the file is shorter
        {
            var head = new byte[56];
            using (var s = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            {
                int n = 0, got;
                while (n < head.Length && (got = s.Read(head, n, head.Length - n)) > 0) n += got;
            }
            return head;
        }
        // A small half: with none of the mod's own beside it, the game's sharp half is what shows up close.
        internal static bool SmallHalf(string file) { byte[] h = Head(file); return IsTexture(h) && !Whole(h); }

        // Whether GameCopy has to read the whole texture (the header alone rules out most).
        internal static bool MayBeGameCopy(string file, GameReference reference, string path)
        {
            byte[] h = Head(file);
            return Whole(h) && Math.Min(BitConverter.ToUInt16(h, 8), BitConverter.ToUInt16(h, 10)) >= Smallest && Beside(reference, path) != null;
        }
        // The path of the game's sharp half when this texture could stand in for the pair: null when the mod ships its own.
        private static string Beside(GameReference reference, string path)
        {
            if (reference == null || path == null) return null;
            string high = HighOf(ModFixes.NormalizeNativePath(path));
            if (high == null || (reference.ModPaths != null && reference.ModPaths.Any(p => ModFixes.NormalizeNativePath(p).Equals(high, StringComparison.OrdinalIgnoreCase)))) return null;
            return high;
        }
        // The game's own small half when the texture is the game's picture at a lower resolution than its sharp half; else null.
        internal static byte[] GameCopy(byte[] mod, GameReference reference, string path)
        {
            try { return Copy(mod, reference, path); }
            catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); return null; }
        }
        private static byte[] Copy(byte[] mod, GameReference reference, string path)
        {
            string high = Whole(mod) ? Beside(reference, path) : null;
            if (high == null) return null;
            int w = BitConverter.ToUInt16(mod, 8), h = BitConverter.ToUInt16(mod, 10);
            if (Math.Min(w, h) < Smallest) return null;
            byte[] sharp = null; byte[] found = null;
            foreach (byte[] small in Game(reference, ModFixes.NormalizeNativePath(path)))
            {
                if (!IsTexture(small) || Whole(small) || !SameFormat(mod, small) || BitConverter.ToUInt16(small, 8) > w) continue;
                bool size = BitConverter.ToUInt16(small, 8) == w && BitConverter.ToUInt16(small, 10) == h;
                if (size && !SameLevel(mod, small, 0)) continue;
                byte[] low = small;
                if (sharp == null) sharp = Game(reference, high).FirstOrDefault(x => Whole(x) && Pair(low, x));
                if (sharp == null || !Pair(small, sharp)) continue;
                if (size) return small;
                int gw = BitConverter.ToUInt16(sharp, 8), gh = BitConverter.ToUInt16(sharp, 10), level = 0;
                while ((gw >> level) > w) level++;
                if (level == 0 || (w << level) != gw || (h << level) != gh || !SameLevel(mod, sharp, level)) return null;
                if (found != null && !found.SequenceEqual(small)) return null;   // two turned-off rows fit: no guess
                found = small;
            }
            return found;
        }
        // Not through ReadGameFile: it keeps what it read, and a sharp half has 22 MB. With its row turned off (a replacement installed
        // over it, this mod itself too), every row that can have been it: the content tells which one is.
        private static IEnumerable<byte[]> Game(GameReference reference, string path)
        {
            byte[] b = reference.GameFile == null ? null : reference.GameFile(path);
            return b != null ? new[] { b } : reference.TurnedOffGameFiles == null ? new byte[0][] : reference.TurnedOffGameFiles(path);
        }
        // The small half says how many levels the sharp one adds (bits 13 to 15 of the flags).
        private static bool Pair(byte[] small, byte[] sharp)
        {
            int more = small[29] >> 5;
            return Whole(sharp) && SameFormat(small, sharp) && BitConverter.ToUInt16(small, 8) << more == BitConverter.ToUInt16(sharp, 8) && BitConverter.ToUInt16(small, 10) << more == BitConverter.ToUInt16(sharp, 10);
        }
        private static bool SameFormat(byte[] a, byte[] b) { return BitConverter.ToInt32(a, 16) == BitConverter.ToInt32(b, 16); }

        // Level 0 of the mod's texture against a level of the game's, row by row, each read by its own pitch.
        private static bool SameLevel(byte[] mod, byte[] game, int level)
        {
            long a, b; int pa, pb, bytes, rows, bytes2, rows2;
            if (!Level(mod, 0, out a, out pa, out bytes, out rows) || !Level(game, level, out b, out pb, out bytes2, out rows2) || bytes != bytes2 || rows != rows2) return false;
            for (int y = 0; y < rows; y++, a += pa, b += pb) for (int x = 0; x < bytes; x++) if (mod[a + x] != game[b + x]) return false;
            return true;
        }
        private static bool Level(byte[] t, int level, out long at, out int pitch, out int bytes, out int rows)
        {
            at = 0; pitch = bytes = rows = 0;
            long entry = 40 + 16L * level;
            if (t[14] > 1 || level >= t[15] / 16 || entry + 16 > t.Length) return false;
            int w = Math.Max(1, BitConverter.ToUInt16(t, 8) >> level), h = Math.Max(1, BitConverter.ToUInt16(t, 10) >> level), format = BitConverter.ToInt32(t, 16);
            if (format == 71 || format == 72 || format == 80) { bytes = (w + 3) / 4 * 8; rows = (h + 3) / 4; }
            else if (format == 77 || format == 78 || format == 83 || format == 98 || format == 99) { bytes = (w + 3) / 4 * 16; rows = (h + 3) / 4; }
            else if (format == 28 || format == 29 || format == 87 || format == 91) { bytes = w * 4; rows = h; }
            else return false;
            at = BitConverter.ToInt64(t, (int)entry); pitch = BitConverter.ToInt32(t, (int)entry + 8);
            return at >= 0 && pitch >= bytes && at + (long)pitch * (rows - 1) + bytes <= t.Length;
        }
    }
}
