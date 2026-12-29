using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;

namespace SlotsInstaller
{
    // 30 Dec 2026 (the user: "for stages that have BGM, if its easy to preview the bgm then that could be cool"): the songs
    // stage mods carry, decoded for the Mod library's Play button (MainFormMusic.cs). A song is one Wwise media (.wem, a RIFF
    // file) inside a package (.spck, AKPK) or a sound bank (.sbnk). Codecs: Wwise Vorbis (0xFFFF), PCM (0xFFFE, 0x0001) and
    // Wwise IMA ADPCM (0x0002; the layout in stages/loader/music_wem.hpp). Always read as 16-bit stereo, block by block.
    // Everything in the file is checked before it is used: damaged data ends in an InvalidDataException or in an early end.
    internal abstract class WwiseAudio
    {
        internal const int FileLimit = 192 * 1024 * 1024, StartBytes = 64 * 1024;
        internal int Rate, Channels, Codec;
        internal long Frames;               // the length the file states
        protected byte[] Data;
        // Fills `stereo` with up to stereo.Length / 2 frames; 0 at the end.
        internal abstract int Read(short[] stereo);

        internal static WwiseAudio Open(byte[] file)
        {
            int start, length; Find(file, out start, out length);
            return OpenWem(file, start, length, false);
        }
        // Whether a file that begins like this holds a song Open can play (its first StartBytes are enough).
        internal static bool Playable(byte[] beginning)
        {
            try { int start, length; Find(beginning, out start, out length); return OpenWem(beginning, start, length, true) != null; }
            catch (InvalidDataException) { return false; }
        }

        private static InvalidDataException Bad(string what) { return new InvalidDataException("The song can't be played: " + what + "."); }
        private static bool Tag(byte[] b, long at, string tag) { return at >= 0 && at + 4 <= b.Length && b[at] == tag[0] && b[at + 1] == tag[1] && b[at + 2] == tag[2] && b[at + 3] == tag[3]; }
        private static uint U32(byte[] b, long at) { if (at < 0 || at + 4 > b.Length) throw Bad("it is cut off"); return BitConverter.ToUInt32(b, (int)at); }
        private static int U16(byte[] b, long at) { if (at < 0 || at + 2 > b.Length) throw Bad("it is cut off"); return BitConverter.ToUInt16(b, (int)at); }

        // The largest sound of a package or bank: the whole song, beside short intros or effects.
        private static void Find(byte[] b, out int start, out int length)
        {
            long at = -1, size = 0;
            if (b == null) throw Bad("it is empty");
            if (Tag(b, 0, "RIFF")) { at = 0; size = 8L + U32(b, 4); }
            else if (Tag(b, 0, "AKPK"))
            {
                // Sizes of the language, bank and stream tables, then the tables; a row: id, block, size, first block, language
                long table = 0x1CL + U32(b, 0x0C) + U32(b, 0x10), rows = Math.Min(U32(b, table), U32(b, 0x14) / 20);
                for (long i = 0, row = table + 4; i < rows && row + 20 <= b.Length; i++, row += 20)
                {
                    long s = U32(b, row + 8), o = (long)U32(b, row + 4) * U32(b, row + 12);
                    if (s > size && Tag(b, o, "RIFF")) { at = o; size = s; }
                }
            }
            else
                foreach (long[] media in SoundBanks.MediaRanges(b))
                    if (media[1] > size && Tag(b, media[0], "RIFF")) { at = media[0]; size = media[1]; }
            if (at < 0 || at >= b.Length) throw Bad("no sound was found in it");
            start = (int)at; length = (int)Math.Min(size, Int32.MaxValue);
        }

