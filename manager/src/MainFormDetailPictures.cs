using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 4 Dec 2026 (the user: "im also aiming for a preview image too to understand better what the mod is quickly, same
    // for variants"; layout A of the mockups: the picture beside the title, a small one in each variant row, the header
    // picture following the row under the pointer). The pictures are the mod's own, read the way the Mod library reads
    // them (ModPackage.PreviewBytes): an Install all variants copy, a manual archive or folder from where it is, a managed
    // outfit or replacement from its mod in the library. A variant's picture is that of the option its label names
    // (VariantOptionId), or of that option's parent; a variant without one shows an empty box. Without a mod picture the
    // fighter's portrait (the Mod library's) stands in; with neither the picture column is not shown.
    internal sealed class DetailPicture : Control
    {
        private Image image;
        internal Image Image { get { return image; } set { if (image == value) return; image = value; Cursor = image != null ? Cursors.Hand : Cursors.Default; Invalidate(); } }   // not owned; a click opens it large
        internal DetailPicture()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
            BackColor = Palette.Surface; TabStop = false; AccessibleRole = AccessibleRole.Graphic; AccessibleName = "Mod picture";
        }
        internal int FrameHeight { get { return DpiMetrics.Px(this, 96); } }
        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.Clear(BackColor);
            var frame = new Rectangle(0, 0, Width, Math.Min(Height, FrameHeight));
            int radius = DpiMetrics.Px(this, 6);
            Glyphs.FillRounded(e.Graphics, Palette.Raised, frame, radius);
            if (image != null) DrawCover(e.Graphics, image, frame, radius);
        }
        // The picture scaled to fill `frame` inside rounded corners, cropped at the sides, or at the bottom for a tall
        // one (a fighter's face is near the top).
        internal static void DrawCover(Graphics g, Image image, Rectangle frame, float radius)
        {
            if (image == null || frame.Width <= 0 || frame.Height <= 0) return;
            try
            {
                double scale = Math.Max((double)frame.Width / image.Width, (double)frame.Height / image.Height);
                double w = frame.Width / scale, h = frame.Height / scale;
                var source = new RectangleF((float)((image.Width - w) / 2), (float)((image.Height - h) * 0.2), (float)w, (float)h);
                GraphicsState state = g.Save();
                try
                {
                    using (GraphicsPath clip = Glyphs.Rounded(frame, radius))
                    {
                        g.SetClip(clip, CombineMode.Intersect);
                        g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                        g.DrawImage(image, frame, source, GraphicsUnit.Pixel);
                    }
                }
                finally { g.Restore(state); }
            }
            catch (ArgumentException) { }   // an image disposed under us draws nothing
        }
    }

    internal sealed partial class MainForm
    {
        private Panel installedHeader, headerGap;
        private DetailPicture detailPicture;
        private bool detailPictureShown, picturesLoading;
        private int pictureTicket;
        private readonly Dictionary<string, Image> pictureCache = new Dictionary<string, Image>(StringComparer.OrdinalIgnoreCase);   // null: no picture
        private readonly List<string> pictureOrder = new List<string>();
        private Image modPicture;   // the header's own picture; a hovered variant's shows over it
        private readonly Dictionary<string, Image> variantPictures = new Dictionary<string, Image>(StringComparer.Ordinal);   // label -> picture, the shown outfit's
        private bool variantPicturesWanted;
        // 4 Dec 2026 (the user: "if one clicks that image, it opens up normally like it does in the library"): what the
        // header picture was read from, so a click opens it at full size (the header keeps a small copy).
        private string pictureSource, pictureOption;
        private bool modPictureFromMod;
        private ModPackage picturePackage;   // the selection's package once the pool thread read it
        private const int PictureLongSide = 640, ThumbLongSide = 320, PicturesKept = 64;
        internal Image DetailPictureForTest { get { return detailPicture == null ? null : detailPicture.Image; } }
        internal bool DetailPictureShownForTest { get { return detailPictureShown; } }
        internal void WaitPicturesForTest(int milliseconds)
        {
            var clock = System.Diagnostics.Stopwatch.StartNew();
            while (picturesLoading && clock.ElapsedMilliseconds < milliseconds) { Application.DoEvents(); Thread.Sleep(10); }
        }

        private Panel BuildInstalledHeader()
        {
            installedHeader = new Panel { Dock = DockStyle.Top, Height = 104, Name = "installedHeader" };
            detailPicture = new DetailPicture { Dock = DockStyle.Left, Width = 76, Visible = false, Name = "detailPicture" };
            headerGap = new Panel { Dock = DockStyle.Left, Width = 14, Visible = false };
            var text = new Panel { Dock = DockStyle.Fill };
            text.Controls.Add(installedChips); text.Controls.Add(installedTitle);   // the title docks first (highest index)
            installedHeader.Controls.Add(text); installedHeader.Controls.Add(headerGap); installedHeader.Controls.Add(detailPicture);
            detailPicture.Click += delegate { EnlargeDetailPicture(); };
            installedTitle.SizeChanged += delegate { FitInstalledHeader(); };
            installedChips.SizeChanged += delegate { FitInstalledHeader(); };
            dpiLayouts.Add(FitInstalledHeader);
            if (variantList != null) variantList.HoverChanged += ShowHoveredVariant;
            return installedHeader;
        }
        // As tall as the title and chips, or the picture when it is taller.
        private void FitInstalledHeader()
        {
            if (installedHeader == null) return;
            int wanted = Math.Max(installedTitle.Height + installedChips.Height, detailPictureShown ? Px(96) : 0) + Px(4);
            if (installedHeader.Height != wanted) installedHeader.Height = wanted;
        }
        private void SetPictureShown(bool shown)
        {
            if (detailPicture == null) return;
            detailPictureShown = shown; detailPicture.Visible = shown; headerGap.Visible = shown;
            FitInstalledHeader();
        }
        // Every selection starts without a picture; one outfit or replacement asks for its own below.
        private void HideDetailPicture()
        {
            if (detailPicture == null) return;
            pictureTicket++; picturesLoading = false;
            modPicture = null; detailPicture.Image = null; SetPictureShown(false);
            pictureSource = pictureOption = null; modPictureFromMod = false; picturePackage = null;
            variantPictures.Clear(); variantPicturesWanted = false; ApplyVariantPictures();
        }

        private void ShowOutfitPicture(InstalledOutfit outfit)
        {
            string source = null;
            if (!outfit.Managed && PathThere(outfit.Folder)) source = outfit.Folder;   // a copy or a manual mod is read where it is
            else if (PathThere(outfit.SourcePath)) source = outfit.SourcePath;
            List<string> labels = variantsOutfit == outfit && outfit.Variants != null ? variantStates.Select(v => v.Label).ToList() : new List<string>();
            RequestPictures(source, outfit.Managed ? LastOption(outfit.SelectedIds) : null, CharacterCode(outfit.Character), labels);
        }
        private void ShowReplacementPicture(GameModRow row)
        {
            if (row.Mod == null || LoaderCostumePak.IsLoaderMod(row.Mod)) return;
            string codes = (row.Mod.Affects ?? "") + " " + String.Join(" ", row.Mod.Files.Take(20).Select(f => f.Path));
            Match code = Regex.Match(codes, @"esf(\d{3})(?!\d)", RegexOptions.IgnoreCase);
            RequestPictures(PathThere(row.Mod.SourcePath) ? row.Mod.SourcePath : null, LastOption(row.Mod.SelectedIds), code.Success && code.Groups[1].Value != "000" ? code.Groups[1].Value : null, new List<string>());
        }
        private void ShowFluffyPicture(GameModRow row)
        {
            if (row.Fluffy != null && PathThere(row.Fluffy.Root)) RequestPictures(row.Fluffy.Root, null, null, new List<string>());
        }
        private static bool PathThere(string path)
        {
            try { return !String.IsNullOrEmpty(path) && (File.Exists(path) || Directory.Exists(path)); }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return false; }
        }
        private static string LastOption(List<string> ids) { return ids == null ? null : ids.LastOrDefault(id => !String.IsNullOrEmpty(id)); }
        private static string CharacterCode(string character)
        {
            return Characters.ByCode.Where(kv => String.Equals(kv.Value, character, StringComparison.OrdinalIgnoreCase)).Select(kv => kv.Key).FirstOrDefault();
        }
        private static string PictureStamp(string path)
        {
            try
            {
                if (File.Exists(path)) { var f = new FileInfo(path); return f.Length + ":" + f.LastWriteTimeUtc.Ticks; }
                if (Directory.Exists(path)) return "d:" + Directory.GetLastWriteTimeUtc(path).Ticks;
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; }
            return "";
        }

        // Shows what is known at once (a cached picture, the portrait) and reads the rest on a pool thread; a later
        // selection makes an earlier answer stale (the ticket).
        private void RequestPictures(string source, string option, string code, List<string> labels)
        {
            if (detailPicture == null) return;
            int ticket = ++pictureTicket;
            string stamp = source == null ? "" : PictureStamp(source);
            string headKey = source == null ? null : "mod|" + source + "|" + stamp + "|" + (option ?? "*");
            Image portrait = Portrait(code), head = null;
            bool haveHead = headKey == null || pictureCache.TryGetValue(headKey, out head);
            variantPicturesWanted = source != null && labels.Count > 0;
            variantPictures.Clear();
            var missing = new List<string>();
            foreach (string label in labels)
            {
                Image p;
                if (pictureCache.TryGetValue(VariantKey(source, stamp, label), out p)) { if (p != null) variantPictures[label] = p; }
                else missing.Add(label);
            }
            modPicture = head ?? portrait;
            pictureSource = source; pictureOption = option; modPictureFromMod = head != null; picturePackage = null;
            detailPicture.Image = modPicture;
            picturesLoading = !haveHead || missing.Count > 0;
            SetPictureShown(modPicture != null || picturesLoading);
            ApplyVariantPictures();
            if (!picturesLoading) return;
            string sevenZip = config.SevenZipPath;
            ThreadPool.QueueUserWorkItem(delegate
            {
                ModPackage package = null;
                try { package = PackageReader.Load(source, sevenZip, false); }
                catch (Exception ex) { try { Program.Log(ex); } catch { } }
                if (package != null)
                {
                    ModPackage read = package;
                    try { BeginInvoke((MethodInvoker)delegate { if (ticket == pictureTicket) picturePackage = read; }); }
                    catch (InvalidOperationException) { }
                }
                if (!haveHead)
                {
                    Image read = null;
                    try { if (package != null) read = Scaled(RecipeBuilderForm.ReadPreview(package, option, sevenZip), PictureLongSide); }
                    catch (Exception ex) { try { Program.Log(ex); } catch { } }
                    PostPicture(ticket, headKey, null, read);
                }
                var byOption = new Dictionary<string, Image>(StringComparer.OrdinalIgnoreCase);
                foreach (string label in missing)
                {
                    if (ticket != pictureTicket) break;
                    Image read = null;
                    try
                    {
                        string id = package == null ? null : OwnPictureOption(package, VariantOptionId(package, label));
                        if (id != null && !byOption.TryGetValue(id, out read)) { read = Scaled(RecipeBuilderForm.ReadPreview(package, id, sevenZip), ThumbLongSide); byOption[id] = read; }
                    }
                    catch (Exception ex) { try { Program.Log(ex); } catch { } }
                    PostPicture(ticket, VariantKey(source, stamp, label), label, read);
                }
                PostPicture(ticket, null, null, null);   // done
            });
        }
        private static string VariantKey(string source, string stamp, string label) { return "variant|" + source + "|" + stamp + "|" + label; }
        // One answer from the pool thread: the header's (label null), a variant's, or the end (key null).
        private void PostPicture(int ticket, string key, string label, Image image)
        {
            try
            {
                BeginInvoke((MethodInvoker)delegate
                {
                    if (key != null) AddPicture(key, image);   // shared pictures (several labels) are added once by reference
                    if (ticket != pictureTicket || IsDisposed) return;
                    if (key == null) { picturesLoading = false; if (modPicture == null) SetPictureShown(false); ApplyVariantPictures(); return; }
                    if (label == null) { if (image != null) modPictureFromMod = true; modPicture = image ?? modPicture; detailPicture.Image = modPicture; SetPictureShown(modPicture != null || picturesLoading); return; }
                    if (image != null) variantPictures[label] = image;
                    ApplyVariantPictures();
                });
            }
            catch (InvalidOperationException) { }   // the window closed meanwhile; the images go with the GC
        }
        private void AddPicture(string key, Image image)
        {
            if (pictureCache.ContainsKey(key)) return;
            pictureCache[key] = image; pictureOrder.Add(key);
            while (pictureOrder.Count > PicturesKept)
            {
                string oldest = pictureOrder[0]; pictureOrder.RemoveAt(0);
                Image gone; if (!pictureCache.TryGetValue(oldest, out gone)) continue;
                pictureCache.Remove(oldest);
                // Never dispose a picture still shown or held under another key (variants share their option's).
                if (gone != null && gone != modPicture && gone != detailPicture.Image && !variantPictures.Values.Contains(gone) && !pictureCache.Values.Contains(gone)) gone.Dispose();
            }
        }
        private Image Portrait(string code)
        {
            if (String.IsNullOrEmpty(code) || filterPanel == null) return null;
            string key = "portrait|" + code; Image cached;
            if (pictureCache.TryGetValue(key, out cached) && cached != null) return cached;
            FighterCard card = filterPanel.Grid.Cards.FirstOrDefault(c => c.Code == code && c.Portrait != null);
            if (card == null) return null;
            Image copy = (Bitmap)card.Portrait.Clone(); pictureCache.Remove(key); pictureOrder.Remove(key); AddPicture(key, copy);
            return copy;
        }
        private static Image Scaled(Image full, int longSide)
        {
            if (full == null || Math.Max(full.Width, full.Height) <= longSide) return full;
            using (full)
            {
                double scale = (double)longSide / Math.Max(full.Width, full.Height);
                var small = new Bitmap(Math.Max(1, (int)(full.Width * scale)), Math.Max(1, (int)(full.Height * scale)));
                using (Graphics g = Graphics.FromImage(small)) { g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.DrawImage(full, 0, 0, small.Width, small.Height); }
                return small;
            }
        }

        // The variant rows take the pictures known so far; rows wait in a muted box while the rest load, and the rows
        // go back to their plain height when the mod has none.
        private void ApplyVariantPictures()
        {
            if (variantList == null) return;
            variantList.Pictures = variantPicturesWanted && (picturesLoading || variantPictures.Count > 0);
            foreach (VariantList.Row row in variantList.Rows) { Image p; row.Picture = variantPictures.TryGetValue(row.Label, out p) ? p : null; }
            variantList.RepaintPictures();
        }
        private Image VariantPicture(string label) { Image p; return label != null && variantPictures.TryGetValue(label, out p) ? p : null; }

        // A click on the header picture: the Mod library's preview window. The mod's own picture is read again at full
        // size (the header holds a copy at most 640 wide); a fighter portrait opens as it is.
        private void EnlargeDetailPicture()
        {
            Image shown = detailPicture == null ? null : detailPicture.Image;
            if (shown == null || Program.Headless) return;
            Image full = shown == modPicture && modPictureFromMod ? FullModPicture() : null;
            using (Image copy = full ?? new Bitmap(shown))
            using (Form viewer = CreatePreviewForm(copy, installedTitle.Text)) viewer.ShowDialog(this);
        }
        internal Image FullModPicture()
        {
            if (pictureSource == null) return null;
            Cursor previous = Cursor; Cursor = Cursors.WaitCursor;
            try
            {
                string sevenZip = config.SevenZipPath;
                ModPackage package = picturePackage ?? PackageReader.Load(pictureSource, sevenZip, false);
                string id = pictureOption;
                if (id == null) { try { id = Composer.DefaultSelection(package, false).FirstOrDefault(); } catch (Exception ex) { if (ex is OutOfMemoryException) throw; } }
                using (PreviewImageResult decoded = PreviewImageResult.Decode(package.PreviewBytes(id, sevenZip))) return decoded.TakeImage();
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return null; }
            finally { Cursor = previous; }
        }
        private void ShowHoveredVariant(int index)
        {
            if (detailPicture == null || !detailPictureShown) return;
            Image picture = index >= 0 && index < variantList.Rows.Count ? variantList.Rows[index].Picture : null;
            detailPicture.Image = picture ?? modPicture;
        }

        // The option a variant label names: Slotsloader joins the names of the options a variant is made of ("Ingrid
        // C1 Bare Legs Bundle - 03 C1 Shoes - Ingrid C1 Bare Legs - Hood - Full - C1 Shoes"), so the option whose name
        // (or folder name) ends latest in the label, as whole words, is the most specific one; the longer name wins a tie.
        internal static string VariantOptionId(ModPackage package, string label)
        {
            string best = null, text = label ?? ""; int bestEnd = -1, bestLength = -1;
            foreach (ModComponent c in package.Components)
            {
                string id = (c.Id ?? "").Replace('\\', '/').TrimEnd('/');
                foreach (string raw in new[] { c.Name, id.Substring(id.LastIndexOf('/') + 1) })
                {
                    string name = (raw ?? "").Trim(); if (name.Length == 0) continue;
                    int at = text.LastIndexOf(name, StringComparison.OrdinalIgnoreCase);
                    if (at < 0 || !WordEdge(text, at - 1) || !WordEdge(text, at + name.Length)) continue;
                    int end = at + name.Length;
                    if (end > bestEnd || (end == bestEnd && name.Length > bestLength)) { best = c.Id; bestEnd = end; bestLength = name.Length; }
                }
            }
            return best;
        }
        private static bool WordEdge(string text, int i) { return i < 0 || i >= text.Length || text[i] == ' ' || text[i] == '-' || text[i] == '/' || text[i] == '_'; }
        // The option itself or the nearest parent with a picture of its own (never the mod's first picture: every
        // variant would show the same one), or null.
        private static string OwnPictureOption(ModPackage package, string id)
        {
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            ModComponent c = id == null ? null : package.Find(id);
            while (c != null && seen.Add(c.Id ?? ""))
            {
                if (!String.IsNullOrEmpty(c.PreviewEntry)) return c.Id;
                c = c.ParentId == null ? null : package.Find(c.ParentId);
            }
            return null;
        }
    }
}
