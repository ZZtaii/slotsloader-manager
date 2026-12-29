using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    // 1.8 (the user, of a RAR with one pair of boots for nine fighters: "for rar mods which have multiple characters, they can't be
    // installed as extra huh?"): an extra outfit belongs to one fighter, so a mod for several goes in as one outfit per fighter, each
    // with that fighter's files (RAR, 7Z, ZIP and folders alike). Composer.Plan(..., fighter) cuts the ticks to one fighter.
    internal static class FighterSplit
    {
        private static readonly Regex Model = new Regex(@"/esf/esf(\d{3})/", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        private static readonly Regex Effect = new Regex(@"/product/vfx/character/fgm/esf(\d{3})/", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        private static HashSet<string> CodesOf(IEnumerable<string> paths) { return new HashSet<string>(paths.SelectMany(p => Model.Matches(p ?? "").Cast<Match>().Select(m => m.Groups[1].Value)), StringComparer.Ordinal); }

        // The fighters the ticked files have models or colours for, in the game's order; one the Manager doesn't know is left out.
        internal static List<string> Codes(CompositionPlan plan)
        {
            return plan == null ? new List<string>() : CodesOf(plan.Files.Keys).Where(Characters.ByCode.ContainsKey).OrderBy(c => c, StringComparer.Ordinal).ToList();
        }
        internal static string CodeOf(string character)
        {
            return Characters.ByCode.Where(k => String.Equals(k.Value, character, StringComparison.OrdinalIgnoreCase)).Select(k => k.Key).FirstOrDefault();
        }

        // The outfit name a mod suggests. One for several fighters is often named after the first ("RE4R Ashley Graham Boot "AKI""),
        // which says the wrong thing on the others' outfits: that name is left out unless the outfit is that fighter's own.
        // `character` null: an outfit for each of them.
        internal static string OutfitName(ModPackage package, string character)
        {
            string name = package.Name ?? "", named = Characters.Guess(name);
            if (String.IsNullOrEmpty(named) || String.Equals(named, character, StringComparison.OrdinalIgnoreCase)) return name;
            List<string> fighters = CodesOf(package.Components.SelectMany(c => c.Assets).Select(a => a.DestinationPath)).Where(Characters.ByCode.ContainsKey).Select(c => Characters.ByCode[c]).ToList();
            if (fighters.Count < 2 || !fighters.Contains(named)) return name;
            string word = String.Join("[^A-Za-z0-9]*", Regex.Split(named, "[^A-Za-z0-9]+").Where(w => w.Length > 0)), last = Regex.Split(named, "[^A-Za-z0-9]+").Last(w => w.Length > 0);
            if (named == "A.K.I") word = "A[^A-Za-z0-9]*K[^A-Za-z0-9]*I"; else if (last.Length > 4) word = "(?:" + word + "|" + last + ")";   // "Viper", "Honda"
            string rest = Regex.Replace(name, "(?<![A-Za-z0-9])" + word + "(?![A-Za-z0-9])", "", RegexOptions.IgnoreCase);
            if (rest == name || !String.IsNullOrEmpty(Characters.Guess(rest))) return name;   // several fighters in the name: it lists them
            rest = Regex.Replace(Regex.Replace(rest, "[\"“”'(\\[]\\s*[\"“”')\\]]", ""), "\\s+", " ").Trim(' ', '-', '_', '·', ':', ',', '&', '+');
            return rest.Count(Char.IsLetterOrDigit) < 3 ? name : rest;
        }

        // Whether a file belongs to one of the other fighters of this mod. A file with no fighter in its path is shared by all.
        internal static bool Foreign(string path, string fighter, ICollection<string> others)
        {
            MatchCollection models = Model.Matches(path ?? "");
            if (models.Count > 0) return models.Cast<Match>().All(m => m.Groups[1].Value != fighter);
            Match effect = Effect.Match((path ?? "").Replace('\\', '/'));
            return effect.Success && effect.Groups[1].Value != fighter && others.Contains(effect.Groups[1].Value);
        }
        // The other fighters the layers have files for, or null when there is nothing to cut: they are for this fighter alone, or have
        // none of this fighter's files (the install then says whose they are).
        internal static HashSet<string> Others(IEnumerable<ModComponent> layers, string fighter)
        {
            if (String.IsNullOrEmpty(fighter)) return null;
            HashSet<string> codes = CodesOf(layers.SelectMany(c => c.Assets).Select(a => a.DestinationPath));
            return codes.Remove(fighter) && codes.Count > 0 ? codes : null;
        }
        // Options for different fighters: never alternatives of one outfit, also when they share a texture.
        internal static bool Apart(ModComponent a, ModComponent b)
        {
            HashSet<string> first = CodesOf(a.Assets.Select(f => f.DestinationPath)), second = CodesOf(b.Assets.Select(f => f.DestinationPath));
            return first.Count > 0 && second.Count > 0 && !first.Overlaps(second);
        }
        // One fighter's file: only that fighter's outfit gets it (one without a fighter in its path goes in every outfit).
        internal static bool OfOne(string path) { return CodesOf(new[] { path }).Count == 1; }
        // Options with a file of this fighter, and those whose files are for nobody in particular (shared textures).
        internal static List<ModComponent> Layers(IEnumerable<ModComponent> layers, string fighter)
        {
            return layers.Where(c => { HashSet<string> own = CodesOf(c.Assets.Select(a => a.DestinationPath)); return own.Count == 0 || own.Contains(fighter); }).ToList();
        }

        // This plan with only one fighter's files (the plan itself when it holds no other's).
        internal static CompositionPlan For(CompositionPlan plan, string fighter)
        {
            return Others(plan.Layers, fighter) == null ? plan : Composer.Plan(plan.Package, plan.Layers.Select(c => c.Id), plan.ReplaceMode, fighter);
        }
    }

    // One fighter's outfit: its name, whether it takes the place of one the Manager installed under it, and the add-ons' parts.
    internal sealed class FighterTarget { internal string Name; internal bool Replace; internal List<string> DropPartSources; internal readonly List<CompositionPlan> AddParts = new List<CompositionPlan>(); }

    // What installing for every ticked fighter did.
    internal sealed class FightersResult
    {
        internal readonly List<string> Installed = new List<string>();
        internal readonly List<KeyValuePair<string, string>> Failed = new List<KeyValuePair<string, string>>();   // fighter, why
        internal readonly List<KeyValuePair<string, string>> Parts = new List<KeyValuePair<string, string>>();    // fighter, what became of its added parts (InstallResult.PartsNote)
        internal int FileCount, Total; internal bool Cancelled;
        internal string Text()
        {
            string text = Failed.Count == 0 && !Cancelled ? String.Format("Installed for {0} fighters", Installed.Count) : String.Format("Installed for {0} of {1} fighters", Installed.Count, Total);
            if (Cancelled) text += " · cancelled";
            foreach (var f in Failed.Take(3)) text += " · " + f.Key + ": " + f.Value;
            if (Failed.Count > 3) text += " · " + String.Format("{0} more", Failed.Count - 3);
            foreach (var p in Parts.OrderBy(p => p.Value.Contains(" · removed ") ? 0 : 1).Take(3)) text += " · " + p.Key + p.Value;   // a part that is gone comes first
            if (Parts.Count > 3) text += " · " + String.Format("{0} more", Parts.Count - 3);
            return text;
        }
    }

    internal static class FighterInstall
    {
        // One outfit per fighter, each its own install (all or nothing); one that can't go in doesn't stop the others.
        internal static FightersResult Install(CompositionPlan plan, string costumeRoot, Func<string, FighterTarget> target, string sevenZip)
        {
            List<string> codes = FighterSplit.Codes(plan);
            var result = new FightersResult { Total = codes.Count };
            using (SharedExtraction.Begin(plan, costumeRoot))
                for (int i = 0; i < codes.Count; i++)
                {
                    string character = Characters.ByCode[codes[i]];
                    try
                    {
                        OperationContext.ThrowIfCancellationRequested();
                        OperationContext.Report(String.Format("Installing for {0}", character), i, codes.Count);
                        CompositionPlan own = FighterSplit.For(plan, codes[i]);
                        if (!own.CanInstall) throw new IOException(String.Join(" ", own.Errors.DefaultIfEmpty("Nothing to install.")));
                        FighterTarget t = target(character);
                        InstallResult one = Installer.Install(own, costumeRoot, character, t.Name, sevenZip, t.Replace, t.DropPartSources, t.AddParts);
                        result.FileCount += one.FileCount; result.Installed.Add(character);
                        if (!String.IsNullOrEmpty(one.PartsNote)) result.Parts.Add(new KeyValuePair<string, string>(character, one.PartsNote));
                    }
                    catch (OperationCanceledException) { if (result.Installed.Count == 0) throw; result.Cancelled = true; break; }
                    catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); result.Failed.Add(new KeyValuePair<string, string>(character, ex.Message)); }
                }
            if (result.Installed.Count == 0) throw new IOException(result.Failed.Count == 0 ? "Nothing to install." : result.Failed[0].Key + ": " + result.Failed[0].Value);
            return result;
        }
    }

    // A RAR or 7Z is usually one solid block: taking out one fighter's files unpacks everything before them, so nine fighters
    // would unpack it nine times. While this is open, the first install takes out every ticked file and the others use them.
    // Only on the thread that opened it, for that archive as it was then; any trouble here and each install unpacks for itself.
    internal sealed class SharedExtraction : IDisposable
    {
        [ThreadStatic] private static SharedExtraction current;
        internal readonly string Source, Stamp, Folder, Raw;
        private readonly string root;
        private readonly HashSet<string> entries, taken = new HashSet<string>(StringComparer.OrdinalIgnoreCase);   // taken: moved out of Raw into an outfit
        private bool failed, ready;
        internal ModPackage Package;   // the archive's options as the first install read them again
        internal static int Runs;      // tests: how often an archive was unpacked for several fighters

        private SharedExtraction(CompositionPlan plan, string root, string folder)
        {
            Source = Path.GetFullPath(plan.Package.SourcePath); Stamp = SourceReader.Stamp(Source); this.root = root; Folder = folder; Raw = Path.Combine(folder, "r");
            // of each fighter's own files: where two fighters' options have a same texture, the plan for all names only one of the two copies
            entries = new HashSet<string>(FighterSplit.Codes(plan).SelectMany(c => FighterSplit.For(plan, c).Files.Values).Select(f => f.Asset.EntryPath), StringComparer.OrdinalIgnoreCase);
        }
        internal static IDisposable Begin(CompositionPlan plan, string costumeRoot)
        {
            try
            {
                string source = plan.Package.SourcePath;
                if (current != null || !File.Exists(source) || Path.GetExtension(source).Equals(".zip", StringComparison.OrdinalIgnoreCase) || FighterSplit.Codes(plan).Count < 2) return null;
                // beside costume_mods, as an install's own staging folder: on the game's drive, so the files are moved, not copied
                string root = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(costumeRoot).TrimEnd(Path.DirectorySeparatorChar)), ".slotsloader-installer-staging");
                Safety.NoReparseChain(root); Directory.CreateDirectory(root);
                return current = new SharedExtraction(plan, root, Safety.NewFolder(root, ""));
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return null; }
        }
        // The open one for this archive, or null.
        internal static SharedExtraction For(string source, string stamp)
        {
            SharedExtraction s = current;
            return s != null && !s.failed && stamp != null && s.Stamp == stamp && String.Equals(s.Source, source, StringComparison.OrdinalIgnoreCase) ? s : null;
        }
        internal void Taken(string entry) { lock (taken) taken.Add(entry); }
        // Puts these entries of the archive in Raw (all the ticked ones, the first time); false: unpack them yourself (also when
        // one was taken before: an outfit's added part can come from the same archive).
        internal bool Extract(IEnumerable<string> wanted, Action<string, IList<string>> run)
        {
            if (failed || !entries.IsSupersetOf(wanted)) return false;
            if (ready) lock (taken) return !taken.Overlaps(wanted);
            try { LongPaths.Check(entries.Select(e => Safety.Under(Raw, e))); Directory.CreateDirectory(Raw); run(Raw, entries.ToList()); ready = true; Runs++; return true; }
            catch (OperationCanceledException) { throw; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); failed = true; return false; }
        }
        public void Dispose()
        {
            if (current == this) current = null;
            try { Safety.DeleteGenerated(Folder, root); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
        }
    }
}