        // `startOnly`: only the header is there. The length asked for may run past it; the sound itself is not opened.
        private static WwiseAudio OpenWem(byte[] b, int start, int length, bool startOnly)
        {
            if (!Tag(b, start, "RIFF") || !Tag(b, start + 8L, "WAVE")) throw Bad("no sound was found in it");
            long end = (long)start + length, fmt = -1, fmtSize = 0, data = -1, dataSize = 0;
            for (long at = start + 12L; at + 8 <= Math.Min(end, b.Length); )
            {
                long size = U32(b, at + 4);
                if (Tag(b, at, "fmt ") && fmt < 0) { fmt = at + 8; fmtSize = size; }
                else if (Tag(b, at, "data")) { data = at + 8; dataSize = size; break; }
                at += 8 + size + (size & 1);
            }
            // A bank often holds only the first seconds of a song that is streamed from its package: not a song to play
            if (fmt < 0 || data < 0 || fmtSize < 16 || data + dataSize > end || (!startOnly && data + dataSize > b.Length)) throw Bad("only a part of it is here");
            int codec = U16(b, fmt), channels = U16(b, fmt + 2), block = U16(b, fmt + 12), bits = U16(b, fmt + 14); uint rate = U32(b, fmt + 4);
            if (channels < 1 || channels > 8 || rate < 8000 || rate > 192000 || dataSize < 1) throw Bad("unknown sound format");
            WwiseAudio song = null;
            if (codec == 0xFFFF && fmtSize == 0x42) song = new Vorbis();
            else if ((codec == 0xFFFE || codec == 1) && bits == 16 && block == channels * 2) song = new Pcm { Block = block, Frames = dataSize / block };
            else if (codec == 2 && bits == 4 && block == channels * 0x24) song = new Adpcm { Block = block, Frames = dataSize / block * 64 };
            if (song == null) throw Bad("unknown sound format");
            song.Codec = codec; song.Rate = (int)rate; song.Channels = channels; song.Data = b;
            if (!startOnly) song.Start(fmt, (int)data, (int)(data + dataSize));
            return song;
        }
        protected abstract void Start(long fmt, int data, int end);

        // One frame's channels to left and right: mono on both sides, more than two as front plus the others at -3 dB.
        protected static void Mix(float[] channels, int count, out float left, out float right)
        {
            left = channels[0]; right = count > 1 ? channels[1] : left;
            for (int c = 2; c < count; c++) if ((c & 1) == 0) left += channels[c] * 0.7071f; else right += channels[c] * 0.7071f;
        }
        protected static short Clip(float v) { return v >= 32767f ? (short)32767 : v <= -32768f ? (short)-32768 : (short)Math.Round(v); }

        private sealed class Pcm : WwiseAudio
        {
            internal int Block; private int at, end; private float[] frame;
            protected override void Start(long fmt, int data, int stop) { at = data; end = stop; frame = new float[Channels]; }
            internal override int Read(short[] stereo)
            {
                int n = 0;
                for (; n < stereo.Length / 2 && at + Block <= end; n++, at += Block)
                {
                    for (int c = 0; c < Channels; c++) frame[c] = BitConverter.ToInt16(Data, at + c * 2);
                    float l, r; Mix(frame, Channels, out l, out r); stereo[n * 2] = Clip(l); stereo[n * 2 + 1] = Clip(r);
                }
                return n;
            }
        }

        // 64 samples per block and channel: the first as it is with the step index, then 63 nibbles, low one first.
        private sealed class Adpcm : WwiseAudio
        {
            private static readonly int[] Steps = MakeSteps(), Index = { -1, -1, -1, -1, 2, 4, 6, 8 };
            private static int[] MakeSteps()
            {
                return new[] { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
                    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
            }
            internal int Block; private int at, end, left; private float[] frame; private float[][] block;
            protected override void Start(long fmt, int data, int stop) { at = data; end = stop; frame = new float[Channels]; block = Enumerable.Range(0, Channels).Select(c => new float[64]).ToArray(); }
            private bool Next()
            {
                if (at + Block > end) return false;
                for (int c = 0; c < Channels; c++)
                {
                    int p = at + c * 0x24, value = BitConverter.ToInt16(Data, p), step = Math.Min((int)Data[p + 2], 88);
                    block[c][0] = value;
                    for (int i = 0; i < 63; i++)
                    {
                        int code = (Data[p + 4 + i / 2] >> ((i & 1) * 4)) & 15, d = ((code & 7) * 2 + 1) * Steps[step] >> 3;
                        value = Math.Max(-32768, Math.Min(32767, (code & 8) != 0 ? value - d : value + d));
                        step = Math.Max(0, Math.Min(88, step + Index[code & 7]));
                        block[c][i + 1] = value;
                    }
                }
                at += Block; left = 64; return true;
            }
            internal override int Read(short[] stereo)
            {
                int n = 0;
                for (; n < stereo.Length / 2 && (left > 0 || Next()); n++, left--)
                {
                    for (int c = 0; c < Channels; c++) frame[c] = block[c][64 - left];
                    float l, r; Mix(frame, Channels, out l, out r); stereo[n * 2] = Clip(l); stereo[n * 2 + 1] = Clip(r);
                }
                return n;
            }
        }

