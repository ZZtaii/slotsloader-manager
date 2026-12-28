using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace SlotsInstaller
{
    public static class PackageReader
    {
        public static ModPackage Load(string sourcePath, string sevenZipPath)
        {
            return Load(sourcePath,sevenZipPath,false);
        }
        public static ModPackage Load(string sourcePath, string sevenZipPath, bool preloadPreviews)
        {
            using (var reader=new SourceReader(sourcePath,sevenZipPath)) return Load(sourcePath,reader,preloadPreviews);
        }
        internal static ModPackage Load(string sourcePath, SourceReader r, bool preloadPreviews)
        {
            using (InstallMetrics.Measure("package parse")) return LoadCore(sourcePath, r, preloadPreviews);
        }
        private static ModPackage LoadCore(string sourcePath, SourceReader r, bool preloadPreviews, bool readLayout = true)
        {
            var p = new ModPackage { SourcePath=Path.GetFullPath(sourcePath),Name=Path.GetFileNameWithoutExtension(sourcePath),Character=Characters.Guess(Path.GetFileName(sourcePath)) };
            var componentsById = new Dictionary<string,ModComponent>(StringComparer.OrdinalIgnoreCase);
            {
                List<SourceEntry> metadata = r.Entries.Values.Where(e=>Path.GetFileName(e.Path).Equals("modinfo.ini",StringComparison.OrdinalIgnoreCase)).OrderBy(e=>e.Path,StringComparer.OrdinalIgnoreCase).ToList();
                foreach (SourceEntry e in metadata) if (e.Size > 1024 * 1024) throw new IOException("Metadata or preview is too large: " + e.Path);
                List<SourceEntry> previews = preloadPreviews && r.UsesSevenZip ? r.Entries.Values.Where(e=>e.Size <= 25L * 1024 * 1024 && Regex.IsMatch(e.Path,@"\.(jpg|jpeg|png|bmp|gif)$",RegexOptions.IgnoreCase)).ToList() : new List<SourceEntry>();
                long previewBudget = Math.Min(16L*1024*1024,Math.Max(0,64L*1024*1024-metadata.Sum(e=>e.Size)));
                var bounded = new List<SourceEntry>();
                foreach (var image in previews.OrderByDescending(e=>Path.GetFileNameWithoutExtension(e.Path).Equals("screenshot",StringComparison.OrdinalIgnoreCase)).ThenBy(e=>e.Path,StringComparer.OrdinalIgnoreCase))
                    if (bounded.Count < 16 && image.Size <= previewBudget) { bounded.Add(image); previewBudget -= image.Size; }
                previews = bounded;
                Dictionary<string,byte[]> smallFiles = r.ReadManyBytes(metadata.Concat(previews),25 * 1024 * 1024);
                foreach (SourceEntry e in previews) p.PreloadedPreviews[e.Path] = smallFiles[e.Path];
                if (r.UsesSevenZip) { p.PreviewEntries = new Dictionary<string,SourceEntry>(r.Entries,StringComparer.OrdinalIgnoreCase); p.PreviewSourceStamp = r.ListingStamp; }
                foreach (SourceEntry e in metadata)
                {
                    string id = Dir(e.Path);
                    Dictionary<string,string> meta = ParseIni(smallFiles[e.Path]);
                    var c = new ModComponent { Id=id,Metadata=meta,Name=Get(meta,"name",Last(id,p.Name)),Description=Get(meta,"description",""),Author=Get(meta,"author",""),Version=Get(meta,"version",""),AddonFor=Get(meta,"addonfor",""),IsDummy=Regex.IsMatch(Get(meta,"dummymod","").Trim(), @"^(true|yes|on|1)$", RegexOptions.IgnoreCase) };
                    p.Components.Add(c);
                    componentsById.Add(c.Id,c);
                }
                var identity = new CharacterIdentity();
                foreach (SourceEntry e in r.Entries.Values)
                {
                    string[] parts=e.Path.Split('/'); int natives=Array.FindIndex(parts,s=>s.Equals("natives",StringComparison.OrdinalIgnoreCase));
                    if (natives < 0) { identity.AddOutside(e.Path); continue; }
                    string owner=String.Join("/",parts.Take(natives));
                    // 3 Dec 2026 (the user: "why are these appearing", Ingrid Shiori Novella): Color Sync keeps colour
                    // snapshots in backup_colors/snapshots/<name>/natives beside the option it changed. They are never
                    // part of the mod: no option of their own, nothing installed.
                    int backups=Array.FindIndex(parts,0,natives,s=>s.Equals("backup_colors",StringComparison.OrdinalIgnoreCase));
                    if (backups >= 0)
                    {
                        string folder=String.Join("/",parts.Take(backups+1))+"/";
                        if (!p.ColourBackups.Contains(folder,StringComparer.OrdinalIgnoreCase)) p.ColourBackups.Add(folder);
                        continue;
                    }
                    // Each natives root is its own selectable unit. Never absorb nested backups into a parent.
                    ModComponent c;
                    if (!componentsById.TryGetValue(owner,out c))
                    {
                        c=new ModComponent {Id=owner,Name=Last(owner,p.Name),Description="Native files (no modinfo.ini)",Author="",Version="",AddonFor=""};
                        p.Components.Add(c); componentsById.Add(owner,c);
                    }
                    string dst="natives/"+String.Join("/",parts.Skip(natives+1));
                    c.Assets.Add(new NativeAsset {EntryPath=e.Path,DestinationPath=dst,Size=e.Size,Crc=e.ZipChecksum ?? e.ListedCrc});
                    identity.AddNative("/"+dst.Substring("natives/".Length));
                }
                // Keep the listing's fighter identity when opening, including REFramework colour data.
                p.CharacterCodes = identity.Finish();
                CollectRootFiles(p, r, componentsById, metadata.Select(e => Dir(e.Path)).ToList());
                DropDuplicateCopy(p, componentsById);   // 1.0.18
                p.RebuildIndexes();
                var componentsByName = p.Components.GroupBy(c=>c.Name.Trim(),StringComparer.OrdinalIgnoreCase)
                    .ToDictionary(g=>g.Key,g=>g.ToList(),StringComparer.OrdinalIgnoreCase);
                var previewByDirectory = r.Entries.Keys.Where(x=>Regex.IsMatch(x,@"\.(jpg|jpeg|png|bmp|gif)$",RegexOptions.IgnoreCase))
                    .GroupBy(Dir,StringComparer.OrdinalIgnoreCase)
                    .ToDictionary(g=>g.Key,g=>g.OrderByDescending(x=>Path.GetFileNameWithoutExtension(x).Equals("screenshot",StringComparison.OrdinalIgnoreCase)).ThenBy(x=>x).First(),StringComparer.OrdinalIgnoreCase);
                foreach (ModComponent c in p.Components)
                {
                    if (!String.IsNullOrWhiteSpace(c.AddonFor))
                    {
                        List<ModComponent> named;
                        var parents=componentsByName.TryGetValue(c.AddonFor.Trim(),out named) ? named.Where(x=>x!=c).ToList() : new List<ModComponent>();
                        // 1.0.18: one group name in several folders: the one beside this option is its group.
                        if (parents.Count>1) { var beside=parents.Where(x=>String.Equals(Dir(x.Id),Dir(c.Id),StringComparison.OrdinalIgnoreCase)).ToList(); if (beside.Count==1) parents=beside; }
                        if (parents.Count==1) c.ParentId=parents[0].Id;
                        else p.Warnings.Add("Cannot uniquely resolve group '"+c.AddonFor+"' for "+c.Name+".");
                    }
                    else
                    {
                        ModComponent physical=PhysicalParent(c.Id,componentsById);
                        if (physical != null) c.ParentId=physical.Id;
                    }
                    string preview=Get(c.Metadata,"screenshot","").Replace('\\','/');
                    string refPath=(c.Id.Length==0 ? "" : c.Id+"/")+preview;
                    if (preview.Length>0 && r.Entries.ContainsKey(refPath)) c.PreviewEntry=refPath;
                    else
                    {
                        string image;
                        if (previewByDirectory.TryGetValue(c.Id,out image)) c.PreviewEntry=image;
                    }
                    // A malformed dependency cycle must never hang the tree or traversal.
                    var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase); ModComponent ancestor=c;
                    while (ancestor != null)
                    {
                        if (!seen.Add(ancestor.Id)) { c.ParentId=null; p.Warnings.Add("Circular group removed for "+c.Name+"."); break; }
                        ancestor=ancestor.ParentId==null ? null : p.Find(ancestor.ParentId);
                    }
                }
                if (!ModSuite.Unsplit && ModSuite.Apply(p,r)) return p;   // 25 Dec 2026: the SF6 Mod Suite's all-in-one: its parts are the options
                int extras=r.Entries.Keys.Count(x=>!x.Split('/').Any(s=>s.Equals("natives",StringComparison.OrdinalIgnoreCase)) && Regex.IsMatch(x,@"\.(lua|dll|pak|exe)$",RegexOptions.IgnoreCase));
                if (extras>0) p.Warnings.Add(extras+" script/plugin/archive files are outside natives and will not be installed; install them separately if the mod needs them.");
            }
            AddHairChoices(p);
            OptionOrder.Apply(p,r);   // 1.0.4: MenuPriority, default choice, plain before groups, tweaks after their option, name
            ModComponent root=p.Components.FirstOrDefault(x=>x.ParentId==null && x.IsDummy) ?? p.Components.FirstOrDefault(x=>x.ParentId==null);
            // 2.3.1: sibling options without a dummy root that name their bundle (Fluffy's NameAsBundle) are that
            // bundle, not their first option ("Character Back Spotlight Adjuster", not "1. 125%").
            string bundleName=root==null || root.IsDummy ? "" : p.Components.Where(x=>x.ParentId==null && x.Metadata!=null).Select(x=>Get(x.Metadata,"nameasbundle","").Trim()).FirstOrDefault(s=>s.Length>0) ?? "";
            if (bundleName.Length>0) p.Name=bundleName;
            else if (root != null) p.Name=root.Name;
            if (p.CharacterCodes.Count>0) p.Character=p.CharacterCodes.Count==1 && Characters.ByCode.ContainsKey(p.CharacterCodes[0]) ? Characters.ByCode[p.CharacterCodes[0]] : "";
            if (p.Components.Sum(x=>x.Assets.Count)==0) p.Warnings.Add("This mod has no loose natives files, so it can't be an extra outfit.");
            Composer.DropTwinMains(p);
            RootOptionChoices.Add(p); // after original package naming and source option ordering
            MarkOptionalChoiceGroups(p);
            p.PrepareChoices();
            if (readLayout && BundleLayout.IsStored(p.SourcePath) && File.Exists(p.SourcePath)) BundleLayout.ReadStored(p);   // 1.0.16: RAR/7Z, from the Data folder
            else if (readLayout) BundleLayout.Read(p,r.ZipComment);
            return p;
        }
        // 1.0.21: a "Choose one" group whose own text never says optional is a required choice, but when every
        // option in it is named "(Optional)" the author plainly means one or none ("02 Add-ons" holding only
        // "Painted Nails (Optional)", from Mod Packager builds before 2026-11-18). Only fills in the author's
        // intent where nothing set it; a rule from the bundle layout still wins.
        internal static void MarkOptionalChoiceGroups(ModPackage p)
        {
            p.RebuildIndexes();
            foreach (ModComponent group in p.Components.Where(c => c.IsChoiceGroup && c.AuthorChoiceRequired == null && (c.BundleRule == null || c.BundleRule == "Original")))
            {
                var options = p.Components.Where(c => c.ParentId != null && String.Equals(c.ParentId, group.Id, StringComparison.OrdinalIgnoreCase) && !c.IsDummy).ToList();
                if (options.Count > 0 && options.All(o => Regex.IsMatch(o.Name ?? "", @"\boptional\b", RegexOptions.IgnoreCase)))
                    group.AuthorChoiceRequired = false;
            }
        }
        internal static ModPackage AuthorPackage(string path)
        {
            using (var reader = new SourceReader(path,"")) return LoadCore(path,reader,false,false);
        }
        // Fluffy layout: files beside a modinfo.ini go to the game root relative to that
        // folder. Without any modinfo.ini, single wrapper folders are stripped. Previews,
        // modinfo.ini and readme/licence files at a component's top level are not installed.
        private static void CollectRootFiles(ModPackage p, SourceReader r, Dictionary<string,ModComponent> componentsById, List<string> iniDirs)
        {
            var iniSet = new HashSet<string>(iniDirs, StringComparer.OrdinalIgnoreCase);
            var outside = r.Entries.Values.Where(e => !e.Path.Split('/').Any(s => s.Equals("natives", StringComparison.OrdinalIgnoreCase))).ToList();
            if (outside.Count == 0) return;
            string wrapper = null;
            if (iniSet.Count == 0)
            {
                wrapper = "";
                while (true)
                {
                    string prefix = wrapper.Length == 0 ? "" : wrapper + "/";
                    var rest = r.Entries.Keys.Select(k => k.Substring(prefix.Length)).ToList();
                    if (rest.Any(k => k.IndexOf('/') < 0)) break;
                    var tops = rest.Select(k => k.Substring(0, k.IndexOf('/'))).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
                    if (tops.Count != 1 || tops[0].Equals("natives", StringComparison.OrdinalIgnoreCase) || tops[0].Equals("reframework", StringComparison.OrdinalIgnoreCase)) break;
                    wrapper = prefix + tops[0];
                }
            }
            int ignored = 0;
            foreach (SourceEntry e in outside)
            {
                string owner = null;
                if (wrapper != null) { if (wrapper.Length == 0 || e.Path.StartsWith(wrapper + "/", StringComparison.OrdinalIgnoreCase)) owner = wrapper; }
                else { string dir = Dir(e.Path); while (true) { if (iniSet.Contains(dir) || componentsById.ContainsKey(dir)) { owner = dir; break; } if (dir.Length == 0) break; dir = Dir(dir); } }
                if (owner == null) { ignored++; continue; }
                string rel = owner.Length == 0 ? e.Path : e.Path.Substring(owner.Length + 1);
                string leaf = rel.Split('/').Last();
                if (Regex.IsMatch(leaf, @"^(desktop\.ini|thumbs\.db|\.ds_store)$", RegexOptions.IgnoreCase) || rel.Split('/').Any(s => s.Equals("__MACOSX", StringComparison.OrdinalIgnoreCase))) continue;
                if (rel.IndexOf('/') < 0 && (leaf.Equals("modinfo.ini", StringComparison.OrdinalIgnoreCase) || Regex.IsMatch(leaf, @"\.(jpg|jpeg|png|bmp|gif|webp|txt|url|blend|blend1)$", RegexOptions.IgnoreCase) || Regex.IsMatch(leaf, @"^(readme|read me|lisezmoi|license|licence)([ ._-].*)?$", RegexOptions.IgnoreCase) || leaf.StartsWith("."))) continue;
                ModComponent c;
                if (!componentsById.TryGetValue(owner, out c))
                {
                    // Never add a new tree node to a native-file package: that would change
                    // its option hierarchy for extra-outfit installs.
                    if (componentsById.Count > 0) { ignored++; continue; }
                    c = new ModComponent { Id = owner, Name = Last(owner, p.Name), Description = "Game files (no modinfo.ini)", Author = "", Version = "", AddonFor = "" };
                    p.Components.Add(c); componentsById.Add(owner, c);
                }
                c.RootAssets.Add(new NativeAsset { EntryPath = e.Path, DestinationPath = rel, Size = e.Size, Crc = e.ZipChecksum ?? e.ListedCrc });
            }
            // A costume option's other files are usually notes or tool leftovers (colour-tool backups):
            // only REFramework files accompany native files into the game folder.
            foreach (ModComponent c in p.Components.Where(x => x.Assets.Count > 0 && x.RootAssets.Count > 0))
            {
                int before = c.RootAssets.Count;
                c.RootAssets = c.RootAssets.Where(a => a.DestinationPath.StartsWith("reframework/", StringComparison.OrdinalIgnoreCase)).ToList();
                ignored += before - c.RootAssets.Count;
            }
            p.RootFilesIgnored = ignored;
        }

        internal static string NaturalKey(string value) { return Regex.Replace(value ?? "",@"\d+",m=>m.Value.PadLeft(10,'0')); }
        internal static double? MenuPriority(ModComponent c)
        {
            double value; string raw=c.Metadata==null ? "" : Get(c.Metadata,"menupriority","");
            return Double.TryParse(raw,System.Globalization.NumberStyles.Float,System.Globalization.CultureInfo.InvariantCulture,out value) ? value : (double?)null;
        }
        internal static Dictionary<string,string> ParseIni(byte[] bytes)
        {
            string text;
            if (bytes.Length>1 && bytes[0]==0xFF && bytes[1]==0xFE) text=Encoding.Unicode.GetString(bytes).TrimStart('\uFEFF');
            else { try { text=new UTF8Encoding(false,true).GetString(bytes).TrimStart('\uFEFF'); } catch (DecoderFallbackException) { text=Encoding.GetEncoding(1252).GetString(bytes); } }
            var result=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
            foreach (string line in text.Replace("\r","").Split('\n'))
            {
                string s=line.Trim(); if (s.StartsWith(";") || s.StartsWith("#") || s.StartsWith("[")) continue;
                int eq=s.IndexOf('='); if (eq<1) eq=s.IndexOf(':'); if (eq<1) continue;
                result[s.Substring(0,eq).Trim()]=s.Substring(eq+1).Trim().Replace("\\n",Environment.NewLine);
            }
            return result;
        }
        private static string Get(Dictionary<string,string> d,string key,string def) { string v; return d.TryGetValue(key,out v) ? v : def; }
        private static string Dir(string path) { int i=path.LastIndexOf('/'); return i<0 ? "" : path.Substring(0,i); }
        // 1.0.18 (Ingrid C1 Loose Hair 1.01: the whole mod at the top and again in "C1 Loose Hair/"): two folders whose
        // options have the same names, each pair writing the same files (one may add a few), are one mod packed twice.
        // Every group name was then ambiguous, so no option found its group and all of them were ticked. The copy with
        // more files is kept (the other's options are not listed or installed) and a note says so. Different outfits
        // with the same option names ("Costume 1/Hair A", "Costume 2/Hair A") write different files and stay.
        private static void DropDuplicateCopy(ModPackage p, Dictionary<string,ModComponent> componentsById)
        {
            Func<ModComponent,HashSet<string>> files = c => new HashSet<string>(c.Assets.Select(a => a.DestinationPath).Concat(c.RootAssets.Select(a => a.DestinationPath)), StringComparer.OrdinalIgnoreCase);
            var folders = p.Components.Where(c => c.Id.Length > 0 && c.Metadata != null && c.Metadata.Count > 0)
                .GroupBy(c => Dir(c.Id), StringComparer.OrdinalIgnoreCase).Where(g => g.Count() >= 2)
                .Select(g => new { Folder = g.Key, Options = g.ToList(), Names = g.Select(c => (c.Name ?? "").Trim()).ToList() })
                .Where(g => g.Names.Distinct(StringComparer.OrdinalIgnoreCase).Count() == g.Names.Count).ToList();
            var dropped = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            for (int i = 0; i < folders.Count; i++)
                for (int j = i + 1; j < folders.Count; j++)
                {
                    var a = folders[i]; var b = folders[j];
                    if (dropped.Contains(a.Folder) || dropped.Contains(b.Folder) || a.Options.Count != b.Options.Count) continue;
                    bool same = true; int withFiles = 0;
                    foreach (ModComponent x in a.Options)
                    {
                        ModComponent y = b.Options.FirstOrDefault(o => String.Equals((o.Name ?? "").Trim(), (x.Name ?? "").Trim(), StringComparison.OrdinalIgnoreCase));
                        if (y == null || x.IsDummy != y.IsDummy || !String.Equals((x.AddonFor ?? "").Trim(), (y.AddonFor ?? "").Trim(), StringComparison.OrdinalIgnoreCase)) { same = false; break; }
                        HashSet<string> fx = files(x), fy = files(y);
                        if (fx.Count == 0 && fy.Count == 0) continue;
                        if (fx.Count == 0 || fy.Count == 0 || !(fx.IsSubsetOf(fy) || fy.IsSubsetOf(fx))) { same = false; break; }
                        withFiles++;
                    }
                    if (!same || withFiles == 0) continue;
                    int filesA = a.Options.Sum(c => c.Assets.Count + c.RootAssets.Count), filesB = b.Options.Sum(c => c.Assets.Count + c.RootAssets.Count);
                    var keep = filesB > filesA ? b : a; var drop = keep == a ? b : a;
                    dropped.Add(drop.Folder);
                    foreach (ModComponent c in drop.Options) { p.Components.Remove(c); componentsById.Remove(c.Id); }
                    if (drop.Folder.Length > 0)   // natives folders without a modinfo.ini inside the dropped copy go too
                        foreach (ModComponent c in p.Components.Where(c => c.Id.StartsWith(drop.Folder + "/", StringComparison.OrdinalIgnoreCase) && (c.Metadata == null || c.Metadata.Count == 0)).ToList()) { p.Components.Remove(c); componentsById.Remove(c.Id); }
                    Func<string,string> label = f => f.Length == 0 ? "at the top of the archive" : "in '" + f + "'";
                    p.Warnings.Add("This archive holds the mod twice (" + label(a.Folder) + " and " + label(b.Folder) + "). The copy " + label(keep.Folder) + " is used" + (filesA == filesB ? "." : ": it has more files."));
                }
        }
        private static string Last(string path,string fallback) { return path.Length==0 ? fallback : path.Split('/').Last(); }
        // Authors sometimes describe a hair choice on each add-on while the main
        // component also owns independent body toggles. Keep source component IDs.
        private static void AddHairChoices(ModPackage package)
        {
            var sets = package.Components.Where(c => c.ParentId != null && !c.IsDummy &&
                c.Assets.Count > 0 && Regex.IsMatch(c.Description ?? "", @"\b(choose one hairstyle|disable other hair (options|choices))\b", RegexOptions.IgnoreCase))
                .GroupBy(c => c.ParentId, StringComparer.OrdinalIgnoreCase).ToList();
            foreach (var set in sets)
            {
                if (set.Count() < 2 || package.Find(set.Key).IsDummy) continue;
                var group = new ModComponent { Id = ":hair-choice:" + set.Key, ParentId = set.Key,
                    Name = "Hairstyle", Description = "Optional. Choose one hairstyle, or keep the main outfit's hair.", IsDummy = true };
                package.Components.Add(group);
                foreach (var child in set) child.ParentId = group.Id;
            }
        }
        private static ModComponent PhysicalParent(string id,Dictionary<string,ModComponent> components)
        {
            if (id.Length==0) return null;
            string parent=Dir(id);
            while (true)
            {
                ModComponent component;
                if (components.TryGetValue(parent,out component)) return component;
                if (parent.Length==0) return null;
                parent=Dir(parent);
            }
        }
    }
}
