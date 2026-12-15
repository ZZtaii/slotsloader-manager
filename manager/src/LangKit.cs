using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Xml;

namespace SlotsInstaller
{
    // 1.3: translation kits (tools/lang/kit.py writes them): a spreadsheet with an ID, English and Translation column
    // on a "Translate" sheet and the language's code, names and credits on an "About" sheet. Gear → Language → Add a
    // translation file reads one here and keeps it in Data\lang\<code>.txt (the catalogue format, en:/tr: lines): a
    // translator sees their text in the Manager before sending the file back, and anyone can use a community
    // translation. It is listed beside the built-in language (if any) and stays through updates. A file never runs anything: it only
    // supplies text, and an entry naming a {n} the English doesn't fill is left out (Lang.Fits).
    internal static class LangKit
    {
        internal sealed class Kit
        {
            internal string Code = "", Name = "", EnglishName = "", Credits = "";
            internal readonly List<KeyValuePair<string, string>> Pairs = new List<KeyValuePair<string, string>>();
            internal readonly List<int> MismatchedRows = new List<int>();   // a {n} the English doesn't have (spreadsheet row, or .txt line)
            internal bool IsText;   // a .txt catalogue: MismatchedRows are line numbers
            internal int Rows;
        }

        private const long MaxFileBytes = 64L * 1024 * 1024, MaxPartBytes = 128L * 1024 * 1024;
        private const string Sheet = "Translate", About = "About";

        internal static string Folder { get { return Path.Combine(AppConfig.DataDir, "lang"); } }

        // ---- reading ------------------------------------------------------------------------------------------------

        // A kit (.xlsx) or a catalogue (.txt, as in lang/<code>.txt). Throws InvalidDataException with a reason.
        internal static Kit Read(string path)
        {
            var info = new FileInfo(path);
            if (!info.Exists) throw new FileNotFoundException("The file is gone: " + path);
            if (info.Length > MaxFileBytes) throw new InvalidDataException("The file is too large for a translation (" + info.Length / (1024 * 1024) + " MB).");
            return path.EndsWith(".txt", StringComparison.OrdinalIgnoreCase) ? ReadCatalogue(path) : ReadSpreadsheet(path);
        }

        private static Kit ReadCatalogue(string path)
        {
            var kit = new Kit();
            string text = File.ReadAllText(path, Encoding.UTF8);
            foreach (string raw in text.Split('\n').Take(12))
            {
                string line = raw.TrimEnd('\r');
                Header(line, "# language:", ref kit.Code); Header(line, "# name:", ref kit.Name);
                Header(line, "# english:", ref kit.EnglishName); Header(line, "# credits:", ref kit.Credits);
                Match m = Regex.Match(line, @"^# Slotsloader Manager interface text: (.+) \(([^)]+)\)$");
                if (m.Success) { if (kit.Code.Length == 0) kit.Code = m.Groups[2].Value; if (kit.EnglishName.Length == 0) kit.EnglishName = m.Groups[1].Value; }
            }
            if (kit.Code.Length == 0) kit.Code = Path.GetFileNameWithoutExtension(path);
            kit.Code = Lang.CanonicalCode(kit.Code);
            Lang.Language known = Lang.Available.FirstOrDefault(l => l.Code == kit.Code);
            if (kit.Name.Length == 0) kit.Name = known != null ? known.Name : kit.EnglishName;
            kit.IsText = true;
            string[] lines = text.Split('\n');
            int searchFrom = 0;
            foreach (var p in Lang.Parse(text))
            {
                kit.Rows++;
                if (Lang.Fits(p.Key, p.Value)) { kit.Pairs.Add(p); continue; }
                string tr = "tr: " + p.Value.Replace("\r\n", "\\n").Replace("\n", "\\n");   // the entry's own line, for the message
                int at = Array.FindIndex(lines, searchFrom, l => l.TrimEnd('\r') == tr);
                if (at >= 0) searchFrom = at + 1;
                kit.MismatchedRows.Add(at >= 0 ? at + 1 : kit.Rows);
            }
            return kit;
        }

        private static void Header(string line, string label, ref string value)
        {
            if (line.StartsWith(label, StringComparison.OrdinalIgnoreCase)) value = line.Substring(label.Length).Trim();
        }