        // Vorbis I as Wwise stores it: no Ogg pages and no headers; a 2-byte length before each packet, a short setup packet
        // whose codebooks are numbers into a library (assets\wwise-codebooks.bin.gz), and audio packets without their type bit
        // and without the window bits of a long block, which follow from the packets beside it.
        private sealed class Vorbis : WwiseAudio
        {
            private struct Bits
            {
                private readonly byte[] b; private long at; private readonly long end; internal bool Over;
                internal Bits(byte[] data, int start, int length) { b = data; at = start * 8L; end = (start + (long)length) * 8; Over = false; }
                internal int Peek(int count)   // up to 24 bits; zeros past the end
                {
                    int i = (int)(at >> 3), last = (int)(end >> 3), shift = (int)(at & 7); uint v = 0;
                    if (i + 3 < last) v = (uint)(b[i] | b[i + 1] << 8 | b[i + 2] << 16 | b[i + 3] << 24);
                    else for (int k = 0; k < 4 && i + k < last; k++) v |= (uint)b[i + k] << (8 * k);
                    return (int)((v >> shift) & ((1u << count) - 1));
                }
                internal void Skip(int count) { if (at + count > end) { Over = true; at = end; } else at += count; }
                internal int Read(int count) { if (count == 0) return 0; int v = Peek(count); Skip(count); return Over ? 0 : v; }
                internal uint Read32() { uint low = (uint)Read(16); return low | (uint)Read(16) << 16; }
            }

            private sealed class Book
            {
                internal int Dimensions, Entries;
                internal float[] Values;            // Entries x Dimensions; null: numbers only
                private const int Quick = 10;
                private readonly int[] quick = new int[1 << Quick];   // by the next 10 bits: (entry + 1) << 5 | length; 0: longer or none
                private readonly List<int[]> tree = new List<int[]> { new int[2] };   // node -> children: > 0 node, < 0 ~entry
                private static int Log(int v) { int n = 0; while (v > 0) { n++; v >>= 1; } return n; }

                internal Book(byte[] packed, int start, int length)
                {
                    var r = new Bits(packed, start, length);
                    Dimensions = r.Read(4); Entries = r.Read(14);
                    if (Dimensions < 1 || Entries < 1) throw Bad("damaged codebook");
                    var lengths = new byte[Entries];
                    if (r.Read(1) != 0)
                        for (int at = 0, len = r.Read(5) + 1; at < Entries; len++)
                        {
                            int n = r.Read(Log(Entries - at));
                            if (r.Over || len > 32 || n > Entries - at) throw Bad("damaged codebook");
                            while (n-- > 0) lengths[at++] = (byte)len;
                        }
                    else
                    {
                        int width = r.Read(3); bool sparse = r.Read(1) != 0;
                        for (int i = 0; i < Entries; i++) if (!sparse || r.Read(1) != 0) lengths[i] = (byte)(r.Read(width) + 1);
                    }
                    if (r.Read(1) != 0)
                    {
                        float min = Float(r.Read32()), step = Float(r.Read32()); int width = r.Read(4) + 1; bool sequence = r.Read(1) != 0;
                        int count = 1; while (Power(count + 1, Dimensions) <= Entries) count++;
                        var value = new float[count]; for (int i = 0; i < count; i++) value[i] = r.Read(width) * step + min;
                        Values = new float[Entries * Dimensions];
                        for (int e = 0; e < Entries; e++)
                        {
                            float last = 0; int rest = e;
                            for (int d = 0; d < Dimensions; d++, rest /= count) { float v = value[rest % count] + last; Values[e * Dimensions + d] = v; if (sequence) last = v; }
                        }
                    }
                    if (r.Over) throw Bad("damaged codebook");
                    Codes(lengths);
                }
                private static long Power(long v, int n) { long p = 1; while (n-- > 0 && p < Int32.MaxValue) p *= v; return p; }
                private static float Float(uint v) { double m = v & 0x1fffff; if ((v & 0x80000000) != 0) m = -m; return (float)(m * Math.Pow(2, ((v >> 21) & 0x3ff) - 788.0)); }

                // The entries take the free codes from the left, each at its own length; read from the packet bit by bit.
                private void Codes(byte[] lengths)
                {
                    var free = new uint[33]; bool first = true;
                    for (int e = 0; e < lengths.Length; e++)
                    {
                        int len = lengths[e], z = len; uint code = 0;
                        if (len == 0) continue;
                        if (first) { first = false; for (int i = 1; i <= len; i++) free[i] = 1u << (32 - i); }
                        else
                        {
                            while (z > 0 && free[z] == 0) z--;
                            if (z == 0) throw Bad("damaged codebook");
                            code = free[z]; free[z] = 0;
                            for (int i = len; i > z; i--) free[i] = code + (1u << (32 - i));
                        }
                        if (len <= Quick) { int low = 0; for (int i = 0; i < len; i++) if ((code & (1u << (31 - i))) != 0) low |= 1 << i; for (; low < 1 << Quick; low += 1 << len) quick[low] = (e + 1) << 5 | len; }
                        for (int i = 0, node = 0; i < len; i++)
                        {
                            int bit = (int)(code >> (31 - i)) & 1;
                            if (i == len - 1) tree[node][bit] = ~e;
                            else { if (tree[node][bit] <= 0) { tree.Add(new int[2]); tree[node][bit] = tree.Count - 1; } node = tree[node][bit]; }
                        }
                    }
                }
                internal int Decode(ref Bits r)   // -1: the packet is over
                {
                    int q = quick[r.Peek(Quick)];
                    if (q != 0) { r.Skip(q & 31); return r.Over ? -1 : (q >> 5) - 1; }
                    for (int node = 0; ; )
                    {
                        int next = tree[node][r.Read(1)];
                        if (r.Over || next == 0) { r.Over = true; return -1; }
                        if (next < 0) return ~next;
                        node = next;
                    }
                }
            }

