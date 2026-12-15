using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;

namespace SlotsInstaller
{
    // 1.3 (--lang-check, test.ps1 suite "languages"): the built-in translations and the translation kits.
    //  - every built-in catalogue: each translation fills only the {n} its English has, formats without error, and
    //    names no other product; the language's Help has the English structure and its links resolve;
    //  - a kit as Excel writes it (shared and inline strings, rich text, Japanese phonetic guides, _x000D_ line breaks,
    //    columns moved, a row naming {2}) reads into the right pairs, installs into Data\lang, shows in the Language
    //    list, translates, and is removed again;
    //  - the Windows display language picks the right built-in language.
    // An optional second argument is a kit made by tools/lang/kit.py, read the same way.
    internal static class LangChecks
    {
        internal static int Run(string output, string kitPath = null)
        {
            Directory.CreateDirectory(output);
            var report = new List<string>(); int failures = 0;
            Action<string, Action> check = delegate(string name, Action action)
            {
                try { action(); report.Add("PASS " + name); }
                catch (Exception ex) { failures++; report.Add("FAIL " + name + ": " + ex.Message); }
            };
            try
            {
                foreach (Lang.Language language in Lang.Available.Where(l => l.Code != "en" && l.FilePath == null).ToList())
                {
                    Lang.Language l = language;
                    check("catalogue " + l.Code + ": every translation fits its English", delegate { Catalogue(l, report); });
                    check("Help " + l.Code + ": the English structure, links resolve", delegate { Help(l, report); });
                }
                check("kit: a spreadsheet as Excel writes it reads, installs, translates and goes again", delegate { Kit(output, report); });
                check("Windows display language picks the built-in language", Cultures);
                check("a file for a built-in language: listed beside it, wins where it has text, the built-in text elsewhere", delegate { Beside(output, report); });
                check("templates: counts take numbers, no match across sentences, empty values, people's names kept", delegate { Matching(report); });
                if (!String.IsNullOrEmpty(kitPath)) check("kit made by kit.py: " + Path.GetFileName(kitPath), delegate { RealKit(kitPath, report); });
            }
            finally { Lang.UseForChecks("en"); }
            report.Add(failures == 0 ? "ALL PASS" : failures + " FAILED");
            File.WriteAllLines(Path.Combine(output, "lang-check.txt"), report);
            foreach (string line in report) Console.WriteLine(line);
            return failures == 0 ? 0 : 1;
        }

        private static void Require(bool ok, string message) { if (!ok) throw new InvalidOperationException(message); }

        private static void Catalogue(Lang.Language l, List<string> report)
        {
            string text = Lang.ReadResource(Lang.ResourceName(l.Code));
            Require(!String.IsNullOrEmpty(text), "no embedded catalogue");
            var pairs = Lang.Parse(text);
            var bad = new List<string>();
            foreach (var p in pairs)
            {
                if (!Lang.Fits(p.Key, p.Value)) { bad.Add("names a {n} the English lacks: " + p.Key); continue; }
                if (p.Value.IndexOf("fluffy", StringComparison.OrdinalIgnoreCase) >= 0 && p.Key.IndexOf("fluffy", StringComparison.OrdinalIgnoreCase) < 0) bad.Add("names the other product: " + p.Key);
                var marks = System.Text.RegularExpressions.Regex.Matches(p.Key, @"\{(\d+)(?::[^}]*)?\}");
                if (marks.Count == 0) continue;
                var args = Enumerable.Repeat((object)"x", marks.Cast<System.Text.RegularExpressions.Match>().Max(m => Int32.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture)) + 1).ToArray();
                try { String.Format(CultureInfo.InvariantCulture, p.Key, args); } catch (FormatException) { continue; }   // English not used as a format
                try { String.Format(CultureInfo.InvariantCulture, p.Value, args); } catch (FormatException) { bad.Add("does not format: " + p.Key); }
            }
            Require(bad.Count == 0, bad.Count + " entries: " + String.Join(" | ", bad.Take(12)));
            Lang.UseForChecks(l.Code);
            Require(Lang.T("Settings") != "Settings" && Lang.T("Mod library") != "Mod library", "Settings / Mod library are not translated");
            report.Add("  " + l.Code + ": " + pairs.Count + " entries, Settings = " + Lang.T("Settings"));
            Lang.UseForChecks("en");
        }

