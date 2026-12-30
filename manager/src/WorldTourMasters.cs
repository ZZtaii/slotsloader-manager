using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;

namespace SlotsInstaller
{
    // 1.8 (the user, 30 Dec 2026: "installing an outfit mod so it only replaces the world tour master? usually world tour masters
    // take whatever is outfit 1", then "Build it"): what a fighter's World Tour master wears: an extra outfit, or one of the game's own (the user, 30 Dec 2026:
    // "options here for official costumes too regardless of user owns or not since its giving clothing to a npc"). The Slotsloader (contract,
    // "World Tour masters"; LoaderMark in its DLL) reads reframework\data\SF6_Costumes_Data\manager_masters.json at SF6's start
    // and makes that master's own file name the outfit's files; Outfit 1 stays as it is everywhere else. An outfit is named by its
    // mod's path below costume_mods and the loader's label of the variant, as in manager_names.json. No choice left: no file.
    internal sealed class MasterChoice
    {
        internal string FighterDir = "", Source = "", Label = "";
        internal int Costume;                                  // the game's own outfit (1 = Outfit 2) and no source; 0: an extra outfit
        internal bool Valid { get { return Costume > 0 ? Source.Length == 0 : Source.Length > 0 && Label.Length > 0; } }
        internal string Key { get { return Costume > 0 ? FighterDir.ToLowerInvariant() + "|" + Costume.ToString(CultureInfo.InvariantCulture) : FighterDir.ToLowerInvariant() + "|" + Source.Replace('\\', '/').Trim('/').ToLowerInvariant() + "|" + Label; } }
    }
    internal sealed class MasterOutfit
    {
        internal string Source = "", Label = "", Shown = "", Slot = "";   // Source and Label empty: one of the game's own
        internal int Costume;                                  // ... its number: 0 = Outfit 1
        internal bool Missing;                                 // chosen before, not installed now
        private bool Of(MasterChoice c) { return String.Equals(Source, c.Source.Replace('\\', '/').Trim('/'), StringComparison.OrdinalIgnoreCase); }
        // The chosen one of a fighter's outfits, as the loader finds it: by its mod and label, else the mod's only outfit (an
        // update can change the label); -1: none
        internal static int Find(List<MasterOutfit> outfits, MasterChoice c)
        {
            if (c == null) return -1;
            if (c.Costume > 0) return outfits.FindIndex(o => o.Source.Length == 0 && o.Costume == c.Costume);
            int at = outfits.FindIndex(o => o.Label == c.Label && o.Of(c));
            return at >= 0 || outfits.Count(o => o.Of(c)) != 1 ? at : outfits.FindIndex(o => o.Of(c));
        }
        public override string ToString() { return Shown; }
    }

    internal static class WorldTourMasters
    {
        internal const string LoaderMark = "SF6-WORLD-TOUR-MASTER-2", FileName = "manager_masters.json", Format = "sf6-manager-masters-1";
        internal static string FilePath(string game) { return Path.Combine(game ?? "", OutfitOrder.DataRelative, FileName); }
        // The user, 30 Dec 2026: "the last world tour character was ingrid. all afterward were not added". The game has a master's
        // file for later fighters too, but nobody meets them.
        internal const int LastMaster = 32;
        internal static bool InWorldTour(string fighterDir) { int id = RandomList.FighterId(fighterDir); return id > 0 && id <= LastMaster; }
        // The game's own outfits of a fighter after Outfit 1, owned or not: a master is no player's
        // ("replaced": number -> the Replace original mod that is there now: the master wears what the game then has)
        internal static List<MasterOutfit> Official(GameReference tables, string fighterDir, Dictionary<int, string> replaced = null)
        {
            return tables.CostumesOf(fighterDir).Where(no => no > 0).Select(no => new MasterOutfit { Costume = no, Shown = OfficialName(no, replaced) }).ToList();
        }
        internal static string OfficialName(int no, Dictionary<int, string> replaced = null)
        {
            string by; return PlainName(no) + (replaced != null && replaced.TryGetValue(no, out by) && !String.IsNullOrEmpty(by) ? " (" + by + ")" : "");
        }
        private static string PlainName(int no) { return no == 4 ? LoaderFlags.OthersSeeDriveTech : "Outfit " + (no + 1).ToString(CultureInfo.InvariantCulture); }

        // The file as it stands (missing, unreadable or another format: no choice)
        internal static List<MasterChoice> Read(string game)
        {
            var list = new List<MasterChoice>();
            Dictionary<string, object> doc = Load(FilePath(game));
            if (Text(doc, "format") != Format) return list;
            foreach (Dictionary<string, object> m in Items(doc, "masters"))
            {
                var c = new MasterChoice { FighterDir = Text(m, "fighter_dir").ToLowerInvariant(), Source = Text(m, "source"), Label = Text(m, "outfit"), Costume = Math.Max(0, Number(m, "costume")) };
                if (c.FighterDir.Length > 0 && c.Valid && !list.Any(x => x.FighterDir == c.FighterDir)) list.Add(c);
            }
            return list;
        }