            private sealed class Floor { internal int[] Class, Dim, Sub, Master, X, Order, Low, High; internal int[][] Books; internal int Multiplier; }
            private sealed class Residue { internal int Type, Begin, End, Size, Classes; internal Book ClassBook; internal Book[][] Books; }
            private sealed class Mapping { internal int[] Magnitude, Angle, Mux, FloorOf, ResidueOf; }
            private Book[] books; private Floor[] floors; private Residue[] residues; private Mapping[] mappings; private bool[] modeLong; private int[] modeMap;

            private int at, end, modeBits; private readonly int[] size = new int[2]; private bool lastLong;
            private readonly float[][] slope = new float[2][]; private readonly Mdct[] mdct = new Mdct[2];
            private float[][] spectrum, wave, tail; private int tailSize;   // tail: the second half of the block before, windowed
            private int[][] floorY; private bool[] floorUsed;
            private float[][] ready; private int readyAt, readyEnd; private long given; private float[] frame;

            private static byte[] library; private static readonly object LibraryLock = new object();
            private const int LibraryBooks = 598;
            private static Book LibraryBook(int id)
            {
                lock (LibraryLock)
                    if (library == null)
                        using (Stream raw = typeof(WwiseAudio).Assembly.GetManifestResourceStream("SlotsInstaller.WwiseCodebooks.bin.gz"))
                        {
                            if (raw == null) throw Bad("no codebooks");
                            using (var zip = new GZipStream(raw, CompressionMode.Decompress)) using (var all = new MemoryStream()) { zip.CopyTo(all); library = all.ToArray(); }
                        }
                if (id >= LibraryBooks) throw Bad("unknown codebook");
                int start = LibraryBooks * 2; for (int i = 0; i < id; i++) start += U16(library, i * 2);
                return new Book(library, start, U16(library, id * 2));
            }

            // The Vorbis part of fmt (Wwise 2012 and later): 0x18 samples, 0x28 setup packet, 0x2C first audio packet, 0x40 block sizes
            protected override void Start(long fmt, int data, int stop)
            {
                Frames = U32(Data, fmt + 0x18); long setup = data + (long)U32(Data, fmt + 0x28), audio = data + (long)U32(Data, fmt + 0x2C);
                int small = Data[fmt + 0x40], large = Data[fmt + 0x41];
                if (small < 6 || large > 13 || small > large || setup + 2 > stop || audio > stop) throw Bad("damaged header");
                size[0] = 1 << small; size[1] = 1 << large; at = (int)audio; end = stop;
                int length = U16(Data, setup); if (setup + 2 + length > stop) throw Bad("damaged header");
                ReadSetup(new Bits(Data, (int)setup + 2, length));
                for (int k = 0; k < 2; k++)
                {
                    slope[k] = new float[size[k] / 2]; mdct[k] = new Mdct(size[k]);
                    for (int i = 0; i < slope[k].Length; i++) { double s = Math.Sin((i + 0.5) / size[k] * Math.PI); slope[k][i] = (float)Math.Sin(Math.PI / 2 * s * s); }
                }
                Func<int, float[][]> planes = n => Enumerable.Range(0, Channels).Select(c => new float[n]).ToArray();
                spectrum = planes(size[1] / 2); wave = planes(size[1]); tail = planes(size[1] / 2); ready = planes(size[1]);
                floorY = Enumerable.Range(0, Channels).Select(c => new int[floors.Max(f => f.X.Length)]).ToArray(); floorUsed = new bool[Channels]; frame = new float[Channels];
            }

            private static int Log(int v) { int n = 0; while (v > 0) { n++; v >>= 1; } return n; }
            private Book Pick(int id) { if (id >= books.Length) throw Bad("damaged header"); return books[id]; }

