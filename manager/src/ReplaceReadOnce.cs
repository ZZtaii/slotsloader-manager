using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace SlotsInstaller
{
    // 1.8 (the user: "opportunities to boost mod library startup times"): a refresh parsed replace-state.json eight times (1.1 MB, 50 ms each)
    // and hashed every installed tool file again (0.4 s).
    internal sealed partial class ReplaceEngine
    {
        // Inside ReadOnce, on this thread, the record is parsed once for as long as its file stays as it is. Only around code that reads
        // it: whatever changes a record loads its own outside. (The checks compare it at the end.)
        private sealed class OneRead { internal string Path, Stamp, Before, For; internal ReplaceState State; internal RelocationReport Moved; }
        [ThreadStatic] private static OneRead oneRead;
        private sealed class ReadScope : IDisposable { internal OneRead Previous; public void Dispose() { OneRead read = oneRead; oneRead = Previous; Compare(read); } }   // (given back first: a check that fails here must not leave the record on the thread)
        internal static IDisposable ReadOnce() { var scope = new ReadScope { Previous = oneRead }; oneRead = new OneRead(); return scope; }
        // Inside a ReadOnce, for a step that changes the record: its own copy, as everywhere else
        internal static IDisposable ReadFresh() { var scope = new ReadScope { Previous = oneRead }; oneRead = null; return scope; }
        // Whether RelinkArchives has anything to look at: an installed archive that is not as recorded, or not there
        private bool ArchivesAsRecorded() { return LoadState().Mods.Where(m => m.ArchiveSha != null).All(m => IsLibraryArchive(m.SourcePath) && m.ArchiveStamp != null && StampOrNone(m.SourcePath) == m.ArchiveStamp); }
        internal static int StateReads;   // checks
        private static ReplaceState ReadState(string path)
        {
            OneRead held = oneRead; if (held == null) { StateReads++; return ReadJsonShared<ReplaceState>(path); }
            var file = new FileInfo(path); string stamp = file.Exists ? file.Length + "@" + file.LastWriteTimeUtc.Ticks : null;
            if (stamp != null && held.State != null && held.Path == path && held.Stamp == stamp) return held.State;
            Compare(held); StateReads++; ReplaceState read = ReadJsonShared<ReplaceState>(path);
            held.Path = path; held.Stamp = stamp; held.State = read; held.Before = null; held.For = null; held.Moved = null; return read;
        }
#if CHECKS
        private static string Plain(object o)
        {
            var map = o as IDictionary<string, object>; var list = o as System.Collections.IList;
            if (map != null) return "{" + String.Join(",", map.OrderBy(x => x.Key, StringComparer.Ordinal).Select(x => x.Key + ":" + Plain(x.Value))) + "}";
            return list != null ? "[" + String.Join(",", list.Cast<object>().Select(Plain)) + "]" : o == null ? "null" : o.GetType().Name + "=" + Convert.ToString(o, System.Globalization.CultureInfo.InvariantCulture);
        }
#endif
        private static void Compare(OneRead held)
        {
#if CHECKS
            if (held == null || held.State == null || held.Before == null) return;
            string now = Json.Serializer().Serialize(held.State); if (now == held.Before || Plain(Json.Serializer().DeserializeObject(now)) == Plain(Json.Serializer().DeserializeObject(held.Before))) return;   // (.NET can write a class's fields in another order)
            int at = 0; while (at < now.Length && at < held.Before.Length && now[at] == held.Before[at]) at++;
            Func<string, string> near = t => t.Substring(Math.Max(0, at - 120), Math.Min(t.Length - Math.Max(0, at - 120), 200));
            throw new InvalidOperationException("code inside ReadOnce changed the record: " + near(held.Before) + "  =>  " + near(now));
#endif
        }
        // LoadState fills in a record and moves its paths once per parse: a second time could move a path again (it asks which files are
        // there at that moment), and would lose the report of what was moved.
        private string LoadedFor { get { return GameRoot + "|" + DataDir; } }
        private bool Loaded(ReplaceState s, ref RelocationReport moved)
        {
            OneRead held = oneRead; if (held == null || held.Moved == null || !ReferenceEquals(held.State, s) || held.For != LoadedFor) return false;
            moved = held.Moved; return true;
        }
        private ReplaceState Noted(ReplaceState s, RelocationReport moved)
        {
            if (oneRead != null && ReferenceEquals(oneRead.State, s)) { oneRead.Moved = moved; oneRead.For = LoadedFor; }
#if CHECKS
            if (oneRead != null && ReferenceEquals(oneRead.State, s) && oneRead.Before == null) oneRead.Before = Json.Serializer().Serialize(s);
#endif
            return s;
        }

        // The hash of a tool file, kept with its size and date, in Data between starts too; the refresh buttons and F5 forget them all
        internal sealed class HashRecord { public string Path, Stamp, Sha; }
        private const string HashesName = "tool-hashes.json";
        private static readonly Dictionary<string, HashRecord> hashes = new Dictionary<string, HashRecord>(StringComparer.OrdinalIgnoreCase);
        private static bool hashesRead, hashesNew;
        internal static int HashedFiles;   // checks
        internal static void ForgetHashes() { lock (hashes) { hashes.Clear(); hashesRead = true; hashesNew = true; } }
        private static string StatusSha(string full)
        {
            var file = new FileInfo(full); string stamp = file.Length + "@" + file.LastWriteTimeUtc.Ticks + "@" + file.CreationTimeUtc.Ticks; HashRecord known;
            lock (hashes)
            {
                if (!hashesRead)
                {
                    hashesRead = true;
                    try { string kept = Path.Combine(AppConfig.DataDir, HashesName); if (File.Exists(kept)) foreach (HashRecord r in Json.Read<List<HashRecord>>(kept) ?? new List<HashRecord>()) if (r != null && r.Path != null && r.Sha != null) hashes[r.Path] = r; }
                    catch (Exception ex) { if (ex is OutOfMemoryException) throw; hashes.Clear(); }   // damaged: hashed again
                }
                if (hashes.TryGetValue(full, out known) && known.Stamp == stamp) return known.Sha;
            }
            string sha = Sha(full); lock (hashes) { HashedFiles++; hashes[full] = new HashRecord { Path = full, Stamp = stamp, Sha = sha }; hashesNew = true; }
            return sha;
        }
        private static void KeepHashes()
        {
            List<HashRecord> all; lock (hashes) { if (!hashesNew) return; hashesNew = false; all = hashes.Values.Where(r => File.Exists(r.Path)).OrderBy(r => r.Path, StringComparer.OrdinalIgnoreCase).ToList(); }
            try { Json.Write(Path.Combine(AppConfig.DataDir, HashesName), all); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
        }
    }
}
