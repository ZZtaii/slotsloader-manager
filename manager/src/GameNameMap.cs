using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // One name the game shows that can be given in the Manager (GameNamesForm): an outfit (its modinfo.ini name=,
    // InGameNames.cs), a copy of Install all variants, a row of the costume options menu, or an option in it.
    internal sealed class NameRow
    {
        internal const string Outfit = "outfit", Variant = "variant", Group = "group", Option = "option";
        internal string Kind;    // one of the four above
        internal string Key;     // variant label, group name, option id (else folder); the outfit's own name for Outfit
        internal string Own;     // what the game shows without a given name
        internal string Where;   // a short hint: the slot ("Outfit VII") of a variant, the row of an option
        internal string Given;   // the name typed in the Manager, or null
        internal string Default; // the short name the Manager gives it when none is typed (ShortNames), or null
        internal string Detail;  // a copy's words beside its box: what tells it apart from the other copies
    }

    // 3 Dec 2026 (the user: the names picked by default should be short and meaningful too, not only the ones typed).
    // One rule for the names made from a mod's file names. The loader labels an Install all variants copy with its
    // path and folders ("Ryu/Swimsuit Sakura as Ryu C2.zip/01 Main files - Swimsuit Sakura as Ryu C2 - Sakura hair -
    // Original legs"). Dropped: the path, numbering ("01 ", "02A ", "1) "), the archive extension, "as Ryu C2" (the
    // list is Ryu's already), pieces like "Main files", the mod's own name again, and the pieces every copy shares. The
    // game gets "Swimsuit Sakura: Sakura hair, Original legs"; under the outfit (Variants) "Sakura hair, Original legs".
    internal static class ShortNames
    {
        private static readonly HashSet<string> Generic = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "main", "main file", "main files", "main mod", "mainfiles", "base", "base file", "base files", "core", "core files", "required", "required files", "files" };

        // 22 Dec 2026 (the user's library): what Nexus Mods puts behind a download's file name, old and new ("-2196-1-25-1749060634",
        // " 3631 1 2026-06-28T10-39Z YG8AkuM76"). It took the room of the words that tell the copies apart.
        private static readonly Regex Download = new Regex(@"(-\d+(-\w+)*-\d{10}| \d+ \S+( \S+)? \d{4}-\d\d-\d\dT\d\d-\d\dZ \w+)(?=(\.(zip|rar|7z))?$)", RegexOptions.IgnoreCase);

        // The fighter folder a source starts with ("Ryu/..." -> "Ryu")
        internal static string Character(string source) { string s = (source ?? "").Replace('\\', '/'); int slash = s.IndexOf('/'); return slash > 0 ? s.Substring(0, slash) : ""; }
        // One piece of a name: "01 Main files" -> "Main files", "Swimsuit Sakura as Ryu C2.zip" -> "Swimsuit Sakura"
        internal static string Piece(string text, string character)
        {
            string s = Regex.Replace((text ?? "").Trim(), @"\.(zip|rar|7z)$", "", RegexOptions.IgnoreCase);
            s = Regex.Replace(s, @"^(\d{2,3}[A-Za-z]?|\d{1,3}[.)])\s+(?=\S)", "");
            if (!String.IsNullOrEmpty(character)) s = Regex.Replace(s, @"\s+(as|for)\s+" + Regex.Escape(character) + @"(\s+C\d+)?(?=\s|$)", "", RegexOptions.IgnoreCase);
            s = Regex.Replace(s, @"\s+", " ").Trim();
            return s.Length > 0 ? s : (text ?? "").Trim();
        }
        // A mod's name as the fighter's own list shows it: without the fighter in front or "Bundle" / "Pack" at the end
        // ("Chun-Li Gorgeous Bunny" -> "Gorgeous Bunny", "Ingrid C1 Bare Legs Bundle" -> "C1 Bare Legs")
        internal static string Bare(string text, string character)
        {
            string s = Piece(text, character);
            if (!String.IsNullOrEmpty(character)) { string t = Regex.Replace(s, "^" + Regex.Escape(character) + @"[\s:_-]+", "", RegexOptions.IgnoreCase); if (t.Length > 0) s = t; }
            string u = Regex.Replace(s, @"\s+(bundle|pack)$", "", RegexOptions.IgnoreCase);
            return u.Length > 0 ? u : s;
        }
        // The mod's own name, from its file or folder name
        internal static string Title(string source)
        {
            string s = (source ?? "").Replace('\\', '/').TrimEnd('/'); int slash = s.LastIndexOf('/');
            return Bare(Download.Replace(slash >= 0 ? s.Substring(slash + 1) : s, ""), Character(source));
        }
        // What tells each copy apart, without the mod's name ("" when nothing does)
        internal static List<string> Copies(string source, IList<string> labels)
        {
            string character = Character(source), title = Title(source), prefix = (source ?? "").Replace('\\', '/').Trim('/') + "/";
            List<string> raw = labels.Select(l =>
            {
                string rest = (l ?? "").Replace('\\', '/');
                if (rest.StartsWith(prefix, StringComparison.OrdinalIgnoreCase)) rest = rest.Substring(prefix.Length);
                int slash = rest.LastIndexOf('/'); return slash >= 0 ? rest.Substring(slash + 1) : rest;
            }).ToList();
            List<List<string>> all = raw.Select(rest => rest.Split(new[] { " - " }, StringSplitOptions.None).Select(p => Piece(p, character)).Where(p => p.Length > 0).ToList()).ToList();
            List<List<string>> kept = all.Select(p => p.Where(x => !Generic.Contains(x) && !String.Equals(Bare(x, character), title, StringComparison.OrdinalIgnoreCase)).Distinct(StringComparer.OrdinalIgnoreCase).ToList()).ToList();
            if (kept.Count > 1)
            {
                var shared = kept[0].Where(x => kept.All(k => k.Contains(x, StringComparer.OrdinalIgnoreCase))).ToList();
                kept = kept.Select(k => { var d = k.Where(x => !shared.Contains(x, StringComparer.OrdinalIgnoreCase)).ToList(); return d.Count > 0 ? d : k; }).ToList();
            }
            List<string> result = kept.Select(k => String.Join(", ", k)).ToList();
            // copies the rule made alike keep their own words
            List<string> made = result.ToList();
            for (int i = 0; i < result.Count; i++)
                if (made.Count(r => String.Equals(r, made[i], StringComparison.OrdinalIgnoreCase)) > 1) result[i] = raw[i];
            return result;
        }
        // The copies' names in the game's costume list: the mod, then what tells the copy apart
        internal static List<string> ForGame(string source, IList<string> labels)
        {
            string title = Title(source);
            List<string> parts = Copies(source, labels), names = parts.Select(p => InGameNames.Clean(p.Length == 0 ? title : title.Length == 0 ? p : title + ": " + p)).ToList();
            // Cut to the longest name, some may be the same: then without the mod's name, and counted when that is not enough.
            if (Distinct(names)) return names;
            names = parts.Select(p => InGameNames.Clean(p.Length == 0 ? title : p)).ToList();
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            for (int i = 0; i < names.Count; i++)
            {
                string name = names[i];
                for (int n = 2; !seen.Add(name); n++) { string end = " (" + n + ")"; name = names[i].Substring(0, Math.Min(names[i].Length, InGameNames.Longest - end.Length)).TrimEnd() + end; }
                names[i] = name;
            }
            return names;
        }
        internal static bool Distinct(IList<string> names) { return names.Distinct(StringComparer.OrdinalIgnoreCase).Count() == names.Count; }
        // The names of the copies the loader made an outfit of (`made`: their places in `labels`): told apart among themselves,
        // or among all it lists when that is as clear and shorter (one outfit of several has nothing to be told apart from).
        internal static void ForMade(string source, IList<string> labels, IList<int> made, List<string> details, List<string> shown)
        {
            List<string> own = made.Select(i => labels[i]).ToList(), shortDetails = Copies(source, own), shortNames = ForGame(source, own), among = made.Select(i => shown[i]).ToList();
            bool keep = Distinct(among) && among.Sum(n => n.Length) < shortNames.Sum(n => n.Length);
            for (int i = 0; i < labels.Count; i++)
            {
                int k = made.IndexOf(i);
                if (k < 0) shown[i] = labels[i]; else if (!keep) { details[i] = shortDetails[k]; shown[i] = shortNames[k]; }
            }
        }
        // A costume options row or option: its pieces without numbering and the mod's name ("06 Sakura hair - Swimsuit
        // Sakura as Ryu C2" -> "Sakura hair"); null when that changes nothing
        internal static string Shorter(string name, string source)
        {
            string character = Character(source), title = Title(source);
            List<string> pieces = (name ?? "").Split(new[] { " - " }, StringSplitOptions.None).Select(p => Piece(p, character)).Where(p => p.Length > 0).ToList();
            List<string> kept = pieces.Count > 1 ? pieces.Where(p => !String.Equals(Bare(p, character), title, StringComparison.OrdinalIgnoreCase)).ToList()
                : pieces.Count == 1 && String.Equals(Bare(pieces[0], character), title, StringComparison.OrdinalIgnoreCase) ? new List<string> { title } : pieces;
            string s = InGameNames.Clean(String.Join(" - ", kept.Count > 0 ? kept : pieces));
            return s.Length == 0 || s == name ? null : s;
        }
    }

    // 3 Dec 2026 (the user: short, meaningful names in the game's menus, easy to change). The Slotsloader (contract 2,
    // "names given in the Manager", work\suite-game-names) reads reframework\data\SF6_Costumes_Data\manager_names.json:
    // per mod source (its path below costume_mods), names for its Install all variants copies (by variants.json's
    // label), its costume options rows (by costume_options.json's group name) and options (by id, else folder). Only
    // what the game shows changes: ids, slots, saved choices and the options' keys stay. The Manager writes the file
    // whole (temporary file, renamed over) and removes it once nothing is named; a source whose files are gone is
    // dropped at the next save. What can be named comes from what the loader built at the last SF6 start.
    internal static class GameNameMap
    {
        internal const string FileName = "manager_names.json", Format = "sf6-manager-names-1";
        internal static string FilePath(string gameRoot) { return Path.Combine(gameRoot ?? "", OutfitOrder.DataRelative, FileName); }

        // A costume_mods entry's path as the loader names it ("Juri/My Outfit", "Ryu/Sakura as Ryu C1.zip")
        internal static string SourceOf(string costumeRoot, string path)
        {
            if (String.IsNullOrEmpty(costumeRoot) || String.IsNullOrEmpty(path)) return "";
            string root = Path.GetFullPath(costumeRoot).TrimEnd('\\', '/') + "\\", full = Path.GetFullPath(path).TrimEnd('\\', '/');
            return full.StartsWith(root, StringComparison.OrdinalIgnoreCase) ? full.Substring(root.Length).Replace('\\', '/') : "";
        }

        internal sealed class Entry
        {
            internal string Source = "";
            internal readonly Dictionary<string, string> Outfits = new Dictionary<string, string>(StringComparer.Ordinal);
            internal readonly Dictionary<string, string> Groups = new Dictionary<string, string>(StringComparer.Ordinal);
            internal readonly Dictionary<string, string> Options = new Dictionary<string, string>(StringComparer.Ordinal);
            // The names the Manager picked (ShortNames), not typed: "variant:<label>", "group:<name>", "option:<id>"
            internal readonly HashSet<string> Auto = new HashSet<string>(StringComparer.Ordinal);
            internal bool Empty { get { return Outfits.Count + Groups.Count + Options.Count == 0; } }
            internal Dictionary<string, string> Map(string kind) { return kind == NameRow.Variant ? Outfits : kind == NameRow.Group ? Groups : Options; }
        }
        private static readonly string[][] Kinds = { new[] { NameRow.Variant, "outfits" }, new[] { NameRow.Group, "groups" }, new[] { NameRow.Option, "options" } };

        // The file as it stands (an unreadable or other-format file reads as empty)
        internal static List<Entry> Read(string gameRoot)
        {
            var list = new List<Entry>();
            Dictionary<string, object> doc = Load(FilePath(gameRoot));
            if (doc == null || Text(doc, "format") != Format) return list;
            foreach (Dictionary<string, object> s in Items(doc, "sources"))
            {
                var e = new Entry { Source = Text(s, "source") };
                if (e.Source.Length == 0) continue;
                Fill(e.Outfits, s, "outfits"); Fill(e.Groups, s, "groups"); Fill(e.Options, s, "options");
                object auto; Dictionary<string, object> autoMap = s.TryGetValue("auto", out auto) ? auto as Dictionary<string, object> : null;
                if (autoMap != null)
                    foreach (string[] k in Kinds)
                    {
                        object keys; if (autoMap.TryGetValue(k[1], out keys) && keys is object[]) foreach (string key in ((object[])keys).OfType<string>()) e.Auto.Add(k[0] + ":" + key);
                    }
                list.Add(e);
            }
            return list;
        }
        internal static Entry Of(List<Entry> all, string source) { return all.FirstOrDefault(e => SameSource(e.Source, source)); }
        private static bool SameSource(string a, string b) { return String.Equals((a ?? "").Replace('\\', '/').Trim('/'), (b ?? "").Replace('\\', '/').Trim('/'), StringComparison.OrdinalIgnoreCase); }

        // What can be named for one source: its Install all variants copies (variants.json), then the rows and options of
        // its costume options menu (costume_options.json), each with the name given now
        internal static List<NameRow> Rows(string gameRoot, string source)
        {
            if (String.IsNullOrEmpty(gameRoot) || String.IsNullOrEmpty(source)) return new List<NameRow>();
            string data = Path.Combine(gameRoot, OutfitOrder.DataRelative);
            return Rows(Load(Path.Combine(data, "variants.json")), Load(Path.Combine(data, "costume_options.json")), Of(Read(gameRoot), source), source, null);
        }
        // `forecast`: the labels of a copy the loader has not started with yet (LabelForecast), in place of its list
        private static List<NameRow> Rows(Dictionary<string, object> variants, Dictionary<string, object> options, Entry given, string source, List<string> forecast)
        {
            var rows = new List<NameRow>();
            // 22 Dec 2026: combinations the loader lists but made no outfit of (on, without a slot: their options are picked in
            // the game). They get no short name, and don't count when the others are told apart: "C4 Hair" and "Main outfit -
            // C4 Hair" both shortened to "C4 Hair", so the outfit kept its long words.
            var notMade = new HashSet<string>(StringComparer.Ordinal);
            if (forecast != null) rows.AddRange(forecast.Select(label => new NameRow { Kind = NameRow.Variant, Key = label, Own = label, Where = "" }));
            else if (variants != null)
                foreach (Dictionary<string, object> a in Items(variants, "archives").Where(a => SameSource(Text(a, "source"), source)))
                    foreach (Dictionary<string, object> v in Items(a, "variants"))
                    {
                        string label = Text(v, "label");
                        if (label.Length == 0 || rows.Any(r => r.Kind == NameRow.Variant && r.Key == label)) continue;
                        rows.Add(new NameRow { Kind = NameRow.Variant, Key = label, Own = label, Where = Text(v, "slot") });
                        object on; if (Text(v, "slot").Length == 0 && !(v.TryGetValue("enabled", out on) && on is bool && !(bool)on)) notMade.Add(label);
                    }
            if (options != null)
                foreach (Dictionary<string, object> mod in Items(options, "mods").Where(m => SameSource(Text(m, "source"), source)))
                    foreach (Dictionary<string, object> g in Items(mod, "groups"))
                    {
                        string group = Text(g, "name");
                        if (group.Length > 0 && !rows.Any(r => r.Kind == NameRow.Group && r.Key == group)) rows.Add(new NameRow { Kind = NameRow.Group, Key = group, Own = group, Where = "" });
                        foreach (Dictionary<string, object> o in Items(g, "options"))
                        {
                            string id = Text(o, "id"); if (id.Length == 0) id = Text(o, "folder");
                            string own = Text(o, "name"); if (own.Length == 0) own = Text(o, "folder");
                            if (id.Length > 0 && !rows.Any(r => r.Kind == NameRow.Option && r.Key == id)) rows.Add(new NameRow { Kind = NameRow.Option, Key = id, Own = own, Where = group });
                        }
                    }
            // The short names picked when none is typed (ShortNames); a name the Manager picked earlier is not a typed one
            List<NameRow> copies = rows.Where(r => r.Kind == NameRow.Variant).ToList();
            List<string> details = ShortNames.Copies(source, copies.Select(r => r.Own).ToList()), shown = ShortNames.ForGame(source, copies.Select(r => r.Own).ToList());
            // a lone outfit the loader names by its folder keeps that name (the mod's own); copies and archive labels get one
            List<int> made = Enumerable.Range(0, copies.Count).Where(i => !notMade.Contains(copies[i].Key)).ToList();
            if (made.Count > 0 && made.Count < copies.Count) ShortNames.ForMade(source, copies.Select(r => r.Own).ToList(), made, details, shown);
            for (int i = 0; i < copies.Count; i++) { copies[i].Detail = details[i].Length > 0 ? details[i] : ShortNames.Title(source); if (shown[i] != copies[i].Own && (copies.Count > 1 || copies[i].Own.Contains('/'))) copies[i].Default = shown[i]; }
            foreach (NameRow r in rows.Where(r => r.Kind != NameRow.Variant)) r.Default = ShortNames.Shorter(r.Own, source);
            if (given != null)
                foreach (NameRow r in rows)
                {
                    string name; if (given.Map(r.Kind).TryGetValue(r.Key, out name) && !given.Auto.Contains(r.Kind + ":" + r.Key)) r.Given = name;
                }
            return rows;
        }

        // Writes the short names for every mod the loader listed at the last SF6 start, keeping every typed name. Run
        // with the Installed page's refresh; does nothing while the loader's lists are as they were at the last run.
        private static string syncedStamp;
        // 22 Dec 2026: a copy put in since the loader last ran gets the names of the labels it will have (LabelForecast), so
        // the first SF6 start shows them.
        internal static bool SyncDefaults(string gameRoot, string costumeRoot, string sevenZip = "")
        {
            if (String.IsNullOrEmpty(gameRoot) || String.IsNullOrEmpty(costumeRoot)) return false;
            string data = Path.Combine(gameRoot, OutfitOrder.DataRelative);
            if (!Directory.Exists(data)) return false;   // no Slotsloader here (its package brings the folder): nothing reads names, and the Manager makes no folder for it
            string[] files = { Path.Combine(data, "variants.json"), Path.Combine(data, "costume_options.json"), FilePath(gameRoot), Path.Combine(gameRoot, "SF6_CostumeLoader.log"), ArchiveInstalls.RecordsPath };
            string stamp = gameRoot + "|" + String.Join("|", files.Select(f => File.Exists(f) ? File.GetLastWriteTimeUtc(f).Ticks.ToString() : "-"));
            if (stamp == syncedStamp) return false;
            Dictionary<string, object> variants = Load(files[0]), options = Load(files[1]);
            var sources = Items(variants, "archives").Select(a => Text(a, "source")).Concat(Items(options, "mods").Select(m => Text(m, "source")))
                .Where(s => s.Length > 0 && Exists(costumeRoot, s)).GroupBy(s => s.Replace('\\', '/').Trim('/'), StringComparer.OrdinalIgnoreCase).Select(g => g.Key).ToList();
            // The loader adds to its log at every start and writes variants.json only when it builds.
            DateTime ran = new[] { files[0], files[3] }.Where(File.Exists).Select(f => File.GetLastWriteTimeUtc(f)).DefaultIfEmpty(DateTime.MinValue).Max();
            var forecasts = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
            foreach (string copy in ArchiveInstalls.CopiedAfter(costumeRoot, ran))
            {
                string source = SourceOf(costumeRoot, copy); List<string> labels = Forecast(copy, source, sevenZip);
                if (labels == null || labels.Count == 0) continue;
                // 22 Dec 2026 (review): the same mod installed again: the loader's list has exactly these outfits and also knows
                // which of them it made, so it stays the one that counts.
                if (new HashSet<string>(Items(variants, "archives").Where(a => SameSource(Text(a, "source"), source)).SelectMany(a => Items(a, "variants")).Select(v => Text(v, "label")), StringComparer.Ordinal).SetEquals(labels)) continue;
                forecasts[source] = labels;
                if (!sources.Contains(source, StringComparer.OrdinalIgnoreCase)) sources.Add(source);
            }
            bool changed;
            using (Installer.AcquireMutation(costumeRoot))
            {
                List<Entry> all = Read(gameRoot);
                foreach (string source in sources)
                {
                    List<string> forecast; Entry before = Of(all, source);
                    if (!forecasts.TryGetValue(source, out forecast)) forecast = null;
                    Entry entry = Build(source, Rows(variants, options, before, source, forecast));
                    // A forecast may miss a label: no typed name goes because of it.
                    if (forecast != null && before != null)
                        foreach (string[] k in Kinds)
                            foreach (var typed in before.Map(k[0]).Where(n => !before.Auto.Contains(k[0] + ":" + n.Key)).ToList()) { entry.Map(k[0])[typed.Key] = typed.Value; entry.Auto.Remove(k[0] + ":" + typed.Key); }
                    all.RemoveAll(e => SameSource(e.Source, source));
                    if (!entry.Empty) all.Add(entry);
                }
                changed = Write(gameRoot, costumeRoot, all);
            }
            syncedStamp = gameRoot + "|" + String.Join("|", files.Select(f => File.Exists(f) ? File.GetLastWriteTimeUtc(f).Ticks.ToString() : "-"));
            return changed;
        }

        // The labels are worked out once per copy: the refresh runs often, and a RAR or 7Z is slow to list.
        private static readonly Dictionary<string, List<string>> forecastCache = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
        private static List<string> Forecast(string copy, string source, string sevenZip)
        {
            try
            {
                var info = new FileInfo(copy);
                string key = info.FullName + "|" + info.Length + "|" + info.LastWriteTimeUtc.Ticks;
                List<string> labels;
                lock (forecastCache) if (forecastCache.TryGetValue(key, out labels)) return labels;
                labels = LabelForecast.Of(PackageReader.Load(copy, sevenZip), source);
                lock (forecastCache) forecastCache[key] = labels;
                return labels;
            }
            catch (Exception ex) { if (ex is OutOfMemoryException || ex is OperationCanceledException) throw; Program.LogLine("Names in game: " + source + " not read for its short names (" + ex.Message + ")."); return null; }
        }

        // One source's names: the typed ones, else the short ones (marked as picked by the Manager)
        private static Entry Build(string source, IEnumerable<NameRow> rows)
        {
            var entry = new Entry { Source = source };
            foreach (NameRow r in rows ?? new NameRow[0])
            {
                if (r.Kind == NameRow.Outfit) continue;
                string typed = InGameNames.Clean(r.Given), picked = InGameNames.Clean(r.Default);
                bool auto = typed.Length == 0 || typed == picked;
                string name = auto ? picked : typed;
                // the mod's own name typed is kept only where a short one would show instead
                if (name.Length == 0 || (name == r.Own && (auto || picked.Length == 0))) continue;
                entry.Map(r.Kind)[r.Key] = name;
                if (auto) entry.Auto.Add(r.Kind + ":" + r.Key);
            }
            return entry;
        }

        // Sets the names of one source (rows without a name drop theirs); sources whose files are gone are dropped; no name
        // left: the file goes. True when the file changed.
        internal static bool Save(string gameRoot, string costumeRoot, string source, IEnumerable<NameRow> rows)
        {
            List<Entry> all = Read(gameRoot);
            all.RemoveAll(e => SameSource(e.Source, source));
            Entry entry = Build(source, rows);
            if (!entry.Empty) all.Add(entry);
            return Write(gameRoot, costumeRoot, all);
        }
        private static bool Write(string gameRoot, string costumeRoot, List<Entry> all)
        {
            string path = FilePath(gameRoot);
            // A source whose files are gone keeps its typed names (Disable outfit moves the folder out, Undo puts an outfit
            // back; release review, 3 Dec 2026); the short names the Manager picked go and come back with its files.
            if (!String.IsNullOrEmpty(costumeRoot))
                foreach (Entry e in all.Where(e => !Exists(costumeRoot, e.Source)))
                {
                    foreach (string auto in e.Auto.ToList())
                    {
                        int colon = auto.IndexOf(':');
                        e.Map(auto.Substring(0, colon)).Remove(auto.Substring(colon + 1));
                    }
                    e.Auto.Clear();
                }
            all.RemoveAll(e => e.Empty);
            string before = File.Exists(path) ? File.ReadAllText(path, Encoding.UTF8) : null;
            if (LinuxPlatform.IsLinux) Safety.NoReparseChain(path);   // the host's containment check
            if (all.Count == 0)
            {
                if (before == null) return false;
                File.Delete(path); return true;
            }
            var sources = all.OrderBy(e => e.Source, StringComparer.OrdinalIgnoreCase).Select(e =>
            {
                var s = new Dictionary<string, object> { { "source", e.Source } };
                if (e.Outfits.Count > 0) s["outfits"] = e.Outfits;
                if (e.Groups.Count > 0) s["groups"] = e.Groups;
                if (e.Options.Count > 0) s["options"] = e.Options;
                var auto = new Dictionary<string, object>();
                foreach (string[] k in Kinds)
                {
                    List<string> keys = e.Auto.Where(a => a.StartsWith(k[0] + ":", StringComparison.Ordinal)).Select(a => a.Substring(k[0].Length + 1)).Where(e.Map(k[0]).ContainsKey).OrderBy(a => a, StringComparer.Ordinal).ToList();
                    if (keys.Count > 0) auto[k[1]] = keys;
                }
                if (auto.Count > 0) s["auto"] = auto;   // the names the Manager picked; the loader reads only the maps above
                return s;
            }).ToList();
            string text = Json.Serializer().Serialize(new Dictionary<string, object> { { "format", Format }, { "sources", sources } });
            if (text == before) return false;
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            Json.Write(path, new Dictionary<string, object> { { "format", Format }, { "sources", sources } });
            return true;
        }
        private static bool Exists(string costumeRoot, string source)
        {
            string p = Path.Combine(costumeRoot, (source ?? "").Replace('/', '\\'));
            return File.Exists(p) || Directory.Exists(p);
        }

        private static Dictionary<string, object> Load(string path)
        {
            try { return File.Exists(path) ? Json.Serializer().DeserializeObject(File.ReadAllText(path, Encoding.UTF8).TrimStart('﻿')) as Dictionary<string, object> : null; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.LogLine("Names in game: " + Path.GetFileName(path) + " not read (" + ex.Message + ")."); return null; }
        }
        private static string Text(Dictionary<string, object> d, string key) { object v; return d != null && d.TryGetValue(key, out v) && v is string ? (string)v : ""; }
        private static IEnumerable<Dictionary<string, object>> Items(Dictionary<string, object> d, string key)
        {
            object v; return d != null && d.TryGetValue(key, out v) && v is object[] ? ((object[])v).OfType<Dictionary<string, object>>() : Enumerable.Empty<Dictionary<string, object>>();
        }
        private static void Fill(Dictionary<string, string> into, Dictionary<string, object> s, string key)
        {
            object v; if (!s.TryGetValue(key, out v) || !(v is Dictionary<string, object>)) return;
            foreach (var kv in (Dictionary<string, object>)v) if (kv.Value is string && ((string)kv.Value).Trim().Length > 0) into[kv.Key] = (string)kv.Value;
        }
    }
}
