using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Win32.SafeHandles;

namespace SlotsInstaller
{
    // 25 Dec 2026 (the user: "have a linking system so mods are ... not needed to be stored in costumes folder"): the big
    // textures of an extra outfit are on the PC three times: in the mod library, in the outfit's folder below costume_mods and
    // in the pak Slotsloader builds. An outfit whose textures are the library's own bytes is LINKED: this Manager lists them
    // in the outfit's folder, and Slotsloader empties them there once a build has put them in its pak (loader_core.cpp,
    // empty_linked_outfits; NTFS sparse, name, size and dates unchanged). Two dot files in the outfit's folder:
    //   .slots-linked   written here: "slots-linked-1|<source stamp>", "source|<the mod's path, UTF-8 as hex>", then
    //                   "<rel with \>|<size>|<FILETIME>|<SHA-256>|<CRC-32>". Slotsloader empties only what stands here with its
    //                   size and date, and nothing when the mod is not there any more as the stamp describes it.
    //   .hollow         written by Slotsloader before the first file is emptied: what is empty (lower case).
    // An emptied file reads as zeros, so nothing here reads, copies or moves away an outfit's textures before MakeWhole has put
    // them back: from the pak in place (pak_sources.tsv says where; no archive to unpack), else from the library. Every
    // restored file is checked against its recorded SHA-256 first.
    // Refresh (every refresh of the Installed page) looks after what changed outside: a mod that left the library, an archive
    // that is another one now, a pak or its list that is gone, an older Slotsloader that would read the zeros, and the outfits
    // Slotsloader left out (linked_needs_restore.json). On from the start in a new Manager (FirstStart), else off unless turned on (Settings > Slotsloader, or linked-outfits on).
    internal static class OutfitLinks
    {
        internal const string ListName = ".slots-linked", EmptiedName = ".hollow", Format = "slots-linked-1", FileName = "linked-outfits.json";
        internal const string RestoreRelative = @"reframework\data\SF6_Costumes_Data\linked_needs_restore.json", SourcesRelative = @"reframework\data\SF6_Costumes_Data\pak_sources.tsv";
        internal const string LoaderDll = "amd_ags_x64.dll", LoaderMark = "SF6-LINKED-OUTFITS-1:tex1";   // in every Slotsloader that reads emptied files (and by these read rules)
        internal const long MinSize = 1024 * 1024, KeptHead = 64 * 1024;   // common/hollow_file.hpp
        private const long SpaceMargin = 256L * 1024 * 1024;
        // Linux (OutfitLinksLinux): never on by itself, not in a new Manager either. It was tried under Wine on made-up outfits, not in
        // SF6 on a player's PC yet: the one-time card says so, and the player decides (the user, 31 Dec 2026; MainFormSpaceOffer.cs).
        internal static bool StartsOn { get { return !LinuxPlatform.IsLinux; } }

