using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace SlotsInstaller
{
    // 19 Dec 2026 (the user): "Clean up game files" (gear → Restore). A clean game folder that keeps every mod: the
    // outfit mods are turned off first, as Turn outfit mods off does (the banner's Turn mods back on brings them back),
    // then every patch PAK (the external mod manager's leftovers, Slotsloader's costume and stage paks, which it builds
    // again at the next start) and the natives folder go to the Recycle Bin. re_chunk_000.pak, dlc and pdlc,
    // REFramework, costume_mods and stage_mods stay. Unlike Restore game to vanilla nothing is uninstalled, the
    // invalidated game entries are put back before natives goes, and the files go to the Recycle Bin.
    // Refused, with nothing changed, while the external mod manager still lists mods (their files are in the same
    // places) or can't be read, or while a game entry is invalidated with nothing to prove its value (a loose file in
    // natives may stand in for it).
    internal sealed class CleanupPlan
    {
        internal List<string> Paks = new List<string>();   // full paths of the patch PAKs that go
        internal long PakBytes, NativesBytes;               // NativesBytes: the files that are not this Manager's
        internal int NativesFiles, TurnOff, Repair;         // NativesFiles: the files that are not this Manager's
        internal bool NativesExists;                        // something there goes (links and the folders leading to them stay)
        internal List<string> Links = new List<string>();   // linked folders inside natives, game-relative: they stay
        internal string Blocker;                            // why it can't run now (null: it can)
        internal string BinUnavailable;                     // why the Recycle Bin can't take them (null: it can)
        internal bool Nothing { get { return Paks.Count == 0 && !NativesExists && TurnOff == 0; } }
    }

    // A clean-up that stopped after it changed something: the message says what was done.
    internal sealed class CleanupStoppedException : IOException
    {
        internal CleanupStoppedException(string message, Exception inner) : base(message, inner) { }
    }

    internal sealed partial class ReplaceEngine
    {
        internal const string CleanupAction = "clean up the game files";

        // A record that is an outfit mod, the Manager's Slotsloader, or has any file in natives or a patch PAK
        // (a tool mod that also replaces outfit files too: its natives files go with the folder).
        internal static bool OffForCleanup(ReplaceMod m)
        {
            return m != null && (IsOutfitMod(m) || LoaderCostumePak.IsLoaderMod(m) || m.Files.Any(f => UnderNativesOrPatchPak(f.Path)));
        }
        internal static bool UnderNativesOrPatchPak(string path)
        {
            string p = PakHash.Normalize(path ?? "").TrimStart('/');
            return p.StartsWith("natives/", StringComparison.OrdinalIgnoreCase) || IsPatchPakPath(p);
        }
        private List<string> RootPatchPaks()
        {
            if (!Directory.Exists(GameRoot)) return new List<string>();
            return Directory.GetFiles(GameRoot, "re_chunk_000.pak.patch_*.pak").Where(p => IsPatchPakPath(Path.GetFileName(p))).OrderBy(p => p, StringComparer.OrdinalIgnoreCase).ToList();
        }
        private static long LengthOf(string file) { try { return new FileInfo(file).Length; } catch (IOException) { return 0; } catch (UnauthorizedAccessException) { return 0; } }

        // 1.5 review: a linked folder inside natives (a junction or folder symlink, like Physics Lab's natives\stm\physlab)
        // stays with what it points to: the files around it go, the folders that lead to it stay. Full paths.
        // A folder that can't be read stops it (a link inside would otherwise go with that folder).
        private static List<string> LinksBelow(string folder)
        {
            var links = new List<string>();
            var todo = new Stack<string>(); todo.Push(folder);
            while (todo.Count > 0)
            {
                string dir = todo.Pop();
                try
                {
                    foreach (string d in Directory.GetDirectories(dir))
                        if ((File.GetAttributes(d) & FileAttributes.ReparsePoint) != 0) links.Add(d); else todo.Push(d);
                }
                catch (Exception ex)
                {
                    if (!(ex is IOException || ex is UnauthorizedAccessException)) throw;
                    throw new IOException("Can't read " + dir + " to look for linked folders in it (" + ex.Message.TrimEnd('.') + "), so nothing in natives was removed.", ex);
                }
            }
            return links;
        }
        private static bool LeadsToLink(string dir, List<string> links) { return links.Any(l => l.StartsWith(dir.TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase)); }
        // What goes from `dir` when `links` stay: every entry that is no link and leads to none (counted with apply false;
        // with apply, recycled, or deleted for good when `permanent`). Folders that lead to a link are walked, not removed.
        private static int AroundLinks(string dir, List<string> links, IRecycleBin bin, bool apply, bool permanent)
        {
            int removed = 0;
            return AroundLinks(dir, links, bin, apply, permanent, ref removed);
        }
        // removed: the entries gone so far (a stop names them).
        private static int AroundLinks(string dir, List<string> links, IRecycleBin bin, bool apply, bool permanent, ref int removed)
        {
            int n = 0;
            foreach (string entry in Directory.GetFileSystemEntries(dir))
            {
                if (links.Contains(entry, StringComparer.OrdinalIgnoreCase)) continue;
                bool folder = Directory.Exists(entry);
                if (folder && LeadsToLink(entry, links)) { n += AroundLinks(entry, links, bin, apply, permanent, ref removed); continue; }
                n++;
                if (!apply) continue;
                if (!permanent) bin.Recycle(entry, folder);
                if (folder ? Directory.Exists(entry) : File.Exists(entry))
                {
                    if (!permanent) throw new IOException("Windows didn't move " + Path.GetFileName(entry) + " to the Recycle Bin; nothing more was deleted.");
                    if (folder) Directory.Delete(entry, true); else File.Delete(entry);
                }
                removed++;
            }
            return n;
        }

        // Why it can't run now, or null. dry: the repair's dry run (null when refused before it).
        private string CleanupBlocker(out PakRepairResult dry)
        {
            dry = null;
            if (GameProcesses.Probe.IsGameRunning()) return "Close SF6 to clean up the game files.";
            if (GameProcesses.Probe.IsFluffyRunning()) return "Close the external mod manager to clean up the game files.";
            if (JournalPending) return "An interrupted change has to finish first. Refresh and try again.";
            if (File.Exists(ModMigration.Pending(this))) return MigrationPendingReason;   // 1.5 review: it waits for files the external manager put back
            string nativesDir = GamePath("natives");
            try { if (Directory.Exists(nativesDir)) Safety.NoReparseChain(nativesDir); }   // 1.5 review: refused before the mods go off, not after
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return ex.Message; }
            FluffyInstalls fluffy = Fluffy();
            if (fluffy.Warnings.Count > 0) return "The external mod manager's list can't be read, so its files can't be told apart: " + fluffy.Warnings[0].TrimEnd('.') + ".";
            if (fluffy.Mods.Count > 0)
                return String.Format(fluffy.Mods.Count == 1 ? "Uninstall the mod your external mod manager lists first ({1}): its files are in the patch PAKs and the natives folder too." : "Uninstall the {0} mods your external mod manager lists first: their files are in the patch PAKs and the natives folder too.", fluffy.Mods.Count, fluffy.Mods[0].Name);
            try { dry = RepairOrphanedRows(false); }
            catch (IOException ex) { return ex.Message; }
            if (dry.Unproven.Count > 0)
                return String.Format(dry.Unproven.Count == 1 ? "{0} game entry is invalidated and nothing proves its value, so a file in natives may stand in for it: verify SF6's files in Steam first." : "{0} game entries are invalidated and nothing proves their values, so files in natives may stand in for them: verify SF6's files in Steam first.", dry.Unproven.Count);
            return null;
        }

        internal CleanupPlan PlanCleanup() { PakRepairResult dry; return PlanCleanup(out dry); }
        private CleanupPlan PlanCleanup(out PakRepairResult dry)
        {
            var plan = new CleanupPlan();
            plan.Blocker = CleanupBlocker(out dry);
            if (dry != null) plan.Repair = dry.Repaired.Count;
            ReplaceState state = LoadState();
            plan.TurnOff = state.Mods.Count(m => m.Enabled && OffForCleanup(m));
            plan.Paks = RootPatchPaks();
            plan.PakBytes = plan.Paks.Sum(p => LengthOf(p));
            string natives = GamePath("natives");
            plan.NativesExists = Directory.Exists(natives);
            if (plan.NativesExists)
            {
                List<string> links;
                try { links = LinksBelow(natives); }
                catch (IOException ex) { links = new List<string>(); plan.Blocker = plan.Blocker ?? ex.Message; }
                string game = Path.GetFullPath(GameRoot).TrimEnd('\\');
                plan.Links = links.Select(l => l.Substring(game.Length + 1).Replace('\\', '/')).OrderBy(l => l, StringComparer.OrdinalIgnoreCase).ToList();
                if (links.Count > 0) plan.NativesExists = AroundLinks(natives, links, null, false, false) > 0;
            }
            if (plan.NativesExists)
            {
                // The Manager's own files there leave with Turn outfit mods off: only the rest is counted.
                var mine = new HashSet<string>(state.Deployed.Select(d => FluffyInstalls.Key(d.Path)), StringComparer.OrdinalIgnoreCase);
                string root = Path.GetFullPath(GameRoot).TrimEnd('\\');
                foreach (string f in FilesBelow(Path.Combine(root, "natives")))
                {
                    if (mine.Contains(FluffyInstalls.Key(f.Substring(root.Length + 1).Replace('\\', '/')))) continue;
                    plan.NativesFiles++; plan.NativesBytes += LengthOf(f);
                }
            }
            IRecycleBin bin = RecycleBin.Current;
            plan.BinUnavailable = plan.Paks.Select(p => bin.Unavailable(p, false, LengthOf(p))).FirstOrDefault(w => w != null)
                ?? (plan.NativesExists ? bin.Unavailable(natives, true, plan.NativesBytes) : null);
            return plan;
        }

        // The question's text (the window and the CLI's dry run).
        internal static string CleanupPlanText(CleanupPlan plan)
        {
            var lines = new List<string>();
            if (plan.TurnOff > 0) lines.Add(String.Format(plan.TurnOff == 1 ? "• 1 mod is turned off first, as Turn outfit mods off does. Turn mods back on brings it back." : "• {0} mods are turned off first, as Turn outfit mods off does. Turn mods back on brings them back.", plan.TurnOff));
            if (plan.Repair > 0) lines.Add(String.Format(plan.Repair == 1 ? "• 1 game entry another tool invalidated is put back." : "• {0} game entries another tool invalidated are put back.", plan.Repair));
            if (plan.Paks.Count > 0) lines.Add(String.Format(plan.Paks.Count == 1 ? "• 1 patch PAK goes ({1}). Slotsloader builds its own again when SF6 starts with your mods on." : "• {0} patch PAKs go ({1}). Slotsloader builds its own again when SF6 starts with your mods on.", plan.Paks.Count, Utilities.FriendlyBytes(plan.PakBytes)));
            if (plan.NativesExists) lines.Add(plan.NativesFiles == 0 ? "• The natives folder goes; only your mods' files are in it." : String.Format(plan.NativesFiles == 1 ? "• The natives folder goes, with 1 file that is not this Manager's ({1})." : "• The natives folder goes, with {0} files that are not this Manager's ({1}).", plan.NativesFiles, Utilities.FriendlyBytes(plan.NativesBytes)));
            if (plan.Links.Count > 0) lines.Add(String.Format(plan.Links.Count == 1 ? "• The linked folder {0} stays, and what it points to is not touched." : "• The linked folders {0} stay, and what they point to is not touched.", String.Join(", ", plan.Links)));
            lines.Add(plan.BinUnavailable == null ? "They go to the Recycle Bin. The game's re_chunk_000.pak and its DLC stay, and so do REFramework, your extra outfits and your library." : "The Recycle Bin can't take them (" + plan.BinUnavailable + "), so they are deleted for good. The game's re_chunk_000.pak and its DLC stay, and so do REFramework, your extra outfits and your library.");
            return String.Join("\n", lines);
        }

        // allowPermanent: the user agreed to a deletion for good (the Recycle Bin can't take them).
        internal string CleanupGameFiles(DriftChoice choice, bool allowPermanent)
        {
            PakRepairResult dry;
            CleanupPlan plan = PlanCleanup(out dry);
            if (plan.Blocker != null) throw new IOException(plan.Blocker);
            // Asked before anything changes; checked again before the files go (below).
            if (plan.BinUnavailable != null && !allowPermanent) throw new IOException("The Recycle Bin can't take the files (" + plan.BinUnavailable + "), so nothing was changed.");
            var done = new List<string>();
            OutfitLinks.BeforePakGoes(GameRoot);   // 25 Dec 2026

            // 1. Turn outfit mods off, wider: every record with files in natives or a patch PAK, and the Manager's Slotsloader.
            ReplaceState before = LoadState();
            int off = before.Mods.Count(m => m.Enabled && OffForCleanup(m));
            bool loaderOff = before.Mods.Any(m => m.Enabled && LoaderCostumePak.IsLoaderMod(m));
            if (off > 0)
            {
                Change("Clean up game files", true, delegate(ReplaceState s)
                {
                    ModsOffRecord record = s.ModsOff ?? new ModsOffRecord { SinceUtc = DateTime.UtcNow.ToString("o") };
                    foreach (ReplaceMod m in s.Mods.Where(m => m.Enabled && OffForCleanup(m)))
                    {
                        // The loader that was on comes back on (Turn mods back on turns one Slotsloader on).
                        if (LoaderCostumePak.IsLoaderMod(m)) record.LoaderId = m.Id;
                        else if (!record.ReplacementIds.Contains(m.Id, StringComparer.OrdinalIgnoreCase)) record.ReplacementIds.Add(m.Id);
                        m.Enabled = false;
                    }
                    record.KeptOn.RemoveAll(name => !s.Mods.Any(m => m.Enabled && String.Equals(m.Name, name, StringComparison.Ordinal)));
                    s.ModsOff = record; return s;
                }, new ChangeOptions { Choice = choice }, null, null);
                done.Add(String.Format(off == 1 ? "Turned 1 mod off (Turn mods back on brings it back)." : "Turned {0} mods off (Turn mods back on brings them back).", off));
                if (loaderOff) AfterLoaderRemoved();
            }

            // 2. The entries other tools left invalidated, before the loose files that may stand in for them go.
            if (dry.Repaired.Count > 0)
            {
                PakRepairResult r;
                try { r = RepairOrphanedRows(true); }
                catch (IOException ex) { throw Stopped(done, "Stopped before deleting anything: " + ex.Message, ex); }
                if (r.Unproven.Count > 0) throw Stopped(done, "Stopped before deleting anything: " + r.Message, null);
                if (r.Repaired.Count > 0) done.Add(String.Format(r.Repaired.Count == 1 ? "Put back 1 game entry another tool invalidated." : "Put back {0} game entries other tools invalidated.", r.Repaired.Count));
            }

            // 3. Every patch PAK of the game folder (dlc and pdlc are other folders) and the natives folder.
            int paks = 0; long pakBytes = 0, nativesBytes = 0; int nativesFiles = 0, nativesGone = 0; bool nativesWhole = false; string why = null; List<string> kept = new List<string>();
            try
            {
            using (Lock())
            {
                RequireIdleForFiles(CleanupAction);
                List<string> list = RootPatchPaks();
                string natives = GamePath("natives");
                bool hasNatives = Directory.Exists(natives);
                if (hasNatives)
                {
                    Safety.NoReparseChain(natives);
                    kept = LinksBelow(natives);
                    foreach (string f in FilesBelow(natives)) { nativesFiles++; nativesBytes += LengthOf(f); }
                }
                IRecycleBin bin = RecycleBin.Current;
                why = list.Select(p => bin.Unavailable(p, false, LengthOf(p))).FirstOrDefault(w => w != null) ?? (hasNatives ? bin.Unavailable(natives, true, nativesBytes) : null);
                if (why != null && !allowPermanent)
                    throw new IOException("The Recycle Bin can't take the files (" + why + "), so nothing was deleted.");
                foreach (string pak in list)
                {
                    Safety.NoReparse(pak);
                    File.SetAttributes(pak, FileAttributes.Normal);
                    DropLoaderUndo(pak);
                    long length = LengthOf(pak);
                    if (why == null) bin.Recycle(pak, false);
                    if (File.Exists(pak))
                    {
                        if (why == null) throw new IOException("Windows didn't move " + Path.GetFileName(pak) + " to the Recycle Bin; nothing more was deleted.");
                        File.Delete(pak);
                    }
                    GamePaks.Forget(pak); paks++; pakBytes += length;
                }
                foreach (string undo in Directory.GetFiles(GameRoot, "re_chunk_000.pak.patch_*.pak.undo")) { Safety.NoReparse(undo); File.SetAttributes(undo, FileAttributes.Normal); File.Delete(undo); }
                if (hasNatives)
                {
                    foreach (string f in FilesBelow(natives)) File.SetAttributes(f, FileAttributes.Normal);
                    if (kept.Count > 0) AroundLinks(natives, kept, bin, true, why != null, ref nativesGone);
                    else
                    {
                        if (why == null) bin.Recycle(natives, true);
                        if (Directory.Exists(natives))
                        {
                            if (why == null) throw new IOException("Windows didn't move the natives folder to the Recycle Bin; it stays.");
                            Directory.Delete(natives, true);
                        }
                        nativesWhole = true;
                    }
                }
            }
            }
            catch (Exception ex)
            {
                // 1.5 review: mods are off already (and entries put back), and some PAKs may be gone: say so, also when the
                // shell's own dialog was cancelled, so the window doesn't report "nothing committed".
                if (ex is OutOfMemoryException) throw;
                if (done.Count == 0 && paks == 0 && nativesGone == 0 && !nativesWhole) { if (ex is OperationCanceledException) throw new IOException("Cancelled: nothing was changed.", ex); throw; }
                var said = new List<string>(done);
                if (paks > 0) said.Add(String.Format(why == null ? "Moved {0} ({1}) to the Recycle Bin." : "Deleted {0} ({1}).", ReplacePlanner.N(paks, "patch PAK"), Utilities.FriendlyBytes(pakBytes)));
                if (nativesGone > 0) said.Add(String.Format(why == null ? "Moved {0} from the natives folder to the Recycle Bin." : "Deleted {0} from the natives folder.", nativesGone == 1 ? "1 file or folder" : nativesGone + " files and folders"));
                throw Stopped(said, "Stopped: " + (ex is OperationCanceledException ? "the move to the Recycle Bin was cancelled." : ex.Message), ex);
            }
            string where = why == null ? "to the Recycle Bin" : "for good";
            string pakPart = String.Format("{0} ({1})", ReplacePlanner.N(paks, "patch PAK"), Utilities.FriendlyBytes(pakBytes));
            string nativesPart = kept.Count > 0 ? String.Format("{0} ({1}) from the natives folder", ReplacePlanner.N(nativesFiles, "file"), Utilities.FriendlyBytes(nativesBytes))
                : String.Format("the natives folder ({0}, {1})", ReplacePlanner.N(nativesFiles, "file"), Utilities.FriendlyBytes(nativesBytes));
            string gonePart = paks > 0 && nativesFiles > 0 ? pakPart + " and " + nativesPart : paks > 0 ? pakPart : nativesFiles > 0 ? nativesPart : null;
            if (gonePart != null) done.Add(why == null ? "Moved " + gonePart + " to the Recycle Bin." : "Deleted " + gonePart + ".");
            if (kept.Count > 0)
            {
                string game = Path.GetFullPath(GameRoot).TrimEnd('\\');
                string names = String.Join(", ", kept.Select(l => l.Substring(game.Length + 1).Replace('\\', '/')));
                done.Add(String.Format(kept.Count == 1 ? "The linked folder {0} stays." : "The linked folders {0} stay.", names));
            }

            // 4. Records about files that are gone now: kept files of another tool and Keep changes choices there.
            try
            {
                EditState(delegate(ReplaceState s)
                {
                    int n = s.Released.RemoveAll(r => UnderNativesOrPatchPak(r.Path));
                    n += s.KeptChanged.RemoveAll(k => UnderNativesOrPatchPak(k));
                    return n;
                });
            }
            catch (IOException ex) { throw Stopped(done, "Stopped before the Manager's records were updated: " + ex.Message, ex); }
            LoaderCostumePak.ClearFingerprint(GameRoot);   // a Slotsloader that stays builds its paks again at the next start
            if (LoaderCostumePak.LoaderPresent(GameRoot)) done.Add("Slotsloader was not installed by this Manager, so it stays: it builds its paks again when SF6 starts.");
            done.Add(kept.Count > 0 ? "The game files are clean, apart from the linked folders." : "The game files are clean.");
            Program.LogLine("Clean up game files (" + where + "): " + String.Join(" ", done));
            return String.Join(" ", done);
        }
        // After something changed: what was done, why it stopped, and that running it again finishes it.
        private static CleanupStoppedException Stopped(IEnumerable<string> done, string why, Exception inner)
        {
            string text = String.Join(" ", done.Concat(new[] { why, "The game files are not clean yet: Clean up game files again finishes it." }));
            Program.LogLine("Clean up game files stopped: " + text);
            return new CleanupStoppedException(text, inner);
        }
    }
}
