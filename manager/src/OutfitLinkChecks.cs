using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32.SafeHandles;

namespace SlotsInstaller
{
    // --links-check: outfits whose big textures are kept once (OutfitLinks.cs), on a generated game. Slotsloader's part (its
    // pak, pak_sources.tsv, the emptied files and their list) is made here the way loader_core.cpp makes it; the real loader over
    // the same files is a separate bench (docs/DEVELOPMENT.md).
    internal static class OutfitLinkChecks
    {
        private const string M = "natives/stm/product/model/esf/esf016/001/01/";
        private const string Body = M + "esf016_001_01.mesh.230110883", Albd = M + "esf016_001_01_body_albd.tex.241101895", Nrrc = M + "esf016_001_01_body_nrrc.tex.241101895", Small = M + "esf016_001_01_dot_albd.tex.241101895", Skirt = M + "esf016_001_01_skirt_albd.tex.241101895";
        private static void Require(bool condition, string message) { if (!condition) throw new InvalidOperationException(message); }
        private static void Refused(Action action, string needs, string message)
        {
            try { action(); } catch (IOException ex) { Require(ex.Message.IndexOf(needs, StringComparison.OrdinalIgnoreCase) >= 0, message + ": " + ex.Message); return; }
            throw new InvalidOperationException(message);
        }

        private sealed class Game
        {
            internal string Root, Costumes, Data, Library;
            internal string Folder(string name) { return Path.Combine(Costumes, "Juri", name); }
            internal InstalledOutfit Outfit(string name) { return Installer.ListInstalled(Costumes).Single(o => o.Name == name); }
        }
        private static byte[] Bytes(string magic, int size, int seed) { var b = new byte[size]; new Random(seed).NextBytes(b); Encoding.ASCII.GetBytes(magic).CopyTo(b, 0); b[3] = 0; b[size - 1] = 7; return b; }
        private static string Mod(Game g, string name, int seed, params string[] extra)
        {
            string file = Path.Combine(g.Library, name + ".zip"); if (File.Exists(file)) File.Delete(file);
            using (ZipArchive zip = ZipFile.Open(file, ZipArchiveMode.Create))
            {
                Action<string, byte[]> add = delegate(string path, byte[] data) { using (Stream s = zip.CreateEntry(path, CompressionLevel.Fastest).Open()) s.Write(data, 0, data.Length); };
                add("Main/modinfo.ini", Encoding.ASCII.GetBytes("name=Main Files\r\n"));
                add("Main/" + Body, Bytes("MES", 1300000, seed)); add("Main/" + Albd, Bytes("TEX", 1500000, seed + 1)); add("Main/" + Nrrc, Bytes("TEX", 1200000, seed + 2)); add("Main/" + Small, Bytes("TEX", 90000, seed + 3));
                foreach (string option in extra)
                {
                    add(option + "/modinfo.ini", Encoding.ASCII.GetBytes("name=" + option + "\r\n")); add(option + "/" + Skirt, Bytes("TEX", 1100000, option.GetHashCode() ^ seed));
                }
            }
            return file;
        }
        private static CompositionPlan Plan(string mod, params string[] options)
        {
            ModPackage p = PackageReader.Load(mod, "");
            return Composer.Plan(p, p.Components.Where(c => !c.IsDummy && (c.Name == "Main Files" || options.Contains(c.Name))).Select(c => c.Id));
        }
        private static Dictionary<string, string> Snapshot(string folder)
        {
            return Directory.EnumerateFiles(folder, "*", SearchOption.AllDirectories).Where(f => !Path.GetFileName(f).StartsWith("."))
                .ToDictionary(f => f.Substring(folder.Length + 1).Replace('\\', '/').ToLowerInvariant(), f => ReplaceEngine.Sha(f) + "|" + new FileInfo(f).Length + "|" + File.GetLastWriteTimeUtc(f).Ticks);
        }
        private static bool Same(Dictionary<string, string> a, Dictionary<string, string> b) { return a.Count == b.Count && a.All(k => b.ContainsKey(k.Key) && b[k.Key] == k.Value); }
        private static bool Whole(string folder) { return Directory.EnumerateFiles(folder, "*", SearchOption.AllDirectories).All(f => (File.GetAttributes(f) & FileAttributes.SparseFile) == 0 && !OutfitLinksLinux.Marked(f)) && !File.Exists(Path.Combine(folder, OutfitLinks.EmptiedName)); }

        // ---- Slotsloader's part
        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern bool DeviceIoControl(SafeFileHandle h, uint code, byte[] input, int size, IntPtr output, int outSize, out int got, IntPtr overlapped);
        private static int Build(Game g)
        {
            foreach (string old in Directory.GetFiles(g.Root, "re_chunk_000.pak.patch_*.pak")) File.Delete(old);
            string pak = Path.Combine(g.Root, "re_chunk_000.pak.patch_001.pak"), list = Path.Combine(g.Root, OutfitLinks.SourcesRelative);
            var files = new List<KeyValuePair<string, byte[]>> { new KeyValuePair<string, byte[]>(LoaderCostumePak.CostumeMarker, LoaderCostumePak.MarkerBytes) };
            var keys = new List<string>(); var empty = new List<KeyValuePair<string, string>>();
            foreach (string folder in OutfitLinks.Folders(g.Costumes))
            {
                OutfitLinks.LinkedList linked = OutfitLinks.ReadList(folder); if (linked == null) continue;
                Require(OutfitLinks.Emptied(folder).Count == 0, "the fixture loader builds from whole files only");
                foreach (OutfitLinks.LinkedFile f in linked.Files.Values)
                {
                    string path = Path.Combine(folder, f.Path.Replace('/', '\\')); if (!File.Exists(path) || new FileInfo(path).Length != f.Size || File.GetLastWriteTimeUtc(path).ToFileTimeUtc() != f.Time) continue;
                    keys.Add(@"raw|d|" + path.ToLowerInvariant() + "|" + f.Size + "|" + f.Time + "|r=tex1"); files.Add(new KeyValuePair<string, byte[]>("x/" + keys.Count, File.ReadAllBytes(path))); empty.Add(new KeyValuePair<string, string>(folder, f.Path.Replace('/', '\\')));
                }
            }
            PakWriter.WriteFixture(pak, files, 0, 0);
            var text = new StringBuilder("sf6-pak-sources-2\t;game\tre_chunk_000.pak.patch_001.pak\t" + new FileInfo(pak).Length + "\t" + File.GetLastWriteTimeUtc(pak).ToFileTimeUtc() + "\n");
            PakIndex index = PakIndex.Open(pak);
            for (int i = 0; i < keys.Count; i++) { PakEntry e = index.Entry(index.Find(PakHash.PathHash("x/" + (i + 1)))[0]); text.Append(keys[i]).Append('\t').Append(e.Offset).Append('\t').Append(e.CompressedSize).Append("\t0\t").Append(e.DecompressedSize).Append("\t0\n"); }
            Directory.CreateDirectory(Path.GetDirectoryName(list)); File.WriteAllText(list, text.ToString(), Encoding.Default);
            foreach (var group in empty.GroupBy(e => e.Key))
            {
                DateTime dir = Directory.GetLastWriteTimeUtc(group.Key);
                File.WriteAllText(Path.Combine(group.Key, OutfitLinks.EmptiedName), String.Concat(group.Select(e => e.Value.ToLowerInvariant() + "\n")), Encoding.Default);
                foreach (var e in group) Empty(Path.Combine(e.Key, e.Value));
                Directory.SetLastWriteTimeUtc(group.Key, dir);
            }
            return empty.Count;
        }
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] private static extern bool MoveFileExW(string from, string to, int flags);
        [DllImport("kernel32.dll", SetLastError = true)] private static extern bool LockFileEx(SafeFileHandle file, uint flags, uint reserved, uint low, uint high, ref NativeOverlapped at);
        private static void Empty(string file)
        {
            DateTime time = File.GetLastWriteTimeUtc(file); int got;
            if (LinuxPlatform.IsWine)
            {   // hollow::swap_hollow: another file with the head, the mark and a hole, over this one
                var head = new byte[OutfitLinks.KeptHead]; long size; string made = file + ".new";
                using (var s = File.OpenRead(file)) { size = s.Length; for (int at = 0, n; at < head.Length && (n = s.Read(head, at, head.Length - at)) > 0; at += n) { } }
                byte[] mark = Encoding.ASCII.GetBytes("SF6-EMPTIED-1|" + size + "\n");
                using (var s = new FileStream(made, FileMode.Create, FileAccess.ReadWrite)) { s.Write(head, 0, head.Length); s.Write(mark, 0, mark.Length); s.SetLength(size); }
                File.SetLastWriteTimeUtc(made, time); if (!MoveFileExW(made, file, 1)) { int error = Marshal.GetLastWin32Error(); File.Delete(made); throw new IOException("emptied: " + new Win32Exception(error).Message); }
                return;
            }
            using (var s = new FileStream(file, FileMode.Open, FileAccess.ReadWrite))
            {
                var range = new byte[16]; BitConverter.GetBytes(OutfitLinks.KeptHead).CopyTo(range, 0); BitConverter.GetBytes(s.Length).CopyTo(range, 8);
                if (!DeviceIoControl(s.SafeFileHandle, 0x900C4, null, 0, IntPtr.Zero, 0, out got, IntPtr.Zero) || !DeviceIoControl(s.SafeFileHandle, 0x980C8, range, 16, IntPtr.Zero, 0, out got, IntPtr.Zero)) throw new Win32Exception(Marshal.GetLastWin32Error());
            }
            File.SetLastWriteTimeUtc(file, time);
        }
        private static void Loader(Game g, bool reads)
        {
            File.WriteAllText(Path.Combine(g.Root, "amd_ags_x64_real.dll"), "real");
            File.WriteAllText(Path.Combine(g.Root, OutfitLinks.LoaderDll), reads ? "loader " + OutfitLinks.LoaderMark + " " + OutfitLinksLinux.LoaderMark + " end" : "an older loader, longer than the other one was");
        }