        internal static string DataDirForTests;                    // tests: another Data folder for the setting
        internal static Func<string, long> FreeSpaceForTests;
        private static string DataDir { get { return DataDirForTests ?? AppConfig.DataDir; } }
        public sealed class Choice { public string Format = "sf6-linked-outfits-v1"; public bool On, New; }   // New: nobody chose it, a new Manager starts with it (FirstStart)
        internal static bool On(string dataDir = null) { return Setting(dataDir) == true; }
        internal static bool Chosen(string dataDir = null) { return File.Exists(Path.Combine(dataDir ?? DataDir, FileName)); }   // or offered once (MainFormSpaceOffer.cs)
        // null: never chosen in this app folder
        private static bool? Setting(string dataDir = null)
        {
            Choice c = ReadChoice(dataDir); return c == null || (c.New && !StartsOn) ? (bool?)null : c.On;   // (New: a Data folder from Windows, where nobody chose yet)
        }
        private static Choice ReadChoice(string dataDir)
        {
            try { string path = Path.Combine(dataDir ?? DataDir, FileName); return File.Exists(path) ? Json.Read<Choice>(path) : null; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return null; }
        }
        // 25 Dec 2026 (the user: "for newer installs, have the space thing toggled from the start"): a new Manager starts with it on. New
        // is a Data folder with nothing in it, so this is called before anything is written there. Whoever updates keeps what they
        // had. Settle, once the game folder is known: only a game without extra outfits. Outfits installed by another Manager
        // folder stay as they are, as an older Manager may still be used for them.
        internal static void FirstStart(string dataDir = null)
        {
            try
            {
                if (!StartsOn) return;
                string dir = dataDir ?? DataDir;
                if (Directory.Exists(dir) && Directory.EnumerateFileSystemEntries(dir).Any()) return;
                Directory.CreateDirectory(dir); Json.Write(Path.Combine(dir, FileName), new Choice { On = true, New = true });
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
        }
        internal static void Settle(string gameRoot, string dataDir = null)
        {
            try
            {
                Choice c = ReadChoice(dataDir);
                if (c == null || !c.New || String.IsNullOrWhiteSpace(gameRoot) || !Directory.Exists(gameRoot)) return;
                if (!StartsOn || Folders(Path.Combine(gameRoot, "reframework", "costume_mods")).Any(f => Installer.ReadManaged(f) != null)) File.Delete(Path.Combine(dataDir ?? DataDir, FileName));   // never chosen
                else SetOn(true, dataDir);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
        }
        // The user's mod libraries, or null when the settings can't be read
        internal static List<string> LibrariesForTests;
        private static List<string> Libraries()
        {
            if (LibrariesForTests != null) return LibrariesForTests;
            try
            {
                if (File.Exists(Path.Combine(AppConfig.DataDir, "settings.json"))) return AppConfig.Load().Libraries;
                // Settings never saved: the libraries this Manager found by itself, as the window shows them
                if (found == null) found = AppConfig.Detected().Libraries;
                return found.Count == 0 ? null : found;
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return null; }
        }
        private static List<string> found;
        // A mod outside every library (a project's folder, a download) is not kept for the outfits: it is cleaned up one day
        private static bool InLibrary(string source, List<string> libraries)
        {
            try { return libraries != null && libraries.Any(l => !String.IsNullOrWhiteSpace(l) && NativeModCheck.IsWithin(source, l)); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }
        // Nothing was put back for lack of room: it can be tried again
        internal sealed class NoRoomException : IOException { internal NoRoomException(string message) : base(message) { } }
        // Neither the pak nor the library has them: no second try helps
        internal class LostException : IOException { internal LostException(string message) : base(message) { } }
        // Linux: the same as long as the mod's library isn't there (a card that is out, a drive that isn't mounted)
        internal sealed class LibraryAwayException : LostException { internal LibraryAwayException(string message) : base(message) { } }
        // The costume pak has bytes that nothing else has: it stays
        internal sealed class OnlyCopyException : IOException { internal OnlyCopyException(string message) : base(message) { } }
        internal static void SetOn(bool on, string dataDir = null) { string dir = dataDir ?? DataDir; Directory.CreateDirectory(dir); Json.Write(Path.Combine(dir, FileName), new Choice { On = on }); }

        // ---- The two lists ------------------------------------------------------------------------------------------------
        internal sealed class LinkedFile { internal string Path, Sha; internal long Size, Time; internal uint? Crc; }   // Path: natives/..., as the install record writes it
        internal sealed class LinkedList
        {
            internal string Stamp = "", Source = "";
            internal readonly Dictionary<string, LinkedFile> Files = new Dictionary<string, LinkedFile>(StringComparer.OrdinalIgnoreCase);
        }
        internal static LinkedList ReadList(string folder)
        {
            string file = Path.Combine(folder, ListName);
            if (!File.Exists(file)) return null;
            string[] lines = File.ReadAllLines(file, Encoding.Default);
            if (lines.Length == 0 || !lines[0].StartsWith(Format, StringComparison.Ordinal)) return null;
            var list = new LinkedList { Stamp = lines[0].Length > Format.Length + 1 ? lines[0].Substring(Format.Length + 1) : "" };
            foreach (string line in lines.Skip(1))
            {
                string[] p = line.Split('|');
                if (p.Length == 2 && p[0] == "source") { list.Source = FromHex(p[1]); continue; }
                long size, time; uint crc;
                if (p.Length < 4 || !Int64.TryParse(p[1], NumberStyles.None, CultureInfo.InvariantCulture, out size) || !Int64.TryParse(p[2], NumberStyles.None, CultureInfo.InvariantCulture, out time)) continue;
                string path = p[0].Replace('\\', '/');
                list.Files[path] = new LinkedFile { Path = path, Size = size, Time = time, Sha = p[3], Crc = p.Length > 4 && UInt32.TryParse(p[4], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out crc) ? crc : (uint?)null };
            }
            return list;
        }
        private static void WriteList(string folder, LinkedList list)
        {
            string file = Path.Combine(folder, ListName);
            using (new KeptFolderTimes(folder))
            {
                if (list == null || list.Files.Count == 0) { if (File.Exists(file)) File.Delete(file); return; }
                var text = new StringBuilder(Format + "|" + list.Stamp + "\n").Append("source|").Append(Hex(Encoding.UTF8.GetBytes(list.Source ?? ""))).Append('\n');
                foreach (LinkedFile f in list.Files.Values.OrderBy(x => x.Path, StringComparer.OrdinalIgnoreCase))
                    text.Append(f.Path.Replace('/', '\\')).Append('|').Append(f.Size).Append('|').Append(f.Time).Append('|').Append(f.Sha).Append('|').Append(f.Crc.HasValue ? f.Crc.Value.ToString("x8") : "").Append('\n');
                DurableFile.Write(file, Encoding.Default.GetBytes(text.ToString()));
            }
        }
        private static string FromHex(string hex)
        {
            try { return Encoding.UTF8.GetString(Enumerable.Range(0, hex.Length / 2).Select(i => Convert.ToByte(hex.Substring(i * 2, 2), 16)).ToArray()); }
            catch (FormatException) { return ""; }
        }
        // Slotsloader must not empty anything here again: only what is still emptied stays listed
        private static void ListOnlyEmptied(string folder)
        {
            LinkedList list = ReadList(folder); if (list == null) return;
            var still = new HashSet<string>(Emptied(folder, list), StringComparer.OrdinalIgnoreCase);
            foreach (string p in list.Files.Keys.Where(k => !still.Contains(k)).ToList()) list.Files.Remove(p);
            WriteList(folder, list);
        }
        private static HashSet<string> ReadEmptied(string folder)
        {
            string file = Path.Combine(folder, EmptiedName);
            var set = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            if (File.Exists(file)) foreach (string line in File.ReadAllLines(file, Encoding.Default)) if (line.Trim().Length > 0) set.Add(line.Trim().Replace('\\', '/'));
            return set;
        }
        private static void WriteEmptied(string folder, ICollection<string> names)
        {
            string file = Path.Combine(folder, EmptiedName);
            using (new KeptFolderTimes(folder))
            {
                if (names.Count == 0) { if (File.Exists(file)) File.Delete(file); return; }
                DurableFile.Write(file, Encoding.Default.GetBytes(String.Concat(names.Select(n => n.Replace('/', '\\').ToLowerInvariant()).OrderBy(n => n, StringComparer.Ordinal).Select(n => n + "\n"))));
            }
        }
        // The outfit folder's own dates stay: "Restart SF6 to load it" (LoaderResults) and the snapshot stamp read them.
        private sealed class KeptFolderTimes : IDisposable
        {
            private readonly string folder; private readonly DateTime created, written;
            internal KeptFolderTimes(string path) { folder = path; created = Directory.GetCreationTimeUtc(path); written = Directory.GetLastWriteTimeUtc(path); }
            public void Dispose()
            {
                try { if (Directory.Exists(folder)) { Directory.SetCreationTimeUtc(folder, created); Directory.SetLastWriteTimeUtc(folder, written); } }
                catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; Program.Log(ex); }
            }
        }

        internal static bool IsList(string relative) { return relative.Equals(ListName, StringComparison.OrdinalIgnoreCase) || relative.StartsWith(EmptiedName, StringComparison.OrdinalIgnoreCase) || relative.StartsWith(ListName + ".", StringComparison.OrdinalIgnoreCase); }
        // Cheap: nothing else is read for an outfit without either list
        internal static bool Has(string folder) { return !String.IsNullOrEmpty(folder) && (File.Exists(Path.Combine(folder, EmptiedName)) || File.Exists(Path.Combine(folder, ListName))); }
        // Linux: also when both lists are gone (a copy without its dot files): an emptied file is known there by its own bytes, and is listed again
        private static bool Linked(string folder) { return Has(folder) || (LinuxPlatform.IsLinux && !String.IsNullOrEmpty(folder) && Relist(folder)); }
        private static bool Relist(string folder)
        {
            string natives = Path.Combine(folder, "natives"); var found = new List<string>();
            if (!Directory.Exists(natives)) return false;
            try
            {
                foreach (string file in Directory.EnumerateFiles(natives, "*.tex.*", SearchOption.AllDirectories))
                {
                    string path = file.Substring(folder.TrimEnd('\\').Length + 1).Replace('\\', '/');
                    if (Texture(path, new FileInfo(file).Length) && OutfitLinksLinux.Marked(file)) found.Add(path);
                }
                if (found.Count == 0) return false;
                WriteEmptied(folder, found); Program.LogLine("Linked outfits: " + Path.GetFileName(folder) + " had " + found.Count + " emptied textures no list named: listed again"); return true;
            }
            // never "nothing is emptied here" when that could not be found out: whoever asks is about to move, copy or delete something
            catch (UnauthorizedAccessException ex) { throw new IOException("The emptied textures of " + Path.GetFileName(folder) + " could not be listed: " + ex.Message, ex); }
        }
        private static bool Texture(string path, long size) { return size >= MinSize && path.IndexOf(".tex.", StringComparison.OrdinalIgnoreCase) >= 0 && path.StartsWith("natives/", StringComparison.OrdinalIgnoreCase); }
        private static bool Plain(string path) { return path.IndexOf('|') < 0 && path.All(c => c >= 32 && c < 127); }

        private static long Time(string file) { return File.GetLastWriteTimeUtc(file).ToFileTimeUtc(); }
        // Its own bytes say it: sparse, and zeros up to its end (hollow::tail_is_zero)
        private static bool LooksEmptied(string file)
        {
            if ((File.GetAttributes(file) & FileAttributes.SparseFile) != 0 && ZeroTail(file)) return true;
            if (LinuxPlatform.IsLinux) return OutfitLinksLinux.Marked(file);   // Wine shows no file as sparse
            // Windows: a game folder that was copied here from Linux. Slotsloader knows such a file by the mark too, and leaves the outfit out
            try { return OutfitLinksLinux.Marked(file); } catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; return false; }
        }
        private static bool ZeroTail(string file)
        {
            using (var s = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            {
                if (s.Length <= KeptHead) return false;
                var tail = new byte[(int)Math.Min(4096, s.Length - KeptHead)];
                s.Position = s.Length - tail.Length; int read = 0;
                while (read < tail.Length) { int n = s.Read(tail, read, tail.Length - read); if (n <= 0) return false; read += n; }
                return tail.All(b => b == 0);
            }
        }
        // The emptied files of an outfit, by the rules Slotsloader reads them with (linked_emptied)
        internal static List<string> Emptied(string folder) { return Emptied(folder, ReadList(folder)); }
        // passOver: a file that can't be read is left out of the answer; else it throws (whoever asks is about to move, copy or delete something)
        private static List<string> Emptied(string folder, LinkedList list, bool passOver = false)
        {
            Func<Func<bool>, bool> ask = delegate(Func<bool> test) { if (!passOver) return test(); try { return test(); } catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; Program.Log(ex); return false; } };
            var result = new List<string>();
            HashSet<string> named = ReadEmptied(folder);
            foreach (string name in named)
            {
                string file = Safety.Under(folder, name); LinkedFile f = null;
                if (!File.Exists(file)) continue;
                if (list != null) list.Files.TryGetValue(name, out f);
                // Linux: the bytes alone decide. A build cut short after it wrote the list leaves whole files in it; a file Windows emptied has no
                // mark and shows no flag there, and a copied game folder has other dates
                if (ask(() => LinuxPlatform.IsLinux ? LooksEmptied(file) || ((f == null || new FileInfo(file).Length == f.Size) && OutfitLinksLinux.RestIsZero(file))
                    : f == null || (new FileInfo(file).Length == f.Size && Time(file) == f.Time) || LooksEmptied(file))) result.Add(f == null ? name : f.Path);
            }
            if (list != null)
                foreach (LinkedFile f in list.Files.Values)
                {
                    if (named.Contains(f.Path)) continue;
                    string file = Safety.Under(folder, f.Path);
                    if (File.Exists(file) && ask(() => LooksEmptied(file))) result.Add(f.Path);
                }
            return result;
        }

        // ---- Linking ------------------------------------------------------------------------------------------------------
        // The checksums the source lists for the files of a plan (ZIP, or 7-Zip's listing), taken while it is open
        internal static Dictionary<string, uint> Checksums(SourceReader reader, CompositionPlan plan)
        {
            var sums = new Dictionary<string, uint>(StringComparer.OrdinalIgnoreCase);
            foreach (KeyValuePair<string, PlannedFile> f in plan.Files)
            {
                SourceEntry e;
                if (!Texture(f.Key, f.Value.Asset.Size) || !reader.Entries.TryGetValue(f.Value.Asset.EntryPath, out e)) continue;
                uint? crc = e.ZipChecksum ?? e.ListedCrc;
                if (crc.HasValue) sums[f.Key] = crc.Value;
            }
            return sums;
        }
        private static bool Rebuilt(InstallManifest m, string path) { return (m.RebuiltSwatches != null && m.RebuiltSwatches.ContainsKey(path)) || (m.RebuiltMaterials != null && m.RebuiltMaterials.ContainsKey(path)); }
        // Why an outfit keeps all its files, or null. Added parts come from other mods: left alone in this version.
        internal static string WhyNot(InstallManifest m) { return WhyNot(m, Libraries()); }
        private static string WhyNot(InstallManifest m, List<string> libraries)
        {
            if (m == null || m.Sha256 == null) return "not installed by the Manager";
            if (m.Parts != null && m.Parts.Count > 0) return "has parts added from other mods";
            if (String.IsNullOrWhiteSpace(m.SourcePath) || (!File.Exists(m.SourcePath) && !Directory.Exists(m.SourcePath)) || !InLibrary(m.SourcePath, libraries)) return "its mod is not in the library";
            return null;
        }
        // An install that just copied its files from the source: they are the library's bytes. Never fails the install.
        internal static void Installed(string stage, InstallManifest m, Dictionary<string, uint> sums, string stamp, string costumeRoot)
        {
            try
            {
                if (!On() || WhyNot(m) != null || String.IsNullOrEmpty(stamp) || NativeModCheck.IsWithin(m.SourcePath, Path.GetDirectoryName(Path.GetFullPath(costumeRoot)))) return;
                var list = new LinkedList { Stamp = stamp, Source = m.SourcePath };
                foreach (KeyValuePair<string, string> f in m.Sha256)
                {
                    string file = Safety.Under(stage, f.Key);
                    if (!Plain(f.Key) || Rebuilt(m, f.Key) || !File.Exists(file)) continue;
                    long size = new FileInfo(file).Length; uint crc;
                    if (!Texture(f.Key, size)) continue;
                    list.Files[f.Key] = new LinkedFile { Path = f.Key, Size = size, Time = Time(file), Sha = f.Value.ToLowerInvariant(), Crc = sums != null && sums.TryGetValue(f.Key, out crc) ? crc : (uint?)null };
                }
                WriteList(stage, list);
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); try { File.Delete(Path.Combine(stage, ListName)); } catch { } }
        }
        // An installed outfit compared with its source again: the list then names what is the same there. Files that are whole
        // are read and compared (size, CRC-32 and the recorded SHA-256); an emptied one by its recorded checksum. A source that
        // lists no checksum has the file unpacked and hashed. Files emptied here that the source no longer has are put back.
        private static LinkedList Link(string folder, InstallManifest m, string sevenZip, Action<long> read)
        {
            Linked(folder); LinkedList old = ReadList(folder);
            var emptied = new HashSet<string>(Emptied(folder, old), StringComparer.OrdinalIgnoreCase);
            var list = new LinkedList { Source = m.SourcePath };
            using (var reader = new SourceReader(m.SourcePath, sevenZip))
            {
                list.Stamp = MainForm.SourceStamp(m.SourcePath) ?? "";
                CompositionPlan plan = Composer.Plan(PackageReader.Load(m.SourcePath, reader, false), m.SelectedIds, false, FighterSplit.CodeOf(m.Character));
                Dictionary<string, uint> sums = Checksums(reader, plan);
                var candidates = new List<LinkedFile>(); var unlisted = new List<LinkedFile>();
                foreach (KeyValuePair<string, string> f in m.Sha256)
                {
                    PlannedFile p; string file = Safety.Under(folder, f.Key); uint crc;
                    if (!Plain(f.Key) || Rebuilt(m, f.Key) || !plan.Files.TryGetValue(f.Key, out p) || !File.Exists(file)) continue;
                    long size = new FileInfo(file).Length;
                    if (!Texture(f.Key, size) || p.Asset.Size != size) continue;
                    candidates.Add(new LinkedFile { Path = f.Key, Size = size, Time = Time(file), Sha = f.Value.ToLowerInvariant(), Crc = sums.TryGetValue(f.Key, out crc) ? crc : (uint?)null });
                }
                object gate = new object(); CancellationToken token = OperationContext.Token; Action<OperationProgress> progress = OperationContext.Progress;
                Each(candidates, delegate(LinkedFile c)
                {
                    using (OperationContext.Begin(token, progress))
                    {
                        LinkedFile was = null; if (old != null) old.Files.TryGetValue(c.Path, out was);
                        if (emptied.Contains(c.Path))
                        {
                            if (was == null || was.Sha != c.Sha) return;
                            if (!c.Crc.HasValue || !was.Crc.HasValue) { lock (gate) unlisted.Add(c); return; }
                            if (c.Crc.Value == was.Crc.Value) lock (gate) list.Files[c.Path] = c;
                            return;
                        }
                        uint crc; string sha = HashFile(Safety.Under(folder, c.Path), out crc);
                        if (read != null) read(c.Size);
                        if (sha != c.Sha) return;   // changed by hand since it was installed
                        if (!c.Crc.HasValue) lock (gate) unlisted.Add(c);
                        else if (crc == c.Crc.Value) lock (gate) list.Files[c.Path] = c;
                    }
                });
                if (unlisted.Count > 0)
                {
                    Dictionary<string, string> there = reader.VerifyFiles(unlisted.Select(c => plan.Files[c.Path]));
                    foreach (LinkedFile c in unlisted) { string sha; if (there.TryGetValue(c.Path, out sha) && String.Equals(sha, c.Sha, StringComparison.OrdinalIgnoreCase)) list.Files[c.Path] = c; }
                }
            }
            List<string> lost = emptied.Where(e => !list.Files.ContainsKey(e)).ToList();
            if (lost.Count > 0) MakeWhole(folder, sevenZip, lost);
            WriteList(folder, list);
            return list;
        }
        private static void Each<T>(ICollection<T> items, Action<T> work)
        {
            try { Parallel.ForEach(items, new ParallelOptions { MaxDegreeOfParallelism = Math.Max(1, Math.Min(4, Environment.ProcessorCount)), CancellationToken = OperationContext.Token }, work); }
            catch (AggregateException ex) { System.Runtime.ExceptionServices.ExceptionDispatchInfo.Capture(ex.InnerExceptions[0]).Throw(); }
        }
        private static string HashFile(string file, out uint crc)
        {
            var sum = new ZipCrc32();
            using (SHA256 sha = FastHash.Sha256())
            using (var s = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.Read, 4096, FileOptions.SequentialScan))
            {
                var buffer = new byte[1024 * 1024]; int n;
                while ((n = s.Read(buffer, 0, buffer.Length)) > 0) { OperationContext.ThrowIfCancellationRequested(); sum.Update(buffer, n); sha.TransformBlock(buffer, 0, n, null, 0); }
                sha.TransformFinalBlock(new byte[0], 0, 0); crc = sum.Value; return Hex(sha.Hash);
            }
        }
        private static string Hex(byte[] hash) { return BitConverter.ToString(hash).Replace("-", "").ToLowerInvariant(); }

