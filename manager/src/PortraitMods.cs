using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace SlotsInstaller
{
    // 1.8: the game folder's own loose files at the portrait paths (a portrait mod installed with the loose method, whose
    // PAK rows are zeroed). Part of the cache identity, so installing, disabling or removing one refreshes the tiles.
    internal sealed class LoosePortraits
    {
        internal const string Name = "loose file";
        internal readonly Dictionary<string, FileInfo> Files = new Dictionary<string, FileInfo>(StringComparer.OrdinalIgnoreCase);   // candidate path -> file
        internal bool Loaded;          // REFramework's loose file loader is on: the game reads them
        internal string Identity = "";

        internal static LoosePortraits Find(string gameRoot)
        {
            var found = new LoosePortraits();
            string root = String.IsNullOrWhiteSpace(gameRoot) ? null : Path.Combine(gameRoot, FighterPortraits.Root.Replace('/', '\\'));
            try
            {
                if (root == null || !Directory.Exists(root)) return found;
                List<string> versions = null;
                foreach (string id in Directory.GetDirectories(root).Select(Path.GetFileName).Where(n => n.Length == 3 && n.All(Char.IsDigit)).OrderBy(n => n, StringComparer.Ordinal))
                    foreach (var c in FighterPortraits.Candidates(id, versions ?? (versions = FighterPortraits.TexVersions(gameRoot))))
                    {
                        var file = new FileInfo(Path.Combine(gameRoot, c.Value.Replace('/', '\\')));
                        if (file.Exists) found.Files[c.Value] = file;
                    }
                if (found.Files.Count == 0) return found;
                string detail; found.Loaded = LooseLoader.State(gameRoot, out detail) == LooseLoaderState.Enabled;
                found.Identity = ";loose=" + (found.Loaded ? "on" : "off") + ";" + String.Join(";", found.Files.Select(f => f.Key.Substring(FighterPortraits.Root.Length) + "|" + f.Value.Length.ToString(CultureInfo.InvariantCulture) + "|" + f.Value.LastWriteTimeUtc.Ticks.ToString(CultureInfo.InvariantCulture)));
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            return found;
        }

        internal static byte[] Read(FileInfo file)
        {
            using (FileStream fs = GamePakReader.OpenRead(file.FullName))
            {
                if (fs.Length > PortraitMod.PictureLimit) throw new IOException("The loose file is too large for a portrait.");
                return PakIndex.ReadExactly(fs, (int)fs.Length);
            }
        }
    }

    // 1.8 (the user: "support reading out of portrait mods"): a library mod whose fighter pictures the tiles show without
    // installing it (right-click > Use its portraits here). Its pictures are cached beside the game's, so the choice
    // survives the mod being moved or deleted. portrait-mod.tsv names the picture folder and is replaced as a whole, so a
    // stopped read leaves the earlier choice.
    internal sealed class PortraitMod
    {
        internal const string Format = "slotsloader-portrait-mod-v1", FileName = "portrait-mod.tsv", FolderPrefix = "mod-";
        internal const int PictureLimit = 64 * 1024 * 1024;
        private const long BatchBytes = 48L * 1024 * 1024;   // read together: one 7-Zip run
        internal string Home, Folder, Name = "", Source = "";
        internal bool Used;   // false: back to the game's portraits; the mod stays in the tiles' menu
        internal readonly HashSet<string> Codes = new HashSet<string>(StringComparer.Ordinal);
        internal string Key { get { return Folder; } }
        internal string PictureFile(string code) { return Path.Combine(Home, Folder, code + ".png"); }
        internal bool From(string source) { return String.Equals(Source, source, StringComparison.OrdinalIgnoreCase); }

        // The fighter and kind of a mod's file: its place in the game's own candidate order (0 = the character-select
        // face), -1 for any other file. The small battle HUD picture is no portrait. Any .tex version and letter case.
        private static readonly Regex Picture = new Regex("(?:^|/)" + Regex.Escape(FighterPortraits.Root) + @"(\d{3}/[^/]+/[^/]+)\.tex\.\d+$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant | RegexOptions.Compiled);
        internal static int Rank(string path, out string code, out string kind)
        {
            code = kind = null;
            Match m = Picture.Match((path ?? "").Replace('\\', '/'));
            if (!m.Success) return -1;
            string id = m.Groups[1].Value.Substring(0, 3); List<string[]> kinds = FighterPortraits.Kinds(id);
            int rank = kinds.FindIndex(t => t[0] != "battlehud" && String.Equals(t[1].Replace("{id}", id), m.Groups[1].Value, StringComparison.OrdinalIgnoreCase));
            if (rank >= 0) { code = id; kind = kinds[rank][0]; }
            return rank;
        }
        internal static bool Holds(IEnumerable<string> entries) { string code, kind; return (entries ?? new string[0]).Any(e => Rank(e, out code, out kind) >= 0); }

        // The remembered mod (null = none was ever chosen, or its pictures are gone).
        internal static PortraitMod Load(string home)
        {
            try
            {
                string file = Path.Combine(home, FileName);
                if (!File.Exists(file)) return null;
                var mod = new PortraitMod { Home = home }; bool format = false;
                foreach (string line in File.ReadAllLines(file, Encoding.UTF8))
                {
                    int tab = line.IndexOf('\t'); if (tab < 0) continue;
                    string key = line.Substring(0, tab), value = line.Substring(tab + 1);
                    if (key == "format") format = value == Format; else if (key == "used") mod.Used = value == "1";
                    else if (key == "name") mod.Name = value; else if (key == "source") mod.Source = value; else if (key == "folder") mod.Folder = value;
                }
                if (!format || !FolderName.IsMatch(mod.Folder ?? "") || !Directory.Exists(Path.Combine(home, mod.Folder))) return null;
                foreach (string png in Directory.GetFiles(Path.Combine(home, mod.Folder), "*.png")) mod.Codes.Add(Path.GetFileNameWithoutExtension(png));
                return mod.Codes.Count == 0 ? null : mod;
            }
            catch (Exception ex) { if (!(ex is IOException || ex is UnauthorizedAccessException || ex is ArgumentException)) throw; return null; }
        }
        private static readonly Regex FolderName = new Regex("^" + FolderPrefix + "[0-9a-f]{8}$", RegexOptions.CultureInvariant);

        internal void Save()
        {
            Func<string, string> clean = delegate(string s) { return (s ?? "").Replace('\t', ' ').Replace('\r', ' ').Replace('\n', ' '); };
            FighterPortraits.WriteAtomic(Path.Combine(Home, FileName), Encoding.UTF8.GetBytes(String.Join("\r\n", "format\t" + Format, "used\t" + (Used ? "1" : "0"), "name\t" + clean(Name), "source\t" + clean(Source), "folder\t" + Folder) + "\r\n"));
        }

        // Reads the mod's portraits (only those files of the archive) and makes it the tiles' source. A fighter in several
        // options: the best kind, then the first option in the bundle's order; an unreadable picture gives way to the next.
        internal static PortraitMod Make(string source, string name, string sevenZip, string home)
        {
            // One at a time: a cancelled read has ended before the next one writes the choice.
            lock (Gate) { OperationContext.ThrowIfCancellationRequested(); return Read(source, name, sevenZip, home); }
        }
        private static readonly object Gate = new object();
        private static PortraitMod Read(string source, string name, string sevenZip, string home)
        {
            var mod = new PortraitMod { Home = home, Folder = FolderPrefix + Guid.NewGuid().ToString("N").Substring(0, 8), Name = name, Source = source, Used = true };
            string folder = Path.Combine(home, mod.Folder);
            try
            {
                using (var reader = new SourceReader(source, sevenZip))
                {
                    var found = new Dictionary<string, List<Found>>(StringComparer.Ordinal);
                    foreach (ModComponent option in InOrder(PackageReader.Load(source, reader, false)))
                        foreach (NativeAsset asset in option.Assets)
                        {
                            string code, kind; int rank = Rank(asset.DestinationPath, out code, out kind); SourceEntry entry;
                            if (rank < 0 || asset.Size > PictureLimit || !reader.Entries.TryGetValue(asset.EntryPath, out entry)) continue;
                            List<Found> list; if (!found.TryGetValue(code, out list)) found[code] = list = new List<Found>();
                            list.Add(new Found { Entry = entry, Kind = kind, Rank = rank });
                        }
                    foreach (string code in found.Keys.ToList()) found[code] = found[code].OrderBy(f => f.Rank).ToList();   // stable: the options' order stays
                    Directory.CreateDirectory(folder);
                    while (found.Count > 0)
                    {
                        var batch = new List<string>(); long size = 0;
                        foreach (var kv in found.OrderBy(kv => kv.Key, StringComparer.Ordinal)) { if (batch.Count > 0 && size + kv.Value[0].Entry.Size > BatchBytes) break; batch.Add(kv.Key); size += kv.Value[0].Entry.Size; }
                        Dictionary<string, byte[]> bytes = null;
                        try { bytes = reader.ReadManyBytes(batch.Select(c => found[c][0].Entry), PictureLimit); }
                        catch (IOException) { }   // one damaged file: each on its own below
                        foreach (string code in batch)
                        {
                            OperationContext.ThrowIfCancellationRequested();
                            Found f = found[code][0]; found[code].RemoveAt(0);
                            try
                            {
                                using (Bitmap tile = FighterPortraits.Tile(bytes != null ? bytes[f.Entry.Path] : reader.ReadBytes(f.Entry.Path, PictureLimit), f.Kind, new PortraitInfo { Id = code }))
                                    tile.Save(mod.PictureFile(code), ImageFormat.Png);
                                mod.Codes.Add(code); found.Remove(code);
                            }
                            catch (Exception ex)
                            {
                                if (ex is OutOfMemoryException || ex is OperationCanceledException) throw;
                                if (found[code].Count == 0) found.Remove(code);
                            }
                        }
                    }
                }
                if (mod.Codes.Count == 0) throw new IOException("Its portraits can't be read.");
                OperationContext.ThrowIfCancellationRequested();
                mod.Save();
            }
            catch { Remove(folder); throw; }
            foreach (string old in Directory.GetDirectories(home, FolderPrefix + "*")) if (FolderName.IsMatch(Path.GetFileName(old)) && Path.GetFileName(old) != mod.Folder) Remove(old);
            return mod;
        }
        private sealed class Found { internal SourceEntry Entry; internal string Kind; internal int Rank; }
        internal static void Remove(string folder) { try { if (Directory.Exists(folder)) Directory.Delete(folder, true); } catch (IOException) { } catch (UnauthorizedAccessException) { } }

        // The options as the tree shows them: each group's options under it, in list order.
        private static IEnumerable<ModComponent> InOrder(ModPackage package)
        {
            var done = new HashSet<ModComponent>(); var order = new List<ModComponent>();
            Action<ModComponent> add = null;
            add = delegate(ModComponent c) { if (!done.Add(c)) return; order.Add(c); foreach (ModComponent child in package.Components.Where(x => x.ParentId != null && String.Equals(x.ParentId, c.Id, StringComparison.OrdinalIgnoreCase))) add(child); };
            foreach (ModComponent c in package.Components.Where(x => x.ParentId == null)) add(c);
            foreach (ModComponent c in package.Components) add(c);
            return order;
        }
    }
}