            private void ReadSetup(Bits r)
            {
                var known = new Dictionary<int, Book>();
                books = new Book[r.Read(8) + 1];
                for (int i = 0; i < books.Length; i++)
                {
                    int id = r.Read(10); if (r.Over) throw Bad("damaged header");
                    if (!known.TryGetValue(id, out books[i])) known[id] = books[i] = LibraryBook(id);
                }
                floors = new Floor[r.Read(6) + 1];
                for (int i = 0; i < floors.Length; i++)
                {
                    var f = floors[i] = new Floor { Class = new int[r.Read(5)] };
                    for (int p = 0; p < f.Class.Length; p++) f.Class[p] = r.Read(4);
                    int classes = f.Class.Length == 0 ? 0 : f.Class.Max() + 1;
                    f.Dim = new int[classes]; f.Sub = new int[classes]; f.Master = new int[classes]; f.Books = new int[classes][];
                    for (int c = 0; c < classes; c++)
                    {
                        f.Dim[c] = r.Read(3) + 1; f.Sub[c] = r.Read(2); if (f.Sub[c] != 0) { f.Master[c] = r.Read(8); Pick(f.Master[c]); }
                        f.Books[c] = new int[1 << f.Sub[c]];
                        for (int s = 0; s < f.Books[c].Length; s++) { f.Books[c][s] = r.Read(8) - 1; if (f.Books[c][s] >= 0) Pick(f.Books[c][s]); }
                    }
                    f.Multiplier = r.Read(2) + 1; int range = r.Read(4); var x = new List<int> { 0, 1 << range };
                    foreach (int c in f.Class) for (int d = 0; d < f.Dim[c]; d++) x.Add(r.Read(range));
                    if (x.Count > 65 || x.Distinct().Count() != x.Count) throw Bad("damaged header");
                    f.X = x.ToArray(); f.Order = Enumerable.Range(0, x.Count).OrderBy(k => x[k]).ToArray(); f.Low = new int[x.Count]; f.High = new int[x.Count];
                    for (int k = 2; k < x.Count; k++)
                    {
                        f.Low[k] = Enumerable.Range(0, k).Where(j => x[j] < x[k]).OrderByDescending(j => x[j]).First();
                        f.High[k] = Enumerable.Range(0, k).Where(j => x[j] > x[k]).OrderBy(j => x[j]).DefaultIfEmpty(-1).First();
                        if (f.High[k] < 0) throw Bad("damaged header");
                    }
                }
                residues = new Residue[r.Read(6) + 1];
                for (int i = 0; i < residues.Length; i++)
                {
                    var s = residues[i] = new Residue { Type = r.Read(2), Begin = r.Read(24), End = r.Read(24), Size = r.Read(24) + 1, Classes = r.Read(6) + 1, ClassBook = Pick(r.Read(8)) };
                    if (s.Type > 2) throw Bad("damaged header");
                    var passes = new int[s.Classes]; for (int c = 0; c < s.Classes; c++) { int low = r.Read(3); passes[c] = low | (r.Read(1) != 0 ? r.Read(5) << 3 : 0); }
                    s.Books = new Book[s.Classes][];
                    for (int c = 0; c < s.Classes; c++)
                    {
                        s.Books[c] = new Book[8];
                        for (int p = 0; p < 8; p++) if ((passes[c] >> p & 1) != 0) { s.Books[c][p] = Pick(r.Read(8)); if (s.Books[c][p].Values == null) throw Bad("damaged header"); }
                    }
                }
                mappings = new Mapping[r.Read(6) + 1];
                for (int i = 0; i < mappings.Length; i++)
                {
                    var m = mappings[i] = new Mapping { Mux = new int[Channels] };
                    int submaps = r.Read(1) != 0 ? r.Read(4) + 1 : 1, steps = r.Read(1) != 0 ? r.Read(8) + 1 : 0;
                    m.Magnitude = new int[steps]; m.Angle = new int[steps];
                    for (int k = 0; k < steps; k++)
                    {
                        m.Magnitude[k] = r.Read(Log(Channels - 1)); m.Angle[k] = r.Read(Log(Channels - 1));
                        if (m.Magnitude[k] == m.Angle[k] || m.Magnitude[k] >= Channels || m.Angle[k] >= Channels) throw Bad("damaged header");
                    }
                    if (r.Read(2) != 0) throw Bad("damaged header");
                    if (submaps > 1) for (int c = 0; c < Channels; c++) { m.Mux[c] = r.Read(4); if (m.Mux[c] >= submaps) throw Bad("damaged header"); }
                    m.FloorOf = new int[submaps]; m.ResidueOf = new int[submaps];
                    for (int s = 0; s < submaps; s++) { r.Read(8); m.FloorOf[s] = r.Read(8); m.ResidueOf[s] = r.Read(8); if (m.FloorOf[s] >= floors.Length || m.ResidueOf[s] >= residues.Length) throw Bad("damaged header"); }
                }
                modeLong = new bool[r.Read(6) + 1]; modeMap = new int[modeLong.Length]; modeBits = Log(modeLong.Length - 1);
                for (int i = 0; i < modeLong.Length; i++) { modeLong[i] = r.Read(1) != 0; modeMap[i] = r.Read(8); if (modeMap[i] >= mappings.Length) throw Bad("damaged header"); }
                if (r.Over) throw Bad("damaged header");
            }