        // ---- Putting files back -------------------------------------------------------------------------------------------
        internal static int Restores;   // tests: files put back
        private const string ManifestUnreadable = "the outfit's record is missing or unreadable";
        // `only`: these files (natives/...), else every emptied one. pakOnly: the archive is not unpacked (the pak is about to
        // go). Returns the bytes put back; throws when a file can't be, after putting back what can: NoRoomException (before the
        // first file), LostException (nothing has it), any other IOException (something was in the way: try again).
        // An outfit the last build had to leave out is built again at the next start.
        internal static long MakeWhole(string folder, string sevenZip = null, IEnumerable<string> only = null, bool pakOnly = false)
        {
            if (!Linked(folder)) return 0;
            Safety.NoReparseChain(folder);
            using (PaksLock.Take(GameOf(folder)))
            {
                LinkedList list = ReadList(folder);
                List<string> emptied = Emptied(folder, list);
                InstallManifest m = Installer.ReadManaged(folder);
                HashSet<string> wanted = only == null ? null : new HashSet<string>(only.Select(p => p.Replace('\\', '/')), StringComparer.OrdinalIgnoreCase);
                List<string> todo = emptied.Where(e => wanted == null || wanted.Contains(e)).ToList();
                if (todo.Count == 0) { if (emptied.Count == 0) WriteEmptied(folder, new string[0]); return 0; }
                string name = m == null ? Path.GetFileName(folder) : m.Name;
                var files = new List<LinkedFile>(); var failed = new List<string>();
                foreach (string path in todo)
                {
                    LinkedFile f = null; string sha = null, exact = path;
                    if (list != null) list.Files.TryGetValue(path, out f);
                    if (m != null) foreach (KeyValuePair<string, string> k in m.Sha256) if (k.Key.Equals(path, StringComparison.OrdinalIgnoreCase)) { exact = k.Key; sha = k.Value.ToLowerInvariant(); break; }
                    if (f != null && f.Sha.Length == 64) sha = f.Sha.ToLowerInvariant();
                    if (sha == null) { failed.Add(path); continue; }
                    string file = Safety.Under(folder, path);
                    files.Add(new LinkedFile { Path = exact, Sha = sha, Size = new FileInfo(file).Length, Time = Time(file) });
                }
                // no record says what they were (the outfit's own is unreadable): the pak may well have them
                string unknown = failed.Count == 0 || !pakOnly ? null : String.Format("The textures of {0} could not be read: {1}", name, ManifestUnreadable);
                long need = files.Sum(f => f.Size), free = FreeSpace(folder);
                if (free >= 0 && free < need + SpaceMargin) throw new NoRoomException("Not enough free space to put the textures of " + name + " back: " + Utilities.FriendlyBytes(need) + " needed, " + Utilities.FriendlyBytes(free) + " free on the game's drive.");
                string staging = Path.Combine(ReframeworkOf(folder), ".slotsloader-installer-staging"); Safety.NoReparseChain(staging); Directory.CreateDirectory(staging);
                // left by a run that was cut short (this runs alone: PaksLock)
                foreach (string stale in Directory.GetDirectories(staging, "w????????")) try { Safety.DeleteGenerated(stale, staging); } catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; Program.Log(ex); }
                string scratch = Safety.NewFolder(staging, "w");
                var back = new HashSet<string>(StringComparer.OrdinalIgnoreCase); long bytes = 0; string trouble = null;
                var own = new HashSet<string>(StringComparer.OrdinalIgnoreCase);   // Linux: the user's own black textures: nothing but zeros after the head, as in a file Windows emptied
                string place = m == null ? RelativeOf(folder) : NativeModCheck.IsWithin(folder, Path.Combine(ReframeworkOf(folder), "costume_mods")) ? RelativeOf(folder) : m.Character + "\\" + m.Name;
                try
                {
                    CancellationToken token = OperationContext.Token; Action<OperationProgress> progress = OperationContext.Progress;
                    object gate = new object(); int number = 0;
                    Action<LinkedFile, string> put = delegate(LinkedFile f, string from)
                    {
                        string now = Safety.Under(folder, f.Path);
                        if (LinuxPlatform.IsLinux && !OutfitLinksLinux.Marked(now) && !OutfitLinksLinux.SameHead(from, now)) { lock (gate) own.Add(f.Path); return; }
                        Place(from, Safety.Under(folder, f.Path), f.Time);
                        lock (gate) { back.Add(f.Path); bytes += f.Size; Restores++; OperationContext.Report("Putting textures back · " + name, bytes, need); }
                    };
                    string there; PakMap pak = PakMap.Load(GameOf(folder));
                    if (pak == null && PakMap.ListInPlace(GameOf(folder), out there) != null) trouble = "Slotsloader's costume pak could not be opened";
                    if (pak != null)
                        Each(files, delegate(LinkedFile f)
                        {
                            using (OperationContext.Begin(token, progress))
                            {
                                OperationContext.ThrowIfCancellationRequested();
                                byte[] data;
                                try { data = pak.Read(place, f); } catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; Program.Log(ex); trouble = ex.Message; return; }
                                if (data == null) return;
                                string tmp = Path.Combine(scratch, "p" + Interlocked.Increment(ref number));
                                File.WriteAllBytes(tmp, data);
                                put(f, tmp);
                            }
                        });
                    List<LinkedFile> rest = files.Where(f => !back.Contains(f.Path) && !own.Contains(f.Path)).ToList();
                    if (rest.Count > 0 && !pakOnly && m != null && (File.Exists(m.SourcePath) || Directory.Exists(m.SourcePath)))
                    {
                        try
                        {
                            using (var reader = new SourceReader(m.SourcePath, sevenZip ?? SevenZip()))
                            {
                                CompositionPlan plan = Composer.Plan(PackageReader.Load(m.SourcePath, reader, false), m.SelectedIds, false, FighterSplit.CodeOf(m.Character));
                                var known = new Dictionary<string, LinkedFile>(StringComparer.OrdinalIgnoreCase);
                                foreach (LinkedFile f in rest) { PlannedFile p; if (plan.Files.TryGetValue(f.Path, out p) && p.Asset.Size == f.Size) known[f.Path] = f; }
                                if (known.Count > 0)
                                {
                                    string to = Path.Combine(scratch, "s"), raw = Path.Combine(scratch, "x"); Directory.CreateDirectory(to); Directory.CreateDirectory(raw);
                                    // short names in the scratch, so the path limit is the outfit's own
                                    var planned = new List<PlannedFile>(); var byName = new Dictionary<string, LinkedFile>(StringComparer.OrdinalIgnoreCase); int n = 0;
                                    foreach (LinkedFile f in known.Values)
                                    {
                                        PlannedFile p = plan.Files[f.Path]; string s = (n++).ToString(CultureInfo.InvariantCulture); byName[s] = f;
                                        planned.Add(new PlannedFile { Component = p.Component, Asset = new NativeAsset { EntryPath = p.Asset.EntryPath, Size = p.Asset.Size, DestinationPath = s } });
                                    }
                                    reader.CopyFilesEach(planned, to, raw, delegate(PlannedFile p, string sha) { LinkedFile f = byName[p.Asset.DestinationPath]; if (String.Equals(sha, f.Sha, StringComparison.OrdinalIgnoreCase)) put(f, Safety.Under(to, p.Asset.DestinationPath)); });
                                }
                            }
                        }
                        catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); trouble = ex.Message; }
                    }
                }
                finally
                {
                    // also after a cancel: what is back is no longer listed as empty
                    if (back.Count + own.Count > 0)
                    {
                        HashSet<string> named = ReadEmptied(folder); named.ExceptWith(back); named.ExceptWith(own); WriteEmptied(folder, named);
                        // same names, sizes and dates: Slotsloader would find nothing changed and keep the pak without the outfit
                        if (LeftOut(GameOf(folder)).Contains(place.Replace('\\', '/'))) LoaderCostumePak.ClearFingerprint(GameOf(folder));
                    }
                    try { Safety.DeleteGenerated(scratch, staging); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
                }
                failed.AddRange(files.Where(f => !back.Contains(f.Path) && !own.Contains(f.Path)).Select(f => f.Path));
                if (unknown != null) throw new IOException(unknown);
                if (failed.Count > 0 && trouble != null) throw new IOException(String.Format("The textures of {0} could not be read: {1}", name, trouble));
                if (failed.Count > 0 && !pakOnly && m != null && OutfitLinksLinux.LibraryAway(m.SourcePath, Libraries())) throw new LibraryAwayException(String.Format("The textures of {0} can't be put back while its mod library isn't there. Connect its drive or card first.", name));
                if (failed.Count > 0) throw new LostException(String.Format(pakOnly
                    ? failed.Count == 1 ? "{0} texture of {1} can't be put back: Slotsloader's costume pak doesn't have it." : "{0} textures of {1} can't be put back: Slotsloader's costume pak doesn't have them."
                    : failed.Count == 1 ? "{0} texture of {1} can't be put back: neither Slotsloader's costume pak nor its mod in the library has it. Install the outfit again from its mod." : "{0} textures of {1} can't be put back: neither Slotsloader's costume pak nor its mod in the library has them. Install the outfit again from its mod.", failed.Count, name));
                return bytes;
            }
        }
        // The restored file takes the emptied one's place under its name, with the same dates (Slotsloader knows a file by them)
        private static void Place(string from, string target, long time)
        {
            // on the disk before the emptied file goes and its line in the list with it: a power cut never leaves zeros unlisted
            using (var s = new FileStream(from, FileMode.Open, FileAccess.ReadWrite, FileShare.Read)) s.Flush(true);
            DateTime created = File.GetCreationTimeUtc(target);
            File.SetCreationTimeUtc(from, created); File.SetLastWriteTimeUtc(from, DateTime.FromFileTimeUtc(time));
            for (int attempt = 0; ; attempt++)
            {
                if (MoveFileEx(from, target, 1 | 8)) break;   // replace, write through
                int error = Marshal.GetLastWin32Error();
                if (attempt >= DurableFile.ReplaceRetries || (error != 5 && error != 32 && error != 33)) throw new IOException(Path.GetFileName(target) + " could not be put back: " + new Win32Exception(error).Message);
                Thread.Sleep(15 + 15 * attempt);
            }
            if (Time(target) != time) File.SetLastWriteTimeUtc(target, DateTime.FromFileTimeUtc(time));
        }
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool MoveFileEx(string from, string to, int flags);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        private static extern uint GetCompressedFileSizeW(string name, out uint high);

        private static long FreeSpace(string folder) { if (FreeSpaceForTests != null) return FreeSpaceForTests(folder); if (LinuxPlatform.IsLinux) return OutfitLinksLinux.FreeSpace(folder); try { return new DriveInfo(Path.GetPathRoot(Path.GetFullPath(folder))).AvailableFreeSpace; } catch (Exception ex) { if (ex is OutOfMemoryException) throw; return -1; } }
        private static string SevenZip()
        {
            try { return File.Exists(Path.Combine(AppConfig.DataDir, "settings.json")) ? AppConfig.Load().SevenZipPath : ""; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return ""; }
        }
        // <game>\reframework of an outfit folder (costume_mods\Ryu\Outfit, or a sibling area such as the disabled outfits)
        private static string ReframeworkOf(string folder)
        {
            for (string d = Path.GetFullPath(folder).TrimEnd('\\'); d != null; d = Path.GetDirectoryName(d))
                if (Path.GetFileName(d).Equals("costume_mods", StringComparison.OrdinalIgnoreCase) || Path.GetFileName(d).StartsWith(".slotsloader-installer-", StringComparison.OrdinalIgnoreCase)) return Path.GetDirectoryName(d);
            throw new IOException("Not an extra outfit's folder: " + folder);
        }
        private static string GameOf(string folder) { return Path.GetDirectoryName(ReframeworkOf(folder)); }
        private static string RelativeOf(string folder) { string f = Path.GetFullPath(folder).TrimEnd('\\'); return Path.GetFileName(Path.GetDirectoryName(f)) + "\\" + Path.GetFileName(f); }

        // Slotsloader's lock (slots_proxy.cpp): one process at a time builds its paks, and empties files while it does
        internal static class PaksLock
        {
            internal const string Name = @"Local\SF6_SlotsLoader_paks";
            internal static IDisposable Take(string gameRoot)
            {
                var mutex = new Mutex(false, Name); bool got = false; IDisposable linux = null;
                try
                {
                    for (int tries = 0; !got; tries++)
                    {
                        try { got = mutex.WaitOne(tries == 0 ? 0 : 200); } catch (AbandonedMutexException) { got = true; }
                        if (got) break;
                        OperationContext.ThrowIfCancellationRequested();
                        OperationContext.Report("Waiting for Slotsloader to finish its costume pak", 0, 0);
                        if (tries > 10 * 60 * 5) throw new IOException("Slotsloader is still building its costume pak. Try again when it is done.");
                    }
                    if (LinuxPlatform.IsLinux) linux = OutfitLinksLinux.OutfitsLock.Take(gameRoot);   // the mutex isn't seen from SF6's own Proton prefix
                    return new Held(mutex, linux);
                }
                catch { if (got) mutex.ReleaseMutex(); mutex.Dispose(); throw; }
            }
            // While an outfit's folder is copied or moved after MakeWhole: a build ending in that moment would empty its files again.
            // Nothing to wait for (null) when it is not linked.
            internal static IDisposable For(string folder) { return Linked(folder) ? Take(GameOf(folder)) : null; }
            private sealed class Held : IDisposable
            {
                private Mutex mutex; private readonly IDisposable linux;
                internal Held(Mutex m, IDisposable l) { mutex = m; linux = l; }
                public void Dispose() { Mutex m = mutex; mutex = null; if (m == null) return; try { if (linux != null) linux.Dispose(); } finally { m.ReleaseMutex(); m.Dispose(); } }
            }
        }

        // Where the costume pak in place holds each file of costume_mods (pak_sources.tsv, written by Slotsloader's build). Read
        // only when its header names a pak that is there by size and date; else the list of the build before (.prev.tsv).
        internal sealed class PakMap
        {
            private struct Place { internal long Offset, Size, Attributes, Full; }
            private string pak; private readonly Dictionary<string, Place> files = new Dictionary<string, Place>(StringComparer.Ordinal);
            private string stamp;
            private static PakMap last; private static readonly object gate = new object();
            private static readonly Encoding Bytes = Encoding.GetEncoding(28591);   // the list is in the ANSI code page: compared byte by byte
            internal int Count { get { return files.Count; } }

            // The pak a list names, or null
            // (anyDate: in a game folder that was copied the pak has another one)
            internal static string PakOf(string gameRoot, string list, bool anyDate = false)
            {
                if (!File.Exists(list)) return null;
                string header; using (var r = new StreamReader(new FileStream(list, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete), Bytes)) header = r.ReadLine();
                string[] f = (header ?? "").Split('\t');
                if (f.Length != 5 || f[0] != "sf6-pak-sources-2") return null;
                foreach (string p in Directory.EnumerateFiles(gameRoot, "re_chunk_000.pak.patch_*.pak"))
                    if (new FileInfo(p).Length.ToString(CultureInfo.InvariantCulture) == f[3] && (anyDate || Time(p).ToString(CultureInfo.InvariantCulture) == f[4])) return p;
                return null;
            }
            internal static string ListInPlace(string gameRoot, out string pak, bool anyDate = false)
            {
                pak = null;
                if (String.IsNullOrEmpty(gameRoot) || !Directory.Exists(gameRoot)) return null;
                string list = Path.Combine(gameRoot, SourcesRelative);
                foreach (string l in new[] { list, list.Substring(0, list.Length - 4) + ".prev.tsv" }) { pak = PakOf(gameRoot, l, anyDate); if (pak != null) return l; }
                return null;
            }
            internal bool Exact;   // the list names the pak by its date too. Else a file is in it only when its bytes there have the recorded SHA-256 (Read)
            internal static PakMap Load(string gameRoot)
            {
                try
                {
                    string pak, list = ListInPlace(gameRoot, out pak); bool exact = list != null;
                    if (!exact) list = ListInPlace(gameRoot, out pak, true);
                    if (list == null) return null;
                    string now = list + "|" + new FileInfo(list).Length + "|" + Time(list) + "|" + pak + "|" + Time(pak);
                    lock (gate)
                    {
                        if (last != null && last.stamp == now) return last;
                        var map = new PakMap { pak = pak, stamp = now, Exact = exact };
                        using (var r = new StreamReader(new FileStream(list, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete, 1 << 20), Bytes))
                        {
                            r.ReadLine(); string line;
                            while ((line = r.ReadLine()) != null)
                            {
                                int a = line.StartsWith("raw|d|", StringComparison.Ordinal) ? 6 : line.StartsWith("data|d|", StringComparison.Ordinal) ? 7 : 0, tab = line.IndexOf('\t');
                                if (a == 0 || tab < 0) continue;
                                string[] key = line.Substring(a, tab - a).Split('|'), v = line.Substring(tab + 1).Split('\t');
                                const string root = @"\reframework\costume_mods\"; int at = key[0].IndexOf(root, StringComparison.Ordinal);
                                if (key.Length < 3 || v.Length < 4 || at < 0) continue;
                                Place p; if (!Int64.TryParse(v[0], out p.Offset) | !Int64.TryParse(v[1], out p.Size) | !Int64.TryParse(v[2], out p.Attributes) | !Int64.TryParse(v[3], out p.Full)) continue;
                                map.files[key[0].Substring(at + root.Length) + "|" + key[1] + "|" + key[2]] = p;
                            }
                        }
                        return last = map;
                    }
                }
                catch (Exception ex) { if (ex is IOException || ex is UnauthorizedAccessException) { Program.Log(ex); return null; } throw; }
            }
            // Lower case the way the loader does it: A to Z only
            private static string Key(string place, LinkedFile f)
            {
                byte[] b = Encoding.Default.GetBytes(place + "\\" + f.Path.Replace('/', '\\'));
                for (int i = 0; i < b.Length; i++) if (b[i] >= 'A' && b[i] <= 'Z') b[i] += 32;
                return Bytes.GetString(b) + "|" + f.Size.ToString(CultureInfo.InvariantCulture) + "|" + f.Time.ToString(CultureInfo.InvariantCulture);
            }
            // A copied outfit has other dates, and SF6's Proton prefix may write names in another code page than this one reads. Then the files
            // of the same path below natives\ and the same size are tried: the SHA-256 decides (Read). The index is made at the first miss.
            private Dictionary<string, List<Place>> byTail;
            private static string Tail(string path, string size) { int n = path.IndexOf("\\natives\\", StringComparison.Ordinal); return n < 0 ? "" : path.Substring(n + 1) + "|" + size; }
            private List<Place> SameTail(LinkedFile f)
            {
                lock (files)
                {
                    List<Place> same;
                    if (byTail == null)
                    {
                        byTail = new Dictionary<string, List<Place>>(StringComparer.Ordinal);
                        foreach (KeyValuePair<string, Place> e in files) { string[] k = e.Key.Split('|'); string n = Tail(k[0], k[1]); if (n.Length == 0) continue; if (!byTail.TryGetValue(n, out same)) byTail[n] = same = new List<Place>(); same.Add(e.Value); }
                    }
                    return byTail.TryGetValue(Tail("\\" + f.Path.Replace('/', '\\').ToLowerInvariant(), f.Size.ToString(CultureInfo.InvariantCulture)), out same) ? same : new List<Place>();
                }
            }
            internal bool Holds(string place, LinkedFile f)
            {
                if (Exact && files.ContainsKey(Key(place, f))) return true;
                try { return !String.IsNullOrEmpty(f.Sha) && Read(place, f) != null; } catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; Program.Log(ex); return false; }
            }
            // The file's bytes, or null: not in the pak, or not the recorded bytes (never handed out then). Throws when the pak
            // could not be read: it may well have them.
            internal byte[] Read(string place, LinkedFile f)
            {
                Place p; bool known = files.TryGetValue(Key(place, f), out p); byte[] data = known ? Read(p, f) : null;
                if (data != null) return data;
                var tried = new HashSet<long>(); if (known) tried.Add(p.Offset);
                foreach (Place q in SameTail(f)) if (tried.Add(q.Offset) && (data = Read(q, f)) != null) return data;
                return null;
            }
            private byte[] Read(Place p, LinkedFile f)
            {
                if (p.Full != f.Size || p.Size <= 0 || p.Size > Int32.MaxValue - 64) return null;
                try
                {
                    var raw = new byte[p.Size]; int read = 0;
                    using (var s = new FileStream(pak, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete, 1 << 20))
                    {
                        s.Position = p.Offset;
                        while (read < raw.Length) { int n = s.Read(raw, read, raw.Length - read); if (n <= 0) return null; read += n; }
                    }
                    byte[] data = PakIndex.Decompress(raw, p.Attributes, p.Full);
                    if (data.LongLength != f.Size) return null;
                    using (SHA256 sha = FastHash.Sha256()) return Hex(sha.ComputeHash(data)) == f.Sha ? data : null;
                }
                catch (InvalidDataException ex) { Program.Log(ex); return null; }
            }
        }

        // ---- All outfits --------------------------------------------------------------------------------------------------
        internal static List<string> Folders(string costumeRoot)
        {
            var list = new List<string>();
            if (String.IsNullOrEmpty(costumeRoot) || !Directory.Exists(costumeRoot)) return list;
            foreach (string character in Directory.EnumerateDirectories(costumeRoot))
            {
                if (Path.GetFileName(character).StartsWith(".") || (File.GetAttributes(character) & (FileAttributes.Hidden | FileAttributes.ReparsePoint)) != 0) continue;
                foreach (string folder in Directory.EnumerateDirectories(character))
                    if (!Path.GetFileName(folder).StartsWith(".") && (File.GetAttributes(folder) & (FileAttributes.Hidden | FileAttributes.ReparsePoint)) == 0) list.Add(folder);
            }
            return list;
        }
        internal sealed class State { internal int Linked, Emptied, Files; internal long Bytes, Saved; }
        // How much the game's drive holds less
        internal static State Measure(string costumeRoot)
        {
            var s = new State();
            foreach (string folder in Folders(costumeRoot).Where(Has))
            {
                LinkedList list = ReadList(folder); if (list != null) { s.Linked++; s.Bytes += list.Files.Values.Sum(f => f.Size); }
                List<string> emptied = Emptied(folder, list); if (emptied.Count > 0) s.Emptied++;
                foreach (string e in emptied)
                {
                    string file = Safety.Under(folder, e); uint high, low;
                    if (LinuxPlatform.IsLinux) { s.Files++; long held = OutfitLinksLinux.Held(file); if (held >= 0) s.Saved += Math.Max(0, new FileInfo(file).Length - held); continue; }
                    low = GetCompressedFileSizeW(file, out high);
                    s.Files++; if (low != UInt32.MaxValue || Marshal.GetLastWin32Error() == 0) s.Saved += Math.Max(0, new FileInfo(file).Length - (((long)high << 32) | low));
                }
            }
            return s;
        }
        // The installed Slotsloader reads emptied files: true, false (an older one would read zeros), or null (none installed)
        private static string markedStamp; private static bool marked;
        internal static bool? LoaderReads(string gameRoot)
        {
            string dll = Path.Combine(gameRoot, LoaderDll);
            if (!File.Exists(dll) || !File.Exists(Path.Combine(gameRoot, "amd_ags_x64_real.dll"))) return null;
            string stamp = dll + "|" + new FileInfo(dll).Length + "|" + Time(dll);
            if (stamp != markedStamp) { marked = Marked(dll); markedStamp = stamp; }
            return marked;
        }
        // Slotsloader empties files here: on Linux one with that part as well. An older one reads them (by their lists) and empties nothing.
        internal static bool? LoaderEmpties(string gameRoot)
        {
            bool? reads = LoaderReads(gameRoot);
            return reads != true || !LinuxPlatform.IsLinux ? reads : OutfitLinksLinux.LoaderEmpties(Path.Combine(gameRoot, LoaderDll));
        }
        internal static bool Holds(string dll, string mark)
        {
            byte[] data; using (var s = new FileStream(dll, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) { data = new byte[s.Length]; int read = 0; while (read < data.Length) { int n = s.Read(data, read, data.Length - read); if (n == 0) break; read += n; } }
            return Encoding.GetEncoding(28591).GetString(data).IndexOf(mark, StringComparison.Ordinal) >= 0;
        }
        private static bool Marked(string dll) { return Holds(dll, LoaderMark); }
        // Linux: SF6 can be started meanwhile, and a Slotsloader that waits for the lock would empty an outfit again between its files being
        // back and its list being gone. Held over both, it goes on without a build. (null: Windows)
        private static IDisposable HoldLinux(string costumeRoot) { return LinuxPlatform.IsLinux ? PaksLock.Take(GameOf(costumeRoot)) : null; }
        // Every outfit with emptied files; the room they need, asked before the first one: half of them back and a full drive helps nobody
        private static List<string> EmptiedFolders(string costumeRoot) { return Folders(costumeRoot).Where(f => Linked(f) && Emptied(f).Count > 0).ToList(); }
        private static void NeedRoom(string costumeRoot, IEnumerable<string> folders)
        {
            long need = 0; foreach (string f in folders) need += Emptied(f).Sum(e => new FileInfo(Safety.Under(f, e)).Length);
            long free = need == 0 ? -1 : FreeSpace(costumeRoot);
            if (free >= 0 && free < need + SpaceMargin) throw new NoRoomException("Not enough free space to put the textures back: " + Utilities.FriendlyBytes(need) + " needed, " + Utilities.FriendlyBytes(free) + " free on the game's drive. Nothing was changed.");
        }
        // Before a change puts another Slotsloader in the game folder (ReplaceEngine.Change): one that doesn't know emptied files
        // would build zeros into its pak. Everything is back first, or the change is refused.
        internal static bool AnyEmptied(string gameRoot) { if (LinuxPlatform.IsLinux) return EmptiedFolders(Path.Combine(gameRoot, "reframework", "costume_mods")).Count > 0; return Folders(Path.Combine(gameRoot, "reframework", "costume_mods")).Any(f => File.Exists(Path.Combine(f, EmptiedName))); }
        internal static void BeforeLoaderGoesIn(string gameRoot, string dll)
        {
            if (!File.Exists(dll) || (Marked(dll) && (!LinuxPlatform.IsLinux || Holds(dll, OutfitLinksLinux.LoaderMark)))) return;   // (Linux: without that mark it goes by the lists alone, and builds zeros where one is lost)
            string root = Path.Combine(gameRoot, "reframework", "costume_mods"); List<string> folders = EmptiedFolders(root); if (folders.Count == 0) return;
            try { NeedRoom(root, folders); foreach (string folder in folders) try { MakeWhole(folder); } catch (LostException ex) { if (ex is LibraryAwayException) throw; Program.Log(ex); } }
            catch (IOException ex) { throw new IOException(String.Format("This Slotsloader is an older one that can't read emptied textures, so they have to be put back first. {0}", ex.Message), ex); }
            Program.LogLine("Linked outfits: " + folders.Count + " made whole for an older Slotsloader");
        }
        // Before update-rollback puts an older Manager back (AppUpdater.Rollback). Does that one know the lists? Its strings say so.
        internal static bool ManagerKnows(string exe)
        {
            return File.Exists(exe) && Encoding.GetEncoding(28591).GetString(File.ReadAllBytes(exe)).IndexOf(Encoding.GetEncoding(28591).GetString(Encoding.Unicode.GetBytes(Format)), StringComparison.Ordinal) >= 0;
        }
        internal static string BeforeOlderManager(string exe, string costumeRoot, string sevenZip, string dataDir)
        {
            if (String.IsNullOrEmpty(costumeRoot) || !Folders(costumeRoot).Any(Linked) || ManagerKnows(exe)) return null;
            try { return TurnOff(costumeRoot, sevenZip, dataDir); }   // the lists go too: Slotsloader would empty the files again
            catch (IOException ex) { throw new IOException(String.Format("Nothing was rolled back: the previous Slotsloader Manager can't read emptied textures, so they have to be put back first. {0}", ex.Message), ex); }
        }
        private static long BigTextures(string folder, InstallManifest m) { return m.Sha256.Keys.Select(k => { var f = new FileInfo(Safety.Under(folder, k)); return f.Exists && Texture(k, f.Length) ? f.Length : 0; }).Sum(); }
        // At most what TurnOn frees, without reading a texture: 0 where Slotsloader can't empty files (sparse files are NTFS's and ReFS's)
        internal static long CouldSave(string costumeRoot)
        {
            if (!Directory.Exists(costumeRoot)) return 0;
            if (!LinuxPlatform.IsLinux) { string format = new DriveInfo(Path.GetPathRoot(Path.GetFullPath(costumeRoot))).DriveFormat; if (!(format == "NTFS" || format == "ReFS")) return 0; }
            List<string> libraries = Libraries(); long bytes = 0;
            foreach (string folder in Folders(costumeRoot).Where(f => !Has(f))) { InstallManifest m = Installer.ReadManaged(folder); if (m != null && WhyNot(m, libraries) == null) bytes += BigTextures(folder, m); }
            return bytes > 0 && LinuxPlatform.IsLinux && OutfitLinksLinux.Holes(GameOf(costumeRoot)) != true ? 0 : bytes;   // (last: it tries the drive with a file)
        }
        // Turned on: every outfit installed before is compared with its mod and linked. Slotsloader empties the files at its next
        // build, so the next start of the game makes one.
        internal static string TurnOn(string costumeRoot, string sevenZip, string dataDir = null)
        {
            int linked = 0; long bytes = 0; var left = new List<string>(); var made = new List<string>(); List<string> libraries = Libraries();
            using (Installer.AcquireMutation(costumeRoot))
            try
            {
                if (LinuxPlatform.IsLinux) OutfitLinksLinux.RequireHoles(GameOf(costumeRoot));
                var work = new List<KeyValuePair<string, InstallManifest>>(); long total = 0, done = 0;
                foreach (string folder in Folders(costumeRoot))
                {
                    InstallManifest m = Installer.ReadManaged(folder); if (m == null) continue;
                    long size = BigTextures(folder, m);
                    if (size == 0) continue;   // nothing big in it: not one that was left out
                    string why = WhyNot(m, libraries); if (why != null) { left.Add(m.Name + ": " + why); continue; }
                    work.Add(new KeyValuePair<string, InstallManifest>(folder, m)); total += size;
                }
                object gate = new object();
                foreach (KeyValuePair<string, InstallManifest> w in work)
                {
                    OperationContext.ThrowIfCancellationRequested();
                    string stage = "Comparing with the library · " + w.Value.Name; long before; lock (gate) before = done;
                    OperationContext.Report(stage, before, total);
                    try
                    {
                        if (!Has(w.Key)) made.Add(w.Key);
                        LinkedList list = Link(w.Key, w.Value, sevenZip, delegate(long n) { long at; lock (gate) { done += n; at = done; } OperationContext.Report(stage, Math.Min(at, total), total); });
                        if (list.Files.Count > 0) { linked++; bytes += list.Files.Values.Sum(f => f.Size); } else left.Add(w.Value.Name + ": no big texture is the same in its mod");
                    }
                    catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.Log(ex); left.Add(w.Value.Name + ": " + ex.Message.TrimEnd('.')); }
                }
                SetOn(true, dataDir);
                if (linked > 0) using (PaksLock.Take(GameOf(costumeRoot))) LoaderCostumePak.ClearFingerprint(GameOf(costumeRoot));
            }
            catch (OperationCanceledException) { if (!On(dataDir)) foreach (string f in made) WriteList(f, null); throw; }   // as it was
            foreach (string l in left) Program.LogLine("Linked outfits: left as it is · " + l);
            return String.Format(linked == 1 ? "{0} outfit linked to the library." : "{0} outfits linked to the library.", linked) + (linked == 0 ? "" : " About " + Utilities.FriendlyBytes(bytes) + " is freed once Slotsloader has built its pak again.")
                + (left.Count > 0 ? " " + String.Format(left.Count == 1 ? "{0} outfit left as it is (see the log)." : "{0} outfits left as they are (see the log).", left.Count) : "");
        }
        // Turned off: every file is back and nothing is emptied again
        internal static string TurnOff(string costumeRoot, string sevenZip, string dataDir = null)
        {
            int outfits = 0; long bytes = 0; var failed = new List<string>();
            using (Installer.AcquireMutation(costumeRoot))
            using (HoldLinux(costumeRoot))
            {
                // It stays on, with its lists, until every file is back: a cancel or a crash on the way leaves it on
                List<string> folders = Folders(costumeRoot).Where(Linked).ToList(); var stuck = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                NeedRoom(costumeRoot, folders);
                foreach (string folder in folders)
                {
                    OperationContext.ThrowIfCancellationRequested();
                    try { long n = MakeWhole(folder, sevenZip); if (n > 0) { outfits++; bytes += n; } }
                    catch (LostException ex) { Program.Log(ex); failed.Add(ex.Message); stuck.Add(folder); }
                }
                SetOn(false, dataDir);
                foreach (string folder in folders) if (stuck.Contains(folder)) ListOnlyEmptied(folder); else WriteList(folder, null);
            }
            return (outfits == 0 ? "No texture had to be put back." : String.Format(outfits == 1 ? "The textures of {0} outfit are back ({1})." : "The textures of {0} outfits are back ({1}).", outfits, Utilities.FriendlyBytes(bytes))) + (failed.Count > 0 ? " " + String.Join(" ", failed) : "");
        }

        // The outfits Slotsloader left out of its last build: "Ryu/Outfit"
        private static HashSet<string> LeftOut(string gameRoot)
        {
            var set = new HashSet<string>(StringComparer.OrdinalIgnoreCase); string file = Path.Combine(gameRoot, RestoreRelative);
            try
            {
                if (!File.Exists(file) || new FileInfo(file).Length > 4L * 1024 * 1024) return set;
                foreach (Dictionary<string, object> o in NativeModCheck.Rows(Json.Read<Dictionary<string, object>>(file), "outfits")) set.Add(NativeModCheck.Value(o, "source").Replace('\\', '/'));
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            return set;
        }
        private static readonly HashSet<string> gaveUp = new HashSet<string>(StringComparer.OrdinalIgnoreCase);   // this session: what could not be put back, not tried at every refresh
        private static readonly HashSet<string> looked = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        private static readonly Dictionary<string, int> tries = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        // Every refresh of the Installed page. Returns what the user should know, or null. Never throws.
        internal static string Refresh(string costumeRoot, string sevenZip)
        {
            try
            {
                bool look = LinuxPlatform.IsLinux && looked.Add(costumeRoot);   // (textures no list names are looked for once a session: every big one is opened)
                List<string> folders = Folders(costumeRoot).Where(f => { try { return look ? Linked(f) : Has(f); } catch (IOException ex) { Program.Log(ex); return false; } }).ToList();
                if (folders.Count == 0) return null;
                bool? set = Setting(); List<string> libraries = Libraries();
                if (set == null) { SetOn(true); set = true; Program.LogLine("Linked outfits: this game folder has some, so it is on in this app folder too"); }
                string game = GameOf(costumeRoot); bool? reads = LoaderReads(game); HashSet<string> leftOut = LeftOut(game);
                string pak; bool listed = PakMap.ListInPlace(game, out pak) != null;
                var work = new List<KeyValuePair<string, string>>();
                foreach (string folder in folders)
                {
                    InstallManifest m = Installer.ReadManaged(folder); LinkedList list = ReadList(folder); bool left = leftOut.Contains(RelativeOf(folder).Replace('\\', '/')), emptied = File.Exists(Path.Combine(folder, EmptiedName));
                    // (one texture that can't be read keeps nobody from looking after the other outfits)
                    if (!emptied && (left || LinuxPlatform.IsLinux)) try { emptied = Emptied(folder, list).Count > 0; } catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; Program.Log(ex); continue; }
                    string source = m == null ? null : m.SourcePath, stamp = String.IsNullOrEmpty(source) ? null : MainForm.SourceStamp(source), why = null;
                    if (set == false) why = "off";   // turned off, not finished then
                    // (Linux: a mod that isn't there, of a library the player took out of Settings, is no card that is out. Z:\ is Linux's own tree: an
                    // outfit that Windows linked, in a game folder both use, has a path like D:\Mods and stays Windows' affair)
                    else if (list != null && ((stamp == null && DriveThere(source, libraries)) || ((stamp != null || (LinuxPlatform.IsLinux && source != null && source.StartsWith("Z:\\", StringComparison.OrdinalIgnoreCase))) && libraries != null && !InLibrary(source, libraries)))) why = "gone";
                    else if (list != null && stamp != null && stamp != list.Stamp) why = "changed";
                    else if (emptied && reads == false) why = "old";
                    else if (emptied && reads == true && (!listed || left)) why = "lost";
                    else if (list != null && stamp != null && !String.Equals(list.Source, source, StringComparison.Ordinal)) why = "moved";
                    if (why != null && !gaveUp.Contains(folder + "|" + why + "|" + stamp)) work.Add(new KeyValuePair<string, string>(folder, why + "|" + stamp));
                }
                if (work.Count == 0) return null;
                IDisposable hold;
                try { hold = Installer.AcquireMutation(costumeRoot); } catch (IOException) { return null; }   // another task: the refresh after it comes here again
                var gone = new List<string>(); var failed = new List<string>(); bool build = false;
                using (hold)
                    foreach (KeyValuePair<string, string> w in work)
                    {
                        string folder = w.Key, why = w.Value.Substring(0, w.Value.IndexOf('|')); InstallManifest m = Installer.ReadManaged(folder); string name = m == null ? Path.GetFileName(folder) : m.Name;
                        try
                        {
                            if (why == "changed")
                            {
                                if (WhyNot(m, libraries) == null) { Link(folder, m, sevenZip, null); Program.LogLine("Linked outfits: " + name + " compared with its changed mod"); }
                                else { MakeWhole(folder, sevenZip); WriteList(folder, null); }
                                continue;
                            }
                            if (why == "moved") { LinkedList l = ReadList(folder); if (l != null) { l.Source = m.SourcePath; WriteList(folder, l); } continue; }
                            long n;
                            using (why == "off" || why == "gone" ? HoldLinux(costumeRoot) : null) { n = MakeWhole(folder, sevenZip); if (why == "off" || why == "gone") WriteList(folder, null); }
                            if (why == "gone") { if (n > 0) gone.Add(name); }
                            else if (why == "off") { }
                            else if (n > 0 && reads == true) build = true;   // the last build went without it (or without a pak)
                            Program.LogLine("Linked outfits: " + name + " · " + Utilities.FriendlyBytes(n) + " put back (" + why + ")");
                        }
                        catch (Exception ex)
                        {
                            if (ex is OutOfMemoryException || ex is OperationCanceledException) throw;
                            Program.Log(ex); failed.Add(ex.Message);
                            // no room: tried again at every refresh. Anything else that was in the way (a damaged archive, a file in use): three times
                            string key = folder + "|" + w.Value; int n; tries.TryGetValue(key, out n); tries[key] = ++n;
                            if (ex is LostException || (n >= 3 && !(ex is NoRoomException))) gaveUp.Add(key);
                            if (ex is LostException && why == "off") ListOnlyEmptied(folder);
                        }
                    }
                if (build) using (PaksLock.Take(game)) LoaderCostumePak.ClearFingerprint(game);
                string text = (gone.Count == 0 ? "" : (gone.Count == 1 ? "The textures of " + gone[0] + " were put back in the game folder: its mod is no longer in the library."
                    : gone.Count <= 3 ? "The textures of " + String.Join(", ", gone) + " were put back in the game folder: their mods are no longer in the library."
                    : String.Format("The textures of {0} outfits were put back in the game folder: their mods are no longer in the library.", gone.Count)) + " ") + String.Join(" ", failed.Distinct().Take(3));
                return text.Trim().Length == 0 ? null : text.Trim();
            }
            catch (OperationCanceledException) { return null; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return null; }
        }
        // (a library on a drive that is not there now is no deleted mod)
        private static bool DriveThere(string source, List<string> libraries) { if (LinuxPlatform.IsLinux) return OutfitLinksLinux.LibraryThere(source, libraries); try { return !String.IsNullOrEmpty(source) && Directory.Exists(Path.GetPathRoot(Path.GetFullPath(source))); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; } }

        // Before a mod is deleted from the library: the outfits linked to it get their files back. Throws when one can't, so the
        // mod is not deleted.
        internal static void BeforeSourceGoes(IEnumerable<string> sources, string costumeRoot, string sevenZip)
        {
            List<string> folders = Folders(costumeRoot).Where(Linked).ToList();
            if (folders.Count == 0) return;
            List<string> going = sources.Where(s => !String.IsNullOrEmpty(s)).Select(s => Path.GetFullPath(s).TrimEnd('\\')).ToList();
            using (Installer.AcquireMutation(costumeRoot))
            using (HoldLinux(costumeRoot))
                foreach (string folder in folders)
                {
                    InstallManifest m = Installer.ReadManaged(folder); if (m == null || String.IsNullOrEmpty(m.SourcePath)) continue;
                    string own = Path.GetFullPath(m.SourcePath).TrimEnd('\\');
                    if (!going.Any(g => own.Equals(g, StringComparison.OrdinalIgnoreCase) || own.StartsWith(g + "\\", StringComparison.OrdinalIgnoreCase))) continue;
                    try { MakeWhole(folder, sevenZip); } catch (IOException ex) { throw new IOException("It stays in the library: " + ex.Message, ex); }
                    WriteList(folder, null);
                }
        }
        // Before Slotsloader's pak is taken away: it is the quick way to put the files back. What the drive has no room for may stay
        // emptied when the library has it as it was (Refresh puts it back once a Slotsloader is installed again); else the pak is
        // the only copy: OnlyCopyException, and the caller leaves it there.
        internal static void BeforePakGoes(string gameRoot)
        {
            string root = Path.Combine(gameRoot, "reframework", "costume_mods"); string pak;
            List<string> folders = EmptiedFolders(root); if (folders.Count == 0) return;
            bool exact = PakMap.ListInPlace(gameRoot, out pak) != null, listed = exact || PakMap.Load(gameRoot) != null; var only = new List<string>();
            foreach (string folder in folders)
            {
                if (listed)
                    try { MakeWhole(folder, null, null, true); continue; }
                    catch (LostException ex) { Program.Log(ex); if (exact) continue; }   // the pak doesn't have them either
                    catch (IOException ex) { Program.Log(ex); }
                LinkedList list = ReadList(folder); InstallManifest m = Installer.ReadManaged(folder);
                if (InLibraryAsListed(m, list) && Emptied(folder, list).All(list.Files.ContainsKey)) continue;
                only.Add(m == null ? Path.GetFileName(folder) : m.Name);
            }
            if (only.Count > 0) throw new OnlyCopyException(only.Count <= 3
                ? String.Format("Slotsloader's costume pak stays: it has the only copy of the big textures of {0}. Free some space on the game's drive or uninstall what is named here, then try again.", String.Join(", ", only))
                : String.Format("Slotsloader's costume pak stays: it has the only copy of the big textures of {0} outfits. Free some space on the game's drive, then try again.", only.Count));
        }
        // The mod is where it was, as it was when the list was made
        private static bool InLibraryAsListed(InstallManifest m, LinkedList list) { return m != null && list != null && list.Stamp.Length > 0 && MainForm.SourceStamp(m.SourcePath) == list.Stamp; }
        // The health check: an emptied file counts as the recorded one when it can be put back
        internal static HashSet<string> Kept(string folder)
        {
            var set = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            try { if (!Linked(folder)) return set; } catch (IOException ex) { Program.Log(ex); return set; }
            LinkedList list = ReadList(folder); PakMap pak = PakMap.Load(GameOf(folder)); InstallManifest m = Installer.ReadManaged(folder);
            bool library = InLibraryAsListed(m, list);
            foreach (string e in Emptied(folder, list, true))   // (the check itself says which file can't be read)
            {
                LinkedFile f = null; if (list != null) list.Files.TryGetValue(e, out f);
                string file = Safety.Under(folder, e);
                string sha = null; if (f != null) sha = f.Sha.ToLowerInvariant(); else if (m != null && m.Sha256 != null) sha = m.Sha256.Where(k => k.Key.Equals(e, StringComparison.OrdinalIgnoreCase)).Select(k => k.Value.ToLowerInvariant()).FirstOrDefault();
                if ((library && f != null) || (pak != null && pak.Holds(RelativeOf(folder), new LinkedFile { Path = e, Sha = sha, Size = new FileInfo(file).Length, Time = Time(file) }))) set.Add(e);
            }
            return set;
        }
    }

    // Save space under Wine (Bottles) and Proton. Slotsloader can't empty a file in place there (Wine refuses FSCTL_SET_ZERO_DATA): it puts
    // one with the same first 64 KiB, size and dates over it, whose rest is a hole Linux keeps no room for (common/hollow_file.hpp,
    // swap_hollow). What differs for this Manager: how such a file is known, how much it holds, which drive a folder is on, and that
    // SF6 runs in another Wine prefix, which sees no mutex of this one.
    internal static class OutfitLinksLinux
    {
        internal const string LoaderMark = "SF6-LINKED-LINUX-1";      // in a Slotsloader that empties on Linux (loader_core.cpp, LINKED_LINUX_MARK)
        private const string Mark = "SF6-EMPTIED-1|";                 // after the head of an emptied file, then its size and a line end (hollow::kMark)
        private const string LockRelative = @"reframework\data\SF6_Costumes_Data\linux_outfits.lock", TryName = ".slots-room.tmp";
        internal const string NoHoles = "The drive with SF6 can't save space this way: its format (exFAT, FAT or NTFS) can't leave a part of a file empty. Nothing was changed.";

        // Its own bytes say it was emptied, whatever became of the lists beside it
        internal static bool Marked(string file)
        {
            using (var s = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            {
                byte[] want = Encoding.ASCII.GetBytes(Mark + s.Length.ToString(CultureInfo.InvariantCulture) + "\n");
                if (s.Length < OutfitLinks.MinSize) return false;
                var have = new byte[want.Length]; s.Position = OutfitLinks.KeptHead; int read = 0;
                while (read < have.Length) { int n = s.Read(have, read, have.Length - read); if (n <= 0) return false; read += n; }
                return have.SequenceEqual(want);
            }
        }
        // Nothing but zeros after the head (hollow::rest_is_zero). A whole texture answers at its first block with anything in it.
        internal static bool RestIsZero(string file)
        {
            using (var s = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete, 1, FileOptions.SequentialScan))
            {
                if (s.Length <= OutfitLinks.KeptHead) return false;
                var part = new byte[OutfitLinks.KeptHead]; s.Position = OutfitLinks.KeptHead;
                for (int n; (n = s.Read(part, 0, part.Length)) > 0; ) for (int i = 0; i < n; i++) if (part[i] != 0) return false;
                return s.Position == s.Length;
            }
        }
        // An emptied file keeps the head it had
        internal static bool SameHead(string a, string b)
        {
            Func<string, byte[]> head = delegate(string file)
            {
                using (var s = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                {
                    var data = new byte[(int)Math.Min(OutfitLinks.KeptHead, s.Length)]; int read = 0;
                    while (read < data.Length) { int n = s.Read(data, read, data.Length - read); if (n <= 0) throw new EndOfStreamException(file); read += n; }
                    return data;
                }
            };
            return head(a).SequenceEqual(head(b));
        }
        private static string markedStamp; private static bool marked;
        internal static bool LoaderEmpties(string dll)
        {
            string stamp = dll + "|" + new FileInfo(dll).Length + "|" + File.GetLastWriteTimeUtc(dll).ToFileTimeUtc();
            if (stamp != markedStamp) { marked = OutfitLinks.Holds(dll, LoaderMark); markedStamp = stamp; }
            return marked;
        }

        [StructLayout(LayoutKind.Sequential)] private struct StandardInfo { internal long Allocated, Size; internal uint Links; internal byte DeletePending, Directory; }
        [DllImport("kernel32.dll", SetLastError = true)] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool GetFileInformationByHandleEx(SafeFileHandle file, int kind, out StandardInfo info, int size);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool GetDiskFreeSpaceExW(string folder, out ulong free, out ulong total, out ulong all);
        [DllImport("kernel32.dll", SetLastError = true)] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool LockFileEx(SafeFileHandle file, uint flags, uint reserved, uint low, uint high, ref NativeOverlapped at);

        // The bytes a file holds on the disk (Linux's st_blocks), or -1. Wine's GetCompressedFileSize gives the file's size.
        internal static long Held(string file)
        {
            StandardInfo info;
            using (var s = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) return GetFileInformationByHandleEx(s.SafeFileHandle, 1, out info, Marshal.SizeOf(typeof(StandardInfo))) ? info.Allocated : -1;
        }
        // Free where the folder is. Z:\ is Linux's whole tree: asked by its root, it tells of the system's drive, not of the game's or the card's.
        internal static long FreeSpace(string folder)
        {
            ulong free, total, all;
            for (string d = Path.GetFullPath(folder); d != null; d = Path.GetDirectoryName(d)) if (Directory.Exists(d)) return GetDiskFreeSpaceExW(d, out free, out total, out all) ? (long)Math.Min(free, (ulong)Int64.MaxValue) : -1;
            return -1;
        }
        // The game's drive keeps no room for the empty part of a file: a file of 1 MiB made only by its length, looked at and deleted. The
        // drive's name for its format says nothing (Wine says NTFS for most). null: it could not be tried.
        internal static bool? Holes(string gameRoot)
        {
            string folder = Path.Combine(gameRoot, "reframework", ".slotsloader-installer-staging"); string file = Path.Combine(folder, TryName);
            try
            {
                Safety.NoReparseChain(folder); Directory.CreateDirectory(folder);
                using (var s = new FileStream(file, FileMode.Create, FileAccess.ReadWrite, FileShare.None, 4096, FileOptions.DeleteOnClose))
                {
                    s.SetLength(OutfitLinks.MinSize); s.Flush(true); StandardInfo info;
                    if (!GetFileInformationByHandleEx(s.SafeFileHandle, 1, out info, Marshal.SizeOf(typeof(StandardInfo))) || info.Size != OutfitLinks.MinSize) return null;
                    return info.Allocated <= OutfitLinks.KeptHead;
                }
            }
            catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException)) throw; Program.Log(ex); return null; }
        }
        internal static void RequireHoles(string gameRoot)
        {
            bool? holes = Holes(gameRoot);
            if (holes == false) throw new IOException(NoHoles);
            if (holes == null) throw new IOException("The drive with SF6 could not be tried (is it full, or read-only?). Nothing was changed.");
        }
        // A mod that isn't found was deleted only when its library is there: a card that is out, or a drive not mounted, is no deleted mod.
        internal static bool LibraryThere(string source, List<string> libraries)
        {
            try { return !String.IsNullOrEmpty(source) && libraries != null && libraries.Any(l => !String.IsNullOrWhiteSpace(l) && NativeModCheck.IsWithin(source, l) && Directory.Exists(l) && Directory.EnumerateFileSystemEntries(l).Any()); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }

        // The mod can't be read because its library, one of those in Settings, isn't there now
        internal static bool LibraryAway(string source, List<string> libraries)
        {
            if (!LinuxPlatform.IsLinux || String.IsNullOrEmpty(source) || File.Exists(source) || Directory.Exists(source) || LibraryThere(source, libraries)) return false;
            try { return libraries != null && libraries.Any(l => !String.IsNullOrWhiteSpace(l) && NativeModCheck.IsWithin(source, l)); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }

        // Held while outfits' textures are put back or their lists change; Slotsloader takes it while it empties, and empties nothing when it
        // is held (loader_core.cpp, LinuxLock). A lock on a file is Linux's own, so it works between two Wine prefixes. Inside PaksLock's mutex:
        // one thread at a time, which may take it again.
        internal static class OutfitsLock
        {
            private static FileStream file; private static int depth;
            internal static IDisposable Take(string gameRoot)
            {
                if (depth > 0) { depth++; return new Held(); }
                string path = Path.Combine(gameRoot, LockRelative);
                if (!Directory.Exists(Path.GetDirectoryName(path))) return null;   // Slotsloader was never here
                var s = new FileStream(path, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.ReadWrite | FileShare.Delete);
                try
                {
                    for (int tries = 0; ; tries++)
                    {
                        var at = new NativeOverlapped();
                        if (LockFileEx(s.SafeFileHandle, 3, 0, 1, 0, ref at)) break;   // exclusive, not waited for
                        int error = Marshal.GetLastWin32Error(); if (error != 33 && error != 997) throw new IOException("Slotsloader's outfits could not be locked: " + new Win32Exception(error).Message);
                        OperationContext.ThrowIfCancellationRequested();
                        OperationContext.Report("Waiting for Slotsloader to finish its costume pak", 0, 0);
                        if (tries > 10 * 60 * 5) throw new IOException("Slotsloader is still building its costume pak. Try again when it is done.");
                        Thread.Sleep(200);
                    }
                }
                catch { s.Dispose(); throw; }
                file = s; depth = 1; return new Held();
            }
            private sealed class Held : IDisposable { private bool done; public void Dispose() { if (done) return; done = true; if (--depth == 0) { FileStream s = file; file = null; s.Dispose(); } } }
        }
    }

    // Slotsloader CLI.exe linked-outfits [on|off|status]
    internal static class OutfitLinksCommandLine
    {
        internal static int Run(string[] args)
        {
            string what = "status", game = null;
            for (int i = 1; i < args.Length; i++)
            {
                if (args[i] == "--game" && i + 1 < args.Length) game = Path.GetFullPath(args[++i]);
                else if (i == 1 && (args[i] == "on" || args[i] == "off" || args[i] == "status" || args[i] == "check")) what = args[i];
                else { Console.Error.WriteLine("linked-outfits takes on, off, status or check, and --game <folder>."); return 2; }
            }
            try
            {
                AppConfig config = File.Exists(Path.Combine(AppConfig.DataDir, "settings.json")) ? AppConfig.Load() : AppConfig.Detected();
                if (game != null) config.GameRoot = game;
                if (!Directory.Exists(config.GameRoot)) throw new IOException("Game folder not found: " + config.GameRoot);
                using (OperationContext.Begin(CancellationToken.None, null))
                {
                    if (what == "on") Console.WriteLine(OutfitLinks.TurnOn(config.CostumeRoot, config.SevenZipPath));
                    else if (what == "off") Console.WriteLine(OutfitLinks.TurnOff(config.CostumeRoot, config.SevenZipPath));
                    else if (what == "check") Console.WriteLine(OutfitLinks.Refresh(config.CostumeRoot, config.SevenZipPath) ?? "Nothing to put back.");
                    OutfitLinks.State s = OutfitLinks.Measure(config.CostumeRoot); bool? reads = OutfitLinks.LoaderEmpties(config.GameRoot);
                    Console.WriteLine("Big textures kept once: " + (OutfitLinks.On() ? "on" : "off") + " · " + ReplacePlanner.N(s.Linked, "outfit") + " linked (" + Utilities.FriendlyBytes(s.Bytes) + ") · " + ReplacePlanner.N(s.Files, "texture") + " emptied, " + Utilities.FriendlyBytes(s.Saved) + " saved");
                    if (reads != true) Console.WriteLine(reads == null ? "No Slotsloader is installed: nothing is emptied." : "The installed Slotsloader is older than this: it empties nothing. Update it.");
                }
                return 0;
            }
            catch (Exception ex) { Console.Error.WriteLine("ERROR: " + ex.Message); Program.Log(ex); return 1; }
        }
    }
}