        private static void Help(Lang.Language l, List<string> report)
        {
            List<HelpTopic> english = HelpDocument.Parse(Lang.ReadResource(HelpDocument.ResourceName) ?? "");
            string text = Lang.ReadResource(HelpDocument.TranslatedResource(l.Code));
            if (text == null) { report.Add("  " + l.Code + ": no translated Help (English is shown)"); return; }
            List<HelpTopic> translated = HelpDocument.Translated(english, text);
            Require(translated != null, "structure differs: " + HelpDocument.StructureProblem(english, HelpDocument.Parse(text)));
            var broken = new List<string>(); int links = 0;
            foreach (HelpTopic t in translated)
                foreach (string block in new[] { t.Lead }.Concat(t.Blocks.Select(b => b.Text)))
                    foreach (HelpRun run in HelpDocument.Runs(block).Where(r => r.Link != null))
                    {
                        links++;
                        string target = run.Link; int hash = target.IndexOf('#');
                        string title = (hash >= 0 ? target.Substring(0, hash) : target).Trim(), heading = hash >= 0 ? target.Substring(hash + 1).Trim() : null;
                        HelpTopic topic = translated.FirstOrDefault(p => String.Equals(p.Key, title, StringComparison.OrdinalIgnoreCase));
                        if (topic == null || (heading != null && !topic.Blocks.Any(b => b.Kind == HelpBlockKind.Heading && String.Equals(b.Key, heading, StringComparison.OrdinalIgnoreCase)))) broken.Add(t.Key + " → " + run.Link);
                    }
            Require(broken.Count == 0, "links to no topic or heading: " + String.Join("; ", broken));
            report.Add("  " + l.Code + ": Help " + translated.Count + " topics, " + links + " links");
        }

        // ---- a kit as Excel writes it -------------------------------------------------------------------------------

        private const string Main = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";

        private static void Kit(string output, List<string> report)
        {
            const string code = "qz";   // no such language: never a real one's file
            string path = Path.Combine(output, "kit-check.xlsx");
            WriteKit(path, code);
            LangKit.Kit kit = LangKit.Read(path);
            Require(kit.Code == code && kit.Name == "Qzish" && kit.EnglishName == "Test" && kit.Credits == "A Tester", "About: " + kit.Code + " / " + kit.Name + " / " + kit.EnglishName + " / " + kit.Credits);
            Require(kit.Rows == 6, "rows read: " + kit.Rows);
            Require(kit.MismatchedRows.SequenceEqual(new[] { 5 }), "rows with a {n} the English lacks: " + String.Join(",", kit.MismatchedRows));
            var pairs = kit.Pairs.ToDictionary(p => p.Key, p => p.Value);
            Require(pairs.Count == 3 && pairs["Settings"] == "Einstellungen" && pairs["{0} selected"] == "{0} ausgewählt" && pairs["Line one\nLine two"] == "Zeile eins\nZeile zwei",
                "pairs: " + String.Join(" | ", kit.Pairs.Select(p => p.Key + " = " + p.Value)));

            string file = Path.Combine(LangKit.Folder, code + ".txt");
            Require(!File.Exists(file), "a test file is already there: " + file);
            try
            {
                Lang.Language added = LangKit.Install(kit, "kit-check.xlsx");
                Require(added != null && added.FilePath == file && added.Name == "Qzish" && Lang.Known(Lang.FilePrefix + code) && !Lang.Known(code), "not in the Language list after install");
                Lang.UseForChecks(Lang.FilePrefix + code);
                Require(Lang.Code == code && Lang.Current == Lang.FilePrefix + code, "current: " + Lang.Code + " / " + Lang.Current);
                Require(Lang.T("Settings") == "Einstellungen", "Settings: " + Lang.T("Settings"));
                Require(Lang.T("3 selected") == "3 ausgewählt", "3 selected: " + Lang.T("3 selected"));
                Require(Lang.T("Line one\r\nLine two") == "Zeile eins\r\nZeile zwei", "a CRLF text: " + Lang.T("Line one\r\nLine two"));
                Require(Lang.T("by {0}", "Zed") == "by Zed" && Lang.T("Install") == "Install", "untranslated rows do not show English");
                report.Add("  kit: " + kit.Pairs.Count + " pairs installed as " + Path.GetFileName(file) + "; row 5 skipped");
            }
            finally
            {
                Lang.UseForChecks("en");
                if (File.Exists(file)) File.Delete(file);
                Lang.ForgetLanguages();
            }
            Require(!Lang.Known(Lang.FilePrefix + code), "still listed after its file went");
        }