        private static Kit ReadSpreadsheet(string path)
        {
            ZipArchive zip;
            try { zip = ZipFile.OpenRead(path); }
            catch (InvalidDataException) { throw new InvalidDataException("This isn't an .xlsx spreadsheet. Save the kit as Excel (.xlsx) and try again."); }
            using (zip)
            {
                Dictionary<string, string> sheets = SheetPaths(zip);
                string translate;
                if (!sheets.TryGetValue(Sheet, out translate)) throw new InvalidDataException("This spreadsheet has no \"Translate\" sheet, so it isn't a Slotsloader Manager translation kit.");
                List<string> strings = SharedStrings(zip);
                var kit = new Kit();
                string about;
                if (sheets.TryGetValue(About, out about))
                {
                    foreach (var row in Cells(zip, about, strings))
                    {
                        string label, value;
                        if (!row.Value.TryGetValue(0, out label) || !row.Value.TryGetValue(1, out value)) continue;
                        value = value.Trim();
                        switch (label.Trim())
                        {
                            case "Language code": kit.Code = value; break;
                            case "Language name in the language itself": kit.Name = value; break;
                            case "Language name in English": kit.EnglishName = value; break;
                            case "Translated by": kit.Credits = value; break;
                        }
                    }
                }
                int id = -1, en = -1, tr = -1;
                foreach (var row in Cells(zip, translate, strings))
                {
                    if (en < 0)   // the header row: the columns by name, wherever a translator moved them
                    {
                        foreach (var cell in row.Value)
                        {
                            string h = cell.Value.Trim();
                            if (h == "ID") id = cell.Key; else if (h == "English") en = cell.Key; else if (h == "Translation") tr = cell.Key;
                        }
                        if (en < 0 || tr < 0) throw new InvalidDataException("The \"Translate\" sheet needs its English and Translation columns.");
                        continue;
                    }
                    string english, text;
                    if (!row.Value.TryGetValue(en, out english)) continue;
                    if (!row.Value.TryGetValue(tr, out text)) text = "";
                    english = english.Replace("\r\n", "\n"); text = text.Replace("\r\n", "\n").Trim();
                    kit.Rows++;
                    if (english.Trim().Length == 0 || text.Length == 0 || text == english.Trim()) continue;
                    if (!Lang.Fits(english, text)) { kit.MismatchedRows.Add(row.Key); continue; }
                    kit.Pairs.Add(new KeyValuePair<string, string>(english, text));
                }
                return kit;
            }
        }

        // Sheet name → the part holding it (xl/workbook.xml and its relationships).
        private static Dictionary<string, string> SheetPaths(ZipArchive zip)
        {
            var ids = new Dictionary<string, string>(StringComparer.Ordinal);
            using (XmlReader r = Part(zip, "xl/_rels/workbook.xml.rels"))
                while (r != null && r.Read())
                    if (r.NodeType == XmlNodeType.Element && r.LocalName == "Relationship")
                    {
                        string target = (r.GetAttribute("Target") ?? "").Replace('\\', '/');
                        target = target.StartsWith("/", StringComparison.Ordinal) ? target.TrimStart('/') : "xl/" + target;
                        ids[r.GetAttribute("Id") ?? ""] = target;
                    }
            var sheets = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            using (XmlReader r = Part(zip, "xl/workbook.xml"))
            {
                if (r == null) throw new InvalidDataException("This spreadsheet has no workbook part.");
                while (r.Read())
                    if (r.NodeType == XmlNodeType.Element && r.LocalName == "sheet")
                    {
                        string rid = null;
                        for (bool more = r.MoveToFirstAttribute(); more; more = r.MoveToNextAttribute())
                            if (r.LocalName == "id") rid = r.Value;
                        r.MoveToElement();
                        string target, name = r.GetAttribute("name") ?? "";
                        if (rid != null && ids.TryGetValue(rid, out target) && !sheets.ContainsKey(name)) sheets[name] = target;
                    }
            }
            return sheets;
        }

        private static List<string> SharedStrings(ZipArchive zip)
        {
            var list = new List<string>();
            using (XmlReader r = Part(zip, "xl/sharedStrings.xml"))
            {
                if (r == null) return list;
                while (r.Read())
                    if (r.NodeType == XmlNodeType.Element && r.LocalName == "si") list.Add(RichText(r));
            }
            return list;
        }

