using System;
using System.Collections.Generic;
using System.Linq;

namespace SlotsInstaller
{
    // 22 Dec 2026 (the user, with Desert Chun C1: a mod just installed with Install all variants showed its long path in the
    // game): the loader matches a given name on the exact label it gives an outfit, and it lists its labels only once SF6
    // has started with the mod. So for a copy it has not seen yet the labels are worked out here from the archive's menu,
    // by the rules of its build_modular (costumes/loader/loader_core.cpp). A label that is wrong names nothing: the game
    // then shows the long name until the next start, as before. Null: a menu these rules don't cover (add-ons of options,
    // options beside a menu), left to the loader's own list.
    internal static class LabelForecast
    {
        private const int MaxCombinations = 50;   // MODULAR_MAX_COMBINATIONS

        private sealed class Unit
        {
            internal string Rel, Name, AddonFor;
            internal HashSet<string> Files;
            internal bool Mesh, Body, FromRoot;
            internal List<ModComponent> Chain = new List<ModComponent>();   // the menu entries from its own up to the top one
        }
        private sealed class Group
        {
            internal string Key, Order = "";
            internal bool Root;
            internal ModComponent Top;
            internal List<Unit> Members = new List<Unit>();
        }

        internal static List<string> Of(ModPackage package, string source)
        {
            if (package == null || String.IsNullOrEmpty(source)) return null;
            // The Manager's own groups (":hair-choice:...") are not in the archive.
            List<ModComponent> own = package.Components.Where(c => c.Id != null && !c.Id.StartsWith(":", StringComparison.Ordinal)).ToList();
            List<ModComponent> menus = own.Where(c => c.Assets.Count == 0).ToList();
            List<Unit> units = own.Where(c => c.Assets.Count > 0).Select(c => Read(c, source)).OrderBy(u => u.Rel, StringComparer.Ordinal).ToList();
            if (units.Count == 0) return null;
            if (units.All(u => u.AddonFor.Length == 0))
                // outfits side by side (Fluffy's NameAsBundle), each named by its modinfo.ini
                return units.Count > 1 && units.All(u => u.Body) ? units.Select(u => u.Name).Distinct(StringComparer.Ordinal).ToList() : null;
            if (units.Count < 2 || units.Any(u => u.AddonFor.Length == 0 || units.Any(o => o != u && Same(o.Name, u.AddonFor)))) return null;

            string modName = "";
            foreach (Unit u in units) { string parent = Place(u, menus); if (modName.Length == 0) modName = parent; }
            bool nested = units.Any(u => u.Chain.Count >= 2);
            // A complete option that requires another of its group is made with that one's files under its own.
            var bare = units.ToDictionary(u => u, u => u.Files);
            foreach (Unit u in units.Where(x => x.Body))
            {
                string want = Requirement(own, u, source);
                Unit needs = want.Length == 0 ? null : units.FirstOrDefault(o => o != u && Same(o.Name, want) && Same(o.AddonFor, u.AddonFor));
                if (needs != null) u.Files = new HashSet<string>(bare[needs].Concat(bare[u]), StringComparer.OrdinalIgnoreCase);
            }

            var groups = new List<Group>();
            foreach (Unit u in units)
            {
                var g = new Group { Key = u.AddonFor.ToLowerInvariant(), Top = u.Chain.LastOrDefault() };
                g.Order = g.Key;
                g.Root = u.FromRoot || g.Key[0] == '(' || (nested && u.Chain.Count == 0 && modName.Length > 0 && Same(u.AddonFor, modName));
                if (nested && g.Root) { g.Key = "(root)"; g.Order = ""; }
                else if (nested && g.Top != null) { g.Key = "menu:" + (g.Top.Name ?? "").Trim().ToLowerInvariant(); g.Order = Tail(g.Top.Id).ToLowerInvariant(); }
                Group known = groups.FirstOrDefault(x => x.Key == g.Key);
                if (known == null) groups.Add(known = g);
                known.Members.Add(u);
            }
            if (!nested) foreach (Group g in groups.Where(x => x.Root).ToList()) groups.AddRange(TakeSteps(g));
            groups = nested ? groups.OrderBy(g => g.Root ? 0 : 1).ThenBy(g => g.Order, StringComparer.Ordinal).ThenBy(g => g.Key, StringComparer.Ordinal).ToList()
                : groups.OrderBy(g => g.Key, StringComparer.Ordinal).ToList();

            string root = "";
            var always = new List<Unit>();
            var axes = new List<KeyValuePair<int, List<Unit>>>();   // the group's place, its options: one outfit each
            for (int i = 0; i < groups.Count; i++)
            {
                Group g = groups[i];
                List<Unit> plain = g.Members.Where(u => !Optional(u, g)).ToList();
                if (plain.Count == 0) continue;
                if (!nested && g.Root && root.Length == 0 && g.Key[0] == '(') root = plain[0].AddonFor;
                if (plain.Count > 1 && plain.Any(u => u.Mesh)) axes.Add(new KeyValuePair<int, List<Unit>>(i, plain));
                else always.Add(plain[0]);
            }
            axes = JoinAlternatives(axes, groups);
            if (nested && root.Length == 0) root = modName;
            if (root.Length > 2 && root[0] == '(' && root[root.Length - 1] == ')') root = root.Substring(1, root.Length - 2).Trim();
            if (root.Length == 0) root = units[0].Rel;

            long total = 1;
            foreach (var a in axes) total = Math.Min(Int32.MaxValue, total * a.Value.Count);
            if (total > MaxCombinations && axes.Count > 1)
            {
                axes = axes.OrderByDescending(a => a.Value.Count).ToList();
                always.AddRange(axes.Skip(1).Select(a => a.Value[0]));
                axes = axes.Take(1).ToList(); total = axes[0].Value.Count;
            }
            var labels = new List<string>();
            var pick = new int[axes.Count];
            for (long n = 0; n < total; n++)
            {
                List<Unit> picked = axes.Select((a, k) => a.Value[pick[k]]).ToList();
                // Without a body mesh a combination is no outfit ("Painted nails" alone).
                if (always.Concat(picked).Any(u => u.Body)) labels.Add(root + String.Concat(picked.Select(u => " - " + Label(u, nested))));
                for (int k = 0; k < pick.Length; k++) { if (++pick[k] < axes[k].Value.Count) break; pick[k] = 0; }
            }
            return labels.Count == 0 ? null : labels.Distinct(StringComparer.Ordinal).ToList();
        }