        private static void WriteKit(string path, string code)
        {
            if (File.Exists(path)) File.Delete(path);
            using (ZipArchive zip = ZipFile.Open(path, ZipArchiveMode.Create))
            {
                Part(zip, "[Content_Types].xml", "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"/>");
                Part(zip, "xl/workbook.xml", "<workbook xmlns=\"" + Main + "\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><sheets>"
                    + "<sheet name=\"Read me\" sheetId=\"1\" r:id=\"rId1\"/><sheet name=\"Translate\" sheetId=\"2\" r:id=\"rId2\"/><sheet name=\"About\" sheetId=\"3\" r:id=\"rId3\"/></sheets></workbook>");
                Part(zip, "xl/_rels/workbook.xml.rels", "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
                    + "<Relationship Id=\"rId1\" Target=\"worksheets/sheet1.xml\"/><Relationship Id=\"rId2\" Target=\"worksheets/sheet2.xml\"/><Relationship Id=\"rId3\" Target=\"/xl/worksheets/sheet3.xml\"/></Relationships>");
                // 0 ID, 1 English, 2 Translation, 3 Settings, 4 Einstellungen (two runs and a phonetic guide), 5 Line one_x000D_\nLine two
                Part(zip, "xl/sharedStrings.xml", "<sst xmlns=\"" + Main + "\"><si><t>ID</t></si><si><t>English</t></si><si><t>Translation</t></si><si><t>Settings</t></si>"
                    + "<si><r><t>Einst</t></r><r><rPr><b/></rPr><t>ellungen</t></r><rPh sb=\"0\" eb=\"1\"><t>エイ</t></rPh></si>"
                    + "<si><t xml:space=\"preserve\">Line one_x000D_\nLine two</t></si></sst>");
                Part(zip, "xl/worksheets/sheet1.xml", "<worksheet xmlns=\"" + Main + "\"><sheetData><row r=\"1\"><c r=\"A1\" t=\"inlineStr\"><is><t>Read me</t></is></c></row></sheetData></worksheet>");
                // Columns moved: English in A, ID in B, Translation in D; row 6 empty, row 7 the English again.
                Part(zip, "xl/worksheets/sheet2.xml", "<worksheet xmlns=\"" + Main + "\"><sheetData>"
                    + "<row r=\"1\"><c r=\"A1\" t=\"s\"><v>1</v></c><c r=\"B1\" t=\"s\"><v>0</v></c><c r=\"D1\" t=\"s\"><v>2</v></c></row>"
                    + "<row r=\"2\"><c r=\"A2\" t=\"s\"><v>3</v></c><c r=\"B2\" t=\"inlineStr\"><is><t>9ac1a8e1</t></is></c><c r=\"D2\" t=\"s\"><v>4</v></c></row>"
                    + "<row r=\"3\"><c r=\"A3\" t=\"inlineStr\"><is><t>{0} selected</t></is></c><c r=\"D3\" t=\"inlineStr\"><is><t xml:space=\"preserve\"> {0} ausgewählt </t></is></c></row>"
                    + "<row r=\"4\"><c r=\"A4\" t=\"s\"><v>5</v></c><c r=\"D4\" t=\"str\"><v>Zeile eins\nZeile zwei</v></c></row>"
                    + "<row r=\"5\"><c r=\"A5\" t=\"inlineStr\"><is><t>by {0}</t></is></c><c r=\"D5\" t=\"inlineStr\"><is><t>von {2}</t></is></c></row>"
                    + "<row r=\"6\"><c r=\"A6\" t=\"inlineStr\"><is><t>Install</t></is></c></row>"
                    + "<row r=\"7\"><c r=\"A7\" t=\"inlineStr\"><is><t>Cancel</t></is></c><c r=\"D7\" t=\"inlineStr\"><is><t>Cancel</t></is></c></row>"
                    + "</sheetData></worksheet>");
                Part(zip, "xl/worksheets/sheet3.xml", "<worksheet xmlns=\"" + Main + "\"><sheetData>"
                    + "<row r=\"1\"><c r=\"A1\" t=\"inlineStr\"><is><t>Slotsloader Manager translation</t></is></c></row>"
                    + Pair(3, "Language code", code) + Pair(4, "Language name in the language itself", "Qzish") + Pair(5, "Language name in English", "Test") + Pair(6, "Translated by", "A Tester")
                    + "</sheetData></worksheet>");
            }
        }

        private static string Pair(int row, string label, string value)
        {
            return "<row r=\"" + row + "\"><c r=\"A" + row + "\" t=\"inlineStr\"><is><t>" + label + "</t></is></c><c r=\"B" + row + "\" t=\"inlineStr\"><is><t>" + value + "</t></is></c></row>";
        }

        private static void Part(ZipArchive zip, string name, string xml)
        {
            using (var w = new StreamWriter(zip.CreateEntry(name).Open(), new UTF8Encoding(false))) w.Write("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>" + xml);
        }

        private static void RealKit(string path, List<string> report)
        {
            LangKit.Kit kit = LangKit.Read(path);
            Require(Lang.ValidCode(kit.Code) && kit.Name.Length > 0, "About: '" + kit.Code + "' / '" + kit.Name + "'");
            Require(kit.Rows > 1000, "rows: " + kit.Rows);
            Require(kit.MismatchedRows.Count == 0, "rows naming a {n} the English lacks: " + String.Join(",", kit.MismatchedRows.Take(20)));
            report.Add("  " + Path.GetFileName(path) + ": " + kit.Code + " " + kit.Name + ", " + kit.Rows + " rows, " + kit.Pairs.Count + " translated");
        }

        private static void Beside(string output, List<string> report)
        {
            Lang.Language builtIn = Lang.Available.FirstOrDefault(l => l.Code == "fr" && l.FilePath == null) ?? Lang.Available.FirstOrDefault(l => l.Code != "en" && l.FilePath == null);
            Require(builtIn != null, "no built-in language");
            Lang.UseForChecks(builtIn.Id);
            string library = Lang.T("Mod library"), settings = Lang.T("Settings");
            Lang.UseForChecks("en");
            Require(library != "Mod library", "Mod library is not translated in " + builtIn.Code);
            var kit = new LangKit.Kit { Code = builtIn.Code, Name = builtIn.Name, EnglishName = builtIn.EnglishName, Credits = "A Reviewer" };
            kit.Pairs.Add(new KeyValuePair<string, string>("Settings", "Settings (review)"));
            string file = Path.Combine(LangKit.Folder, builtIn.Code + ".txt");
            Require(!File.Exists(file), "a file is already there: " + file);
            try
            {
                Lang.Language added = LangKit.Install(kit, "review.xlsx");
                var list = Lang.Available.ToList();
                int a = list.FindIndex(l => l.Id == builtIn.Id), b = list.FindIndex(l => l.Id == Lang.FilePrefix + builtIn.Code);
                Require(added != null && a > 0 && b == a + 1, "not listed right after the built-in language: " + String.Join(", ", list.Select(l => l.Id)));
                Require(Lang.FromCulture(CultureInfo.GetCultureInfo(builtIn.Code)) == builtIn.Id, "Automatic picks the file over the built-in language");
                Lang.UseForChecks(added.Id);
                Require(Lang.T("Settings") == "Settings (review)" && Lang.T("Mod library") == library, "file over built-in: Settings = " + Lang.T("Settings") + ", Mod library = " + Lang.T("Mod library") + " (built-in " + library + ")");
                Lang.UseForChecks(builtIn.Id);
                Require(Lang.T("Settings") == settings, "the built-in language changed: " + Lang.T("Settings"));
                report.Add("  " + builtIn.Code + " file beside the built-in: its own text where it has it, " + library + " from the built-in elsewhere");
            }
            finally
            {
                Lang.UseForChecks("en");
                if (File.Exists(file)) File.Delete(file);
                Lang.ForgetLanguages();
            }
        }

        // The review's cases, on a made-up language "qy" so the result does not depend on any translator's wording.
        private static void Matching(List<string> report)
        {
            var kit = new LangKit.Kit { Code = "qy", Name = "Matching", EnglishName = "Matching", Credits = "checks" };
            foreach (var p in new[] {
                new[] { "Uninstalled {0}.", "UNINSTALLED[{0}]." }, new[] { "{0} file", "{0} F1" }, new[] { "{0} files", "{0} FS" },
                new[] { "{0} from {1}", "{1}-OF-{0}" }, new[] { "Freed {0}.", "FREED {0}." }, new[] { "{0} is available{1}", "{0} AVAILABLE{1}" },
                new[] { "Uninstall {0}", "UNINSTALL {0}" }, new[] { "Mod archives", "ARCHIVES" }, new[] { "Requires {0}", "NEEDS {0}" } })
                kit.Pairs.Add(new KeyValuePair<string, string>(p[0], p[1]));
            string file = Path.Combine(LangKit.Folder, "qy.txt");
            Require(!File.Exists(file), "a file is already there: " + file);
            try
            {
                Lang.Language added = LangKit.Install(kit, "matching.txt");
                Require(added != null, "qy not listed");
                Lang.UseForChecks(added.Id);
                var expect = new[] {
                    new[] { "Uninstalled 3 files.", "UNINSTALLED[3 FS]." },              // a count inside a sentence
                    new[] { "Uninstall 1 file", "UNINSTALL 1 F1" },
                    new[] { "Installed 3 files", "Installed 3 files" },                   // "{0} files" never takes "Installed 3"
                    new[] { "Freed 2 GB. Restart SF6.", "FREED 2 GB. Restart SF6." },     // "Freed {0}." stops at the sentence
                    new[] { "Slotsloader 1.41.0 is available", "Slotsloader 1.41.0 AVAILABLE" },   // an empty {1}
                    new[] { "Blue from Bikini", "Bikini-OF-Blue" } };
                var wrong = expect.Where(e => Lang.T(e[0]) != e[1]).Select(e => e[0] + " → " + Lang.T(e[0])).ToList();
                Lang.Keep("Bikini from DOA", "Requires REFramework. Install the files into the game folder.");
                foreach (string name in new[] { "Bikini from DOA", "Requires REFramework. Install the files into the game folder.", "Requires REFramework." })
                    if (Lang.T(name) != name) wrong.Add("kept " + name + " → " + Lang.T(name));
                if (Lang.T("Uninstall Bikini from DOA") != "UNINSTALL Bikini from DOA") wrong.Add("kept value → " + Lang.T("Uninstall Bikini from DOA"));
                if (Lang.Filter("Mod archives|*.zip;*.7z|All files|*.*") != "ARCHIVES|*.zip;*.7z|All files|*.*") wrong.Add("filter → " + Lang.Filter("Mod archives|*.zip;*.7z|All files|*.*"));
                Require(wrong.Count == 0, String.Join("; ", wrong));
                report.Add("  matching: " + expect.Length + " cases, kept names, a dialog filter");
            }
            finally
            {
                Lang.UseForChecks("en");
                if (File.Exists(file)) File.Delete(file);
                Lang.ForgetLanguages();
            }
        }

        private static void Cultures()
        {
            var expect = new Dictionary<string, string> { { "ja-JP", "ja" }, { "zh-CN", "zh-Hans" }, { "zh-TW", "zh-Hans" }, { "zh-HK", "zh-Hans" }, { "fr-FR", "fr" }, { "fr-CA", "fr" }, { "es-ES", "es" }, { "es-MX", "es" }, { "en-GB", "en" }, { "de-DE", "en" }, { "pt-BR", "en" } };
            var wrong = expect.Where(p => Lang.FromCulture(CultureInfo.GetCultureInfo(p.Key)) != p.Value).Select(p => p.Key + " → " + Lang.FromCulture(CultureInfo.GetCultureInfo(p.Key))).ToList();
            Require(wrong.Count == 0, String.Join(", ", wrong));
        }
    }
}
