using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 3 Dec 2026 (the user: options that conflict, installed as one Extra outfit, should be switched "via the menu that
    // appears in matchmaking", always, without Install all variants). An Extra outfit whose ticked options ship a same
    // file is still one outfit, its folder as before (the last option wins each file), and those options are recorded in
    // its install record (InstallManifest.MenuIds). ManagerParts then lists them in manager_parts.json as parts of the
    // outfit, so the loader offers them in the game's costume options: the options that replace a same file as one choice
    // (the one ticked last is its default), every other ticked option that is no main files as On / Off.
    //
    // Only when two ticked options that are no main files ship a same file (nothing changes for any other install). The
    // loader takes such parts on these terms, checked here so an install never lists what it refuses:
    //   - the outfit's own files (the options that stay main files) are not empty: when every ticked option would be a
    //     choice, the first one stays the outfit's own (in the game it is the choice's "None");
    //   - the folder is the own files with the choices laid over them in order: no own option may win a file a choice
    //     ships (main files go first, so this holds unless an option's Requirement= put one below another);
    //   - a choice ships no file for another costume folder than the outfit's (its body folders, or the shared 000).
    // Shown only while "Costume options in the game" is on (LoaderFlags); with it off the outfit is installed the same.
    internal static class InGameChoices
    {
        // Set by the thread that installs "as one outfit" around its Installer.Install call (MainForm.InstallSlot).
        [ThreadStatic] internal static bool EveryOption;
        private static readonly Regex ModelFolder = new Regex(@"^natives/stm/(?:streaming/)?product/model/esf/esf\d{3}/(\d{3})/", RegexOptions.IgnoreCase);
        private static readonly Regex BodyMesh = new Regex(@"^natives/stm/product/model/esf/esf\d{3}/(\d{3})/01/[^/]+\.mesh\.\d+$", RegexOptions.IgnoreCase);

        internal sealed class Menu
        {
            internal List<ModComponent> Options = new List<ModComponent>();   // in the order laid over the outfit
            internal ModComponent KeptOwn;                                    // the option kept as the outfit's own ("None"), or null
            internal List<List<ModComponent>> Choices = new List<List<ModComponent>>();   // options that replace a same file
            internal List<ModComponent> Toggles = new List<ModComponent>();   // On / Off each
            internal string Why;                                              // why there is no menu although options overlap
            internal bool OtherOutfit;                                        // Why: an option is for an outfit the mod has no body for (an add-on: Add to outfit)
            internal bool Any { get { return Options.Count > 0; } }
        }

        private static HashSet<string> Paths(ModComponent c) { return new HashSet<string>(c.Assets.Select(a => a.DestinationPath), StringComparer.OrdinalIgnoreCase); }

        internal static Menu Of(CompositionPlan plan) { return Of(plan, false); }
        // every: Install as one outfit (MainFormAddonMode.cs, InstallManifest.EveryOptionInGame): every ticked option that
        // is no main files is switched in the game, whether or not it shares a file with another.
        internal static Menu Of(CompositionPlan plan, bool every)
        {
            var menu = new Menu();
            if (plan == null || plan.ReplaceMode || plan.Errors.Count > 0 || plan.Layers.Count < 2) return menu;
            // 28 Dec 2026: options with effects alone are no choice (the outfit's scene names its effects, no option switches them): worn, the last one wins
            Func<ModComponent, bool> costume = c => c.Assets.Any(a => !Installer.ForEffects(a.DestinationPath));
            List<ModComponent> free = plan.Layers.Where(c => !Composer.IsBase(c) && costume(c)).ToList();
            var paths = free.ToDictionary(c => c, Paths);
            // 3 Dec 2026 (release review): options meant to stack are never one choice. When one of two options sharing a
            // file requires the other (Requirement=) or ships only some of its files (a recolor over a jacket), both stay
            // the outfit's own files, laid as before; the loader would make any two menu options sharing a file one choice
            // and wear only the last.
            var stacked = new HashSet<ModComponent>();
            for (int i = 0; i < free.Count; i++)
                for (int k = i + 1; k < free.Count; k++)
                {
                    ModComponent a = free[i], b = free[k];
                    if (!paths[a].Overlaps(paths[b])) continue;
                    bool requires = plan.Package != null && (plan.Package.RequiredOptions(b).Contains(a) || plan.Package.RequiredOptions(a).Contains(b));
                    if (requires || paths[b].IsProperSubsetOf(paths[a]) || paths[a].IsProperSubsetOf(paths[b])) { stacked.Add(a); stacked.Add(b); }
                }
            free = free.Where(c => !stacked.Contains(c)).ToList();
            bool overlap = false;
            for (int i = 0; i < free.Count && !overlap; i++)
                for (int k = i + 1; k < free.Count && !overlap; k++) overlap = paths[free[i]].Overlaps(paths[free[k]]);
            if (!overlap && !every) return menu;
            var options = free.ToList();
            if (options.Count == plan.Layers.Count(costume)) { menu.KeptOwn = options[0]; options.RemoveAt(0); }
            // The folder must be the own files with the choices laid over them in order
            foreach (var kv in plan.Files)
            {
                ModComponent last = null;
                foreach (ModComponent c in plan.Layers) if (options.Contains(c) && paths[c].Contains(kv.Key)) last = c;
                if (last != null && last != kv.Value.Component) { menu.Why = "an option below another one wins " + System.IO.Path.GetFileName(kv.Key); return menu; }
            }
            // A choice ships nothing for another costume folder than the outfit's
            var bodies = new HashSet<string>(plan.Files.Keys.Select(p => BodyMesh.Match(p)).Where(m => m.Success).Select(m => m.Groups[1].Value), StringComparer.Ordinal);
            foreach (ModComponent c in options)
                foreach (string p in paths[c])
                {
                    Match m = ModelFolder.Match(p);
                    if (m.Success && m.Groups[1].Value != "000" && !bodies.Contains(m.Groups[1].Value)) { menu.Why = c.Name + " is made for Outfit " + Int32.Parse(m.Groups[1].Value) + " only, and this mod has no Outfit " + Int32.Parse(m.Groups[1].Value) + " body"; menu.OtherOutfit = true; return menu; }
                }
            menu.Options = options;
            // As the loader groups them: options that replace a same file (directly or through another one) are one choice
            var cluster = options.ToDictionary(c => c, c => c);
            Func<ModComponent, ModComponent> find = null;
            find = c => cluster[c] == c ? c : (cluster[c] = find(cluster[c]));
            for (int i = 0; i < options.Count; i++)
                for (int k = i + 1; k < options.Count; k++)
                    if (paths[options[i]].Overlaps(paths[options[k]])) cluster[find(options[k])] = find(options[i]);
            foreach (var g in options.GroupBy(find))
            {
                if (g.Count() == 1) menu.Toggles.Add(g.First());
                else menu.Choices.Add(g.ToList());
            }
            return menu;
        }

        // The ids recorded with the outfit (InstallManifest.MenuIds), or null when there is no menu.
        internal static List<string> Ids(CompositionPlan plan, bool every)
        {
            Menu m = Of(plan, every);
            return m.Any ? m.Options.Select(c => c.Id).ToList() : null;
        }

        // The name the loader gives a choice: the last word of 3+ letters every option's name shares (a few small words
        // aside), else "<outfit> - choice N" (loader_core.cpp shared_word, build_addon_options).
        internal static string ChoiceName(IList<ModComponent> options, string outfit, int number)
        {
            Func<string, List<string>> words = s => Regex.Matches(s ?? "", "[A-Za-z0-9]+").Cast<Match>().Select(x => x.Value).ToList();
            var skip = new HashSet<string>(new[] { "optional", "addon", "add", "on", "for", "the", "and", "with", "only", "hide", "hidden", "remove", "removed", "without", "use", "no" }, StringComparer.OrdinalIgnoreCase);
            List<string> first = words(options[0].Name);
            for (int k = first.Count - 1; k >= 0; k--)
            {
                string w = first[k];
                if (w.Length < 3 || skip.Contains(w)) continue;
                if (options.Skip(1).All(o => words(o.Name).Any(x => String.Equals(x, w, StringComparison.OrdinalIgnoreCase)))) return w;
            }
            return outfit + " - choice " + number;
        }

        // The rows of the game's costume options menu, for the preview: (row name, what it shows first).
        internal static List<KeyValuePair<string, string>> Rows(Menu menu, string outfit)
        {
            var rows = new List<KeyValuePair<string, string>>();
            int n = 0;
            foreach (List<ModComponent> choice in menu.Choices)
                rows.Add(new KeyValuePair<string, string>(ChoiceName(choice, outfit, ++n), choice[choice.Count - 1].Name));
            if (menu.Toggles.Count > 0) foreach (ModComponent t in menu.Toggles) rows.Add(new KeyValuePair<string, string>(t.Name, "On"));
            return rows;
        }

        // One line for the footer and the notes.
        internal static string Summary(Menu menu)
        {
            if (!menu.Any) return null;
            var parts = new List<string>();
            if (menu.Choices.Count > 0) parts.Add(menu.Choices.Count == 1 ? "1 choice of " + menu.Choices[0].Count : ReplacePlanner.N(menu.Choices.Count, "choice"));
            if (menu.Toggles.Count > 0) parts.Add(ReplacePlanner.N(menu.Toggles.Count, "on/off option"));
            return String.Join(" + ", parts) + " in the game menu";
        }
    }
}