        // The text of an <si> or <is> element: its <t> runs, without the phonetic guides (<rPh>) Japanese Excel adds.
        private static string RichText(XmlReader r)
        {
            if (r.IsEmptyElement) return "";
            var b = new StringBuilder();
            int depth = r.Depth, phonetic = 0;
            while (r.Read() && r.Depth > depth)
            {
                if (r.NodeType == XmlNodeType.Element && r.LocalName == "rPh" && !r.IsEmptyElement) phonetic = r.Depth;
                else if (r.NodeType == XmlNodeType.EndElement && phonetic > 0 && r.Depth == phonetic) phonetic = 0;
                else if (phonetic == 0 && (r.NodeType == XmlNodeType.Text || r.NodeType == XmlNodeType.SignificantWhitespace || r.NodeType == XmlNodeType.Whitespace || r.NodeType == XmlNodeType.CDATA)) b.Append(r.Value);
            }
            return Decode(b.ToString());
        }

        // Rows (by row number) of column index → text.
        private static IEnumerable<KeyValuePair<int, Dictionary<int, string>>> Cells(ZipArchive zip, string part, List<string> strings)
        {
            using (XmlReader r = Part(zip, part))
            {
                if (r == null) yield break;
                int rowNumber = 0;
                Dictionary<int, string> row = null;
                while (r.Read())
                {
                    if (r.NodeType == XmlNodeType.Element && r.LocalName == "row")
                    {
                        if (row != null) yield return new KeyValuePair<int, Dictionary<int, string>>(rowNumber, row);
                        int n; rowNumber = Int32.TryParse(r.GetAttribute("r"), NumberStyles.Integer, CultureInfo.InvariantCulture, out n) ? n : rowNumber + 1;
                        row = new Dictionary<int, string>();
                        if (r.IsEmptyElement) { yield return new KeyValuePair<int, Dictionary<int, string>>(rowNumber, row); row = null; }
                    }
                    else if (r.NodeType == XmlNodeType.Element && r.LocalName == "c" && row != null)
                    {
                        int column = Column(r.GetAttribute("r"), row.Count == 0 ? 0 : row.Keys.Max() + 1);
                        string type = r.GetAttribute("t") ?? "", value = null;
                        if (!r.IsEmptyElement)
                        {
                            int depth = r.Depth;
                            while (r.Read() && r.Depth > depth)
                            {
                                if (r.NodeType != XmlNodeType.Element) continue;
                                if (r.LocalName == "v") value = r.ReadElementContentAsString();
                                else if (r.LocalName == "is") value = RichText(r);
                                if (r.Depth <= depth) break;
                            }
                        }
                        if (value == null) continue;
                        if (type == "s") { int i; value = Int32.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out i) && i >= 0 && i < strings.Count ? strings[i] : ""; }
                        else if (type == "str" || type == "inlineStr") value = Decode(value);
                        row[column] = value;
                    }
                }
                if (row != null) yield return new KeyValuePair<int, Dictionary<int, string>>(rowNumber, row);
            }
        }

        private static int Column(string reference, int fallback)
        {
            if (String.IsNullOrEmpty(reference)) return fallback;
            int n = 0, i = 0;
            for (; i < reference.Length && Char.IsLetter(reference[i]); i++) n = n * 26 + (Char.ToUpperInvariant(reference[i]) - 'A' + 1);
            return i == 0 ? fallback : n - 1;
        }

        // Excel writes characters XML can't hold as _xHHHH_.
        private static string Decode(string s)
        {
            return s.IndexOf("_x", StringComparison.Ordinal) < 0 ? s : Regex.Replace(s, "_x([0-9A-Fa-f]{4})_", m => ((char)Int32.Parse(m.Groups[1].Value, NumberStyles.HexNumber, CultureInfo.InvariantCulture)).ToString());
        }

        private static XmlReader Part(ZipArchive zip, string name)
        {
            ZipArchiveEntry entry = zip.GetEntry(name) ?? zip.Entries.FirstOrDefault(e => String.Equals(e.FullName.Replace('\\', '/'), name, StringComparison.OrdinalIgnoreCase));
            if (entry == null) return null;
            if (entry.Length > MaxPartBytes) throw new InvalidDataException("This spreadsheet is too large for a translation.");
            var settings = new XmlReaderSettings { DtdProcessing = DtdProcessing.Prohibit, XmlResolver = null, IgnoreComments = true, CloseInput = true, MaxCharactersInDocument = MaxPartBytes };
            return XmlReader.Create(entry.Open(), settings);
        }

