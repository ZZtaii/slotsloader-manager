using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 3 Dec 2026 (the user: "be able to easily adjust the name that appears in-game menu so its shorter and meaningful as
    // possible rather than being too long. and also be able to rename/change it easily"). The game shows an extra
    // outfit under the name= of the modinfo.ini in its folder (the loader's g_mod_names, written into the costume
    // pak's name messages; "Mod names in the costume lists" on). The Manager writes that line from the outfit name; a
    // name typed here replaces it there only: the folder, the install record's Name, recipes, presets, history and
    // manager_parts.json keep the outfit name, so nothing else follows a rename. The name is kept in the install record
    // (InstallManifest.GameName) and written again by every reinstall of the outfit (Edit options, Add to outfit).
    // The loader sees the changed file and rebuilds the outfits at the next start; the outfit keeps its slot.
    //
    // Install all variants copies are named by the loader from their path and can't be renamed this way.
    // The game keeps an outfit's costume options choices under its name, so a renamed outfit with options starts on
    // their defaults again once (the window says so).
    internal static class InGameNames
    {
        internal const int Suggested = 24;   // the Costume row shows about this much before it scrolls
        internal const int Longest = 80;
        private const string ManifestName = ".slots-installer.json";

        // One line, without characters the game can't show (< >, control and direction marks), spaces collapsed.
        internal static string Clean(string name)
        {
            string s = Regex.Replace(name ?? "", @"[\u0000-\u001F\u007F<>‎‏‪-‮⁦-⁩]", " ");
            s = Regex.Replace(s, @"\s+", " ").Trim();
            return s.Length > Longest ? s.Substring(0, Longest).TrimEnd() : s;
        }
        // The name the game shows for an outfit the Manager installed
        internal static string Of(InstalledOutfit o) { return o == null ? "" : String.IsNullOrWhiteSpace(o.GameName) ? o.Name : o.GameName; }
        // Why an outfit can't be renamed for the game, or null when it can
        internal static string WhyNot(InstalledOutfit o)
        {
            if (o == null) return "Select an extra outfit.";
            if (o.WholeArchive) return "Install all variants copies are named by Slotsloader from their file name.";
            if (!o.Managed || String.IsNullOrEmpty(o.Folder) || !File.Exists(Path.Combine(o.Folder, ManifestName))) return "Only outfits the Manager installed can be renamed for the game.";
            return null;
        }
        // The game keeps costume options choices under the outfit's name: they go back to their defaults once
        internal static bool HasGameOptions(InstalledOutfit o) { return o != null && ((o.MenuIds != null && o.MenuIds.Count > 0) || (o.Parts != null && o.Parts.Count > 0)); }

        // Sets the name the game shows ("" or the outfit name: the outfit name again). Returns the name now shown.
        internal static string Set(string costumeRoot, InstalledOutfit o, string name)
        {
            string why = WhyNot(o);
            if (why != null) throw new IOException(why);
            string clean = Clean(name);
            string game = clean.Length == 0 || String.Equals(clean, o.Name, StringComparison.Ordinal) ? null : clean;
            using (Installer.AcquireMutation(costumeRoot))
            {
                string manifestPath = Path.Combine(o.Folder, ManifestName);
                InstallManifest m = Json.Read<InstallManifest>(manifestPath);
                if (m == null) throw new IOException("The outfit's install record can't be read.");
                WriteName(o.Folder, game ?? m.Name ?? o.Name);
                m.GameName = game;
                Json.Write(manifestPath, m);
            }
            o.GameName = game;
            return game ?? o.Name;
        }
        // Replaces the name= line of the outfit's modinfo.ini (the first one), every other line kept; a missing file is
        // written with that line alone.
        internal static void WriteName(string folder, string name)
        {
            string path = Path.Combine(folder, "modinfo.ini");
            var lines = File.Exists(path) ? File.ReadAllLines(path).ToList() : new List<string>();
            int at = lines.FindIndex(l => Regex.IsMatch(l, @"^\s*name\s*=", RegexOptions.IgnoreCase));
            string line = "name=" + Clean(name);
            if (at >= 0) lines[at] = line; else lines.Insert(0, line);
            string temp = path + ".tmp";
            if (LinuxPlatform.IsLinux) { Safety.NoReparseChain(path); Safety.NoReparseChain(temp); }   // the host's containment check
            File.WriteAllText(temp, String.Join("\r\n", lines) + "\r\n", new UTF8Encoding(false));
            if (File.Exists(path)) File.Replace(temp, path, null); else File.Move(temp, path);
        }
        // What the game's name message reads now (the name= line), or null
        internal static string Written(string folder)
        {
            string path = Path.Combine(folder ?? "", "modinfo.ini");
            if (!File.Exists(path)) return null;
            foreach (string l in File.ReadAllLines(path)) { Match m = Regex.Match(l, @"^\s*name\s*=(.*)$", RegexOptions.IgnoreCase); if (m.Success) return m.Groups[1].Value.Trim(); }
            return null;
        }
    }

    // "Name in game": every name of one outfit the game shows, one box each: the outfit's name (an outfit the Manager
    // installed), its Install all variants copies, and the rows and options of its costume options menu (GameNameMap).
    // An empty box shows the mod's own name in grey and gives it back. Enter saves, Esc cancels.
    internal sealed class GameNamesForm : Form
    {
        private readonly List<KeyValuePair<NameRow, PaddedTextField>> fields = new List<KeyValuePair<NameRow, PaddedTextField>>();
        private readonly Label count;
        // The rows with the names as typed (null: the mod's own)
        internal List<NameRow> Rows
        {
            get
            {
                // the short name typed is no name (it stays the Manager's pick); the mod's own typed is kept only where a short one would show instead
                return fields.Select(f => { NameRow k = f.Key; string s = InGameNames.Clean(f.Value.Text); return new NameRow { Kind = k.Kind, Key = k.Key, Own = k.Own, Where = k.Where, Default = k.Default, Detail = k.Detail, Given = s.Length == 0 || s == k.Default || (s == k.Own && k.Default == null) ? null : s }; }).ToList();
            }
        }
        internal PaddedTextField FieldForTest(string kind, string key) { return fields.Where(f => f.Key.Kind == kind && f.Key.Key == key).Select(f => f.Value).FirstOrDefault(); }
        internal Label CountForTest { get { return count; } }

        internal GameNamesForm(InstalledOutfit o, List<NameRow> rows)
        {
            // Laid out at 96 DPI and scaled once at the end, docked like the app's other windows (AddedPartsForm): the
            // first build placed everything by hand and was not scaled, so at 150-200% the text overran it (the user,
            // 3 Dec 2026: "that looks pretty bad").
            // 3 Dec 2026 (the user: "make the window longer/bigger so longer text fields can match"): as wide as 860 and
            // as tall as the screen allows (in 96 DPI units, scaled once at the end), so long names show whole.
            const int rowHeight = 38, fixedHeight = 30 + 28 + 34 + 46 + 48 + 28 + 40;   // title, about, count, notes, footer, padding, title bar
            SuspendLayout();
            AutoScaleDimensions = new SizeF(96F, 96F); AutoScaleMode = AutoScaleMode.Dpi;
            Rectangle area = Screen.FromPoint(Cursor.Position).WorkingArea; double scale = Math.Max(1.0, DeviceDpi / 96.0);
            int inner = Math.Max(480, Math.Min(860, (int)(area.Width / scale) - 80)), labelWidth = inner * 36 / 100, fieldLeft = labelWidth + 12, fieldWidth = inner - fieldLeft - 38;
            int visible = Math.Max(160, Math.Min(560, (int)(area.Height / scale) - fixedHeight - 40));
            Text = "Name in game"; StartPosition = FormStartPosition.CenterParent; Name = "gameNamesForm";
            BackColor = Palette.Surface; ForeColor = Palette.Text; Font = Palette.Normal; ShowInTaskbar = false; Padding = new Padding(18, 14, 18, 14);
            MinimizeBox = false; KeyPreview = true;
            AppBranding.Apply(this);
            var title = new Label { UseMnemonic = false, Dock = DockStyle.Top, Height = 30, Font = new Font(UiFonts.Ui, 12F, FontStyle.Bold), AutoEllipsis = true, Text = o.Character + " · " + o.Name };
            var about = new Label { UseMnemonic = false, Dock = DockStyle.Top, Height = 28, ForeColor = Palette.Muted, Font = Palette.Small, AutoEllipsis = true,
                Text = "Shown in the game's costume lists. An empty box keeps the name in grey." };
            var list = new Panel { Dock = DockStyle.Fill, AutoScroll = true, BackColor = Palette.Surface, Name = "gameNamesList" };
            int y = 0; string section = null;
            foreach (NameRow r in rows)
            {
                string heading = r.Kind == NameRow.Outfit ? "OUTFIT" : r.Kind == NameRow.Variant ? "INSTALL ALL VARIANTS COPIES" : r.Kind == NameRow.Group ? "COSTUME OPTIONS ROWS" : "OPTIONS";
                if (heading != section)
                {
                    section = heading; if (y > 0) y += 8;
                    list.Controls.Add(new Label { UseMnemonic = false, Text = heading, Font = Palette.Small, ForeColor = Palette.Muted, Location = new Point(0, y), Size = new Size(fieldLeft + fieldWidth, 22), TextAlign = ContentAlignment.BottomLeft, Tag = "heading" });
                    y += 26;
                }
                list.Controls.Add(new Label { UseMnemonic = false, Text = RowText(r), AutoEllipsis = true, Font = Palette.Small, ForeColor = Palette.Text, TextAlign = ContentAlignment.MiddleLeft, Location = new Point(0, y), Size = new Size(labelWidth, rowHeight - 8) });
                var field = new PaddedTextField { Location = new Point(fieldLeft, y), Size = new Size(fieldWidth, rowHeight - 8), AccessibleName = "Name in game: " + RowText(r), PlaceholderText = r.Default ?? r.Own, Font = Palette.Small, Name = "gameName_" + r.Kind };
                field.Editor.MaxLength = InGameNames.Longest;
                field.Text = r.Given ?? "";
                NameRow row = r;
                field.TextChanged += delegate { UpdateCount(row, field); };
                field.Editor.Enter += delegate { UpdateCount(row, field); };
                list.Controls.Add(field); fields.Add(new KeyValuePair<NameRow, PaddedTextField>(r, field));
                y += rowHeight;
            }
            list.Height = Math.Min(y, visible);
            count = new Label { UseMnemonic = false, Dock = DockStyle.Bottom, Height = 34, Padding = new Padding(0, 6, 0, 0), Font = Palette.Small, ForeColor = Palette.Muted, AutoEllipsis = true, TextAlign = ContentAlignment.BottomLeft, Name = "gameNameCount" };
            var notes = new List<string>();
            if (rows.Any(r => r.Kind == NameRow.Outfit) && InGameNames.HasGameOptions(o)) notes.Add("A new outfit name puts its costume options back to their defaults once in the game.");
            if (rows.Any(r => r.Kind != NameRow.Outfit)) notes.Add("Copies, rows and options need a Slotsloader that reads these names (in testing).");
            else if (InGameNames.HasGameOptions(o)) notes.Add("Its costume options rows are listed here once SF6 has started with it.");
            notes.Add("Applies at the next SF6 start.");
            var after = new Label { UseMnemonic = false, Dock = DockStyle.Bottom, Height = 46, Font = Palette.Small, ForeColor = Palette.Muted, Padding = new Padding(0, 4, 0, 0), Text = String.Join(" ", notes) };
            var footer = new Panel { Dock = DockStyle.Bottom, Height = 48, Padding = new Padding(0, 14, 0, 0) };
            var save = new FlatButton("Save", true) { Width = 100, Dock = DockStyle.Right, Font = Palette.Small, DialogResult = DialogResult.OK, Name = "gameNameSave" };
            var cancel = new FlatButton("Cancel", false) { Width = 96, Dock = DockStyle.Right, Font = Palette.Small, DialogResult = DialogResult.Cancel };
            footer.Controls.Add(cancel); footer.Controls.Add(new Panel { Dock = DockStyle.Right, Width = 8 }); footer.Controls.Add(save);
            Controls.Add(list); Controls.Add(count); Controls.Add(after); Controls.Add(footer); Controls.Add(about); Controls.Add(title);   // the list first: it fills what the others leave
            ClientSize = new Size(inner + Padding.Horizontal, Padding.Vertical + title.Height + about.Height + list.Height + count.Height + after.Height + footer.Height);
            AcceptButton = save; CancelButton = cancel;
            Shown += delegate { if (fields.Count > 0) { fields[0].Value.Focus(); fields[0].Value.Editor.SelectAll(); } };
            if (fields.Count > 0) UpdateCount(fields[0].Key, fields[0].Value);
            DarkTheme.Apply(this); ResumeLayout(true); PerformAutoScale();
            // 1.8: a wider window widens the boxes, a taller one shows more of them
            Action fit = delegate
            {
                int width = list.ClientSize.Width - DpiMetrics.Px(this, 4) - (list.VerticalScroll.Visible ? 0 : DpiMetrics.Px(this, 18)), words = width * 36 / 100, at = words + DpiMetrics.Px(this, 12);
                if (width <= 0) return;
                foreach (Control c in list.Controls) { if (c is PaddedTextField) c.SetBounds(at, 0, width - at, 0, BoundsSpecified.X | BoundsSpecified.Width); else c.Width = (c.Tag as string) == "heading" ? width : words; }
            };
            fit(); list.Resize += delegate { fit(); };
            RememberedSize.Attach(this, new Size(480, 340));
        }
        // The row's words beside its box: the slot and the end of a copy's long label, the row an option is in
        internal static string RowText(NameRow r)
        {
            if (r.Kind == NameRow.Outfit) return "Outfit name";
            if (r.Kind == NameRow.Variant)
            {
                string label = r.Own ?? ""; int dash = label.LastIndexOf(" - ", StringComparison.Ordinal), slash = label.LastIndexOf('/');
                string tail = !String.IsNullOrEmpty(r.Detail) ? r.Detail : dash >= 0 ? label.Substring(dash + 3) : slash >= 0 ? label.Substring(slash + 1) : label;
                return String.IsNullOrEmpty(r.Where) ? tail : r.Where + " · " + tail;
            }
            if (r.Kind == NameRow.Option && !String.IsNullOrEmpty(r.Where)) return r.Where + ": " + r.Own;
            return r.Own ?? "";
        }
        private void UpdateCount(NameRow r, PaddedTextField field)
        {
            string s = InGameNames.Clean(field.Text); int n = s.Length;
            count.Text = n == 0 ? (r.Default != null ? "Empty: the Manager's short name, \"" + r.Default + "\"" : "Empty: the mod's own name, \"" + r.Own + "\"") : n + (n == 1 ? " character" : " characters") + (n > InGameNames.Suggested ? ", long: it scrolls in the game" : "");
            count.ForeColor = n > InGameNames.Suggested ? Palette.Accent : Palette.Muted;
        }
    }
}