            internal override int Read(short[] stereo)
            {
                int n = 0;
                while (n < stereo.Length / 2 && given < Frames)
                {
                    if (readyAt >= readyEnd) { if (!Packet()) break; continue; }
                    for (; n < stereo.Length / 2 && readyAt < readyEnd && given < Frames; n++, readyAt++, given++)
                    {
                        for (int c = 0; c < Channels; c++) frame[c] = ready[c][readyAt] * 32768f;
                        float l, r; Mix(frame, Channels, out l, out r); stereo[n * 2] = Clip(l); stereo[n * 2 + 1] = Clip(r);
                    }
                }
                return n;
            }

            private bool ModeAt(int packet, out bool isLong)
            {
                isLong = false;
                if (packet + 2 > end) return false;
                int length = U16(Data, packet); if (length == 0 || packet + 2 + length > end) return false;
                var r = new Bits(Data, packet + 2, length); int mode = r.Read(modeBits);
                if (r.Over || mode >= modeLong.Length) return false;
                isLong = modeLong[mode]; return true;
            }

            // One packet: its samples up to the middle of its block are ready, the rest waits for the next one.
            private bool Packet()
            {
                bool isLong, nextLong;
                while (at + 2 <= end && U16(Data, at) == 0) at += 2;   // an empty packet: nothing to add
                if (!ModeAt(at, out isLong)) return false;
                int length = U16(Data, at); var r = new Bits(Data, at + 2, length); Mapping map = mappings[modeMap[r.Read(modeBits)]];
                at += 2 + length; ModeAt(at, out nextLong);
                int k = isLong ? 1 : 0, n = size[k], half = n / 2;
                int leftSlope = size[isLong && lastLong ? 1 : 0], rightSlope = size[isLong && nextLong ? 1 : 0];
                lastLong = isLong;

                for (int c = 0; c < Channels; c++) { floorUsed[c] = ReadFloor(floors[map.FloorOf[map.Mux[c]]], ref r, floorY[c]); Array.Clear(spectrum[c], 0, half); }
                var used = (bool[])floorUsed.Clone();
                for (int s = 0; s < map.Magnitude.Length; s++) if (used[map.Magnitude[s]] || used[map.Angle[s]]) used[map.Magnitude[s]] = used[map.Angle[s]] = true;
                for (int s = 0; s < map.ResidueOf.Length; s++)
                {
                    var into = Enumerable.Range(0, Channels).Where(c => map.Mux[c] == s).ToArray();
                    if (into.Length > 0) ReadResidue(residues[map.ResidueOf[s]], ref r, into, used, half);
                }
                for (int s = map.Magnitude.Length - 1; s >= 0; s--)
                {
                    float[] mag = spectrum[map.Magnitude[s]], ang = spectrum[map.Angle[s]];
                    for (int i = 0; i < half; i++)
                    {
                        float m = mag[i], a = ang[i];
                        if (m > 0) { if (a > 0) ang[i] = m - a; else { ang[i] = m; mag[i] = m + a; } }
                        else { if (a > 0) ang[i] = m + a; else { ang[i] = m; mag[i] = m - a; } }
                    }
                }
                int before = tailSize / 2, count = tailSize == 0 ? 0 : before + half / 2;   // from the middle of the block before to this one's
                for (int c = 0; c < Channels; c++)
                {
                    if (floorUsed[c]) DrawFloor(floors[map.FloorOf[map.Mux[c]]], floorY[c], spectrum[c], half); else Array.Clear(spectrum[c], 0, half);
                    mdct[k].Inverse(spectrum[c], wave[c]);
                    Window(wave[c], half / 2 - leftSlope / 4, leftSlope / 2, slope[leftSlope == size[1] ? 1 : 0], false, half);
                    Window(wave[c], half + half / 2 - rightSlope / 4, rightSlope / 2, slope[rightSlope == size[1] ? 1 : 0], true, half);
                    if (count > 0)
                    {
                        float[] to = ready[c], from = tail[c], now = wave[c]; int shift = before - half / 2;
                        for (int i = 0; i < count; i++) { float v = i < tailSize ? from[i] : 0; int j = i - shift; if (j >= 0 && j < half) v += now[j]; to[i] = v; }
                    }
                    Array.Copy(wave[c], half, tail[c], 0, half);
                }
                tailSize = half; readyAt = 0; readyEnd = count;
                return true;
            }
            // Rising (or falling) slope of `length` from `start`; nothing outside it on its side of the block, the rest as it is.
            private static void Window(float[] w, int start, int length, float[] slope, bool falling, int half)
            {
                if (!falling) { Array.Clear(w, 0, start); for (int i = 0; i < length; i++) w[start + i] *= slope[i]; }
                else { for (int i = 0; i < length; i++) w[start + i] *= slope[length - 1 - i]; Array.Clear(w, start + length, half * 2 - start - length); }
            }