        // Writes the choices whole; none: the file goes. True when it changed.
        internal static bool Write(string game, string costumeRoot, IEnumerable<MasterChoice> choices)
        {
            string path = FilePath(game);
            List<MasterChoice> all = (choices ?? new MasterChoice[0]).Where(c => c != null && c.Valid).OrderBy(c => c.FighterDir, StringComparer.Ordinal).ToList();
            using (Installer.AcquireMutation(costumeRoot))
            {
                if (all.Select(c => c.Key).SequenceEqual(Read(game).OrderBy(c => c.FighterDir, StringComparer.Ordinal).Select(c => c.Key))) return false;
                if (LinuxPlatform.IsLinux) Safety.NoReparseChain(path);   // the host's containment check
                if (all.Count == 0) { File.Delete(path); return true; }
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                Json.Write(path, new Dictionary<string, object> { { "format", Format }, { "masters", all.Select(c => c.Costume > 0 ? (object)new Dictionary<string, object> { { "fighter_dir", c.FighterDir }, { "costume", c.Costume } } :
                    new Dictionary<string, object> { { "fighter_dir", c.FighterDir }, { "source", c.Source.Replace('\\', '/').Trim('/') }, { "outfit", c.Label } }).ToList() } });
                return true;
            }
        }

        // The extra outfits of every fighter ("esf004"), as the loader built them at SF6's last start, in the game's order
        internal static Dictionary<string, List<MasterOutfit>> Outfits(string game, string costumeRoot)
        {
            var result = new Dictionary<string, List<MasterOutfit>>(StringComparer.OrdinalIgnoreCase);
            try
            {
                string data = Path.Combine(game ?? "", OutfitOrder.DataRelative);
                Dictionary<string, object> report = Load(Path.Combine(data, "outfits.json")), variants = Load(Path.Combine(data, "variants.json"));
                // A variant's own label by its mod and the place it got: outfits.json shows the name the Manager gave it
                var own = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                foreach (Dictionary<string, object> a in Items(variants, "archives"))
                    foreach (Dictionary<string, object> v in Items(a, "variants"))
                        if (Text(v, "slot").Length > 0) own[Text(a, "fighter_dir") + "|" + Text(a, "source").Replace('\\', '/') + "|" + Text(v, "slot")] = Text(v, "label");
                foreach (Dictionary<string, object> o in Items(report, "outfits").OrderBy(o => Number(o, "costume_no")))
                {
                    string dir = Text(o, "fighter_dir"), written = Text(o, "source").Replace('\\', '/'), source = RealSource(costumeRoot, written), label;
                    if (dir.Length == 0 || source == null || !SourceThere(costumeRoot, source)) continue;   // uninstalled since SF6 last started
                    if (!own.TryGetValue(dir + "|" + written + "|" + Text(o, "name"), out label) || label.Length == 0) label = Text(o, "label");
                    if (label.Length == 0) continue;
                    List<MasterOutfit> list; if (!result.TryGetValue(dir, out list)) result[dir] = list = new List<MasterOutfit>();
                    string shown = Text(o, "label"); if (shown.Length == 0) shown = label;
                    list.Add(new MasterOutfit { Source = source, Label = label, Slot = Text(o, "name"), Shown = shown.Substring(shown.LastIndexOf('/') + 1) });
                }
                // Two outfits of one name (an archive and a folder of one mod, say) are told apart by their place in the game ("Outfit XVIII")
                foreach (List<MasterOutfit> list in result.Values)
                    foreach (var same in list.GroupBy(x => x.Shown, StringComparer.OrdinalIgnoreCase).Where(g => g.Count() > 1).ToList())
                        foreach (MasterOutfit m in same) m.Shown += " (" + m.Slot + ")";
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            return result;
        }

        internal static bool SourceThere(string costumeRoot, string source)
        {
            string path = Path.Combine(costumeRoot ?? "", (source ?? "").Replace('/', '\\')); return File.Exists(path) || Directory.Exists(path);
        }
        // The loader writes a path in the system's code page (LoaderResults.AsLoaderWrote): "Mod · Option" is read back with a
        // broken character. Then the folder or archive it stands for, or null.
        private static string RealSource(string costumeRoot, string written)
        {
            if (written.Length == 0) return null;
            if (written.IndexOf('\uFFFD') < 0) return written;
            string parent = Path.Combine(costumeRoot ?? "", written.Substring(0, Math.Max(0, written.LastIndexOf('/'))).Replace('/', '\\'));
            if (parent.IndexOf('\uFFFD') >= 0 || !Directory.Exists(parent)) return null;
            string head = written.Substring(0, written.LastIndexOf('/') + 1);
            return Directory.EnumerateFileSystemEntries(parent).Select(p => head + Path.GetFileName(p)).FirstOrDefault(p => LoaderResults.AsLoaderWrote(p) == written);
        }

        private static Dictionary<string, object> Load(string path)
        {
            try { return File.Exists(path) ? Json.Serializer().DeserializeObject(File.ReadAllText(path, Encoding.UTF8).TrimStart('\uFEFF')) as Dictionary<string, object> : null; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.LogLine("World Tour masters: " + Path.GetFileName(path) + " not read (" + ex.Message + ")."); return null; }
        }
        private static string Text(Dictionary<string, object> d, string key) { object v; return d != null && d.TryGetValue(key, out v) && v is string ? (string)v : ""; }
        private static int Number(Dictionary<string, object> d, string key) { object v; return d != null && d.TryGetValue(key, out v) && v is int ? (int)v : 0; }
        private static IEnumerable<Dictionary<string, object>> Items(Dictionary<string, object> d, string key)
        {
            object v; return d != null && d.TryGetValue(key, out v) && v is object[] ? ((object[])v).OfType<Dictionary<string, object>>() : Enumerable.Empty<Dictionary<string, object>>();
        }
    }
}