        // ---- keeping it ---------------------------------------------------------------------------------------------

        // Data\lang\<code>.txt, read by Lang.Load in place of the built-in text. Returns the language it adds.
        internal static Lang.Language Install(Kit kit, string sourceName)
        {
            kit.Code = Lang.CanonicalCode(kit.Code);
            if (!Lang.ValidCode(kit.Code)) throw new InvalidDataException("The About sheet needs a language code, such as de, pt-BR or ko" + (kit.Code.Length > 0 ? " (it says \"" + kit.Code + "\")." : "."));
            if (kit.Name.Length == 0) throw new InvalidDataException("The About sheet needs the language's name as it should appear in the Language menu.");
            if (kit.Pairs.Count == 0) throw new InvalidDataException("The file has no translated text yet.");
            Directory.CreateDirectory(Folder);
            var b = new StringBuilder();
            b.Append("# language: ").Append(OneLine(kit.Code)).Append('\n');
            b.Append("# name: ").Append(OneLine(kit.Name)).Append('\n');
            b.Append("# english: ").Append(OneLine(kit.EnglishName)).Append('\n');
            b.Append("# credits: ").Append(OneLine(kit.Credits)).Append('\n');
            b.Append("# from: ").Append(OneLine(sourceName)).Append(", ").Append(DateTime.Now.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture)).Append('\n');
            foreach (var p in kit.Pairs) b.Append("en: ").Append(Escape(p.Key)).Append('\n').Append("tr: ").Append(Escape(p.Value)).Append('\n');
            string target = Path.Combine(Folder, kit.Code + ".txt"), temp = target + ".tmp";
            File.WriteAllText(temp, b.ToString(), new UTF8Encoding(false));
            if (File.Exists(target)) File.Replace(temp, target, null); else File.Move(temp, target);
            Lang.ForgetLanguages();
            return Lang.Available.FirstOrDefault(l => l.Id == Lang.FilePrefix + kit.Code);
        }

        // The translators' files kept so far, as languages (Lang.FindLanguages).
        internal static List<Lang.Language> Installed()
        {
            var list = new List<Lang.Language>();
            string[] files;
            try { files = Directory.Exists(Folder) ? Directory.GetFiles(Folder, "*.txt") : new string[0]; }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); return list; }
            foreach (string path in files.OrderBy(p => p, StringComparer.OrdinalIgnoreCase))
            {
                try   // one unreadable file never hides the others
                {
                    string code = "", name = "", english = "", credits = "";
                    using (var reader = new StreamReader(path, Encoding.UTF8))
                        for (int i = 0; i < 8; i++)
                        {
                            string line = reader.ReadLine();
                            if (line == null) break;
                            Header(line, "# language:", ref code); Header(line, "# name:", ref name); Header(line, "# english:", ref english); Header(line, "# credits:", ref credits);
                        }
                    code = Lang.CanonicalCode(code);
                    if (!Lang.ValidCode(code) || !String.Equals(code + ".txt", Path.GetFileName(path), StringComparison.OrdinalIgnoreCase)) continue;
                    list.Add(new Lang.Language { Id = Lang.FilePrefix + code, Code = code, Name = name.Length > 0 ? name : code, EnglishName = english, Credits = credits, FilePath = path });
                }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; Program.Log(ex); }
            }
            return list;
        }

        // Removes every kept file; returns how many.
        internal static int RemoveAll()
        {
            int n = 0;
            foreach (Lang.Language l in Installed()) { File.Delete(l.FilePath); n++; }
            Lang.ForgetLanguages();
            return n;
        }

        private static string OneLine(string s) { return (s ?? "").Replace("\r", " ").Replace("\n", " ").Trim(); }

        internal static string Escape(string s)
        {
            return s.Replace("\\", "\\\\").Replace("\r", "\\r").Replace("\n", "\\n").Replace("\t", "\\t").Replace("\"", "\\\"");
        }
    }
}