            private static readonly int[] Ranges = { 256, 128, 86, 64 };
            private bool ReadFloor(Floor f, ref Bits r, int[] y)
            {
                if (r.Read(1) == 0 || r.Over) return false;
                int range = Ranges[f.Multiplier - 1], bits = Log(range - 1), n = 2;
                y[0] = r.Read(bits); y[1] = r.Read(bits);
                foreach (int c in f.Class)
                {
                    int sub = f.Sub[c], value = 0;
                    if (sub > 0) { value = books[f.Master[c]].Decode(ref r); if (value < 0) return false; }
                    for (int d = 0; d < f.Dim[c]; d++, value >>= sub)
                    {
                        int book = f.Books[c][value & ((1 << sub) - 1)]; y[n] = 0;
                        if (book >= 0) { y[n] = books[book].Decode(ref r); if (y[n] < 0) return false; }
                        n++;
                    }
                }
                if (r.Over) return false;
                // The points as differences from the line between their neighbours; an unused one becomes -1 - its value on that line
                y[0] = Math.Min(y[0], range - 1); y[1] = Math.Min(y[1], range - 1);
                for (int k = 2; k < n; k++)
                {
                    int lo = f.Low[k], hi = f.High[k], line = Point(f.X[lo], Value(y[lo]), f.X[hi], Value(y[hi]), f.X[k]), v = y[k];
                    int above = range - line, below = line, room = Math.Min(above, below) * 2;
                    if (v == 0) { y[k] = -1 - line; continue; }
                    y[lo] = Value(y[lo]); y[hi] = Value(y[hi]);
                    if (v >= room) v = above > below ? v - below + line : line - v + above - 1;
                    else v = (v & 1) != 0 ? line - (v + 1) / 2 : line + v / 2;
                    y[k] = Math.Max(0, Math.Min(range - 1, v));
                }
                return true;
            }
            private static int Value(int y) { return y < 0 ? -1 - y : y; }
            private static int Point(int x0, int y0, int x1, int y1, int x) { int d = Math.Abs(y1 - y0) * (x - x0) / (x1 - x0); return y1 < y0 ? y0 - d : y0 + d; }

            private static readonly float[] Level = Enumerable.Range(0, 256).Select(i => (float)Math.Pow(10, (i - 255) * 140.0 / 256 / 20)).ToArray();
            private static void DrawFloor(Floor f, int[] y, float[] to, int half)
            {
                int lx = 0, ly = Value(y[f.Order[0]]) * f.Multiplier, x = 0;
                foreach (int k in f.Order.Skip(1))
                {
                    if (y[k] < 0) continue;
                    int hx = f.X[k], hy = y[k] * f.Multiplier, wide = hx - lx, step = (hy - ly) / wide, rest = Math.Abs(hy - ly) - Math.Abs(step * wide), error = 0, v = ly, sign = hy < ly ? -1 : 1;
                    for (x = lx; x < Math.Min(hx, half); x++)
                    {
                        to[x] *= Level[Math.Max(0, Math.Min(255, v))];
                        v += step; error += rest; if (error >= wide) { error -= wide; v += sign; }
                    }
                    lx = hx; ly = hy;
                }
                for (x = lx; x < half; x++) to[x] *= Level[Math.Max(0, Math.Min(255, ly))];
            }

