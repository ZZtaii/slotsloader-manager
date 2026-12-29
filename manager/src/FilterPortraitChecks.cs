using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.8: portraits from installed and library portrait mods, and the fighter tiles' size (group filters).
    internal static partial class FilterChecks
    {
        private const string TexNow = "241101895";
        private static string Loose(Fixture f, string path, byte[] data)
        {
            string file = Path.Combine(f.Game, path.Replace('/', '\\')); Directory.CreateDirectory(Path.GetDirectoryName(file)); File.WriteAllBytes(file, data); return file;
        }
        private static void SetLoader(Fixture f, bool on)
        {
            if (!File.Exists(Path.Combine(f.Game, "dinput8.dll"))) File.WriteAllBytes(Path.Combine(f.Game, "dinput8.dll"), new byte[] { 77, 90 });
            Directory.CreateDirectory(Path.Combine(f.Game, "reframework")); File.WriteAllText(Path.Combine(f.Game, LooseLoader.ConfigName), LooseLoader.EnabledKey + "=" + (on ? "true" : "false") + "\r\n");
        }
        private static PortraitReport LoadColours(Fixture f, string cache, Dictionary<string, Color> colours, PortraitMod mod = null, string shown = null)
        {
            colours.Clear();
            return FighterPortraits.Load(f.Game, f.Known, cache, CancellationToken.None, delegate(PortraitInfo i, Bitmap b) { colours[i.Id] = b == null ? Color.Empty : Center(b); if (b != null) b.Dispose(); }, null, mod, shown);
        }

        private static void CheckLoosePortraits(string root)
        {
            Fixture f = MakeGame(root); string cache = Path.Combine(root, "cache-loose"); var tiles = new Dictionary<string, Color>();
            Func<PortraitReport, string, PortraitInfo> row = delegate(PortraitReport r, string id) { return r.Fighters.Single(x => x.Id == id); };
            PortraitReport plain = LoadColours(f, cache, tiles);
            Require(IsColor(tiles["001"], Blue) && row(plain, "008").Status == "missing" && row(plain, "002").Candidate == "1k" && plain.Identity == GamePakReader.Open(f.Game).Identity, "the game without loose files");
            // Installed: 001 over a PAK entry, 008 whose PAK row is zeroed (it showed a name tile), 002 whose face only the mod has.
            SetLoader(f, true);
            string one = Loose(f, Face("001", false, TexNow), Tex(64, 64, 1, White, TexNow)), eight = Loose(f, Face("008", false, TexNow).Replace("tex_esf", "tex_Esf"), Tex(64, 64, 1, Red, TexNow));
            Loose(f, Face("002", false, TexNow), Tex(64, 64, 1, White, TexNow)); Loose(f, Face("006", false, TexNow), new byte[] { 1, 2, 3 });
            Loose(f, FighterPortraits.Root + "001/caracterselect/tex_esf010_face_l_l_iam.tex." + TexNow, Tex(64, 64, 1, Red, TexNow));   // a stray file of another fighter
            PortraitReport on = LoadColours(f, cache, tiles, null, plain.Shown);
            Require(on.Cache == "stale" && IsColor(tiles["001"], White) && row(on, "001").Pak == LoosePortraits.Name && IsColor(tiles["008"], Red) && row(on, "008").Candidate == "face", "installed: " + on.Cache + " " + tiles["001"] + " " + tiles["008"]);
            Require(IsColor(tiles["002"], White) && row(on, "002").Candidate == "face" && IsColor(tiles["006"], White) && row(on, "006").Candidate == "cfn" && IsColor(tiles["009"], Red), "a mod's face must come before the key art, an unreadable one give way: " + row(on, "002").Candidate + " " + row(on, "006").Candidate);
            Require(LoadColours(f, cache, tiles, null, on.Shown).Cache == "current" && tiles.Count == 0, "unchanged portraits were read again");
            Require(LoadColours(f, cache, tiles).Cache == "hit" && IsColor(tiles["001"], White), "the cache of a game with loose files");
            // The loose file loader off: the game ignores them.
            SetLoader(f, false);
            PortraitReport off = LoadColours(f, cache, tiles, null, on.Shown);
            Require(off.Cache == "stale" && IsColor(tiles["001"], Blue) && IsColor(tiles["008"], Red), "loader off: " + off.Cache + " " + tiles["001"] + " " + tiles["008"]);
            SetLoader(f, true); PortraitReport again = LoadColours(f, cache, tiles, null, off.Shown);
            Require(IsColor(tiles["001"], White), "loader on again");
            // A changed file of the same size, then the removal.
            File.WriteAllBytes(one, Tex(64, 64, 1, Green, TexNow)); File.SetLastWriteTimeUtc(one, DateTime.UtcNow.AddMinutes(1));
            PortraitReport changed = LoadColours(f, cache, tiles, null, again.Shown); Require(changed.Cache == "stale" && IsColor(tiles["001"], Green), "changed file: " + changed.Cache);
            Directory.Delete(Path.Combine(f.Game, "natives"), true);
            PortraitReport removed = LoadColours(f, cache, tiles, null, changed.Shown);
            Require(removed.Cache == "stale" && IsColor(tiles["001"], Blue) && tiles["008"] == Color.Empty && removed.Identity == plain.Identity, "removed: " + removed.Cache + " " + tiles["001"]);
            // The check itself, with every fighter's files there (60 codes).
            for (int i = 1; i <= FighterPortraits.DiscoverUpTo; i++) Loose(f, Face(i.ToString("000"), i >= 30, TexNow), new byte[] { 1 });
            LoosePortraits.Find(f.Game); var clock = Stopwatch.StartNew(); int found = LoosePortraits.Find(f.Game).Files.Count; long ms = clock.ElapsedMilliseconds;
            Require(found == FighterPortraits.DiscoverUpTo && ms < 400, found + " loose portraits checked in " + ms + " ms");
        }

        private static void ZipBytes(string file, params KeyValuePair<string, byte[]>[] entries)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(file));
            using (var zip = ZipFile.Open(file, ZipArchiveMode.Create)) foreach (var e in entries) using (Stream s = zip.CreateEntry(e.Key).Open()) s.Write(e.Value, 0, e.Value.Length);
        }
        private static KeyValuePair<string, byte[]> At(string path, byte[] data) { return new KeyValuePair<string, byte[]>(path, data); }
        private static byte[] Ini(string text) { return System.Text.Encoding.UTF8.GetBytes(text.Replace("|", "\r\n")); }
        // Two options in the bundle's order B then A (MenuPriority), against the folder names' order.
        private static KeyValuePair<string, byte[]>[] PortraitModFiles()
        {
            return new[] {
                At("Pack/B/modinfo.ini", Ini("name=First look|MenuPriority=2")), At("Pack/A/modinfo.ini", Ini("name=Second look|MenuPriority=1")),
                At("Pack/A/" + Face("001", false, TexNow), Tex(64, 64, 1, Red, TexNow)), At("Pack/B/" + Face("001", false, TexNow), Tex(64, 64, 1, Green, TexNow)),
                At("Pack/B/" + Face("001", false, TexNow).Replace("tex_esf001", "tex_esf010"), Tex(64, 64, 1, White, TexNow)),
                At("Pack/A/" + Face("030", true, TexNow).Replace("tex_esf", "tex_Esf").Replace("_iam", "_IAM"), Tex(64, 64, 1, White, TexNow)),
                At("Pack/B/" + Art("009", "cfn"), Tex(64, 64, 1, Blue, TexNow)), At("Pack/A/" + Face("009", false, "143230113"), Tex(64, 64, 1, White, "143230113")),
                At("Pack/B/" + Face("005", false, TexNow), new byte[] { 9, 9, 9 }), At("Pack/A/" + Face("005", false, TexNow), Tex(64, 64, 1, Blue, TexNow)),
                At("Pack/A/" + FighterPortraits.Root + "003/battlehud/tex_battlehud_003_1p_iam.tex." + TexNow, Tex(64, 64, 1, White, TexNow)) };
        }
        private static void CheckPortraitMod(string root)
        {
            Fixture f = MakeGame(root); string cache = Path.Combine(root, "cache-mod"), home = Path.Combine(root, "portrait-mod"); var tiles = new Dictionary<string, Color>();
            string zip = Path.Combine(root, "portrait-lib", "Fancy & Faces.zip"), folder = Path.Combine(root, "portrait-lib", "Folder Faces");
            ZipBytes(zip, PortraitModFiles()); ZipFile.ExtractToDirectory(zip, folder);
            string code, kind;
            Require(PortraitMod.Rank("X/" + Face("034", true, TexNow).ToUpperInvariant(), out code, out kind) == 0 && code == "034" && kind == "face" && PortraitMod.Rank(Face("001", false, TexNow).Replace("001/", "002/"), out code, out kind) < 0 && PortraitMod.Rank(Face("001", false, TexNow).Replace("_l_l_", "_r_l_"), out code, out kind) < 0, "file names");
            foreach (string source in new[] { zip, folder })
            {
                PortraitMod mod = PortraitMod.Make(source, "Fancy & Faces", "", home);
                Require(String.Join(",", mod.Codes.OrderBy(c => c)) == "001,005,009,030" && mod.Used, source + ": fighters " + String.Join(",", mod.Codes));
                PortraitReport game = LoadColours(f, cache, tiles); PortraitReport used = LoadColours(f, cache, tiles, mod, game.Shown);
                Require(used.Cache == "hit" && IsColor(tiles["001"], Green) && IsColor(tiles["030"], White) && IsColor(tiles["009"], White) && IsColor(tiles["005"], Blue), source + ": first option " + tiles["001"] + ", letter case " + tiles["030"] + ", face before key art " + tiles["009"] + ", broken first " + tiles["005"]);
                Require(IsColor(tiles["007"], Green) && IsColor(tiles["003"], Blue) && tiles["004"] == Color.Empty, "fighters the mod lacks must keep the game's");
                Require(LoadColours(f, cache, tiles, mod, used.Shown).Cache == "current" && LoadColours(f, cache, tiles, null, used.Shown).Cache == "hit" && IsColor(tiles["001"], Blue), "back to the game");
                Require(Directory.GetDirectories(home).Length == 1, "an earlier mod's pictures were left behind");
            }
            // No game folder: the mod's pictures still show. The mod is gone: its pictures stay.
            PortraitMod kept = PortraitMod.Load(home);
            Require(kept != null && kept.Used && kept.Name == "Fancy & Faces" && kept.From(folder.ToUpperInvariant()) && kept.Codes.Count == 4, "the remembered mod");
            Directory.Delete(folder, true); tiles.Clear();
            FighterPortraits.Load(Path.Combine(root, "no-game"), f.Known, cache, CancellationToken.None, delegate(PortraitInfo i, Bitmap b) { tiles[i.Id] = b == null ? Color.Empty : Center(b); if (b != null) b.Dispose(); }, null, PortraitMod.Load(home));
            Require(IsColor(tiles["001"], Green) && tiles["003"] == Color.Empty, "without a game folder and the mod");
            kept.Used = false; kept.Save(); Require(!PortraitMod.Load(home).Used, "the choice was not kept");
            // Nothing readable: refused, the earlier mod stays.
            string bad = Path.Combine(root, "portrait-lib", "Broken.zip"); ZipBytes(bad, At("Broken/" + Face("001", false, TexNow), new byte[] { 1 }));
            bool refused = false; try { PortraitMod.Make(bad, "Broken", "", home); } catch (IOException) { refused = true; }
            Require(refused && PortraitMod.Load(home).Name == "Fancy & Faces" && Directory.GetDirectories(home).Length == 1, "a mod without readable portraits replaced the earlier one");
            Directory.Delete(Path.Combine(home, PortraitMod.Load(home).Folder), true); Require(PortraitMod.Load(home) == null, "a mod without its pictures");
        }

        private static void CheckPortraitIndex(string root)
        {
            string lib = Path.Combine(root, "portrait-index"), cache = Path.Combine(root, "portrait-index-cache"), previous = Library.IdentityCacheDirectory;
            string faces = Path.Combine(lib, "Faces.zip"), hud = Path.Combine(lib, "Hud.zip"), outfit = Path.Combine(lib, "Outfit.zip"), sound = Path.Combine(lib, "Sound.zip"); Directory.CreateDirectory(lib);
            Zip(faces, "P/" + Face("001", false, TexNow), "P/" + Face("002", false, TexNow)); Zip(hud, "H/natives/stm/product/gui/cmn/lib/part/tex_icon_cart_iam.tex." + TexNow); Zip(outfit, Mesh); Zip(sound, "S/natives/stm/product/sound/a.bnk.2");
            Func<List<LibraryEntry>, string> text = delegate(List<LibraryEntry> l) { return String.Join(" ", l.OrderBy(e => e.Name).Select(e => e.Name + "=" + (e.HasPortraits.HasValue ? e.HasPortraits.Value ? "yes" : "no" : "?"))); };
            try
            {
                Library.IdentityCacheDirectory = cache;
                Require(text(Library.Scan(new[] { lib }, "")) == "Faces=yes Hud=no Outfit=no Sound=no", "scan: " + text(Library.Scan(new[] { lib }, "")));
                string file = Path.Combine(cache, Library.CacheFilename); LibraryIdentityCache records = Json.Read<LibraryIdentityCache>(file);
                foreach (LibraryIdentityRecord r in records.Records) r.HasPortraits = null;   // as an older Manager wrote them
                Json.Write(file, records); Library.IdentityCacheDirectory = Path.Combine(root, "portrait-index-other"); Library.IdentityCacheDirectory = cache;
                List<LibraryEntry> pending, names; int misses = Library.CacheMisses; List<LibraryEntry> quick = Library.ScanQuick(new[] { lib }, "", out pending, out names);
                Require(text(quick) == "Faces=? Hud=? Outfit=? Sound=no" && pending.Count == 3 && quick.All(e => !e.Pending) && Library.CacheMisses == misses, "older index: " + text(quick) + ", " + pending.Count + " queued");
                foreach (LibraryEntry e in pending) { LibraryEntry c = Library.IndexCopy(e); Library.IndexEntry(c, ""); Library.TakeIdentity(e, c); }
                Library.SaveIndex(); Library.IdentityCacheDirectory = Path.Combine(root, "portrait-index-other"); Library.IdentityCacheDirectory = cache;
                quick = Library.ScanQuick(new[] { lib }, "", out pending, out names); Require(text(quick) == "Faces=yes Hud=no Outfit=no Sound=no" && pending.Count == 0, "after the background read: " + text(quick));
            }
            finally { Library.IdentityCacheDirectory = previous; }
        }

        private static string CheckTileSize(string root)
        {
            MethodInfo capture = typeof(MainForm).GetMethod("CaptureView", PrivateInstance), restore = typeof(MainForm).GetMethod("RestoreView", PrivateInstance);
            string file = Path.Combine(root, "view-settings-tiles.json"), notes = "";
            using (Window w = Open(root, null, new Size(1460, 920), TwoLibraries(), TwoLibraryPaths))
            {
                MainForm form = w.Form; FilterPanel panel = Get<FilterPanel>(form, "filterPanel"); FighterGrid grid = panel.Grid, kinds = panel.Kinds;
                form.ShowFilters(true, false); Settle(w.Host);
                Require(panel.TileSize == FighterGrid.DefaultSize && panel.Sizer.Value == panel.TileSize && !panel.VerticalScroll.Visible, w.Context + ": the default size scrolls (" + panel.Body.Height + " of " + panel.ClientSize.Height + ")");
                foreach (FighterCard c in grid.Cards.ToList()) { var b = new Bitmap(FighterPortraits.TileWidth, FighterPortraits.TileHeight); using (Graphics g = Graphics.FromImage(b)) g.Clear(Color.SteelBlue); grid.SetPortrait(c.Code, b, "face"); }
                // Ctrl+wheel: one column per notch, a part of a notch waits; the ends hold.
                Action<Control, int> wheel = delegate(Control c, int delta) { c.GetType().GetMethod("WheelTileSize", PrivateInstance).Invoke(c, new object[] { delta }); Settle(w.Host); };
                int cols = grid.ColumnCount; wheel(panel, 60); Require(grid.ColumnCount == cols, "half a notch"); wheel(panel, 60);
                Require(grid.ColumnCount == cols - 1 && kinds.CardWidth == grid.CardWidth && panel.Sizer.Value == panel.TileSize, "one notch up: " + cols + " to " + grid.ColumnCount + " columns, tiles " + kinds.CardWidth + "/" + grid.CardWidth);
                wheel(panel, -120); Require(grid.ColumnCount == cols, "one notch back: " + grid.ColumnCount);
                for (int i = 0; i < 20; i++) wheel(panel, -120); Require(panel.TileSize == FighterGrid.MinSize, "smallest " + panel.TileSize);
                Require(grid.Cards.All(grid.CardNameFits) && kinds.Cards.Take(3).All(kinds.CardNameFits), "a name is cut on the smallest tiles (" + grid.CardWidth + " px)"); int least = grid.CardWidth;
                for (int i = 0; i < 20; i++) wheel(panel, 120); Require(grid.ColumnCount <= 4 && panel.TileSize <= FighterGrid.MaxSize, "largest " + panel.TileSize + ", " + grid.ColumnCount + " columns"); notes = "cards " + least + " to " + grid.CardWidth + " px";
                // The slider: its ends, its keys.
                Require(panel.Sizer.ValueAt(-50) == FighterGrid.MinSize && panel.Sizer.ValueAt(9999) == FighterGrid.MaxSize, "slider ends");
                panel.TileSize = FighterGrid.DefaultSize; Settle(w.Host); Key(panel.Sizer, Keys.Right); Settle(w.Host); Require(grid.ColumnCount == cols - 1, "slider: Right"); Key(panel.Sizer, Keys.Left); Settle(w.Host); Require(grid.ColumnCount == cols, "slider: Left");
                // While the size moves the cards are stretched, and drawn sharp once it rests.
                MethodInfo paint = typeof(FacetSurface).GetMethod("OnPaint", PrivateInstance); FieldInfo quick = typeof(FighterGrid).GetField("quick", PrivateInstance);
                using (Graphics screen = grid.CreateGraphics()) using (BufferedGraphics buffer = BufferedGraphicsManager.Current.Allocate(screen, new Rectangle(0, 0, grid.Width, DpiMetrics.Px(form, 700))))   // as on screen: the panel shows no more
                {
                    Action draw = delegate { paint.Invoke(grid, new object[] { new PaintEventArgs(buffer.Graphics, new Rectangle(0, 0, grid.Width, DpiMetrics.Px(form, 700))) }); buffer.Render(); };
                    draw(); long most = 0; int moves = 0;
                    for (int size = 60; size <= 130; size += 5) { var one = Stopwatch.StartNew(); panel.TileSize = size; draw(); most = Math.Max(most, one.ElapsedMilliseconds); moves++; }
                    Require((bool)quick.GetValue(grid) && most < 250, "a step of the drag took " + most + " ms, stretched " + quick.GetValue(grid));
                    Pump(delegate { return !(bool)quick.GetValue(grid); }, 10, "sharp cards");
                    Require(grid.Cards.All(c => grid.Rendered(c, false).Size == grid.ItemBounds(0).Size), "a card stayed stretched"); notes += "; " + moves + " drag steps, the slowest " + most + " ms";
                }
                // Every size settles: a second layout changes nothing (a scroll bar coming or going must not flip the columns).
                for (int size = FighterGrid.MinSize; size <= FighterGrid.MaxSize; size += 4)
                {
                    panel.TileSize = size; Settle(w.Host); int width = panel.ClientSize.Width, now = grid.ColumnCount;
                    for (int i = 0; i < 3; i++) { panel.PerformLayout(); Settle(w.Host); Require(panel.ClientSize.Width == width && grid.ColumnCount == now, "size " + size + " does not settle: " + now + " and " + grid.ColumnCount + " columns"); }
                    Require(grid.ItemBounds(now - 1).Right <= grid.ClientSize.Width && grid.Height >= grid.ItemBounds(grid.ItemCount - 1).Bottom && kinds.CardWidth == grid.CardWidth, "size " + size + ": a card outside the grid");
                }
                panel.TileSize = 104; ((ViewPreferences)capture.Invoke(form, null)).Save(file);
            }
            ViewPreferences saved = ViewPreferences.Load(file); Require(saved.TileSize == 104, "saved " + saved.TileSize);
            using (Window w = Open(root, null, new Size(1232, 640), SearchFixture()))
            {
                FilterPanel panel = Get<FilterPanel>(w.Form, "filterPanel");
                foreach (int[] pair in new[] { new[] { 104, 104 }, new[] { 0, FighterGrid.DefaultSize }, new[] { 5, FighterGrid.MinSize }, new[] { 9000, FighterGrid.MaxSize }, new[] { -3, FighterGrid.DefaultSize } })
                { saved.TileSize = pair[0]; restore.Invoke(w.Form, new object[] { saved }); Require(panel.TileSize == pair[1] && panel.Kinds.TileSize == pair[1] && panel.Sizer.Value == pair[1], "restored " + pair[0] + " as " + panel.TileSize); }
                panel.TileSize = FighterGrid.DefaultSize; Require(((ViewPreferences)capture.Invoke(w.Form, null)).TileSize == 0, "the default is kept as a number");
            }
            return notes;
        }

        private static void CheckPortraitModUi(string root)
        {
            Fixture f = MakeGame(root); string zip = Path.Combine(root, "portrait-ui", "Fancy Faces.zip"); ZipBytes(zip, PortraitModFiles());
            var savedNames = MainForm.StageNames;
            try
            {
                using (Window w = Open(root, f.Game, new Size(1232, 640), SearchFixture()))
                {
                    MainForm form = w.Form; FilterPanel panel = Get<FilterPanel>(form, "filterPanel");
                    var entry = new LibraryEntry { SourcePath = zip, Name = "Fancy Faces", Kind = "ZIP" }; Library.IndexEntry(entry, ""); Require(entry.HasPortraits == true, "index");
                    Get<List<LibraryEntry>>(form, "library").Add(entry); Apply(form);
                    System.Windows.Forms.ContextMenuStrip menu = Get<ListView>(form, "modList").ContextMenuStrip, gridMenu = panel.Grid.ContextMenuStrip; MethodInfo opening = typeof(ContextMenuStrip).GetMethod("OnOpening", PrivateInstance);
                    Func<System.Windows.Forms.ContextMenuStrip, bool> open = delegate(System.Windows.Forms.ContextMenuStrip m) { var e = new System.ComponentModel.CancelEventArgs(); opening.Invoke(m, new object[] { e }); return !e.Cancel; };
                    var item = (System.Windows.Forms.ToolStripMenuItem)menu.Items[6];
                    menu.Tag = Get<List<LibraryEntry>>(form, "library")[0]; open(menu); Require(!item.Available, "offered for a mod without portraits");
                    menu.Tag = entry; open(menu); Require(item.Available && item.Text == "Use its portraits here", "library item: " + item.Text);
                    Require(!open(gridMenu), "the tiles' menu opened with nothing to choose");
                    Action wait = delegate { form.WaitPortraitsForTest(30000); }; Func<string, Color> tile = delegate(string code) { Bitmap b = panel.Grid.Cards.Single(c => c.Code == code).Portrait; return b == null ? Color.Empty : Center(b); };
                    form.ShowFilters(true, false); wait(); Require(IsColor(tile("001"), Blue) && IsColor(tile("007"), Green), "the game's");
                    form.ShowFilters(false, false); item.PerformClick(); Require(form.FiltersOpen, "the tiles are not shown"); wait();
                    Require(IsColor(tile("001"), Green) && IsColor(tile("030"), White) && IsColor(tile("007"), Green), "the mod's: " + tile("001"));
                    menu.Tag = entry; open(menu); Require(item.Text == "Portraits from the game", "library item in use: " + item.Text);
                    Require(open(gridMenu) && gridMenu.Items.Count == 2 && gridMenu.Items[0].Text == "Portraits from the game" && gridMenu.Items[1].Text == "Fancy Faces" && !((System.Windows.Forms.ToolStripMenuItem)gridMenu.Items[0]).Checked && ((System.Windows.Forms.ToolStripMenuItem)gridMenu.Items[1]).Checked, "the tiles' menu");
                    // A portrait mod installed meanwhile does not override the choice; back on the game it shows, and goes with its removal.
                    SetLoader(f, true); string loose = Loose(f, Face("001", false, TexNow), Tex(64, 64, 1, White, TexNow));
                    form.EnsurePortraits(true); wait(); Require(IsColor(tile("001"), Green), "an installed mod replaced the chosen one");
                    gridMenu.Items[0].PerformClick(); wait(); Require(IsColor(tile("001"), White) && IsColor(tile("030"), Blue), "back to the game: " + tile("001") + " " + tile("030"));
                    PortraitReport before = form.LastPortraitReport; Bitmap same = panel.Grid.Cards.Single(c => c.Code == "001").Portrait;
                    form.EnsurePortraits(true); wait(); Require(ReferenceEquals(before, form.LastPortraitReport) && ReferenceEquals(same, panel.Grid.Cards.Single(c => c.Code == "001").Portrait), "an unchanged game was read again");
                    File.Delete(loose); form.EnsurePortraits(true); wait(); Require(IsColor(tile("001"), Blue), "removed: " + tile("001"));
                    // The mod is deleted: its pictures stay to choose.
                    File.Delete(zip); open(gridMenu); gridMenu.Items[1].PerformClick(); wait(); Require(IsColor(tile("001"), Green), "a deleted mod's pictures");
                }
            }
            finally { MainForm.StageNames = savedNames; }
        }
    }
}