        private static void NewManager(Game g)
        {
            if (!OutfitLinks.Suggested)
            {   // Linux: nobody is started with it, and what the player ticks stays
                string fresh = Path.Combine(g.Data, "fresh"); OutfitLinks.FirstStart(fresh); OutfitLinks.Settle(g.Root, fresh); Require(!OutfitLinks.On(fresh) && !File.Exists(Path.Combine(fresh, OutfitLinks.FileName)), "a new Manager on Linux: on");
                OutfitLinks.SetOn(true, fresh); OutfitLinks.FirstStart(fresh); OutfitLinks.Settle(g.Root, fresh); Require(OutfitLinks.On(fresh), "the player's own choice was lost"); return;
            }
            Func<string, string> dir = n => Path.Combine(g.Data, n); string a = dir("a"), b = dir("b"), c = dir("c"), d = dir("d"), setting = Path.Combine(a, OutfitLinks.FileName);
            // a new folder, the game chosen later
            OutfitLinks.FirstStart(a); Require(OutfitLinks.On(a) && File.ReadAllText(setting).Contains("\"New\":true"), "a new Manager: off"); OutfitLinks.Settle("", a); OutfitLinks.Settle(Path.Combine(g.Root, "none"), a); Require(OutfitLinks.On(a) && File.ReadAllText(setting).Contains("\"New\":true"), "decided without a game");
            OutfitLinks.Settle(g.Root, a); Require(OutfitLinks.On(a) && File.ReadAllText(setting).Contains("\"New\":false"), "a game without outfits: " + File.ReadAllText(setting));
            // turned off by the player: the next starts leave it
            OutfitLinks.TurnOff(g.Costumes, "", a); OutfitLinks.FirstStart(a); OutfitLinks.Settle(g.Root, a); Require(!OutfitLinks.On(a), "on again after it was turned off");
            // an updated Manager has something in Data, whatever it is
            Directory.CreateDirectory(b); File.WriteAllText(Path.Combine(b, "view-settings.json"), "{}"); OutfitLinks.FirstStart(b); OutfitLinks.Settle(g.Root, b); Require(!OutfitLinks.On(b) && !File.Exists(Path.Combine(b, OutfitLinks.FileName)), "an updated Manager was changed");
            // its first outfit is linked, and does not count as one that was there already
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Require(OutfitLinks.Has(g.Folder("Red")), "the first outfit is not linked"); OutfitLinks.SetOn(true, d); OutfitLinks.Settle(g.Root, d); Require(OutfitLinks.On(d), "its own first outfit turned it off");
            // a new folder beside outfits another one installed
            OutfitLinks.FirstStart(c); OutfitLinks.Settle(g.Root, c); Require(!OutfitLinks.On(c) && !File.Exists(Path.Combine(c, OutfitLinks.FileName)), "on beside outfits that were there");
        }

        internal static int Run(string output)
        {
            string root = Path.Combine(Path.GetFullPath(output), "links-" + Guid.NewGuid().ToString("N").Substring(0, 6)); Directory.CreateDirectory(root);
            var report = new List<string>(); int failures = 0;
            Action<string, Action<Game>> check = delegate(string name, Action<Game> action)
            {
                var g = new Game { Root = Path.Combine(root, "g" + report.Count) }; g.Costumes = Path.Combine(g.Root, "reframework", "costume_mods"); g.Library = Path.Combine(root, "l" + report.Count); g.Data = Path.Combine(root, "d" + report.Count);
                foreach (string d in new[] { g.Costumes, g.Library, g.Data, Path.Combine(g.Root, "reframework", "data", "SF6_Costumes_Data") }) Directory.CreateDirectory(d);
                OutfitLinks.DataDirForTests = g.Data; OutfitLinks.LibrariesForTests = new List<string> { g.Library }; OutfitLinks.SetOn(true); Loader(g, true);
                var clock = Stopwatch.StartNew();
                try { action(g); report.Add("PASS " + name + " (" + clock.ElapsedMilliseconds + " ms)"); }
                catch (Exception ex) { failures++; report.Add("FAIL " + name + ": " + ex); Program.Log(ex); }
                finally { OutfitLinks.FreeSpaceForTests = null; OutfitLinks.DataDirForTests = null; OutfitLinks.LibrariesForTests = null; }
            };
            IProcessProbe probe = GameProcesses.Probe; GameProcesses.Probe = new FakeProcessProbe();
            Installer.MaterialReference = delegate { return null; };
            var host = LinuxPlatform.TestRequest;
            if (LinuxPlatform.IsWine) LinuxPlatform.TestRequest = delegate(string method, string route, Dictionary<string, object> body)
            { var r = new Dictionary<string, object> { { "protocol", 1 }, { "ok", true }, { "game_running", false }, { "fluffy_running", false } }; if (route == "/validate") r["path"] = body["path"]; return r; };
            try
            {
                if (LinuxPlatform.IsWine) LinuxChecks(check);
                check("an install lists its big textures only while it is on: not the mesh, not a small one, not with the setting off", Listed);
                check("the health check of an outfit with emptied textures: they count while the pak or the library has them", Health);
                check("disabled: whole first; enabled again: still linked, nothing for the refresh to do", Disabled);
                check("Add to outfit: whole first, then the outfit is no longer linked", Added);
                check("a saved copy (preset) holds the real bytes and neither list; a restore next to the installed outfit finds it the same", Presets);
                check("options switched in the game: their copies hold the real textures", Menu);
                check("a mod deleted in the Manager: its outfits are whole first; not deleted when one can't be", Deleted);
                check("Slotsloader's pak removed: whole first, from the pak; too little space leaves them for the library", PakRemoved);
                check("nothing can give a texture back: an error that names the outfit, the other files back, no wrong bytes, not tried at every refresh, and it can still be uninstalled", Lost);
                check("too little free space: refused before the first file, the setting stays", Space);
                check("a pak with other bytes under the same key is never trusted", WrongBytes);
                check("Settings: the box turns it on and off, and shows the setting as it is after a refused change", Settings);
                check("28 Dec 2026, the one-time notice after an update: only for someone who never chose, with a Slotsloader that can do it and enough to save; its button does what the box does; closed or not, it never comes again", g => Offer(g, root));
                check("Restore game to vanilla: whole first; refused before anything changes when the pak has the only copy", Vanilla);
                check("the pak is not removed while it has the only copy (no room, and the mod gone or changed; no list says what it holds)", OnlyCopy);
                check("turning off cancelled: it stays on; cut short: the next refresh finishes it; turning on cancelled: as it was", OffCancelled);
                check("uninstalled with its mod gone and no room: refused, never zeros in the Recycle Bin", Bin);
                check("beside an older Slotsloader with a full drive: said at every refresh, done once there is room", OlderFullDrive);
                check("an older Slotsloader installed or turned on: whole first, else refused; Slotsloader uninstalled with the only copy in its pak: the pak stays", OlderInstalled);
                check("an outfit the last build left out: a build is asked for once it is whole, whoever put it back", LeftOut);
                check("Add to outfit while Slotsloader empties: never zeros without a list", AddRace);
                check("a new Manager starts with it on: not one that is updated, not beside outfits that are there already; a choice stays", NewManager);
                if (!LinuxPlatform.IsLinux) check("update-rollback to a Manager from before this: whole first, else refused; one that knows it leaves them", OlderManager);
                check("only mods in the libraries; renamed there, the list follows; no longer in one: whole again", Outside);
                check("emptied on Linux, then copied here with other dates: known by the mark, put back from the pak, and the pak stays while it has the only copy", CopiedFromLinux);
            }
            finally { GameProcesses.Probe = probe; LinuxPlatform.TestRequest = host; Installer.MaterialReference = null; OutfitLinks.DataDirForTests = null; }
            File.WriteAllLines(Path.Combine(root, "report.txt"), report); foreach (string l in report) Console.WriteLine(l);
            return failures == 0 ? 0 : 1;
        }

        // What a copy of an emptied file is: every byte there, another date. mark: emptied on Linux; else by Windows
        private static void Copied(Game g, string folder, bool mark)
        {
            foreach (string path in new[] { Albd, Nrrc })
            {
                string file = Path.Combine(folder, path.Replace('/', '\\')); byte[] b = File.ReadAllBytes(file); Array.Clear(b, (int)OutfitLinks.KeptHead, b.Length - (int)OutfitLinks.KeptHead);
                if (mark) { byte[] m = Encoding.ASCII.GetBytes("SF6-EMPTIED-1|" + b.Length + "\n"); m.CopyTo(b, (int)OutfitLinks.KeptHead); }
                File.Delete(file); File.WriteAllBytes(file, b); File.SetLastWriteTimeUtc(file, new DateTime(2026, 1, 2, 3, 4, 5, DateTimeKind.Utc));
            }
        }
        private static bool Recorded(Game g, string name) { return Installer.CheckInstalledHealth(g.Outfit(name), g.Costumes).Errors.Count == 0 && Whole(g.Folder(name)); }
        private static void CopiedFromLinux(Game g)
        {
            string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Require(Build(g) == 2, "two emptied"); Copied(g, g.Folder("Red"), true); foreach (PatchPak k in LoaderCostumePak.Generated(g.Root)) File.SetLastWriteTimeUtc(k.Path, new DateTime(2026, 1, 2, 3, 4, 5, DateTimeKind.Utc)); File.Move(mod, mod + ".away"); File.WriteAllText(Path.Combine(g.Library, "another.txt"), "x");
            Require(OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "taken for real textures: " + OutfitLinks.Emptied(g.Folder("Red")).Count); Require(Installer.CheckInstalledHealth(g.Outfit("Red"), g.Costumes).Errors.Count == 0, "the health check: the pak has them");
            OutfitLinks.FreeSpaceForTests = p => 1000; bool stays = false; try { LoaderCostumePak.Remove(g.Root); } catch (IOException) { stays = true; } OutfitLinks.FreeSpaceForTests = null; Require(stays && LoaderCostumePak.Generated(g.Root).Count > 0, "the pak went with the only copy");
            // Slotsloader leaves it out and names it; its own list may have been lost in the copy
            File.Delete(Path.Combine(g.Folder("Red"), OutfitLinks.EmptiedName)); File.WriteAllText(Path.Combine(g.Root, OutfitLinks.RestoreRelative), "{\"outfits\":[{\"source\":\"Juri/Red\",\"why\":\"x\"}]}"); File.Move(mod + ".away", mod);
            string said = OutfitLinks.Refresh(g.Costumes, ""); Require(Recorded(g, "Red") && OutfitLinks.Emptied(g.Folder("Red")).Count == 0, "not the recorded bytes: " + said);
        }

