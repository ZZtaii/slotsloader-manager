using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace SlotsInstaller
{
    // 7 Dec 2026: SF6 material files (.mdf2.31), read and written for the outdated-material repair (MaterialUpdate.cs).
    // A port of RE Mesh Editor's file_re_mdf.py (version 31 only), writer included: a file read and written back comes
    // out byte-identical (checked on the game's own material files), so a file that needs no repair is never touched
    // and a repaired one differs only where the repair changed it.
    internal sealed class MdfProperty
    {
        internal string Name = "";
        internal float[] Values = new float[0];
        internal ushort Flag;
        internal int DataOffset, Padding, FrontPadding;   // as read; the writer recomputes DataOffset
    }
    internal sealed class MdfTexture { internal string Type = "", Path = ""; }
    // A GPU buffer: name and path entries. The path entry's hashes are kept as read (file_re_mdf.py recomputes only the name's).
    internal sealed class MdfBuffer { internal string Name = "", Path = ""; internal uint PathHash16, PathHash8; }
    internal sealed class MdfMaterial
    {
        internal string Name = "", Shader = "";
        internal int BakeTextureArraySize, ShaderType, Flags, FlagsB, ShaderLodNum, PropBlockSize;
        internal List<MdfProperty> Properties = new List<MdfProperty>();
        internal List<MdfTexture> Textures = new List<MdfTexture>();
        internal List<MdfBuffer> Buffers = new List<MdfBuffer>();
        internal List<List<uint>> ShaderLods;   // the mmtrs LOD table (8 index lists), null for a plain .mmtr
    }
    internal sealed class Mdf2File
    {
        internal const uint Magic = 4605005;   // "MDF\0"
        internal const int MaterialEntry = 100, TextureEntry = 32, PropertyEntry = 24, BufferEntry = 16;
        internal ushort Version;
        internal ulong HeaderFlags;
        internal List<MdfMaterial> Materials = new List<MdfMaterial>();

        // ---- reading
        internal static Mdf2File Parse(byte[] b)
        {
            if (b == null || b.Length < 16 || BitConverter.ToUInt32(b, 0) != Magic) throw new InvalidDataException("Not a material file.");
            var f = new Mdf2File { Version = BitConverter.ToUInt16(b, 4), HeaderFlags = BitConverter.ToUInt64(b, 8) };
            int count = BitConverter.ToUInt16(b, 6);
            Need(b, 16, (long)count * MaterialEntry);
            for (int i = 0; i < count; i++) f.Materials.Add(ReadMaterial(b, 16 + i * MaterialEntry));
            return f;
        }
        private static void Need(byte[] b, long at, long n) { if (at < 0 || n < 0 || at + n > b.Length) throw new InvalidDataException("The material file is cut short."); }
        private static long Off(byte[] b, int at) { ulong v = BitConverter.ToUInt64(b, at); if (v > (ulong)b.Length) throw new InvalidDataException("A material file offset lies outside the file."); return (long)v; }
        private static string Str(byte[] b, long at)
        {
            Need(b, at, 2);
            long end = at;
            while (true) { Need(b, end, 2); if (b[end] == 0 && b[end + 1] == 0) break; end += 2; }
            return Encoding.Unicode.GetString(b, (int)at, (int)(end - at));
        }
        private static MdfMaterial ReadMaterial(byte[] b, int at)
        {
            var m = new MdfMaterial();
            long nameOff = Off(b, at);
            m.PropBlockSize = BitConverter.ToInt32(b, at + 12);
            int propCount = BitConverter.ToInt32(b, at + 16), texCount = BitConverter.ToInt32(b, at + 20);
            int bufferCount = BitConverter.ToInt32(b, at + 24);
            m.BakeTextureArraySize = BitConverter.ToInt32(b, at + 32);
            m.ShaderType = BitConverter.ToInt32(b, at + 36);
            m.Flags = BitConverter.ToInt32(b, at + 40); m.FlagsB = BitConverter.ToInt32(b, at + 44); m.ShaderLodNum = BitConverter.ToInt32(b, at + 48);
            long propHeaders = Off(b, at + 52), texHeaders = Off(b, at + 60), buffers = Off(b, at + 68), propData = Off(b, at + 76), shaderOff = Off(b, at + 84), lodOff = Off(b, at + 92);
            if (propCount < 0 || texCount < 0 || bufferCount < 0 || propCount > 100000 || texCount > 100000 || bufferCount > 100000) throw new InvalidDataException("A material file count is out of range.");
            m.Name = Str(b, nameOff); m.Shader = Str(b, shaderOff);
            if (lodOff != 0)
            {
                Need(b, lodOff, 64);
                m.ShaderLods = new List<List<uint>>();
                for (int i = 0; i < 8; i++)
                {
                    long list = Off(b, (int)lodOff + 8 * i);
                    Need(b, list, 4);
                    uint n = BitConverter.ToUInt32(b, (int)list);
                    Need(b, list + 4, 4L * n);
                    var items = new List<uint>();
                    for (uint k = 0; k < n; k++) items.Add(BitConverter.ToUInt32(b, (int)(list + 4 + 4 * k)));
                    m.ShaderLods.Add(items);
                }
            }
            if (bufferCount > 0)
            {
                Need(b, buffers, (long)bufferCount * 2 * BufferEntry);
                for (int i = 0; i < bufferCount; i++)
                {
                    int e = (int)buffers + i * 2 * BufferEntry;
                    m.Buffers.Add(new MdfBuffer { Name = Str(b, Off(b, e)), Path = Str(b, Off(b, e + BufferEntry)), PathHash16 = BitConverter.ToUInt32(b, e + BufferEntry + 8), PathHash8 = BitConverter.ToUInt32(b, e + BufferEntry + 12) });
                }
            }
            Need(b, texHeaders, (long)texCount * TextureEntry);
            for (int i = 0; i < texCount; i++)
            {
                int e = (int)texHeaders + i * TextureEntry;
                m.Textures.Add(new MdfTexture { Type = Str(b, Off(b, e)), Path = Str(b, Off(b, e + 16)) });
            }
            Need(b, propHeaders, (long)propCount * PropertyEntry);
            for (int i = 0; i < propCount; i++)
            {
                int e = (int)propHeaders + i * PropertyEntry;
                var p = new MdfProperty { Name = Str(b, Off(b, e)), DataOffset = BitConverter.ToInt32(b, e + 16), Flag = BitConverter.ToUInt16(b, e + 22) };
                int n = BitConverter.ToUInt16(b, e + 20);
                Need(b, propData + p.DataOffset, 4L * n);
                p.Values = new float[n];
                for (int k = 0; k < n; k++) p.Values[k] = BitConverter.ToSingle(b, (int)(propData + p.DataOffset + 4 * k));
                m.Properties.Add(p);
            }
            // The gaps the shader's constant-buffer packing leaves between settings (file_re_mdf.py, as read).
            for (int i = 0; i < m.Properties.Count; i++)
            {
                MdfProperty p = m.Properties[i];
                if (i == 0) p.FrontPadding = p.DataOffset;
                int end = p.DataOffset + p.Values.Length * 4;
                p.Padding = (i + 1 < m.Properties.Count ? m.Properties[i + 1].DataOffset : m.PropBlockSize) - end;
                if (p.Padding < 0) throw new InvalidDataException("Material settings overlap in '" + m.Name + "'.");
            }
            return m;
        }

        // Every file link of the materials with where the file keeps it: textures, then GPU buffers (28 Dec 2026, FitCheck.cs and TextureLinks.cs).
        // Names and links only: a file with a fault elsewhere, which Parse refuses whole, is read. A material without textures gives one entry
        // with an empty path. A buffer's path has no hash to keep in step (0 and 1 in the game's own files). Null: not readable.
        internal static List<MdfLink> Links(byte[] b)
        {
            if (b == null || b.Length < 16 || BitConverter.ToUInt32(b, 0) != Magic) return null;
            try
            {
                var links = new List<MdfLink>();
                for (int i = 0; i < BitConverter.ToUInt16(b, 6); i++)
                {
                    int at = 16 + i * MaterialEntry, count = BitConverter.ToInt32(b, at + 20), buffers = BitConverter.ToInt32(b, at + 24); if (count < 0 || count > 4096 || buffers < 0 || buffers > 4096) return null;
                    string material = Str(b, Off(b, at)); long table = BitConverter.ToInt64(b, at + 60), bufferTable = BitConverter.ToInt64(b, at + 68);
                    if (count == 0) links.Add(new MdfLink { Material = material });
                    for (int k = 0; k < count; k++) { int entry = checked((int)table + k * TextureEntry + 16); links.Add(new MdfLink { Material = material, At = entry, Path = Str(b, Off(b, entry)) }); }
                    for (int k = 0; k < buffers; k++) { int entry = checked((int)bufferTable + (2 * k + 1) * BufferEntry); links.Add(new MdfLink { Material = material, At = entry, Path = Str(b, Off(b, entry)) }); }
                }
                return links;
            }
            catch (Exception ex) { if (ex is ArgumentException || ex is InvalidDataException || ex is OverflowException) return null; throw; }
        }

        // ---- writing (file_re_mdf.py recalculateHashesAndOffsets + write)
        internal static uint Hash8(string s) { return PakHash.Murmur3(Encoding.UTF8.GetBytes(s), 0xFFFFFFFF); }
        internal static uint Hash16(string s) { return PakHash.Murmur3(Encoding.Unicode.GetBytes(s), 0xFFFFFFFF); }

        internal byte[] Write()
        {
            int n = Materials.Count;
            long texEntries = 0, propEntries = 0, bufferEntries = 0;
            foreach (MdfMaterial m in Materials) { texEntries += m.Textures.Count; propEntries += m.Properties.Count; bufferEntries += m.Buffers.Count * 2; }
            long materialStart = 16, texStart = materialStart + (long)MaterialEntry * n, propStart = texStart + TextureEntry * texEntries;
            long bufferStart = propStart + PropertyEntry * propEntries, stringStart = bufferStart + BufferEntry * bufferEntries;

            // Strings: every use is written, duplicates included, and a repeated string points at its first copy
            // (material names never share; shader paths share; texture types and paths share one table; setting
            // names share; buffer names and paths share), as the game's files are.
            var strings = new List<string>();
            long cursor = stringStart;
            Func<string, long> add = delegate(string s) { long at = cursor; strings.Add(s); cursor += Encoding.Unicode.GetByteCount(s) + 2; return at; };
            var nameAt = new long[n]; var shaderAt = new long[n];
            var shaders = new Dictionary<string, long>(StringComparer.Ordinal);
            for (int i = 0; i < n; i++)
            {
                nameAt[i] = add(Materials[i].Name);
                long first; long at = add(Materials[i].Shader);
                shaderAt[i] = shaders.TryGetValue(Materials[i].Shader, out first) ? first : (shaders[Materials[i].Shader] = at);
            }
            var texTable = new Dictionary<string, long>(StringComparer.Ordinal);
            var texAt = new List<long[]>();
            Func<Dictionary<string, long>, string, long> shared = delegate(Dictionary<string, long> table, string s) { long first; long at = add(s); return table.TryGetValue(s, out first) ? first : (table[s] = at); };
            foreach (MdfMaterial m in Materials)
                foreach (MdfTexture t in m.Textures) { long ty = shared(texTable, t.Type); long pa = shared(texTable, t.Path); texAt.Add(new[] { ty, pa }); }
            var propTable = new Dictionary<string, long>(StringComparer.Ordinal);
            var propAt = new List<long>();
            foreach (MdfMaterial m in Materials) foreach (MdfProperty p in m.Properties) propAt.Add(shared(propTable, p.Name));
            var bufTable = new Dictionary<string, long>(StringComparer.Ordinal);
            var bufAt = new List<long[]>();
            foreach (MdfMaterial m in Materials) foreach (MdfBuffer g in m.Buffers) { long a = shared(bufTable, g.Name); long c = shared(bufTable, g.Path); bufAt.Add(new[] { a, c }); }
            long dataStart = cursor;

            // Setting blocks: front padding, then each setting's values and the gap after it.
            var blockAt = new long[n]; var blockSize = new int[n];
            long data = dataStart;
            for (int i = 0; i < n; i++)
            {
                MdfMaterial m = Materials[i];
                int o = m.Properties.Count > 0 ? m.Properties[0].FrontPadding : 0;
                foreach (MdfProperty p in m.Properties) { p.DataOffset = o; o += p.Values.Length * 4 + p.Padding; }
                blockAt[i] = data; blockSize[i] = o; m.PropBlockSize = o; data += o;
            }
            var lodAt = new long[n];
            long end = data;
            for (int i = 0; i < n; i++)
                if (Materials[i].ShaderLods != null)
                {
                    lodAt[i] = end; end += 64;
                    foreach (List<uint> list in Materials[i].ShaderLods) end += 4 + 4L * list.Count;
                }
            if (end > Int32.MaxValue) throw new InvalidDataException("The material file is too large.");

            var b = new byte[end];
            Action<long, ulong> w64 = delegate(long at, ulong v) { Buffer.BlockCopy(BitConverter.GetBytes(v), 0, b, (int)at, 8); };
            Action<long, uint> w32 = delegate(long at, uint v) { Buffer.BlockCopy(BitConverter.GetBytes(v), 0, b, (int)at, 4); };
            w32(0, Magic); Buffer.BlockCopy(BitConverter.GetBytes(Version), 0, b, 4, 2); Buffer.BlockCopy(BitConverter.GetBytes((ushort)n), 0, b, 6, 2); w64(8, HeaderFlags);
            long texCursor = texStart, propCursor = propStart, bufCursor = bufferStart;
            int ti = 0, pi = 0, gi = 0;
            for (int i = 0; i < n; i++)
            {
                MdfMaterial m = Materials[i];
                long e = materialStart + (long)MaterialEntry * i;
                long myTex = texCursor, myProp = propCursor, myBuf = bufCursor;
                w64(e, (ulong)nameAt[i]); w32(e + 8, Hash16(m.Name)); w32(e + 12, (uint)blockSize[i]); w32(e + 16, (uint)m.Properties.Count); w32(e + 20, (uint)m.Textures.Count);
                w32(e + 24, (uint)m.Buffers.Count); w32(e + 28, (uint)m.Buffers.Count); w32(e + 32, (uint)m.BakeTextureArraySize); w32(e + 36, (uint)m.ShaderType);
                w32(e + 40, (uint)m.Flags); w32(e + 44, (uint)m.FlagsB); w32(e + 48, (uint)m.ShaderLodNum);
                w64(e + 52, (ulong)myProp); w64(e + 60, (ulong)myTex); w64(e + 68, (ulong)myBuf); w64(e + 76, (ulong)blockAt[i]); w64(e + 84, (ulong)shaderAt[i]); w64(e + 92, (ulong)lodAt[i]);
                foreach (MdfTexture t in m.Textures)
                {
                    long[] at = texAt[ti++];
                    w64(texCursor, (ulong)at[0]); w32(texCursor + 8, Hash16(t.Type)); w32(texCursor + 12, Hash8(t.Type)); w64(texCursor + 16, (ulong)at[1]);
                    texCursor += TextureEntry;
                }
                foreach (MdfProperty p in m.Properties)
                {
                    w64(propCursor, (ulong)propAt[pi++]); w32(propCursor + 8, Hash16(p.Name)); w32(propCursor + 12, Hash8(p.Name));
                    w32(propCursor + 16, (uint)p.DataOffset); Buffer.BlockCopy(BitConverter.GetBytes((ushort)p.Values.Length), 0, b, (int)propCursor + 20, 2); Buffer.BlockCopy(BitConverter.GetBytes(p.Flag), 0, b, (int)propCursor + 22, 2);
                    propCursor += PropertyEntry;
                    for (int k = 0; k < p.Values.Length; k++) Buffer.BlockCopy(BitConverter.GetBytes(p.Values[k]), 0, b, (int)(blockAt[i] + p.DataOffset + 4 * k), 4);
                }
                foreach (MdfBuffer g in m.Buffers)
                {
                    long[] at = bufAt[gi++];
                    w64(bufCursor, (ulong)at[0]); w32(bufCursor + 8, Hash16(g.Name)); w32(bufCursor + 12, Hash8(g.Name));
                    w64(bufCursor + 16, (ulong)at[1]); w32(bufCursor + 24, g.PathHash16); w32(bufCursor + 28, g.PathHash8);
                    bufCursor += 2 * BufferEntry;
                }
                if (m.ShaderLods != null)
                {
                    long list = lodAt[i] + 64;
                    for (int k = 0; k < 8; k++)
                    {
                        w64(lodAt[i] + 8 * k, (ulong)list);
                        List<uint> items = k < m.ShaderLods.Count ? m.ShaderLods[k] : new List<uint>();
                        w32(list, (uint)items.Count);
                        for (int x = 0; x < items.Count; x++) w32(list + 4 + 4 * x, items[x]);
                        list += 4 + 4L * items.Count;
                    }
                }
            }
            long textAt = stringStart;
            foreach (string str in strings) { byte[] u = Encoding.Unicode.GetBytes(str); Buffer.BlockCopy(u, 0, b, (int)textAt, u.Length); textAt += u.Length + 2; }
            return b;
        }

        // The setting layout a shader reads by position: names in header order, offsets, sizes, gaps.
        internal static string Layout(MdfMaterial m)
        {
            var sb = new StringBuilder();
            sb.Append(m.Properties.Count > 0 ? m.Properties[0].FrontPadding : 0).Append('|').Append(m.PropBlockSize);
            foreach (MdfProperty p in m.Properties) sb.Append('|').Append(p.Name).Append(',').Append(p.DataOffset).Append(',').Append(p.Values.Length).Append(',').Append(p.Padding).Append(',').Append(p.Flag);
            return sb.ToString();
        }
    }
}
