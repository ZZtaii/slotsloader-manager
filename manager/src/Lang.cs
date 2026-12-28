using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace SlotsInstaller
{
    // 1.3 (the user, players asked for it): the interface in Japanese, Simplified Chinese, French and Spanish.
    //
    // The source stays English. Text is translated where it reaches the screen: the WinForms controls that show text
    // and TextRenderer are shadowed in this namespace (LangControls.cs), so a label's Text, a painted string and a
    // message box all pass through T(). The catalogues (lang/<code>.txt, embedded gzipped by build.ps1 as
    // SlotsInstaller.Lang.<code>.txt.gz) map the English exactly as the app builds it to the translation; where the code
    // joins values in ("Installed " + n + " mods"), the entry is a template ("Installed {0} mods") matched as a whole.
    // A message built from several sentences or "a · b" pieces is translated piece by piece when the whole has no entry.
    // Anything without an entry stays English, so a missing translation never hides text.
    //
    // Which language: Data\language.txt (Gear → Language; empty or "auto" = automatic), else the Windows display
    // language. SLOTSLOADER_LANG overrides both (tests, screenshots). The command line and check runs stay English
    // unless SLOTSLOADER_LANG says otherwise, so scripts and test expectations never change with the machine.
    internal static class Lang
    {
        internal sealed class Language
        {
            internal string Id;     // what Data\language.txt keeps: the code, or "file:" + the code for a translation file
            internal string Code, Name, EnglishName, Credits;
            internal string FilePath;   // a translation file in Data\lang (LangKit.cs)
        }

        internal const string FilePrefix = "file:";

        // English, the languages built in (lang/languages.txt, embedded by build.ps1 as SlotsInstaller.Lang.languages.txt),
        // then translation files in Data\lang (one per language; a community translation or a translator's draft). A file
        // for a built-in language is listed beside it, and text the file doesn't have shows the built-in translation.
        // Files live in Data, so they and the choice stay through updates.
        private static Language[] available;
        internal static Language[] Available { get { Language[] a = available; return a ?? (available = FindLanguages()); } }
        internal static void ForgetLanguages() { available = null; }

        private static Language[] FindLanguages()
        {
            var list = new List<Language> { new Language { Id = "en", Code = "en", Name = "English", EnglishName = "English" } };
            string text = ReadResource("SlotsInstaller.Lang.languages.txt") ?? "";
            foreach (string raw in text.Split('\n'))
            {
                string line = raw.TrimEnd('\r');
                if (line.Length == 0 || line.StartsWith("#", StringComparison.Ordinal)) continue;
                string[] f = line.Split('\t');
                if (!ValidCode(f[0]) || !Drawable(f[0]) || typeof(Lang).Assembly.GetManifestResourceInfo(ResourceName(f[0])) == null) continue;
                list.Add(new Language { Id = f[0], Code = f[0], Name = f.Length > 1 && f[1].Length > 0 ? f[1] : f[0], EnglishName = f.Length > 2 ? f[2] : "", Credits = f.Length > 3 ? f[3] : "" });
            }
            foreach (Language file in LangKit.Installed())
            {
                if (!Drawable(file.Code)) continue;
                int at = list.FindLastIndex(l => l.Code == file.Code);
                if (at >= 0) list.Insert(at + 1, file); else list.Add(file);
            }
            return list.ToArray();
        }

        // Linux: the compatibility runtime draws only the app's own font, Inter, which has no Japanese, Korean or Chinese
        // characters (UiFonts.Ui), so those languages are not offered there: every character would be a box.
        internal static bool Drawable(string code)
        {
            if (!LinuxPlatform.IsLinux) return true;
            string c = (code ?? "").ToLowerInvariant();
            return !(c == "ja" || c.StartsWith("ja-", StringComparison.Ordinal) || c == "ko" || c.StartsWith("ko-", StringComparison.Ordinal)
                || c == "zh" || c.StartsWith("zh-", StringComparison.Ordinal));
        }
        // de, pt-BR, zh-Hant: a language code as Windows and the kits write it ("en" is the source, not a translation).
        internal static bool ValidCode(string c)
        {
            return !String.IsNullOrEmpty(c) && c != "en" && c != Pseudo && Regex.IsMatch(c, @"^[a-z]{2,3}(-[A-Za-z0-9]{2,8})*$");
        }

        // "PT-br" → "pt-BR", "zh-hans" → "zh-Hans": the way Windows and lang/languages.txt write a code, so a
        // translation file matches the Windows language and its built-in language whatever case its translator used.
        internal static string CanonicalCode(string c)
        {
            if (String.IsNullOrEmpty(c)) return c ?? "";
            string[] parts = c.Trim().Replace('_', '-').Split('-');
            parts[0] = parts[0].ToLowerInvariant();
            for (int i = 1; i < parts.Length; i++)
            {
                string p = parts[i];
                if (p.Length == 4 && p.All(Char.IsLetter)) parts[i] = Char.ToUpperInvariant(p[0]) + p.Substring(1).ToLowerInvariant();
                else if (p.Length == 2 && p.All(Char.IsLetter)) parts[i] = p.ToUpperInvariant();
                else parts[i] = p;
            }
            return String.Join("-", parts);
        }

        internal const string ChoiceFileName = "language.txt";
        internal const string Pseudo = "qps";   // check builds: every catalogue text marked, to find text that is not translated

        private static readonly object gate = new object();
        private static volatile bool ready;
        private static string code = "en", current = "en";
        private static Dictionary<string, string> exact = new Dictionary<string, string>(StringComparer.Ordinal);
        private static List<Template> templates = new List<Template>();
        private static Dictionary<string, string> formats = new Dictionary<string, string>(StringComparer.Ordinal);   // every entry with {n}: T(format, args)
        private static Dictionary<string, string> upper;   // ALL-CAPS English to ALL-CAPS text, for labels the code upper-cases as it draws
        private static readonly ConcurrentDictionary<string, string> cache = new ConcurrentDictionary<string, string>(StringComparer.Ordinal);
        // Text this class returned translated: a control's Text set from Lang.T comes through T again and is shown as it
        // is, so a translation is never read as English a second time ("Convertir RAR a ZIP" against "{0} RAR {1}").
        private static readonly ConcurrentDictionary<string, byte> produced = new ConcurrentDictionary<string, byte>(StringComparer.Ordinal);
        // People's own words: mod, option and outfit names, authors and descriptions (Keep). Never translated, at any depth,
        // so "Bikini from DOA" is not read as "{0} from {1}". An exact entry still wins (a mod named "Settings").
        private static readonly ConcurrentDictionary<string, byte> kept = new ConcurrentDictionary<string, byte>(StringComparer.Ordinal);

        // Marks texts that come from mods (names, descriptions) as never translated: each text, its lines, its " · "
        // parts and its sentences, as Pieces would split them.
        internal static void Keep(IEnumerable<string> texts)
        {
            if (texts == null || IsEnglish) return;
            bool added = false;
            foreach (string text in texts)
            {
                if (String.IsNullOrWhiteSpace(text) || text.Length > 4000) continue;
                if (kept.Count > 200000) break;
                string all = text.Replace("\r\n", "\n");
                foreach (string line in new[] { all }.Concat(all.Split('\n')))
                    foreach (string part in new[] { line }.Concat(line.Split(new[] { " · " }, StringSplitOptions.None)))
                        foreach (string piece in new[] { part }.Concat(SentenceBreak.Split(part)))
                        {
                            string k = piece.Trim();
                            if (k.Length > 0 && kept.TryAdd(k, 0)) added = true;
                        }
            }
            if (added) cache.Clear();
        }
        internal static void Keep(params string[] texts) { Keep((IEnumerable<string>)texts); }

        // A file dialog's filter, "Mod archives|*.zip;*.7z|All files|*.*": each description translated, the patterns kept.
        internal static string Filter(string filter)
        {
            if (IsEnglish || String.IsNullOrEmpty(filter)) return filter;
            string[] parts = filter.Split('|');
            for (int i = 0; i < parts.Length; i += 2) parts[i] = T(parts[i]);
            return String.Join("|", parts);
        }

        internal static string Code { get { Ensure(); return code; } }
        // Between list items the code joins: ", " (English and spaced languages), "、" (Japanese, Chinese).
        internal static string ListComma { get { return NoSpaces ? "、" : ", "; } }

        // The language's culture for dates and month names (InvariantCulture when Windows doesn't know the code).
        internal static CultureInfo Culture
        {
            get
            {
                try { return CultureInfo.GetCultureInfo(Code == Pseudo ? "en" : Code); }
                catch (CultureNotFoundException) { return CultureInfo.InvariantCulture; }
            }
        }
        internal static string Current { get { Ensure(); return current; } }   // the Language's Id ("ja", "file:ja")
        internal static bool IsEnglish { get { return Code == "en"; } }
        // Japanese and Chinese: no spaces between words, sentences joined without one.
        internal static bool NoSpaces { get { string c = Code; return c == "ja" || c == "zh" || c.StartsWith("zh-", StringComparison.Ordinal); } }

        // The interface font: Segoe UI, or the Windows UI font made for the language, so Japanese and Chinese characters
        // take their own shapes whatever the system locale (YaHei UI's Latin letters are Segoe UI's own).
        private static string uiFont;
        internal static string UiFont
        {
            get
            {
                if (uiFont != null) return uiFont;
                string c = Code;
                string wanted = c == "ja" ? "Yu Gothic UI" : c == "ko" || c.StartsWith("ko-", StringComparison.Ordinal) ? "Malgun Gothic"
                    : c == "zh-Hant" || c == "zh-TW" || c == "zh-HK" || c == "zh-MO" ? "Microsoft JhengHei UI"
                    : c == "zh" || c.StartsWith("zh-", StringComparison.Ordinal) ? "Microsoft YaHei UI" : "Segoe UI";
                if (wanted != "Segoe UI")
                {
                    try { using (var family = new FontFamily(wanted)) { } }
                    catch (ArgumentException) { wanted = "Segoe UI"; }   // not installed: Windows' font linking still draws the characters
                }
                return uiFont = wanted;
            }
        }

        // Tours' titles and buttons: Segoe UI Semibold, or the language's font (its letters have no semibold of their own).
        internal static string UiFontSemibold { get { return UiFont == "Segoe UI" ? "Segoe UI Semibold" : UiFont; } }

        // ---- choosing the language ----------------------------------------------------------------------------------

        internal static string ChoicePath { get { return Path.Combine(AppConfig.DataDir, ChoiceFileName); } }

        // The saved choice: a language's Id, or "" for automatic.
        internal static string SavedChoice()
        {
            try
            {
                if (!File.Exists(ChoicePath)) return "";
                string c = File.ReadAllText(ChoicePath).Trim();
                return Known(c) ? c : "";
            }
            catch (Exception ex) { if (ex is OutOfMemoryException) throw; return ""; }
        }

        internal static void SaveChoice(string choice)
        {
            Directory.CreateDirectory(AppConfig.DataDir);
            File.WriteAllText(ChoicePath, Known(choice) ? choice : "auto");
        }

        internal static bool Known(string id) { return Available.Any(l => l.Id == id); }

        // The Windows display language as one of ours ("en" when we have none for it): the exact language (pt-BR),
        // else its family (pt); a built-in translation first, else a translation file. Traditional Chinese reads the
        // Simplified text until it has its own.
        internal static string FromWindows() { return FromCulture(CultureInfo.CurrentUICulture); }

        internal static string FromCulture(CultureInfo culture)
        {
            for (CultureInfo c = culture; c != null && !String.IsNullOrEmpty(c.Name); c = c.Parent)
            {
                if (c.TwoLetterISOLanguageName == "en") return "en";
                string hit = ForCode(c.Name);
                if (hit != null) return hit;
                if (c.TwoLetterISOLanguageName == "zh")
                {
                    bool traditional = c.Name == "zh-Hant" || c.Name.StartsWith("zh-Hant-", StringComparison.Ordinal) || c.Name == "zh-TW" || c.Name == "zh-HK" || c.Name == "zh-MO";
                    if (traditional && (hit = ForCode("zh-Hant")) != null) return hit;
                    if ((hit = ForCode("zh-Hans")) != null) return hit;
                }
                if ((hit = ForCode(c.TwoLetterISOLanguageName)) != null) return hit;
            }
            return "en";
        }

        private static string ForCode(string c)
        {
            Language l = Available.FirstOrDefault(x => x.Code == c && x.FilePath == null) ?? Available.FirstOrDefault(x => x.Code == c);
            return l == null ? null : l.Id;
        }

        internal static Language Find(string id) { return Available.FirstOrDefault(l => l.Id == id) ?? Available[0]; }

        private static string Resolve()
        {
            string forced = (Environment.GetEnvironmentVariable("SLOTSLOADER_LANG") ?? "").Trim();
            if (Known(forced)) return forced;
#if CHECKS
            if (forced == Pseudo) return Pseudo;
#endif
#if CLI || CHECKS
            return "en";   // scripts and test expectations never change with the machine; SLOTSLOADER_LANG picks one
#else
            string saved = SavedChoice();
            return saved.Length > 0 ? saved : FromWindows();
#endif
        }

        private static void Ensure()
        {
            if (ready) return;
            lock (gate)
            {
                if (ready) return;
                string id = "en";
                try { id = Resolve(); if (id != "en") Load(id); }
                catch (Exception ex) { if (ex is OutOfMemoryException) throw; id = "en"; exact.Clear(); templates.Clear(); formats.Clear(); Program.Log(ex); }
                current = id; code = id == Pseudo ? Pseudo : Find(id).Code;
                ready = true;
            }
        }

        // Tests: switch language in this process (clears what was translated before). Takes a Language's Id.
        internal static void UseForChecks(string id)
        {
            lock (gate)
            {
                exact = new Dictionary<string, string>(StringComparer.Ordinal); templates = new List<Template>(); formats = new Dictionary<string, string>(StringComparer.Ordinal); upper = null; cache.Clear(); produced.Clear(); uiFont = null;
                current = id; code = id == Pseudo ? Pseudo : Find(id).Code; if (id != "en") Load(id);
                ready = true;
            }
        }

        // ---- the catalogue ------------------------------------------------------------------------------------------

        internal static string ResourceName(string c) { return "SlotsInstaller.Lang." + c + ".txt.gz"; }

        internal static string ReadResource(string name)
        {
            using (Stream s = typeof(Lang).Assembly.GetManifestResourceStream(name))
            {
                if (s == null) return null;
                Stream source = name.EndsWith(".gz", StringComparison.Ordinal) ? (Stream)new GZipStream(s, CompressionMode.Decompress) : s;
                using (var r = new StreamReader(source, Encoding.UTF8)) return r.ReadToEnd();
            }
        }

        private static void Load(string id)
        {
            bool pseudo = id == Pseudo;   // check builds embed every English text as SlotsInstaller.Lang.qps.txt.gz
            Language language = pseudo ? null : Find(id);
            string c = pseudo ? Pseudo : language.Code;
            // A translation file over the built-in text of its language (if any): the file wins, the rest stays translated.
            string builtIn = ReadResource(ResourceName(c));
            var pairs = builtIn == null ? new List<KeyValuePair<string, string>>() : Parse(builtIn, pseudo);
            int builtInCount = pairs.Count;
            if (language != null && language.FilePath != null) pairs.AddRange(Parse(File.ReadAllText(language.FilePath, Encoding.UTF8)));
            if (pairs.Count == 0) return;
            var ex = new Dictionary<string, string>(StringComparer.Ordinal);
            var fm = new Dictionary<string, string>(StringComparer.Ordinal);
            var templatesByKey = new Dictionary<string, Template>(StringComparer.Ordinal);
            for (int at = 0; at < pairs.Count; at++)
            {
                var p = pairs[at];
                bool fromFile = at >= builtInCount;
                string tr = pseudo ? PseudoText(p.Key) : p.Value;
                if (tr.Length == 0 || !Fits(p.Key, tr)) continue;
                // Finished text is looked up trimmed and with plain line breaks (Translate), so the entries are too.
                string key = Lines(p.Key).Trim(), value = Lines(tr).Trim();
                if (key.Length == 0) continue;
                if (Template.Placeholder.IsMatch(p.Key))
                {
                    fm[p.Key] = tr;
                    Template t = Template.Make(key, value);
                    if (t != null) templatesByKey[key] = t;   // a later (file) entry replaces the built-in one
                }
                else if (fromFile || key == p.Key || !ex.ContainsKey(key)) ex[key] = value;   // "Done\n" never replaces "Done"'s own entry (a file's entry does)
            }
            // "{0} file" beside "{0} files": a count (ReplacePlanner.N), so its value is a number, never "Installed 3".
            foreach (var kv in templatesByKey)
            {
                Match m = CountEntry.Match(kv.Key);
                if (!m.Success) continue;
                string w = m.Groups[1].Value;
                var partners = new List<string> { w + "s", w + "es" };
                if (w.EndsWith("s", StringComparison.Ordinal)) partners.Add(w.Substring(0, w.Length - 1));
                if (w.EndsWith("es", StringComparison.Ordinal)) partners.Add(w.Substring(0, w.Length - 2));
                if (w.EndsWith("ies", StringComparison.Ordinal)) partners.Add(w.Substring(0, w.Length - 3) + "y");
                if (w.EndsWith("y", StringComparison.Ordinal)) partners.Add(w.Substring(0, w.Length - 1) + "ies");
                if (partners.Any(x => templatesByKey.ContainsKey("{0} " + x))) kv.Value.NumberOnly = true;
            }
            exact = ex; formats = fm; upper = null;
            templates = templatesByKey.Values.OrderByDescending(t => t.LiteralLength).ToList();
        }

        private static readonly Regex CountEntry = new Regex(@"^\{0\} ([a-z][a-z \-]*[a-z])$", RegexOptions.CultureInvariant);
        private static readonly Regex Number = new Regex(@"^\d[\d,.\u00a0\u202f]*$", RegexOptions.CultureInvariant);

        private static string Lines(string s) { return s.IndexOf('\r') < 0 ? s : s.Replace("\r\n", "\n"); }

        // A translation may move or leave out {0}, {1}, but never name one the English doesn't fill (a translator's
        // slip): such an entry shows the English.
        internal static bool Fits(string en, string tr)
        {
            if (tr.IndexOf('{') < 0) return true;
            var have = new HashSet<string>(Template.Placeholder.Matches(en).Cast<Match>().Select(m => m.Groups[1].Value));
            return Template.Placeholder.Matches(tr).Cast<Match>().All(m => have.Contains(m.Groups[1].Value));
        }

        // en:/tr: pairs, C# escapes undone. Entries without text are left out (they show English), unless `all`.
        internal static List<KeyValuePair<string, string>> Parse(string text, bool all = false)
        {
            var pairs = new List<KeyValuePair<string, string>>();
            string en = null;
            foreach (string raw in text.Split('\n'))
            {
                string line = raw.TrimEnd('\r');
                if (line.StartsWith("en: ", StringComparison.Ordinal)) en = line.Substring(4);
                else if (en != null && (line.StartsWith("tr: ", StringComparison.Ordinal) || line == "tr:"))
                {
                    string tr = line.Length > 4 ? line.Substring(4) : "";
                    if (tr.Length > 0 || all) pairs.Add(new KeyValuePair<string, string>(Unescape(en), Unescape(tr)));
                    en = null;
                }
            }
            return pairs;
        }

        internal static string Unescape(string s)
        {
            if (s.IndexOf('\\') < 0) return s;
            var b = new StringBuilder(s.Length);
            for (int i = 0; i < s.Length; i++)
            {
                char ch = s[i];
                if (ch != '\\' || i + 1 >= s.Length) { b.Append(ch); continue; }
                char n = s[++i];
                switch (n)
                {
                    case 'n': b.Append('\n'); break;
                    case 'r': b.Append('\r'); break;
                    case 't': b.Append('\t'); break;
                    case '0': b.Append('\0'); break;
                    case '"': b.Append('"'); break;
                    case '\'': b.Append('\''); break;
                    case '\\': b.Append('\\'); break;
                    case 'u':
                        int v;
                        if (i + 4 < s.Length && Int32.TryParse(s.Substring(i + 1, 4), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out v)) { b.Append((char)v); i += 4; }
                        else b.Append("\\u");
                        break;
                    default: b.Append('\\').Append(n); break;
                }
            }
            return b.ToString();
        }

        // Accented, a third longer and marked «», placeholders kept: shows at a glance what is translated and what fits.
        internal static string PseudoText(string en)
        {
            const string from = "aceinosuyACEINOSUY", to = "áçéîñöšüýÁÇÉÎÑÖŠÜÝ";
            var b = new StringBuilder("«");
            int letters = 0;
            for (int i = 0; i < en.Length; i++)
            {
                if (en[i] == '{') { int end = en.IndexOf('}', i); if (end > i) { b.Append(en, i, end - i + 1); i = end; continue; } }
                int k = from.IndexOf(en[i]);
                b.Append(k >= 0 ? to[k] : en[i]);
                if (Char.IsLetter(en[i])) letters++;
            }
            b.Append(new string('·', letters / 3));
            return b.Append('»').ToString();
        }

        // ---- translating --------------------------------------------------------------------------------------------

        // The text as it should show: the translation, or the text itself.
        internal static string T(string s) { return Drawn(Text(s)); }
        // Linux: Inter lacks these four signs, and nothing else draws them there (a box, or "..." on a small button): its nearest ones.
        private static readonly char[] NotInInter = { '\u25B8', '\u25BE', '\u25D0', '\u2715' };   // small triangles right and down, half circle, X
        internal static string Drawn(string shown)
        {
            if (!LinuxPlatform.IsLinux || shown == null || shown.IndexOfAny(NotInInter) < 0) return shown;
            return Produced(shown, shown.Replace('\u25B8', '\u25B6').Replace('\u25BE', '\u25BC').Replace('\u25D0', '\u25CB').Replace('\u2715', '\u00D7'));
        }
        private static string Text(string s)
        {
            if (String.IsNullOrEmpty(s) || IsEnglish) return s;
            string hit;
            if (cache.TryGetValue(s, out hit)) return hit;
            if (produced.ContainsKey(s)) return s;
            string result = s.Length > 4000 ? s : (Translate(s, 0) ?? s);
            if (cache.Count > 40000) cache.Clear();
            cache[s] = result;
            return Produced(s, result);
        }

        private static string Produced(string english, string shown)
        {
            if (!String.Equals(english, shown, StringComparison.Ordinal))
            {
                if (produced.Count > 40000) produced.Clear();
                produced[shown] = 0;
            }
            return shown;
        }

        // String.Format with a translated format: T("Installed {0} mods", n).
        // A format written for this (Lang.T("by {0}", author)) is looked up as it is, even when too short to be matched
        // in finished text. A translation the format cannot take (a stray brace) shows the English.
        internal static string T(string format, params object[] args) { return Drawn(Formatted(format, args)); }
        private static string Formatted(string format, object[] args)
        {
            string f = null;
            if (!IsEnglish && !formats.TryGetValue(format, out f)) f = null;
            if (IsEnglish) return String.Format(CultureInfo.CurrentCulture, format, args);
            try { string shown = f ?? T(format); return String.Equals(shown, format, StringComparison.Ordinal) ? String.Format(CultureInfo.CurrentCulture, format, args) : Produced(format, String.Format(CultureInfo.CurrentCulture, shown, args)); }
            catch (FormatException) { return String.Format(CultureInfo.CurrentCulture, format, args); }
        }

        private static readonly Regex TrailingNote = new Regex(@"^(.*\S)\s+(\([^()]+\))$", RegexOptions.CultureInvariant | RegexOptions.Singleline);
        private static readonly Regex SentenceBreak = new Regex(@"(?<=[.!?…])\s+(?=[A-Z0-9'""(‘“])", RegexOptions.CultureInvariant);

        // null when nothing in `s` has an entry.
        private static string Translate(string s, int depth)
        {
            int lead = 0, trail = s.Length;
            while (lead < trail && Char.IsWhiteSpace(s[lead])) lead++;
            while (trail > lead && Char.IsWhiteSpace(s[trail - 1])) trail--;
            if (trail == lead) return null;
            string core = lead == 0 && trail == s.Length ? s : s.Substring(lead, trail - lead);
            if (kept.ContainsKey(core) && !exact.ContainsKey(core)) return null;
            string done = Whole(core, depth);
            if (done == null && depth < 2) done = Affixed(core) ?? Pieces(core, depth);
            if (done == null) return null;
            return lead == 0 && trail == s.Length ? done : s.Substring(0, lead) + done + s.Substring(trail);
        }

        private static string Whole(string core, int depth)
        {
            string tr;
            if (core.IndexOf("\r\n", StringComparison.Ordinal) >= 0)   // entries have plain line breaks
            {
                string lf = Whole(core.Replace("\r\n", "\n"), depth);
                return lf == null ? null : lf.Replace("\n", "\r\n");
            }
            if (exact.TryGetValue(core, out tr)) return tr;
            if (!core.Any(Char.IsLetter)) return null;
            if (core == core.ToUpperInvariant() && core != core.ToLowerInvariant() && Upper().TryGetValue(core, out tr)) return tr;
            foreach (Template t in templates)
            {
                string[] values = t.Match(core);
                if (values == null || !t.Holds(values)) continue;
                for (int i = 0; i < values.Length; i++) values[i] = depth < 2 ? (Translate(values[i], depth + 1) ?? values[i]) : values[i];
                return t.Fill(values);
            }
            return null;
        }

        private static Dictionary<string, string> Upper()
        {
            Dictionary<string, string> u = upper;
            if (u != null) return u;
            u = new Dictionary<string, string>(StringComparer.Ordinal);
            CultureInfo culture;
            try { culture = CultureInfo.GetCultureInfo(code == Pseudo ? "en" : code); } catch (CultureNotFoundException) { culture = CultureInfo.InvariantCulture; }
            foreach (var p in exact)
            {
                string key = p.Key.ToUpperInvariant();
                if (!u.ContainsKey(key) && !exact.ContainsKey(key)) u[key] = p.Value.ToUpper(culture);
            }
            return upper = u;
        }

        // "Installed ↓", "✓ Saved": the words' own entry with the arrow, tick or dot kept where it is.
        private static string Affixed(string core)
        {
            int a = 0, z = core.Length;
            while (a < z && (IsMark(core[a]) || Char.IsWhiteSpace(core[a]))) a++;
            while (z > a && (IsMark(core[z - 1]) || Char.IsWhiteSpace(core[z - 1]))) z--;
            if ((a == 0 && z == core.Length) || z == a) return null;
            string inner = core.Substring(a, z - a), tr;
            if (!exact.TryGetValue(inner, out tr)) return null;
            return core.Substring(0, a) + tr + core.Substring(z);
        }

        private static bool IsMark(char c)
        {
            UnicodeCategory k = Char.GetUnicodeCategory(c);
            return k == UnicodeCategory.MathSymbol || k == UnicodeCategory.OtherSymbol || k == UnicodeCategory.ModifierSymbol;
        }

        // A message the code builds from lines, "a · b" parts or sentences: each piece on its own.
        private static string Pieces(string core, int depth)
        {
            if (core.IndexOf('\n') >= 0) return Join(core.Split('\n'), "\n", depth);
            if (core.Contains(" · ")) return Join(core.Split(new[] { " · " }, StringSplitOptions.None), " · ", depth);
            string[] sentences = SentenceBreak.Split(core);
            if (sentences.Length > 1) return Join(sentences, null, depth);
            Match note = TrailingNote.Match(core);   // "Uninstall (close SF6 first)"
            if (note.Success) return Join(new[] { note.Groups[1].Value, note.Groups[2].Value }, null, depth);
            return null;
        }

        private static string Join(string[] parts, string separator, int depth)
        {
            bool any = false;
            var b = new StringBuilder();
            for (int i = 0; i < parts.Length; i++)
            {
                string done = parts[i].Length == 0 ? null : Translate(parts[i], depth + 1);
                if (done != null) any = true;
                string piece = done ?? parts[i];
                if (i > 0)
                {
                    if (separator != null) b.Append(separator);
                    else if (!(NoSpaces && EndsCjk(b) && done != null)) b.Append(' ');
                }
                b.Append(piece);
            }
            return any ? b.ToString() : null;
        }

        private static bool EndsCjk(StringBuilder b) { return b.Length > 0 && IsCjk(b[b.Length - 1]); }

        internal static bool IsCjk(char c)
        {
            return (c >= '　' && c <= 'ヿ') || (c >= '㐀' && c <= '鿿') || (c >= '豈' && c <= '﫿') || (c >= '＀' && c <= '￯');
        }

        // ---- wrapping text without spaces ---------------------------------------------------------------------------

        // Characters that may not start a line (closing marks, small kana, Japanese and Chinese punctuation) or end one.
        private const string NoLineStart = "、。，．・：；？！）」』】〕〉》〙〛｝］ーぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ々…‥%）,.:;!?)]}”’";
        private const string NoLineEnd = "（「『【〔〈《〘〚｛［“‘(";

        // The units a line may break between, for wrapping code that splits a paragraph at spaces: each word with the
        // space before it, and each Japanese or Chinese character on its own (kept with punctuation that cannot start a
        // line). Joining the units gives the paragraph back.
        internal static List<string> BreakUnits(string paragraph)
        {
            var units = new List<string>();
            var current = new StringBuilder();
            for (int i = 0; i < paragraph.Length; i++)
            {
                char c = paragraph[i];
                bool cjk = IsCjk(c);
                if (c == ' ')
                {
                    if (current.Length > 0) { units.Add(current.ToString()); current.Clear(); }
                    current.Append(c);
                    continue;
                }
                if (cjk && current.Length > 0 && current.ToString().Trim().Length > 0)
                {
                    char last = current[current.Length - 1];
                    bool keep = NoLineStart.IndexOf(c) >= 0 || NoLineEnd.IndexOf(last) >= 0;
                    if (!keep) { units.Add(current.ToString()); current.Clear(); }
                }
                else if (!cjk && current.Length > 0 && IsCjk(current[current.Length - 1]) && NoLineStart.IndexOf(c) < 0 && NoLineEnd.IndexOf(current[current.Length - 1]) < 0)
                {
                    units.Add(current.ToString()); current.Clear();
                }
                current.Append(c);
            }
            if (current.Length > 0) units.Add(current.ToString());
            return units;
        }

        // ---- menus ----------------------------------------------------------------------------------------------------

        private static readonly ConditionalWeakTableSet hooked = new ConditionalWeakTableSet();

        // Menu items made with ToolStripItemCollection.Add(string) are WinForms' own: translated when their menu opens.
        internal static void TranslateItems(ToolStripItemCollection items)
        {
            if (items == null || IsEnglish) return;
            foreach (ToolStripItem item in items)
            {
                if (item.Tag is Language) continue;   // Gear → Language: each language named in its own words
                if (!String.IsNullOrEmpty(item.Text)) { string t = T(item.Text); if (t != item.Text) item.Text = t; }
                var drop = item as ToolStripDropDownItem;
                if (drop == null) continue;
                if (hooked.Add(drop)) drop.DropDownOpening += delegate { TranslateItems(drop.DropDownItems); };
                if (drop.HasDropDownItems) TranslateItems(drop.DropDownItems);
            }
        }

        private sealed class ConditionalWeakTableSet
        {
            private readonly System.Runtime.CompilerServices.ConditionalWeakTable<object, object> table = new System.Runtime.CompilerServices.ConditionalWeakTable<object, object>();
            internal bool Add(object o) { object v; if (table.TryGetValue(o, out v)) return false; table.Add(o, o); return true; }
        }

        // ---- a template entry -----------------------------------------------------------------------------------------

        private sealed class Template
        {
            internal static readonly Regex Placeholder = new Regex(@"\{(\d+)(?::[^}]*)?\}", RegexOptions.CultureInvariant);
            private string[] literals;   // around the placeholders: literals[0] {i0} literals[1] {i1} ... literals[n]
            private int[] indexes;       // the placeholder number at each gap
            private string translation;
            private Regex regex;
            internal int LiteralLength;
            // What the English itself spans: a value may hold a line break, a " · " or a sentence break only if the
            // template does, so a short template never swallows a whole message ("Game files changed. Reapply your …").
            private bool lines, parts, sentences;
            internal bool NumberOnly;   // a count entry ("{0} files"): its value must be a number

            internal static Template Make(string en, string tr)
            {
                var ms = Placeholder.Matches(en);
                var lits = new List<string>(); var idx = new List<int>();
                int at = 0;
                foreach (Match m in ms)
                {
                    lits.Add(en.Substring(at, m.Index - at)); idx.Add(Int32.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture));
                    at = m.Index + m.Length;
                }
                lits.Add(en.Substring(at));
                for (int i = 1; i < lits.Count - 1; i++) if (lits[i].Length == 0) return null;   // two values side by side: no way to tell them apart
                var t = new Template { literals = lits.ToArray(), indexes = idx.ToArray(), translation = tr };
                t.LiteralLength = lits.Sum(l => l.Length);
                int letters = lits.Sum(l => l.Count(Char.IsLetter));
                if (letters < 3) return null;   // would match people's own mod names
                string shape = Placeholder.Replace(en, "X");
                t.lines = shape.IndexOf('\n') >= 0; t.parts = shape.Contains(" · "); t.sentences = SentenceBreak.IsMatch(shape);
                return t;
            }

            internal bool Holds(string[] values)
            {
                foreach (string v in values)
                {
                    if (v.Length == 0) continue;
                    if (!lines && v.IndexOf('\n') >= 0) return false;
                    if (!parts && v.Contains(" · ")) return false;
                    if (!sentences && SentenceBreak.IsMatch(v)) return false;
                    if (NumberOnly && !Number.IsMatch(v)) return false;
                }
                return true;
            }

            internal string[] Match(string s)
            {
                if (s.Length < LiteralLength) return null;
                if (!s.StartsWith(literals[0], StringComparison.Ordinal) || !s.EndsWith(literals[literals.Length - 1], StringComparison.Ordinal)) return null;
                for (int i = 1; i < literals.Length - 1; i++) if (s.IndexOf(literals[i], literals[0].Length, StringComparison.Ordinal) < 0) return null;
                if (regex == null)
                {
                    var p = new StringBuilder("^");
                    for (int i = 0; i < literals.Length; i++) { p.Append(Regex.Escape(literals[i])); if (i < indexes.Length) p.Append("(.*?)"); }   // a value may be empty ("… is available{1}")
                    p.Append('$');
                    regex = new Regex(p.ToString(), RegexOptions.Singleline | RegexOptions.CultureInvariant);
                }
                Match m = regex.Match(s);
                if (!m.Success) return null;
                int count = indexes.Length == 0 ? 0 : indexes.Max() + 1;
                var values = new string[count];
                for (int i = 0; i < indexes.Length; i++) values[indexes[i]] = m.Groups[i + 1].Value;
                for (int i = 0; i < count; i++) if (values[i] == null) values[i] = "";
                return values;
            }

            internal string Fill(string[] values)
            {
                return Placeholder.Replace(translation, delegate(Match m)
                {
                    int i = Int32.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture);
                    return i < values.Length ? values[i] : m.Value;
                });
            }
        }
    }
}