        // ---- Linux (30 Dec 2026): under Wine or Proton only, on the file system of the output folder
        private static void LinuxChecks(Action<string, Action<Game>> check)
        {
            check("Linux: this drive leaves the empty part of a file out, or Save space is refused and nothing changes", delegate(Game g)
            {
                bool? holes = OutfitLinksLinux.Holes(g.Root); Require(holes.HasValue, "the drive could not be tried"); Console.WriteLine("  this drive: " + (holes.Value ? "holes" : "no holes"));
                OutfitLinks.SetOn(false); Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red"));
                if (holes.Value) { Require(OutfitLinks.CouldSave(g.Costumes) > 2000000, "nothing to save"); return; }
                Require(OutfitLinks.CouldSave(g.Costumes) == 0, "space promised"); Refused(delegate { OutfitLinks.TurnOn(g.Costumes, ""); }, "exFAT", "turned on"); Require(!OutfitLinks.On() && !OutfitLinks.Has(g.Folder("Red")) && Same(was, Snapshot(g.Folder("Red"))), "changed");
            });
            check("Linux: an emptied texture is known by its own bytes when Slotsloader's list is lost, and is put back whole", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Require(Build(g) == 2, "two emptied");
                File.Delete(Path.Combine(g.Folder("Red"), OutfitLinks.EmptiedName)); Require(OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "not known: " + OutfitLinks.Emptied(g.Folder("Red")).Count);
                Require(OutfitLinks.MakeWhole(g.Folder("Red"), "") == 2700000 && Same(was, Snapshot(g.Folder("Red"))) && Whole(g.Folder("Red")), "not put back");
            });
            check("Linux: the space saved is what the drive holds less", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Build(g); OutfitLinks.State s = OutfitLinks.Measure(g.Costumes);
                if (OutfitLinksLinux.Holes(g.Root) == true) Require(s.Files == 2 && s.Saved > 2400000 && s.Saved < 2700000, "files " + s.Files + ", saved " + s.Saved);
            });
            check("Linux: free space is the game's drive's, not that of Z:\\ (the system's)", delegate(Game g)
            {
                long at = OutfitLinksLinux.FreeSpace(g.Folder("not there yet")), root = new DriveInfo("Z:\\").AvailableFreeSpace; Require(at > 0, "unknown"); Console.WriteLine("  game's drive " + at + ", Z:\\ " + root);
                string file = Path.Combine(g.Root, "fill"); File.WriteAllBytes(file, new byte[30000000]); long now = OutfitLinksLinux.FreeSpace(g.Root); File.Delete(file); Require(at - now > 20000000, "it does not follow the drive: " + (at - now));
            });
            check("Linux: a mod library that isn't mounted is no deleted mod: the textures stay emptied, and come back when the mod is really gone", delegate(Game g)
            {
                string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g);
                Directory.Move(g.Library, g.Library + "-out"); string said = OutfitLinks.Refresh(g.Costumes, ""); Require(said == null && OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "put back with the card out: " + said);
                Directory.CreateDirectory(g.Library); said = OutfitLinks.Refresh(g.Costumes, ""); Require(said == null && OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "put back beside an empty mount folder: " + said);
                Directory.Delete(g.Library); Directory.Move(g.Library + "-out", g.Library); File.WriteAllText(Path.Combine(g.Library, "another.txt"), "x"); File.Delete(mod);
                said = OutfitLinks.Refresh(g.Costumes, ""); Require(said != null && said.Contains("no longer in the library") && Same(was, Snapshot(g.Folder("Red"))), "deleted: " + said);
            });
            check("Linux: while outfits change, Slotsloader in SF6's own prefix is locked out; while it empties, the Manager waits", delegate(Game g)
            {
                string path = Path.Combine(g.Root, @"reframework\data\SF6_Costumes_Data\linux_outfits.lock"); Func<FileStream> open = () => new FileStream(path, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.ReadWrite | FileShare.Delete);
                var at = new NativeOverlapped();
                using (OutfitLinks.PaksLock.Take(g.Root)) using (OutfitLinks.PaksLock.Take(g.Root)) using (FileStream s = open()) Require(!LockFileEx(s.SafeFileHandle, 3, 0, 1, 0, ref at), "not locked");
                using (FileStream s = open())
                {
                    Require(LockFileEx(s.SafeFileHandle, 3, 0, 1, 0, ref at), "still locked"); bool had = false; var t = new Thread(delegate() { using (OutfitLinks.PaksLock.Take(g.Root)) had = true; });
                    t.Start(); Thread.Sleep(700); Require(!had, "did not wait"); s.Dispose(); t.Join(5000); Require(had, "waits for ever");
                }
            });
            check("Linux: a Slotsloader that reads emptied textures but empties none here: the box says it needs a newer one, and what is emptied stays", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Build(g);
                File.WriteAllText(Path.Combine(g.Root, OutfitLinks.LoaderDll), "loader " + OutfitLinks.LoaderMark + " only, as in 1.47.1.4"); Require(OutfitLinks.LoaderReads(g.Root) == true && OutfitLinks.LoaderEmpties(g.Root) == false, "told apart");
                Require(OutfitLinks.Refresh(g.Costumes, "") == null && OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "put back");
            });
            check("Linux: both lists lost: the textures are still known. Disabled, turned off or without the pak: whole first", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Installer.Install(Plan(Mod(g, "Blue Dress", 50)), g.Costumes, "Juri", "Blue", "", false);
                Dictionary<string, string> red = Snapshot(g.Folder("Red")), blue = Snapshot(g.Folder("Blue")); Action lose = delegate { foreach (string o in new[] { "Red", "Blue" }) if (Directory.Exists(g.Folder(o))) foreach (string l in new[] { OutfitLinks.EmptiedName, OutfitLinks.ListName }) File.Delete(Path.Combine(g.Folder(o), l)); };
                Require(Build(g) == 4, "four emptied"); lose(); Require(!OutfitLinks.Has(g.Folder("Red")), "a list is left");
                string off = Installer.SetEnabled(g.Outfit("Red"), g.Costumes, false); Require(Same(red, Snapshot(off)) && Whole(off), "disabled with emptied textures");
                foreach (string f in Directory.GetFiles(g.Library)) File.Delete(f);
                Require(LoaderCostumePak.Remove(g.Root).StartsWith("Removed") && Same(blue, Snapshot(g.Folder("Blue"))) && Whole(g.Folder("Blue")), "the pak went with the only copy");
            });
            check("Linux: other dates, or another code page in SF6's prefix: the pak still gives the textures back, by their SHA-256", delegate(Game g)
            {
                string a = Mod(g, "Red Dress", 1), b = Mod(g, "Blue Dress", 50); Installer.Install(Plan(a), g.Costumes, "Juri", "Red", "", false); Installer.Install(Plan(b), g.Costumes, "Juri", "Bl\u00fc", "", false);
                Dictionary<string, string> red = Snapshot(g.Folder("Red")), blue = Snapshot(g.Folder("Bl\u00fc")); Build(g); File.Delete(a); File.Delete(b);
                foreach (string f in OutfitLinks.Emptied(g.Folder("Red"))) File.SetLastWriteTimeUtc(Path.Combine(g.Folder("Red"), f.Replace('/', '\\')), new DateTime(2026, 1, 2, 3, 4, 5, DateTimeKind.Utc));
                string list = Path.Combine(g.Root, OutfitLinks.SourcesRelative); Encoding bytes = Encoding.GetEncoding(28591); string text = File.ReadAllText(list, bytes), own = bytes.GetString(Encoding.Default.GetBytes("bl\u00fc")); Require(text.Contains(own), "the fixture's list"); File.WriteAllText(list, text.Replace(own, "bl\u0081\u0040"), bytes);
                Require(LoaderCostumePak.Remove(g.Root).StartsWith("Removed"), "not removed"); Require(Whole(g.Folder("Red")) && OutfitLinks.Emptied(g.Folder("Red")).Count == 0, "other dates");
                Require(Installer.CheckInstalledHealth(g.Outfit("Red"), g.Costumes).Errors.Count == 0 && Installer.CheckInstalledHealth(g.Outfit("Bl\u00fc"), g.Costumes).Errors.Count == 0, "not the recorded bytes"); Require(Same(blue, Snapshot(g.Folder("Bl\u00fc"))), "another code page");
            });
            check("Linux: a build cut short after it wrote its list: the files in it are still whole, and are nothing to put back", delegate(Game g)
            {
                string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red"));
                File.WriteAllText(Path.Combine(g.Folder("Red"), OutfitLinks.EmptiedName), String.Concat(new[] { Albd, Nrrc }.Select(f => f.Replace('/', '\\').ToLowerInvariant() + "\n"))); File.Delete(mod);
                Require(OutfitLinks.Emptied(g.Folder("Red")).Count == 0 && OutfitLinks.MakeWhole(g.Folder("Red")) == 0 && !File.Exists(Path.Combine(g.Folder("Red"), OutfitLinks.EmptiedName)) && Same(was, Snapshot(g.Folder("Red"))), "called emptied");
            });
            check("Linux: the user's own texture in an emptied one's place stays, also one that ends in zeros; a list that can't be written stops what needs whole files", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Require(Build(g) == 2, "two emptied"); string own = Path.Combine(g.Folder("Red"), Nrrc.Replace('/', '\\'));
                var black = new byte[new FileInfo(own).Length]; for (int i = 0; i < 100000; i++) black[i] = 7; File.Delete(own); File.WriteAllBytes(own, black); string sha = ReplaceEngine.Sha(own);
                Require(OutfitLinks.Emptied(g.Folder("Red")).Single() == Albd, "called emptied"); OutfitLinks.MakeWhole(g.Folder("Red"), ""); Require(ReplaceEngine.Sha(own) == sha, "written over");
                Installer.Install(Plan(Mod(g, "Blue Dress", 50)), g.Costumes, "Juri", "Blue", "", false); Require(Build(g) > 0, "emptied again"); File.Delete(Path.Combine(g.Folder("Blue"), OutfitLinks.ListName)); File.Delete(Path.Combine(g.Folder("Blue"), OutfitLinks.EmptiedName)); Directory.CreateDirectory(Path.Combine(g.Folder("Blue"), OutfitLinks.EmptiedName));
                bool kept = false; try { LoaderCostumePak.Remove(g.Root); } catch (IOException) { kept = true; } Require(kept && LoaderCostumePak.Generated(g.Root).Count > 0, "the pak went"); bool stays = false; try { Installer.SetEnabled(g.Outfit("Blue"), g.Costumes, false); } catch (IOException) { stays = true; } Require(stays && Directory.Exists(g.Folder("Blue")), "moved away emptied");
            });
            check("Linux: emptied by Windows, then copied here with other dates: never taken for real textures", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Require(Build(g) == 2, "two emptied"); Copied(g, g.Folder("Red"), false);
                Require(OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "taken for real textures"); Require(OutfitLinks.MakeWhole(g.Folder("Red"), "") == 2700000 && Recorded(g, "Red"), "not the recorded bytes");
            });
            check("Linux: the user's own black texture, as big as the emptied one it took the place of, is not written over", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Require(Build(g) == 2, "two emptied"); string own = Path.Combine(g.Folder("Red"), Nrrc.Replace('/', '\\'));
                var black = new byte[new FileInfo(own).Length]; for (int i = 0; i < 200; i++) black[i] = 9; File.Delete(own); File.WriteAllBytes(own, black); string sha = ReplaceEngine.Sha(own);
                Require(OutfitLinks.MakeWhole(g.Folder("Red"), "") > 0 && ReplaceEngine.Sha(own) == sha, "written over"); Require(!File.Exists(Path.Combine(g.Folder("Red"), OutfitLinks.EmptiedName)), "still in Slotsloader's list");
            });
            check("Linux: turned off while SF6 starts again and again: Slotsloader never gets in between the textures being back and their list being gone", delegate(Game g)
            {
                foreach (string o in new[] { "Red", "Blue", "Green" }) Installer.Install(Plan(Mod(g, o + " Dress", o.Length)), g.Costumes, "Juri", o, "", false); Require(Build(g) == 6, "six emptied");
                string path = Path.Combine(g.Root, @"reframework\data\SF6_Costumes_Data\linux_outfits.lock"); bool done = false; int got = 0; string bad = null;
                var t = new Thread(delegate()
                {
                    while (!Volatile.Read(ref done))
                    {
                        var at = new NativeOverlapped();
                        using (var s = new FileStream(path, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.ReadWrite | FileShare.Delete))
                            if (LockFileEx(s.SafeFileHandle, 3, 0, 1, 0, ref at)) { got++; foreach (string o in new[] { "Red", "Blue", "Green" }) if (!File.Exists(Path.Combine(g.Folder(o), OutfitLinks.EmptiedName)) && OutfitLinks.Has(g.Folder(o))) bad = o; }
                    }
                });
                t.Start(); try { Thread.Sleep(50); OutfitLinks.TurnOff(g.Costumes, ""); Thread.Sleep(50); } finally { Volatile.Write(ref done, true); t.Join(); }
                Require(got > 0, "the lock was never free"); Require(bad == null, bad + " could be emptied again"); Require(new[] { "Red", "Blue", "Green" }.All(o => Recorded(g, o) && !OutfitLinks.Has(g.Folder(o))), "not whole");
            });
            check("Linux: the card with the library is out and the pak is gone: said so, and no older Slotsloader is let in; a library taken out of Settings is no card", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g); string pak = LoaderCostumePak.Generated(g.Root).Single().Path; File.Move(pak, pak + ".away"); Directory.Move(g.Library, g.Library + "-out");
                Refused(delegate { OutfitLinks.MakeWhole(g.Folder("Red"), ""); }, "Connect its drive", "put back"); string dll = Path.Combine(g.Root, "older.dll"); File.WriteAllText(dll, "an older loader"); Refused(delegate { OutfitLinks.BeforeLoaderGoesIn(g.Root, dll); }, "Connect its drive", "let in over emptied textures");
                Directory.Move(g.Library + "-out", g.Library); OutfitLinks.BeforeLoaderGoesIn(g.Root, dll); Require(Same(was, Snapshot(g.Folder("Red"))) && Whole(g.Folder("Red")), "not put back with the card in");
                File.Move(pak + ".away", pak); OutfitLinks.TurnOn(g.Costumes, ""); Require(Build(g) == 2, "emptied again"); Directory.Move(g.Library, g.Library + "-out"); Require(OutfitLinks.Refresh(g.Costumes, "") == null, "the card is out");
                OutfitLinks.LibrariesForTests = new List<string> { g.Root }; string said = OutfitLinks.Refresh(g.Costumes, ""); Require(said != null && said.Contains("no longer in the library") && Recorded(g, "Red"), "taken out of Settings: " + said);
            });
            check("Linux: an outfit Windows linked in a game folder both use stays as it is: its mod is no deleted one", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Build(g); string record = Path.Combine(g.Folder("Red"), ".slots-installer.json"), text = File.ReadAllText(record), own = Json.Read<Dictionary<string, object>>(record)["SourcePath"].ToString();
                string changed = text.Replace(own.Replace("\\", "\\\\"), "D:\\\\Mods\\\\Red Dress.zip"); Require(changed != text, "the record's path"); File.WriteAllText(record, changed);
                Require(OutfitLinks.Refresh(g.Costumes, "") == null && OutfitLinks.Emptied(g.Folder("Red")).Count == 2 && OutfitLinks.Has(g.Folder("Red")), "put back");
            });
            check("Linux: a texture another program holds keeps nobody from looking after the other outfits", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Blue Dress", 50)), g.Costumes, "Juri", "Blue", "", false); string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Build(g); OutfitLinks.MakeWhole(g.Folder("Blue"), ""); File.Delete(mod);
                using (new FileStream(Path.Combine(g.Folder("Blue"), Albd.Replace('/', '\\')), FileMode.Open, FileAccess.Read, FileShare.None)) { string said = OutfitLinks.Refresh(g.Costumes, ""); Require(said != null && said.Contains("no longer in the library") && Whole(g.Folder("Red")), "Red was left: " + said); }
            });
            check("Linux: a Slotsloader that goes by the lists alone is let in only over whole textures; a Data folder from Windows where nobody chose is not on", delegate(Game g)
            {
                Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g); File.Delete(Path.Combine(g.Folder("Red"), OutfitLinks.EmptiedName));
                string dll = Path.Combine(g.Library, "older.dll"); File.WriteAllText(dll, OutfitLinks.LoaderMark); Require(OutfitLinks.AnyEmptied(g.Root), "not seen"); OutfitLinks.BeforeLoaderGoesIn(g.Root, dll); Require(Same(was, Snapshot(g.Folder("Red"))) && !OutfitLinks.AnyEmptied(g.Root), "let in over emptied textures");
                string data = Path.Combine(g.Library, "data"); Directory.CreateDirectory(data); File.WriteAllText(Path.Combine(data, "linked-outfits.json"), "{\"On\":true,\"New\":true}"); Require(File.ReadAllText(Path.Combine(data, "linked-outfits.json")).Length > 0 && !OutfitLinks.On(data), "on without a choice"); OutfitLinks.Settle(g.Root, data); Require(!OutfitLinks.On(data), "settled to on");
            });
        }

        private static void Listed(Game g)
        {
            string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false);
            OutfitLinks.LinkedList list = OutfitLinks.ReadList(g.Folder("Red"));
            Require(list != null && new HashSet<string>(list.Files.Keys, StringComparer.OrdinalIgnoreCase).SetEquals(new[] { Albd, Nrrc }) && list.Stamp == MainForm.SourceStamp(mod), "the list: " + (list == null ? "none" : String.Join(", ", list.Files.Keys)));
            Require(list.Files.Values.All(f => f.Crc.HasValue && f.Sha == ReplaceEngine.Sha(Path.Combine(g.Folder("Red"), f.Path.Replace('/', '\\'))).ToLowerInvariant() && f.Time == File.GetLastWriteTimeUtc(Path.Combine(g.Folder("Red"), f.Path.Replace('/', '\\'))).ToFileTimeUtc()), "the list's sizes, dates or checksums");
            OutfitLinks.SetOn(false); Installer.Install(Plan(mod), g.Costumes, "Juri", "Off", "", false);
            Require(!OutfitLinks.Has(g.Folder("Off")), "a list with the setting off");
        }
        private static void Health(Game g)
        {
            string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false);
            Func<OutfitPatchReport> look = () => Installer.CheckInstalledHealth(g.Outfit("Red"), g.Costumes);
            string before = String.Join("|", look().Errors); Require(before == "", "before: " + before);
            Require(Build(g) == 2, "two textures emptied"); OutfitPatchReport h = look();
            Require(h.Errors.Count == 0 && h.Integrity.Contains("4 of 4") && h.Integrity.Contains("2 big textures"), "emptied: " + h.Integrity + " " + String.Join("|", h.Errors));
            File.Delete(mod); Require(look().Errors.Count == 0, "the pak still has them");
            File.Delete(Path.Combine(g.Root, "re_chunk_000.pak.patch_001.pak")); Require(look().Errors.Count == 2, "neither has them: " + String.Join("|", look().Errors));
        }
        private static void Disabled(Game g)
        {
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g);
            Require(!Same(was, Snapshot(g.Folder("Red"))), "nothing was emptied");
            string off = Installer.SetEnabled(g.Outfit("Red"), g.Costumes, false); Require(Whole(off) && Same(was, Snapshot(off)), "disabled with emptied textures");
            string on = Installer.SetEnabled(g.Outfit("Red"), g.Costumes, true); Require(Same(was, Snapshot(on)) && OutfitLinks.ReadList(on) != null && OutfitLinks.Refresh(g.Costumes, "") == null && Same(was, Snapshot(on)), "enabled again");
            Require(Build(g) == 2, "emptied again after the next build");
        }
        private static void Added(Game g)
        {
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g);
            string other = Path.Combine(g.Library, "Hat.zip"); const string hat = M + "esf016_001_01_hat_albd.tex.241101895";
            using (ZipArchive zip = ZipFile.Open(other, ZipArchiveMode.Create)) using (Stream s = zip.CreateEntry(hat).Open()) { byte[] b = Bytes("TEX", 1200000, 77); s.Write(b, 0, b.Length); }
            ModPackage p = PackageReader.Load(other, ""); Installer.AddToOutfit(g.Outfit("Red"), g.Costumes, Installer.SelectionFiles(p, p.Components.Where(c => !c.IsDummy).Select(c => c.Id)), "");
            Dictionary<string, string> now = Snapshot(g.Folder("Red")); Require(now.Count == was.Count + 1 && was.All(k => k.Key == "modinfo.ini" || now[k.Key] == k.Value) && Whole(g.Folder("Red")) && !OutfitLinks.Has(g.Folder("Red")), "the outfit with the hat");
            Require(OutfitLinks.TurnOn(g.Costumes, "").StartsWith("0 outfits") && !OutfitLinks.Has(g.Folder("Red")), "an outfit with parts was linked");
        }
        private static void Presets(Game g)
        {
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g);
            OutfitSetInfo set = OutfitSetStore.CreateCopyPreset(g.Costumes, "Copy", PresetScope.ExtraOutfits, null);
            string copy = Directory.EnumerateDirectories(Path.Combine(set.Folder, "payload")).Single(); Require(Same(was, Snapshot(copy)) && Whole(copy) && !OutfitLinks.Has(copy), "the saved copy");
            Build(g); OutfitSetRestoreResult r = OutfitSetStore.Restore(g.Costumes, set); Require(r.Skipped == 1 && r.Restored == 0, "the same outfit, emptied, was not seen as the same");
            Build(g); OutfitSetStore.UninstallOutfits(g.Costumes, new[] { g.Outfit("Red") }, new CheckRecycleBin()); Require(!Directory.Exists(g.Folder("Red")), "uninstalled");
            r = OutfitSetStore.Restore(g.Costumes, set); Require(r.Restored == 1 && Same(was, Snapshot(g.Folder("Red"))) && !OutfitLinks.Has(g.Folder("Red")), "restored");
            Require(OutfitLinks.TurnOn(g.Costumes, "").StartsWith("1 outfit linked") && Build(g) == 2, "linked again when it is turned on");
        }
        private static void Menu(Game g)
        {
            string mod = Mod(g, "Skirts", 5, "Skirt A", "Skirt B"); Installer.Install(Plan(mod, "Skirt A", "Skirt B"), g.Costumes, "Juri", "Skirts", "", false);
            InstalledOutfit o = g.Outfit("Skirts"); Require(o.MenuIds != null && o.MenuIds.Count == 2, "the fixture gives no menu");
            string worn = ReplaceEngine.Sha(Path.Combine(o.Folder, Skirt.Replace('/', '\\')));
            Require(OutfitLinks.ReadList(o.Folder).Files.Count == 3 && Build(g) == 3, "three big textures"); Require(ManagerParts.Apply(g.Root, true), "no parts list");
            List<string> copies = Directory.EnumerateFiles(ManagerInstalls.Folder(g.Root), Path.GetFileName(Skirt), SearchOption.AllDirectories).ToList();
            Require(copies.Count == 2 && copies.All(c => (File.GetAttributes(c) & FileAttributes.SparseFile) == 0) && copies.Any(c => ReplaceEngine.Sha(c) == worn), "the options' copies: " + copies.Count);
            Require(OutfitLinks.Emptied(o.Folder).Count == 2, "only the copied one was put back");
        }
        private static void Deleted(Game g)
        {
            string a = Mod(g, "Red Dress", 1), b = Mod(g, "Blue Dress", 50); Installer.Install(Plan(a), g.Costumes, "Juri", "Red", "", false); Installer.Install(Plan(b), g.Costumes, "Juri", "Blue", "", false);
            Dictionary<string, string> red = Snapshot(g.Folder("Red")), blue = Snapshot(g.Folder("Blue")); Build(g);
            OutfitLinks.BeforeSourceGoes(new[] { a }, g.Costumes, ""); Require(Same(red, Snapshot(g.Folder("Red"))) && !OutfitLinks.Has(g.Folder("Red")), "its outfit is not whole");
            Require(OutfitLinks.Emptied(g.Folder("Blue")).Count == 2 && !Same(blue, Snapshot(g.Folder("Blue"))), "the other mod's outfit was touched");
            OutfitLinks.FreeSpaceForTests = f => 1000; Refused(delegate { OutfitLinks.BeforeSourceGoes(new[] { b }, g.Costumes, ""); }, "It stays in the library", "deleted without room for its files"); Require(OutfitLinks.Has(g.Folder("Blue")), "the refused one lost its list");
        }
        private static void PakRemoved(Game g)
        {
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g);
            Require(LoaderCostumePak.Remove(g.Root).StartsWith("Removed") && LoaderCostumePak.Generated(g.Root).Count == 0 && Same(was, Snapshot(g.Folder("Red"))), "the outfit after the pak went");
            Build(g); OutfitLinks.FreeSpaceForTests = f => 1000; LoaderCostumePak.Remove(g.Root); Require(OutfitLinks.Emptied(g.Folder("Red")).Count == 2 && LoaderCostumePak.Generated(g.Root).Count == 0, "a full drive kept the pak");
            OutfitLinks.FreeSpaceForTests = null; Require(OutfitLinks.Refresh(g.Costumes, "") == null && Same(was, Snapshot(g.Folder("Red"))), "the library did not give them back");
        }
        private static void Lost(Game g)
        {
            string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g);
            if (LinuxPlatform.IsLinux) File.WriteAllText(Path.Combine(g.Library, "another mod.txt"), "x"); // an empty library counts as one that isn't mounted there
            // the pak keeps one of the two; the archive is gone
            string list = Path.Combine(g.Root, OutfitLinks.SourcesRelative); File.WriteAllLines(list, File.ReadAllLines(list, Encoding.Default).Where(l => !l.Contains("body_nrrc")).ToArray(), Encoding.Default); File.Delete(mod);
            Refused(delegate { OutfitLinks.MakeWhole(g.Folder("Red"), ""); }, "1 texture of Red can't be put back", "a lost texture");
            Dictionary<string, string> now = Snapshot(g.Folder("Red")); Require(now.Where(k => !k.Key.EndsWith("body_nrrc.tex.241101895")).All(k => was[k.Key] == k.Value) && OutfitLinks.Emptied(g.Folder("Red")).Single() == Nrrc, "the rest");
            string said = OutfitLinks.Refresh(g.Costumes, ""); Require(said != null && said.Contains("Red") && OutfitLinks.Refresh(g.Costumes, "") == null, "said once: " + said);
            Refused(delegate { Installer.SetEnabled(g.Outfit("Red"), g.Costumes, false); }, "can't be put back", "disabled with a lost texture");
            var bin = new CheckRecycleBin(); OutfitSetStore.UninstallOutfits(g.Costumes, new[] { g.Outfit("Red") }, bin); Require(!Directory.Exists(g.Folder("Red")), "it can't be uninstalled");
        }
        private static void Space(Game g)
        {
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Build(g); Dictionary<string, string> was = Snapshot(g.Folder("Red"));
            OutfitLinks.FreeSpaceForTests = f => 3000000; Refused(delegate { OutfitLinks.TurnOff(g.Costumes, ""); }, "Not enough free space", "turned off without room"); Require(OutfitLinks.On() && Same(was, Snapshot(g.Folder("Red"))) && OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "something changed");
        }
        private static void Offer(Game g, string pictures)
        {
            if (!OutfitLinks.Suggested)
            {   // Linux: no card, whatever could be saved
                OutfitLinks.SetOn(false); File.Delete(Path.Combine(OutfitLinks.DataDirForTests, OutfitLinks.FileName)); long was = MainForm.SpaceOfferMin; MainForm.SpaceOfferMin = 1;
                try
                {
                    Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false);
                    using (var form = new MainForm(new AppConfig { GameRoot = g.Root, Libraries = new List<string>(), SevenZipPath = "" }) { ShowInTaskbar = false, StartPosition = FormStartPosition.Manual, Location = new System.Drawing.Point(-32000, -32000) })
                    { form.Show(); form.ShowUpdateToasts(); var t = Stopwatch.StartNew(); while (t.ElapsedMilliseconds < 1500) { Application.DoEvents(); Thread.Sleep(15); } Require(form.UpdateToast(MainForm.SpaceToast) == null && !OutfitLinks.Chosen(), "offered on Linux"); form.Close(); }
                }
                finally { MainForm.SpaceOfferMin = was; }
                return;
            }
            const BindingFlags Any = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public; string setting = Path.Combine(OutfitLinks.DataDirForTests ?? AppConfig.DataDir, OutfitLinks.FileName); long min = MainForm.SpaceOfferMin;
            OutfitLinks.SetOn(false); Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Require(!OutfitLinks.Has(g.Folder("Red")), "linked already"); long size = OutfitLinks.CouldSave(g.Costumes);
            Require(size > 2 * 1024 * 1024 && size == Directory.EnumerateFiles(g.Folder("Red"), "*.tex.*", SearchOption.AllDirectories).Select(f => new FileInfo(f).Length).Where(n => n >= OutfitLinks.MinSize).Sum(), "what it could save: " + size);
            Func<Action<MainForm, Action>, bool> window = delegate(Action<MainForm, Action> steps)
            {
                using (var form = new MainForm(new AppConfig { GameRoot = g.Root, Libraries = new List<string>(), SevenZipPath = "" }) { ShowInTaskbar = false, StartPosition = FormStartPosition.Manual, Location = new System.Drawing.Point(-32000, -32000) })
                {
                    form.Show(); form.ClientSize = new System.Drawing.Size(DpiMetrics.Px(form, 1232), DpiMetrics.Px(form, 720)); Func<string, bool> flag = n => (bool)typeof(MainForm).GetField(n, Any).GetValue(form);
                    Action settle = delegate { var t = Stopwatch.StartNew(); do { Application.DoEvents(); Thread.Sleep(15); } while ((flag("busy") || flag("measuringSpace") || t.ElapsedMilliseconds < 200) && t.ElapsedMilliseconds < 20000); };
                    settle(); form.ShowUpdateToasts(); settle(); steps(form, settle); bool shown = form.UpdateToast(MainForm.SpaceToast) != null; form.Close(); return shown;
                }
            };
            Action<MainForm, Action> nothing = delegate { };
            try
            {
                // Not offered, and the one time is kept: chosen before, an older Slotsloader or none, too little to save
                MainForm.SpaceOfferMin = 1; Loader(g, true); Require(!window(nothing), "offered to someone who turned it off");
                File.Delete(setting); Loader(g, false); Require(!window(nothing) && !File.Exists(setting), "an older Slotsloader"); File.Delete(Path.Combine(g.Root, OutfitLinks.LoaderDll)); Require(!window(nothing) && !File.Exists(setting), "no Slotsloader");
                Loader(g, true); MainForm.SpaceOfferMin = size + 1; Require(!window(nothing) && !File.Exists(setting), "too little to save"); MainForm.SpaceOfferMin = size;
                // Offered; not again, whatever was done with it
                Require(window(delegate(MainForm form, Action settle)
                {
                    Panel card = form.UpdateToast(MainForm.SpaceToast); Require(card != null, "not offered"); Require(((Label)card.Controls["toastTitle"]).Text == "Save space on your game drive" && ((Label)card.Controls["toastText"]).Text == "Frees up to " + Utilities.FriendlyBytes(size) + " the next time SF6 starts", "the card: " + ((Label)card.Controls["toastText"]).Text);
                    UpdateNewsView text = card.Controls.OfType<UpdateNewsView>().Single(); Require(!text.Cut && text.Shown == 3 && card.Controls.Cast<Control>().All(c => card.ClientRectangle.Contains(c.Bounds)) && UiAudit.ToolTipFindings(form).Count == 0, "laid out: " + text.Shown + " lines, card " + card.Size);
                    if (TestTier.Render) using (var b = new System.Drawing.Bitmap(card.Width, card.Height)) { card.DrawToBitmap(b, new System.Drawing.Rectangle(System.Drawing.Point.Empty, b.Size)); b.Save(Path.Combine(pictures, "space-offer.png")); }
                    form.ShowUpdateToasts(); settle(); Require(form.UpdateToast(MainForm.SpaceToast) == card && ((Panel)card.Parent).Controls.Count == 1, "a second card");
                }) && File.Exists(setting) && !OutfitLinks.On() && !OutfitLinks.Has(g.Folder("Red")), "shown, and nothing changed by it");
                Require(!window(nothing), "offered again at the next start");
                // ✕; Learn more; the button; the box in Settings while the card stands
                Func<MainForm, int, FlatButton> button = (form, i) => form.UpdateToast(MainForm.SpaceToast).Controls.OfType<FlowLayoutPanel>().Single().Controls.OfType<FlatButton>().Concat(form.UpdateToast(MainForm.SpaceToast).Controls.OfType<FlatButton>()).ToList()[i];
                File.Delete(setting); Require(!window(delegate(MainForm form, Action settle) { button(form, 2).PerformClick(); settle(); }) && !OutfitLinks.On() && !OutfitLinks.Has(g.Folder("Red")), "✕"); Require(!window(nothing), "offered again after ✕");
                HelpBlock part; Require(MainForm.SpaceHelp(out part) != null && part.Kind == HelpBlockKind.Heading, "Learn more leads to no Help part");
                File.Delete(setting); Require(window(delegate(MainForm form, Action settle) { button(form, 1).PerformClick(); settle(); }), "Learn more closed the card");
                File.Delete(setting); Require(!window(delegate(MainForm form, Action settle) { button(form, 0).PerformClick(); settle(); string said = ((Label)typeof(MainForm).GetField("statusText", Any).GetValue(form)).Text; Require(said.StartsWith("1 outfit linked to the library."), "said: " + said); }) && OutfitLinks.On() && OutfitLinks.ReadList(g.Folder("Red")) != null, "Save space did not do it");
                Require(OutfitLinks.CouldSave(g.Costumes) == 0, "an outfit that is linked counts again"); OutfitLinks.TurnOff(g.Costumes, ""); File.Delete(setting);
                Require(!window(delegate(MainForm form, Action settle) { Require(form.UpdateToast(MainForm.SpaceToast) != null, "not offered"); typeof(MainForm).GetMethod("SetLinkedOutfits", Any).Invoke(form, new object[] { true, typeof(MainForm).GetField("settingsPage", Any).GetValue(form) }); settle(); }) && OutfitLinks.On(), "the card stayed after the box was ticked");
            }
            finally { MainForm.SpaceOfferMin = min; }
        }
        private static void WrongBytes(Game g)
        {
            string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g);
            string pak = Path.Combine(g.Root, "re_chunk_000.pak.patch_001.pak"); DateTime time = File.GetLastWriteTimeUtc(pak);
            using (var s = new FileStream(pak, FileMode.Open, FileAccess.ReadWrite)) { s.Position = 200000; s.Write(new byte[64], 0, 64); s.Position = 1700000; s.Write(new byte[64], 0, 64); }
            File.SetLastWriteTimeUtc(pak, time); OutfitLinks.MakeWhole(g.Folder("Red"), ""); Require(Same(was, Snapshot(g.Folder("Red"))), "damaged pak bytes reached the outfit (the library has the right ones)");
        }
        private static void Settings(Game g)
        {
            const BindingFlags Any = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
            OutfitLinks.SetOn(false); Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false);
            using (var form = new MainForm(new AppConfig { GameRoot = g.Root, Libraries = new List<string>(), SevenZipPath = "" }) { ShowInTaskbar = false, StartPosition = FormStartPosition.Manual, Location = new System.Drawing.Point(-32000, -32000) })
            {
                form.Show(); Func<bool> busy = () => (bool)typeof(MainForm).GetField("busy", Any).GetValue(form);
                Action settle = delegate { var t = Stopwatch.StartNew(); do { Application.DoEvents(); Thread.Sleep(15); } while ((busy() || t.ElapsedMilliseconds < 300) && t.ElapsedMilliseconds < 20000); };
                settle(); typeof(MainForm).GetMethod("ShowPage", Any).Invoke(form, new object[] { typeof(MainForm).GetField("settingsPage", Any).GetValue(form) });
                ((FlatButton)typeof(MainForm).GetField("settingsLoaderTab", Any).GetValue(form)).PerformClick(); settle();
                var box = (CheckBox)typeof(MainForm).GetField("settingsKeepOnce", Any).GetValue(form);
                Require(box.Visible && !box.Checked && box.AutoCheck && box.Width >= box.PreferredSize.Width, "the box before: " + box.Visible + box.Checked + box.AutoCheck);
                box.Checked = true; settle(); Require(OutfitLinks.On() && box.Checked && OutfitLinks.ReadList(g.Folder("Red")) != null, "ticked");
                Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g); OutfitLinks.FreeSpaceForTests = f => 3000000; box.Checked = false; settle(); OutfitLinks.FreeSpaceForTests = null; Require(OutfitLinks.On() && box.Checked, "refused, but the box shows it off"); box.Checked = false; settle(); Require(!OutfitLinks.On() && !box.Checked && !OutfitLinks.Has(g.Folder("Red")) && Same(was, Snapshot(g.Folder("Red"))), "unticked");
                Loader(g, false); ((FlatButton)typeof(MainForm).GetField("settingsLoaderTab", Any).GetValue(form)).PerformClick(); settle(); Require(!box.AutoCheck && box.ForeColor == Palette.Muted, "an older Slotsloader: still offered");
                // 26 Dec 2026: and says why, ticked (a new Manager) or not; nothing to say with a Slotsloader that can do it
                var why = (Control)typeof(MainForm).GetField("settingsGameNote", Any).GetValue(form); Action again = delegate { ((FlatButton)typeof(MainForm).GetField("settingsLoaderTab", Any).GetValue(form)).PerformClick(); settle(); };
                Require(why.Text == "Save space needs a newer Slotsloader than yours." && why.PointToScreen(System.Drawing.Point.Empty).Y >= box.PointToScreen(new System.Drawing.Point(0, box.Height)).Y, "no reason given: " + why.Visible + " " + why.Text);
                OutfitLinks.SetOn(true); again(); Require(box.Checked && box.AutoCheck && why.Text.StartsWith("Save space") && why.ForeColor == Palette.Accent, "ticked beside an older Slotsloader without a word");
                Loader(g, true); again(); Require(box.Checked && !why.Text.StartsWith("Save space") && why.ForeColor == Palette.Muted, "a word too many: " + why.Text);
                File.Delete(Path.Combine(g.Root, OutfitLinks.LoaderDll)); again(); Require(why.Text == "Save space needs Slotsloader, which isn't installed.", "none installed: " + why.Text);
                form.Close();
            }
        }
        // ---- found by the review of 25 Dec 2026
        private static int Zeros(string folder) { return Directory.EnumerateFiles(folder, "*.tex.*", SearchOption.AllDirectories).Count(f => { byte[] b = File.ReadAllBytes(f); return b.Length > 1048576 && b.Skip(65536).Skip(64).Take(4096).All(x => x == 0) && b[b.Length - 1] == 0; }); }
        private static string Said(Action action) { try { action(); return null; } catch (IOException ex) { return ex.Message; } }
        private static void Vanilla(Game g)
        {
            string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g);
            PakWriter.WriteFixture(Path.Combine(g.Root, "re_chunk_000.pak"), new List<KeyValuePair<string, byte[]>> { new KeyValuePair<string, byte[]>("natives/x", new byte[] { 1, 2, 3 }) }, 0, 0);
            File.WriteAllText(Path.Combine(g.Root, "StreetFighter6.exe"), "x"); File.Delete(mod);
            var engine = new ReplaceEngine(g.Root, g.Data, new ReplaceSettings());
            OutfitLinks.FreeSpaceForTests = f => 1000; Refused(delegate { engine.RestoreVanilla(); }, "only copy", "restored to vanilla without room for textures only the pak has"); Require(LoaderCostumePak.Generated(g.Root).Count == 1 && OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "the pak is gone");
            OutfitLinks.FreeSpaceForTests = null; engine.RestoreVanilla(); Require(LoaderCostumePak.Generated(g.Root).Count == 0 && Whole(g.Folder("Red")) && Same(was, Snapshot(g.Folder("Red"))), "the outfit after the pak went");
        }
        private static void OnlyCopy(Game g)
        {
            string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g); byte[] archive = File.ReadAllBytes(mod); DateTime time = File.GetLastWriteTimeUtc(mod);
            OutfitLinks.FreeSpaceForTests = f => 1000; File.Delete(mod); Refused(delegate { LoaderCostumePak.Remove(g.Root); }, "only copy of the big textures of Red", "removed the only copy (its mod is gone)");
            File.WriteAllBytes(mod, archive); Refused(delegate { LoaderCostumePak.Remove(g.Root); }, "only copy", "removed the only copy (its mod is another file now)");
            // (the outfit's own record and its list damaged: nothing says what the pak has of it)
            string own = Path.Combine(g.Folder("Red"), ".slots-installer.json"), linked = Path.Combine(g.Folder("Red"), OutfitLinks.ListName); File.Move(own, own + ".x"); File.Move(linked, linked + ".x"); OutfitLinks.FreeSpaceForTests = null; Refused(delegate { LoaderCostumePak.Remove(g.Root); }, "only copy", "removed a pak with textures of an outfit without a record"); File.Move(own + ".x", own); File.Move(linked + ".x", linked);
            // (a list that names no pak: nothing says where the textures are in it)
            string list = Path.Combine(g.Root, OutfitLinks.SourcesRelative); File.Move(list, list + ".x"); OutfitLinks.FreeSpaceForTests = null; File.Delete(mod); Refused(delegate { LoaderCostumePak.Remove(g.Root); }, "only copy", "removed a pak no list describes"); File.Move(list + ".x", list);
            Require(LoaderCostumePak.Generated(g.Root).Count == 1, "the pak is gone"); File.WriteAllBytes(mod, archive); File.SetLastWriteTimeUtc(mod, time);
            OutfitLinks.FreeSpaceForTests = f => 1000; LoaderCostumePak.Remove(g.Root); Require(LoaderCostumePak.Generated(g.Root).Count == 0, "the mod is as it was: the pak may go"); OutfitLinks.FreeSpaceForTests = null; OutfitLinks.Refresh(g.Costumes, ""); Require(Same(was, Snapshot(g.Folder("Red"))), "from the library");
        }
        private static void OffCancelled(Game g)
        {
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Installer.Install(Plan(Mod(g, "Blue Dress", 50)), g.Costumes, "Juri", "Blue", "", false); Dictionary<string, string> red = Snapshot(g.Folder("Red")), blue = Snapshot(g.Folder("Blue")); Build(g);
            var cancel = new CancellationTokenSource(); int before = OutfitLinks.Restores; bool cancelled = false;
            using (OperationContext.Begin(cancel.Token, delegate(OperationProgress p) { if (OutfitLinks.Restores >= before + 2) cancel.Cancel(); }))
                try { OutfitLinks.TurnOff(g.Costumes, ""); } catch (OperationCanceledException) { cancelled = true; }
            Require(cancelled && OutfitLinks.On() && OutfitLinks.ReadList(g.Folder("Red")) != null && OutfitLinks.ReadList(g.Folder("Blue")) != null, "after the cancel it is still on, with both lists");
            OutfitLinks.SetOn(false); OutfitLinks.Refresh(g.Costumes, "");   // as after a crash between the setting and the lists
            Require(!OutfitLinks.Has(g.Folder("Red")) && !OutfitLinks.Has(g.Folder("Blue")) && Same(red, Snapshot(g.Folder("Red"))) && Same(blue, Snapshot(g.Folder("Blue"))), "off and not finished: the refresh finishes it");
            using (OperationContext.Begin(new CancellationToken(true), null)) try { OutfitLinks.TurnOn(g.Costumes, ""); } catch (OperationCanceledException) { } Require(!OutfitLinks.On() && !OutfitLinks.Has(g.Folder("Red")), "turning on, cancelled");
        }
        private static void Bin(Game g)
        {
            string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g); File.Delete(mod);
            OutfitLinks.FreeSpaceForTests = f => 1000; var bin = new KeepBin { To = Path.Combine(g.Library, "bin") }; Refused(delegate { OutfitSetStore.UninstallOutfits(g.Costumes, new[] { g.Outfit("Red") }, bin); }, "Not enough free space", "textures of zeros went to the Recycle Bin, while the pak still had them"); Require(Directory.Exists(g.Folder("Red")), "uninstalled");
            OutfitLinks.FreeSpaceForTests = null; OutfitSetStore.UninstallOutfits(g.Costumes, new[] { g.Outfit("Red") }, bin); Require(Same(was, Snapshot(bin.To)), "the Recycle Bin has other bytes");
        }
        private sealed class KeepBin : IRecycleBin
        {
            internal string To; public string Unavailable(string path, bool folder, long bytes) { return null; }
            public void Recycle(string path, bool folder) { Directory.Move(path, To); } public void DeletePermanently(string path, bool folder) { throw new InvalidOperationException(); }
        }
        private static void OlderFullDrive(Game g)
        {
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Build(g);
            Loader(g, false); OutfitLinks.FreeSpaceForTests = f => 1000; string said = OutfitLinks.Refresh(g.Costumes, ""), again = OutfitLinks.Refresh(g.Costumes, ""); Require(said != null && said == again && said.Contains("Not enough free space"), "said at every refresh: " + said + " | " + again);
            OutfitLinks.FreeSpaceForTests = null; OutfitLinks.Refresh(g.Costumes, ""); Require(OutfitLinks.Emptied(g.Folder("Red")).Count == 0, "with room again they stay empty beside an older Slotsloader");
        }
        // 26 Dec 2026: update-rollback to a Manager from before linked outfits
        private static void OlderManager(Game g)
        {
            string app = Path.Combine(g.Library, "app"), previous = AppUpdater.PreviousDir(g.Data), exe = Path.Combine(app, "Slotsloader Manager.exe"), kept = Path.Combine(previous, "Slotsloader Manager.exe");
            Directory.CreateDirectory(app); Directory.CreateDirectory(previous);
            Action<string> before = delegate(string text) { foreach (string f in AppUpdater.ReleaseFiles) { File.WriteAllText(Path.Combine(app, f), "now " + f); File.WriteAllText(Path.Combine(previous, f), "before " + f); } File.WriteAllBytes(kept, Encoding.Unicode.GetBytes(text)); };
            Require(OutfitLinks.ManagerKnows(System.Reflection.Assembly.GetExecutingAssembly().Location), "this Manager is not known as one that reads the lists");
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Require(Build(g) == 2, "emptied");
            // no room: nothing is rolled back
            before("an older one"); OutfitLinks.FreeSpaceForTests = f => 1000;
            Refused(delegate { AppUpdater.Rollback(app, g.Data, g.Costumes, ""); }, "Nothing was rolled back", "rolled back over emptied textures without room"); Require(File.ReadAllText(exe).StartsWith("now") && OutfitLinks.On() && OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "something changed");
            // one that knows the lists: the textures stay as they are
            OutfitLinks.FreeSpaceForTests = null; before(OutfitLinks.Format); Require(AppUpdater.Rollback(app, g.Data, g.Costumes, "") == null && OutfitLinks.On() && OutfitLinks.Emptied(g.Folder("Red")).Count == 2 && !File.ReadAllText(exe).StartsWith("now"), "a Manager that reads the lists");
            AppUpdater.CleanupAfterUpdate(app, g.Data);
            // an older one, with room: every texture back, no list left for Slotsloader to empty by
            before("an older one"); string said = AppUpdater.Rollback(app, g.Data, g.Costumes, "");
            Require(said != null && said.Contains("The textures of 1 outfit are back") && !OutfitLinks.On() && !OutfitLinks.Has(g.Folder("Red")) && Same(was, Snapshot(g.Folder("Red"))) && Whole(g.Folder("Red")) && !File.ReadAllText(exe).StartsWith("now"), "rolled back: " + said);
            AppUpdater.CleanupAfterUpdate(app, g.Data); before("an older one"); Require(AppUpdater.Rollback(app, g.Data, g.Costumes, "") == null, "nothing linked: nothing to say");
        }
        // Slotsloader itself through the replacement engine, as the Manager installs it
        private static void OlderInstalled(Game g)
        {
            var f = ReplaceChecks.Create(Path.Combine(g.Library, "e"), true, ReplaceMethods.Loose); g.Root = f.Game; g.Costumes = Path.Combine(f.Game, "reframework", "costume_mods"); Directory.CreateDirectory(g.Costumes); Directory.CreateDirectory(Path.Combine(f.Game, "reframework", "data", "SF6_Costumes_Data"));
            foreach (string v in new[] { "new", "old" })
            {
                ReplaceChecks.Put(f.Mods, v + "/modinfo.ini", Encoding.ASCII.GetBytes("name=Slotsloader " + v + "\r\nversion=1.0\r\n")); ReplaceChecks.Put(f.Mods, v + "/amd_ags_x64.dll", Encoding.ASCII.GetBytes(new string('Z', 210 * 1024) + (v == "new" ? OutfitLinks.LoaderMark : "")));
                ReplaceChecks.Put(f.Mods, v + "/amd_ags_x64_real.dll", Encoding.ASCII.GetBytes("genuine AMD AGS library")); ReplaceChecks.Put(f.Mods, v + "/" + LoaderCostumePak.PluginPath, Encoding.ASCII.GetBytes("plugin " + v)); ReplaceChecks.Put(f.Mods, v + "/reframework/data/SF6_Costumes_Data/loader/vanilla_costume_index.tsv", Encoding.ASCII.GetBytes("#SUFFIXES\n"));
            }
            ReplacePlan plan; ReplaceMod now = ReplaceChecks.Install(f, "new", "Slotsloader"); Require(OutfitLinks.LoaderReads(g.Root) == true, "the fixture loader");
            string mod = Mod(g, "Red Dress", 1); Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red")); Build(g);
            OutfitLinks.FreeSpaceForTests = x => 1000; string said = Said(delegate { ReplaceChecks.Install(f, "old", "Slotsloader", false, now.Id, out plan); });
            Require(said != null && said.Contains("older one") && said.Contains("Not enough free space") && OutfitLinks.LoaderReads(g.Root) == true && OutfitLinks.Emptied(g.Folder("Red")).Count == 2 && f.Engine.LoadState().Mods.Single().Id == now.Id, "an older Slotsloader over emptied textures without room: " + said);
            OutfitLinks.FreeSpaceForTests = null; ReplaceMod old = ReplaceChecks.Install(f, "old", "Slotsloader", false, now.Id, out plan); Require(OutfitLinks.LoaderReads(g.Root) == false && Same(was, Snapshot(g.Folder("Red"))) && Whole(g.Folder("Red")), "installed with emptied textures");
            // the older one uninstalled, the new one in and out again on a full drive (its pak goes, the library has the textures); then the older one restored
            f.Engine.Uninstall(old.Id); RemovedReplacement stored = f.Engine.ListRemoved().Single(); now = ReplaceChecks.Install(f, "new", "Slotsloader new"); Build(g);
            f.Engine.SetEnabled(now.Id, false); f.Engine.RemoveOrphanedCostumePak(); Require(Same(was, Snapshot(g.Folder("Red"))) && LoaderCostumePak.Generated(g.Root).Count == 0, "turned off, its pak removed: the textures are back"); f.Engine.SetEnabled(now.Id, true); Build(g);
            OutfitLinks.FreeSpaceForTests = x => 1000; f.Engine.Uninstall(now.Id); Require(LoaderCostumePak.Generated(g.Root).Count == 0 && OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "uninstalled on a full drive");
            said = Said(delegate { f.Engine.RestoreRemoved(stored.Folder, out old); }); Require(said != null && said.Contains("older one") && OutfitLinks.LoaderReads(g.Root) != false, "an older Slotsloader restored over emptied textures without room: " + said);
            OutfitLinks.FreeSpaceForTests = null; f.Engine.RestoreRemoved(stored.Folder, out old); Require(OutfitLinks.LoaderReads(g.Root) == false && Same(was, Snapshot(g.Folder("Red"))), "restored with room: whole first");
            now = ReplaceChecks.Install(f, "new", "Slotsloader", false, old.Id, out plan); OutfitLinks.TurnOn(g.Costumes, ""); Require(Build(g) == 2, "emptied again"); OutfitLinks.FreeSpaceForTests = x => 1000;
            File.Delete(mod); said = f.Engine.Uninstall(now.Id); Require(said.Contains("only copy") && LoaderCostumePak.Generated(g.Root).Count == 1 && OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "uninstalled Slotsloader with the only copy in its pak: " + said);
        }
        private static void LeftOut(Game g)
        {
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Build(g);
            string reg = Path.Combine(g.Root, "reframework", "data", "SF6_Costumes_Data", "registry.json"), marker = "built-without-red"; Action build = () => File.WriteAllText(reg, "{\"fingerprint\": \"" + marker + "\"}"); Func<bool> stays = () => File.ReadAllText(reg).Contains(marker);
            build(); OutfitLinks.MakeWhole(g.Folder("Red"), ""); Require(stays(), "an outfit of the last build put back asks for no build"); Build(g);
            build(); File.WriteAllText(Path.Combine(g.Root, OutfitLinks.RestoreRelative), "{\"format\":\"sf6-linked-restore-1\",\"outfits\":[{\"source\":\"Juri/Red\",\"why\":\"x\",\"ids\":\"\"}]}");
            OutfitLinks.TurnOff(g.Costumes, ""); Require(!stays(), "the fingerprint of the build without the outfit stays: the next start is 'Up to date' and the outfit is missing in the game");
        }
        private static void AddRace(Game g)
        {
            Installer.Install(Plan(Mod(g, "Red Dress", 1)), g.Costumes, "Juri", "Red", "", false); Build(g);
            string other = Path.Combine(g.Library, "Hat.zip"); const string hat = M + "esf016_001_01_hat_albd.tex.241101895";
            using (ZipArchive zip = ZipFile.Open(other, ZipArchiveMode.Create)) using (Stream s = zip.CreateEntry(hat).Open()) { byte[] b = Bytes("TEX", 1200000, 77); s.Write(b, 0, b.Length); }
            string folder = g.Folder("Red"), albd = Path.Combine(folder, Albd.Replace('/', '\\')), nrrc = Path.Combine(folder, Nrrc.Replace('/', '\\')); bool done = false;
            var t = new Thread(delegate()
            {   // Slotsloader at the end of a build: under its lock, list first, then the files
                for (int i = 0; i < 200000 && !done; i++)
                    try
                    {
                        if (OutfitLinks.Emptied(folder).Count != 0) { Thread.Sleep(0); continue; }
                        using (OutfitLinks.PaksLock.Take(g.Root)) { File.WriteAllText(Path.Combine(folder, OutfitLinks.EmptiedName), Albd.Replace('/', '\\').ToLowerInvariant() + "\n" + Nrrc.Replace('/', '\\').ToLowerInvariant() + "\n", Encoding.Default); Empty(albd); Empty(nrrc); done = true; }
                    }
                    catch (IOException) { Thread.Sleep(0); }   // the folder on its way
            });
            t.Start(); ModPackage p = PackageReader.Load(other, ""); string error = Said(delegate { Installer.AddToOutfit(g.Outfit("Red"), g.Costumes, Installer.SelectionFiles(p, p.Components.Where(c => !c.IsDummy).Select(c => c.Id)), ""); }); done = true; t.Join();
            Require(Zeros(folder) == 0 || OutfitLinks.Has(folder), "the new outfit holds " + Zeros(folder) + " textures of zeros and no list says so (" + error + ")");
        }
        private static void Outside(Game g)
        {
            string mod = Mod(g, "Red Dress", 1); OutfitLinks.LibrariesForTests = new List<string> { Path.Combine(g.Library, "sub") }; Installer.Install(Plan(mod), g.Costumes, "Juri", "Red", "", false); Dictionary<string, string> was = Snapshot(g.Folder("Red"));
            Require(!OutfitLinks.Has(g.Folder("Red")) && OutfitLinks.TurnOn(g.Costumes, "").StartsWith("0 outfits") && !OutfitLinks.Has(g.Folder("Red")), "a mod outside the libraries was linked");
            OutfitLinks.LibrariesForTests = new List<string> { g.Library }; OutfitLinks.TurnOn(g.Costumes, ""); Require(Build(g) == 2 && OutfitLinks.ReadList(g.Folder("Red")).Source == mod, "linked with the library there, its path in the list");
            string to = Path.Combine(g.Library, "R\u00f6d \u8d64 Dress.zip"); File.Move(mod, to); SourceMoved(g, to); OutfitLinks.Refresh(g.Costumes, ""); Require(OutfitLinks.ReadList(g.Folder("Red")).Source == to && OutfitLinks.Emptied(g.Folder("Red")).Count == 2, "renamed in the library: its list names the new path");
            OutfitLinks.LibrariesForTests = new List<string> { Path.Combine(g.Library, "sub") }; string said = OutfitLinks.Refresh(g.Costumes, ""); Require(said != null && said.Contains("no longer in the library") && !OutfitLinks.Has(g.Folder("Red")) && Same(was, Snapshot(g.Folder("Red"))), "its library is no longer one of the Manager's: " + said);
        }
        private static void SourceMoved(Game g, string to)
        {
            string file = Path.Combine(g.Folder("Red"), ".slots-installer.json"); InstallManifest m = Installer.ReadManaged(g.Folder("Red")); m.SourcePath = to; Json.Write(file, m);
        }
    }
}