            private void ReadResidue(Residue s, ref Bits r, int[] into, bool[] used, int half)
            {
                bool together = s.Type == 2; int lanes = together ? 1 : into.Length, limit = together ? half * into.Length : half;
                if (together && !into.Any(c => used[c])) return;
                int begin = Math.Min(s.Begin, limit), parts = (Math.Min(s.End, limit) - begin) / s.Size, per = s.ClassBook.Dimensions;
                if (parts <= 0) return;
                var kind = new int[lanes][]; for (int j = 0; j < lanes; j++) kind[j] = new int[parts + per];
                for (int pass = 0; pass < 8; pass++)
                    for (int part = 0; part < parts; )
                    {
                        if (pass == 0)
                            for (int j = 0; j < lanes; j++)
                            {
                                if (!together && !used[into[j]]) continue;
                                int v = s.ClassBook.Decode(ref r); if (v < 0) return;
                                for (int i = per - 1; i >= 0; i--) { kind[j][part + i] = v % s.Classes; v /= s.Classes; }
                            }
                        for (int i = 0; i < per && part < parts; i++, part++)
                            for (int j = 0; j < lanes; j++)
                            {
                                if (!together && !used[into[j]]) continue;
                                Book book = s.Books[kind[j][part]][pass];
                                if (book != null && !Vectors(s, book, ref r, into, j, begin + part * s.Size)) return;
                            }
                    }
            }
            private bool Vectors(Residue s, Book book, ref Bits r, int[] into, int lane, int from)
            {
                int dim = book.Dimensions, lanes = into.Length; float[] value = book.Values;
                if (s.Type == 0)
                {
                    float[] to = spectrum[into[lane]]; int step = s.Size / dim;
                    for (int i = 0; i < step; i++) { int e = book.Decode(ref r); if (e < 0) return false; for (int d = 0; d < dim; d++) to[from + i + d * step] += value[e * dim + d]; }
                }
                else if (s.Type == 1 || lanes == 1)
                {
                    float[] to = spectrum[into[lane]];
                    for (int i = 0; i < s.Size; ) { int e = book.Decode(ref r); if (e < 0) return false; for (int d = 0; d < dim && i < s.Size; d++, i++) to[from + i] += value[e * dim + d]; }
                }
                else
                {
                    int c = from % lanes, x = from / lanes;
                    for (int i = 0; i < s.Size; ) { int e = book.Decode(ref r); if (e < 0) return false; for (int d = 0; d < dim && i < s.Size; d++, i++) { spectrum[into[c]][x] += value[e * dim + d]; if (++c == lanes) { c = 0; x++; } } }
                }
                return true;
            }

            // The inverse MDCT of n / 2 values into n samples, through a complex FFT of n / 4 points.
            private sealed class Mdct
            {
                private readonly int n, quarter; private readonly int[] swap; private readonly float[] cos, sin, wr, wi, re, im;
                internal Mdct(int size)
                {
                    n = size; quarter = n / 4; swap = new int[quarter]; cos = new float[quarter]; sin = new float[quarter]; wr = new float[quarter / 2]; wi = new float[quarter / 2]; re = new float[quarter]; im = new float[quarter];
                    for (int i = 0, bits = Log(quarter - 1); i < quarter; i++)
                    {
                        double a = 2 * Math.PI * (i + 0.125) / n; cos[i] = (float)Math.Cos(a); sin[i] = (float)Math.Sin(a);
                        for (int b = 0; b < bits; b++) if ((i >> b & 1) != 0) swap[i] |= 1 << (bits - 1 - b);
                    }
                    for (int i = 0; i < quarter / 2; i++) { wr[i] = (float)Math.Cos(2 * Math.PI * i / quarter); wi[i] = (float)Math.Sin(2 * Math.PI * i / quarter); }
                }
                internal void Inverse(float[] x, float[] y)
                {
                    int half = n / 2, eighth = n / 8;
                    for (int k = 0; k < quarter; k++) { float a = -x[half - 1 - 2 * k], b = -x[2 * k]; int j = swap[k]; re[j] = a * cos[k] - b * sin[k]; im[j] = a * sin[k] + b * cos[k]; }
                    for (int len = 1; len < quarter; len <<= 1)
                        for (int k = 0, step = quarter / (2 * len); k < len; k++)
                        {
                            float c = wr[k * step], s = wi[k * step];
                            for (int i = k; i < quarter; i += 2 * len)
                            {
                                int j = i + len; float tr = re[j] * c - im[j] * s, ti = re[j] * s + im[j] * c;
                                re[j] = re[i] - tr; im[j] = im[i] - ti; re[i] += tr; im[i] += ti;
                            }
                        }
                    // The middle half of the block, then the outer quarters, which mirror it
                    for (int k = 0; k < eighth; k++)
                    {
                        int a = eighth - k - 1, b = eighth + k; float ar = im[a], ai = re[a], br = im[b], bi = re[b];
                        y[quarter + 2 * a] = ar * sin[a] - ai * cos[a]; y[quarter + 2 * b + 1] = ar * cos[a] + ai * sin[a];
                        y[quarter + 2 * b] = br * sin[b] - bi * cos[b]; y[quarter + 2 * a + 1] = br * cos[b] + bi * sin[b];
                    }
                    for (int k = 0; k < quarter; k++) { y[k] = -y[half - 1 - k]; y[n - 1 - k] = y[half + k]; }
                }
            }
        }
    }
}