        private static Unit Read(ModComponent c, string source)
        {
            var files = new HashSet<string>(c.Assets.Select(a => (a.DestinationPath ?? "").Replace('\\', '/').ToLowerInvariant()), StringComparer.OrdinalIgnoreCase);
            string rel = c.Id.Length == 0 ? source : source + "/" + c.Id, name = (c.Name ?? "").Trim();
            return new Unit { Rel = rel, Name = name.Length == 0 ? rel : name, AddonFor = (c.AddonFor ?? "").Trim(), Files = files,
                Mesh = files.Any(f => f.Contains(".mesh.")), Body = files.Any(f => CostumeSwaps.BodyMesh.IsMatch(f)) };
        }
        private static string Requirement(List<ModComponent> own, Unit u, string source)
        {
            ModComponent c = own.FirstOrDefault(x => (x.Id.Length == 0 ? source : source + "/" + x.Id) == u.Rel);
            string v; return c != null && c.Metadata != null && c.Metadata.TryGetValue("requirement", out v) ? (v ?? "").Trim() : "";
        }
        // Where an option hangs in the menu (menu_place); returns the mod's name, "" when the option says nothing of it.
        private static string Place(Unit u, List<ModComponent> menus)
        {
            string at = u.AddonFor;
            while (at.Length > 0)
            {
                ModComponent menu = menus.FirstOrDefault(m => Same(m.Name, at));
                if (menu == null || u.Chain.Contains(menu)) break;
                string up = (menu.AddonFor ?? "").Trim();
                if (up.Length == 0) { u.FromRoot = u.Chain.Count == 0; return (menu.Name ?? "").Trim(); }
                u.Chain.Add(menu); at = up;
            }
            return u.Chain.Count > 0 ? at : "";
        }
        private static bool Optional(Unit u, Group g)
        {
            Func<string, bool> says = t => (t ?? "").IndexOf("optional", StringComparison.OrdinalIgnoreCase) >= 0;
            return says(u.AddonFor) || says(u.Name) || u.Chain.Any(m => says(m.Name)) || (g.Top != null && says(g.Top.Description));
        }
        // A flat menu numbered in steps ("2) Oily skin", "3a) Bikini", "3b) Monokini"): a step of alternatives (two or more
        // that ship a same file, or numbered with "!") is a choice of its own, unless the main files are in it.
        private static List<Group> TakeSteps(Group g)
        {
            Func<Unit, System.Text.RegularExpressions.Match> step = u => System.Text.RegularExpressions.Regex.Match(u.Name, @"^([0-9]{1,2})[a-z]?([)!.\]])(?: |$)");
            var taken = new List<Group>();
            if (g.Members.Select(step).Where(m => m.Success).Select(m => Int32.Parse(m.Groups[1].Value)).Distinct().Count() < 2) return taken;
            List<Unit> plain = g.Members.Where(u => !Optional(u, g)).ToList();
            Unit main = plain.FirstOrDefault(u => u.Name.IndexOf("addon", StringComparison.OrdinalIgnoreCase) < 0 && u.Name.IndexOf("add-on", StringComparison.OrdinalIgnoreCase) < 0);
            foreach (var s in plain.Where(u => step(u).Success).GroupBy(u => Int32.Parse(step(u).Groups[1].Value)).OrderBy(x => x.Key).ToList())
            {
                List<Unit> members = s.ToList();
                if (members.Count < 2 || members.Contains(main)) continue;
                var common = new HashSet<string>(members[0].Files, StringComparer.OrdinalIgnoreCase);
                foreach (Unit u in members.Skip(1)) common.IntersectWith(u.Files);
                if (common.Count == 0 && !members.Any(u => step(u).Groups[2].Value == "!")) continue;
                taken.Add(new Group { Key = g.Key + "/" + s.Key.ToString("00"), Order = g.Order, Top = g.Top, Members = members });
                g.Members.RemoveAll(members.Contains);
            }
            return taken;
        }
        // Groups whose options all ship one same mesh or material file of a part are one list ("C1 Shoes" and "Barefoot"
        // bodies), not crossed; an option without a mesh there makes no outfit.
        private static List<KeyValuePair<int, List<Unit>>> JoinAlternatives(List<KeyValuePair<int, List<Unit>>> axes, List<Group> groups)
        {
            var candidates = axes.Where(a => !groups[a.Key].Root).ToList();
            var shared = candidates.Select(a =>
            {
                HashSet<string> common = null;
                foreach (Unit u in a.Value.Where(x => x.Mesh))
                {
                    var parts = new HashSet<string>(u.Files.Select(PartFile).Where(p => p != null), StringComparer.Ordinal);
                    if (common == null) common = parts; else common.IntersectWith(parts);
                }
                return common ?? new HashSet<string>();
            }).ToList();
            int[] head = Enumerable.Range(0, candidates.Count).ToArray();
            for (int a = 0; a < candidates.Count; a++)
                for (int b = a + 1; b < candidates.Count; b++)
                    if (shared[a].Overlaps(shared[b])) { int from = head[b], to = head[a]; for (int k = 0; k < head.Length; k++) if (head[k] == from) head[k] = to; }
            var result = axes.Where(a => groups[a.Key].Root).ToList();
            foreach (var list in Enumerable.Range(0, candidates.Count).GroupBy(k => head[k]))
                result.Add(list.Count() == 1 ? candidates[list.First()] : new KeyValuePair<int, List<Unit>>(list.Min(k => candidates[k].Key),
                    list.SelectMany(k => candidates[k].Value).Where(u => u.Mesh).OrderBy(u => u.Rel, StringComparer.Ordinal).ToList()));
            return result.OrderBy(a => a.Key).ToList();
        }
        private static string PartFile(string path)
        {
            var m = System.Text.RegularExpressions.Regex.Match(path, @"(?:^|/)model/esf/(esf\d{3}/\d{3}/\d{2})/[^/]+\.(mesh|mdf2)\.");
            return m.Success ? m.Groups[1].Value + " " + m.Groups[2].Value : null;
        }
        // An option's name behind the sub-groups it is in ("Lower Neckline - Red")
        private static string Label(Unit u, bool nested)
        {
            return (nested ? String.Concat(Enumerable.Reverse(u.Chain.Take(Math.Max(0, u.Chain.Count - 1))).Select(m => (m.Name ?? "").Trim() + " - ")) : "") + u.Name;
        }
        private static string Tail(string id) { string s = (id ?? "").TrimEnd('/'); return s.Substring(s.LastIndexOf('/') + 1); }
        private static bool Same(string a, string b) { return String.Equals((a ?? "").Trim(), (b ?? "").Trim(), StringComparison.OrdinalIgnoreCase); }
    }
}
