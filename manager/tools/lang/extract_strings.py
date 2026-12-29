#!/usr/bin/env python3
"""Collects the Manager's English interface text from src/*.cs into lang/<code>.txt.

Each catalogue entry is the English text as the app builds it at run time, with {0}, {1} where the code
joins in a value ("Installed " + count + " mods" becomes "Installed {0} mods"). The app translates text
where it reaches the screen (Lang.T in src/Lang.cs), so the source code itself stays English.

Run it after changing interface text:  python tools/lang/extract_strings.py
Existing translations are kept for unchanged English; new text gets an empty tr: line; text that left the
source moves to the end under "# Obsolete" so nothing a translator wrote is lost.
  --report   also writes lang/extract-report.txt (comparisons against interface-looking text, per-file counts)
"""
import hashlib
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]          # manager/
SRC = ROOT / 'src'
LANG = ROOT / 'lang'
def read_langs():
    """lang/languages.txt: code, name in the language, name in English, credits (tab-separated)."""
    langs = {}
    path = ROOT / 'lang' / 'languages.txt'
    for line in path.read_text(encoding='utf-8-sig').split('\n') if path.exists() else []:
        line = line.rstrip('\r')
        if not line.strip() or line.startswith('#'): continue
        parts = (line.split('\t') + ['', '', ''])[:3]
        langs[parts[0].strip()] = parts[2].strip() or parts[1].strip() or parts[0].strip()
    return langs


LANGS = read_langs()

# Test harnesses, command-line output (stays English for scripts and agents), text sent to Claude, and pure data.
# WwiseAudio, SongPlayer: tags of sound files, and errors that go to the log only
SKIP_FILE = re.compile(r'(Checks|Tests|Mock|MockServer|Fixtures|Demo|LiveCheck|WwiseAudio|SongPlayer)\.cs$')
SKIP_NAMES = {
    'CommandLine.cs', 'ReplaceCommandLine.cs', 'AssistantTools.cs', 'AssistantAgent.cs', 'ClaudeClient.cs',
    'AssistantJson.cs', 'AssistantKnowledge.cs', 'Zstd.cs', 'TexDecode.cs', 'FastHash.cs', 'SharedOutfitParts.Data.cs',
    'AssemblyInfo.cs', 'TestTier.cs', 'LocalTestConfig.cs', 'UiAudit.cs', 'CheckRecycleBin.cs', 'Lang.cs',
}
# Calls whose string arguments never reach the screen.
SKIP_CALLS = {
    'Log', 'LogLine', 'LogError', 'Trace', 'TraceLine', 'Debug', 'Assert', 'Fail', 'WriteLine', 'Write', 'Equals', 'StartsWith',
    'EndsWith', 'Contains', 'IndexOf', 'LastIndexOf', 'Replace', 'Split', 'Trim', 'TrimEnd', 'TrimStart', 'Combine',
    'GetFolderPath', 'Matches', 'Match', 'IsMatch', 'Regex', 'GetEnvironmentVariable', 'SetEnvironmentVariable',
    'OpenSubKey', 'CreateSubKey', 'GetValue', 'SetValue', 'GetManifestResourceStream', 'ContainsKey', 'TryGetValue',
    'GetString', 'GetBool', 'GetInt', 'GetLong', 'GetDouble', 'GetList', 'GetObject', 'GetArray', 'Str', 'Num', 'Bool',
    'ParseExact', 'TryParseExact', 'ToString', 'GetEnumerator', 'Field', 'Prop', 'DllImport', 'GetProcessesByName',
    'EnumerateFiles', 'GetFiles', 'GetDirectories', 'EnumerateDirectories', 'ChangeExtension', 'GetExtension',
    'SetWindowTheme', 'FindWindow', 'SendMessage', 'StringComparer', 'Escape', 'Unescape', 'FromName', 'Header',
    'AddHeader', 'Add_Header', 'TryAddWithoutValidation', 'MediaTypeHeaderValue', 'Uri', 'Json', 'JsonEscape',
    'Font', 'FontFamily', 'FromHtml', 'ProcessStartInfo', 'FourCC', 'NotShown',
}
# Properties that hold names for code or screen readers, not text on screen.
DATA_WORDS = {'Fluffy'}   # data keys, never shown (GameModRow.Kind)
SKIP_LHS = {'Name', 'AccessibleName', 'AccessibleDescription', 'Tag', 'Key', 'FileName', 'Arguments', 'Verb', 'Filter', 'DefaultExt'}
DELIMS = {',', ';', '=', '?', ':', '=>', '+=', '-=', '&&', '||', '==', '!=', '??', '<', '>', '<=', '>=', '|', '&', '!'}
KEYWORD_DELIMS = {'return', 'case', 'else', 'yield', 'throw', 'in', 'is', 'as'}
MULTI_OPS = ['==', '!=', '<=', '>=', '&&', '||', '+=', '-=', '*=', '/=', '|=', '&=', '=>', '??', '++', '--', '<<', '>>', '::']


class Tok:
    __slots__ = ('kind', 'v', 'line', 'start', 'end')

    def __init__(self, kind, v, line, start, end):
        self.kind, self.v, self.line, self.start, self.end = kind, v, line, start, end


class Group:
    __slots__ = ('open', 'items', 'line', 'start', 'end')

    def __init__(self, open_, items, line, start, end):
        self.open, self.items, self.line, self.start, self.end = open_, items, line, start, end


def escape_verbatim(s):
    return s.replace('\\', '\\\\').replace('"', '\\"').replace('\r', '').replace('\n', '\\n').replace('\t', '\\t')


def tokenize(text):
    toks = []
    i, n, line = 0, len(text), 1
    stack = []          # preprocessor: list of (skipping_branch, parent_skipping)
    skipping = False
    while i < n:
        c = text[i]
        if c == '\n':
            line += 1; i += 1; continue
        if c in ' \t\r\f\ufeff':
            i += 1; continue
        if c == '#':
            ls = text.rfind('\n', 0, i) + 1
            if text[ls:i].strip() == '':
                end = text.find('\n', i)
                end = n if end < 0 else end
                d = text[i:end].split('//')[0].strip()
                if d.startswith('#if'):
                    cond = d[3:].strip()
                    skip_this = cond in ('CLI', 'CHECKS', 'ASSISTANT') or cond.startswith('CHECKS') or cond.startswith('CLI')
                    stack.append((skip_this, skipping))
                    skipping = skipping or skip_this
                elif d.startswith('#else') and stack:
                    skip_this, parent = stack[-1]
                    stack[-1] = (not skip_this, parent)
                    skipping = parent or (not skip_this)
                elif d.startswith('#endif') and stack:
                    _, parent = stack.pop()
                    skipping = parent
                i = end; continue
        if text.startswith('//', i):
            end = text.find('\n', i); i = n if end < 0 else end; continue
        if text.startswith('/*', i):
            end = text.find('*/', i + 2); end = n if end < 0 else end + 2
            line += text.count('\n', i, end); i = end; continue
        if c == '@' and i + 1 < n and text[i + 1] == '"':
            j, buf, start_line = i + 2, [], line
            while j < n:
                if text[j] == '"':
                    if j + 1 < n and text[j + 1] == '"':
                        buf.append('"'); j += 2; continue
                    break
                if text[j] == '\n': line += 1
                buf.append(text[j]); j += 1
            if not skipping: toks.append(Tok('str', escape_verbatim(''.join(buf)), start_line, i, j + 1))
            i = j + 1; continue
        if c == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == '\\' else 1
            if not skipping: toks.append(Tok('str', text[i + 1:j], line, i, j + 1))
            i = j + 1; continue
        if c == "'":
            j = i + 1
            while j < n and text[j] != "'":
                j += 2 if text[j] == '\\' else 1
            if not skipping: toks.append(Tok('chr', text[i:j + 1], line, i, j + 1))
            i = j + 1; continue
        m = re.match(r'[A-Za-z_@][A-Za-z0-9_]*|[0-9][0-9A-Za-z_.]*', text[i:i + 200])
        if m:
            if not skipping: toks.append(Tok('id', m.group(0), line, i, i + len(m.group(0))))
            i += len(m.group(0)); continue
        op = next((o for o in MULTI_OPS if text.startswith(o, i)), c)
        if not skipping: toks.append(Tok('op', op, line, i, i + len(op)))
        i += len(op)
    return toks


CLOSE = {'(': ')', '[': ']', '{': '}'}


def build(toks):
    root, stack = [], []
    cur = root
    for t in toks:
        if t.kind == 'op' and t.v in CLOSE:
            g = Group(t.v, [], t.line, t.start, t.end)
            cur.append(g); stack.append((cur, g)); cur = g.items
        elif t.kind == 'op' and t.v in (')', ']', '}'):
            if stack:
                parent, g = stack.pop(); g.end = t.end; cur = parent
        else:
            cur.append(t)
    return root


def ui_like(s):
    """True when the text (placeholders removed) reads as words a person sees."""
    t = re.sub(r'\{\d+(:[^}]*)?\}', ' ', s).replace('\\n', ' ').replace('\\t', ' ').strip()
    if not re.search(r'[A-Za-z]{2,}', t): return False
    if re.search(r'https?://|www\.', t): return False
    if re.search(r'\\\\[dswbDSWB]|\(\?|\[\^|\\\\\.|\$\)', s): return False
    if s.startswith('^') or s.endswith('$'): return False
    if re.search(r'\{\\"|\\":', s): return False
    if re.fullmatch(r'<[^>]+>', t): return False
    if re.match(r'[A-Za-z]:\\\\|\\\\\\\\', s.strip()): return False   # a path (C:\..., \\server)
    words = re.sub(r'\{\d+(:[^}]*)?\}', '', s).replace('\\n', ' ').replace('\\t', ' ').strip()
    beside = re.search(r'\{\d+(:[^}]*)?\} | \{\d+(:[^}]*)?\}', s)   # "{0} selected", "by {0}"
    if ' ' not in words and re.search(r'\{\d', s) and not beside: return False   # esf{0}/{1}, b{0}.bin, EX{0}
    if ' ' not in words and not beside:   # one word: names for code
        if re.search(r'[._\\/:=*%#@<>|]', t) and not re.fullmatch(r'[A-Z][a-z]+[.:!?]', t): return False
        if re.fullmatch(r'[a-z][A-Za-z0-9\-]*', t): return False          # identifiers, keys, file stems
        if re.fullmatch(r'[A-Z][a-z0-9]+(?:[A-Z][a-z0-9]+)+', t): return False  # PascalCase keys
        if re.fullmatch(r'[A-Za-z]+[0-9]+[A-Za-z0-9]*', t): return False  # esf030, x64
        if re.fullmatch(r'[0-9A-Fa-f]{6,}', t): return False
        if re.search(r'^[-_]|[-_]$', t): return False                    # file-name stems: SlotsloaderBundle-
    if re.fullmatch(r'[#0.,NnFfDdXxyMHhmsTtz:\-/ ]+', t): return False
    return True


def src_text(text, items):
    if not items: return ''
    a = items[0].start; b = items[-1].end
    return re.sub(r'\s+', ' ', text[a:b]).strip()


class Collector:
    def __init__(self):
        self.entries = {}       # template -> list of (file, line, where, hint)
        self.comparisons = []
        self.order = []

    def add(self, tmpl, file, line, where, hint):
        if tmpl in DATA_WORDS: return
        if tmpl not in self.entries:
            self.entries[tmpl] = []; self.order.append(tmpl)
        if len(self.entries[tmpl]) < 3:
            self.entries[tmpl].append((file, line, where, hint))


def split_top(items, seps, keywords=()):
    segs, cur, delims = [], [], [None]
    for it in items:
        if isinstance(it, Tok) and ((it.kind == 'op' and it.v in seps) or (it.kind == 'id' and it.v in keywords)):
            segs.append(cur); delims.append(it.v); cur = []
        else:
            cur.append(it)
    segs.append(cur); delims.append(None)
    return segs, delims


def walk(items, call, coll, file, text, line_of):
    segs, delims = split_top(items, DELIMS, KEYWORD_DELIMS)
    for k, seg in enumerate(segs):
        before, after = delims[k], delims[k + 1]
        lhs = ''
        if before in ('=', '+=') and k > 0 and segs[k - 1]:
            last = segs[k - 1][-1]
            if isinstance(last, Tok) and last.kind == 'id': lhs = last.v + (' +=' if before == '+=' else ' =')
        operands, _ = split_top(seg, {'+'})
        chain = []
        loose = []
        for op in operands:
            if len(op) == 1 and isinstance(op[0], Tok) and op[0].kind == 'str':
                chain.append(('s', op[0].v, op[0].line))
            elif op:
                chain.append(('x', src_text(text, op), op[0].line))
                for it in op:
                    if isinstance(it, Tok) and it.kind == 'str': loose.append(it)
        # recurse into groups first (they carry their own call names)
        for idx, it in enumerate(seg):
            if isinstance(it, Group):
                name = ''
                if it.open == '(' and idx > 0 and isinstance(seg[idx - 1], Tok) and seg[idx - 1].kind == 'id':
                    name = seg[idx - 1].v
                if it.open == '[':
                    continue        # indexers and attributes: keys, not text
                walk(it.items, name, coll, file, text, line_of)
        if any(p[0] == 's' for p in chain):
            emit(chain, call, before, after, lhs, coll, file, seg)
        for t in loose:
            emit([('s', t.v, t.line)], call, before, after, lhs, coll, file, seg)


# ReplacePlanner.Plural, for the counts ReplacePlanner.N(n, "noun") builds ("1 file", "3 files").
def plural_of(noun):
    if noun in PLURAL_FIX: return PLURAL_FIX[noun]
    if len(noun) > 1 and noun.endswith('y') and noun[-2] not in 'aeiou': return noun[:-1] + 'ies'
    if noun.endswith(('sh', 'ch', 'x', 'ss')): return noun + 'es'
    return noun + 's'

PLURAL_FIX = {'replacement or tool mod': 'replacements and tool mods'}   # the code's own .Replace after N()


def emit(chain, call, before, after, lhs, coll, file, seg):
    if call == 'Filter' and len(chain) == 1 and chain[0][0] == 's':   # Lang.Filter("Mod archives|*.zip|All files|*.*")
        for part in chain[0][1].split('|')[0::2]:
            if ui_like(part): coll.add(part, file, chain[0][2], 'file dialog filter', 'a file type in a file dialog')
        return
    if call in SKIP_CALLS: return
    if before == 'case': return
    if lhs.split(' ')[0] in SKIP_LHS: return
    if call == 'N' and len(chain) == 1 and chain[0][0] == 's' and (ui_like(chain[0][1]) or re.fullmatch(r'[A-Za-z][A-Za-z \-]*', chain[0][1])):   # one word too: "slot"
        noun, ln = chain[0][1], chain[0][2]
        hint = '{0} = a number. English says "1 %s", "2 %s"' % (noun, plural_of(noun))
        for form in (noun, plural_of(noun)):
            coll.add('{0} ' + form, file, ln, 'N()', hint)
    parts = []
    for kind, v, ln in chain:
        if parts and parts[-1][0] == kind == 's':
            parts[-1] = ('s', parts[-1][1] + v, parts[-1][2])
        elif parts and parts[-1][0] == kind == 'x':
            parts[-1] = ('x', parts[-1][1] + ' + ' + v, parts[-1][2])
        else:
            parts.append((kind, v, ln))
    has_x = any(p[0] == 'x' for p in parts)
    lits = [p for p in parts if p[0] == 's']
    if has_x and any(re.search(r'\{\d', p[1]) for p in lits):
        parts = lits; has_x = False       # a format template joined with more: keep its pieces
    if has_x and not ui_like(''.join(p[1] if p[0] == 's' else '{0}' for p in parts)):
        parts = lits; has_x = False
    if has_x:
        tmpl, hints, n = '', [], 0
        for kind, v, ln in parts:
            if kind == 's': tmpl += v
            else:
                tmpl += '{%d}' % n; hints.append('{%d} = %s' % (n, v[:80])); n += 1
        units = [(tmpl, parts[0][2], '; '.join(hints))]
    else:
        units = [(p[1], p[2], '') for p in parts]
    for tmpl, ln, hint in units:
        if not ui_like(tmpl): continue
        core = tmpl.strip()
        # a template that is mostly placeholders would match people's own mod names: keep the pieces instead
        words = re.sub(r'\{\d+(:[^}]*)?\}', '', core)
        # (the app matches finished text only against entries with 3+ letters; shorter ones work through Lang.T(format, ...))
        if '{' in core and len(re.findall(r'[A-Za-z]', words)) < 2: continue
        if before in ('==', '!=') or after in ('==', '!='):
            coll.comparisons.append('%s:%d  %s' % (file, ln, core)); continue
        where = (call + '()') if call else (lhs or '')
        coll.add(core, file, ln, where, hint)


def collect():
    coll = Collector()
    per_file = {}
    for path in sorted(SRC.glob('*.cs')):
        if SKIP_FILE.search(path.name) or path.name in SKIP_NAMES: continue
        text = path.read_text(encoding='utf-8-sig')
        lines = text.split('\n')
        before = len(coll.order)
        walk(build(tokenize(text)), '', coll, path.name, text, None)
        per_file[path.name] = len(coll.order) - before
        coll.lines = getattr(coll, 'lines', {})
        coll.lines[path.name] = lines
    return coll, per_file


def entry_id(en):
    return hashlib.sha1(en.encode('utf-8')).hexdigest()[:8]


def read_catalogue(path):
    tr = {}
    if not path.exists(): return tr
    en = None
    for raw in path.read_text(encoding='utf-8-sig').split('\n'):
        line = raw.rstrip('\r')
        if line.startswith('en: '): en = line[4:]
        elif line.startswith('tr: ') or line == 'tr:':
            if en is not None: tr[en] = line[4:] if len(line) > 3 else ''
            en = None
    return tr


HEADER = """# Slotsloader Manager interface text: {name} ({code})
#
# One entry per English text, in source order. Write the {name} text on the tr: line; leave it empty to show English.
#   en:  the English text exactly as the app builds it. Keep C# escapes as they are: \\n is a line break, \\" a quote.
#   tr:  your text. Keep every {{0}}, {{1}} ... (you may move them; each must appear once). Keep \\n where a line
#        break belongs. Keep **, `, [[...]] marks if any. Product names stay: Slotsloader, Slotsloader Manager, REFramework,
#        Street Fighter 6, SF6, Steam, Nexus, PAK, ZIP, RAR, 7Z, Claude.
# The comment lines above each entry say where the text is used: file:line, the call or setting it goes to
# (Text = for a label or button, DrawText() for painted text, Show() for a message box, Chip.Good() for a small tag),
# and what each {{n}} holds. Regenerated by tools/lang/extract_strings.py; translations are kept by their English text.
"""


def write_catalogues(coll):
    LANG.mkdir(exist_ok=True)
    for code, name in LANGS.items():
        path = LANG / (code + '.txt')
        old = read_catalogue(path)
        out = [HEADER.format(name=name, code=code)]
        for en in coll.order:
            for file, ln, where, hint in coll.entries[en]:
                snippet = coll.lines[file][ln - 1].strip() if ln - 1 < len(coll.lines[file]) else ''
                if len(snippet) > 150: snippet = snippet[:147] + '...'
                out.append('# %s  %s:%d  %s%s' % (entry_id(en), file, ln, where, ('  | ' + hint) if hint else ''))
                out.append('#     ' + snippet)
            out.append('en: ' + en)
            out.append('tr: ' + old.get(en, ''))
            out.append('')
        gone = [en for en in old if en not in coll.entries and old[en]]
        if gone:
            out.append('# Obsolete: no longer in the source. Kept so the text is not lost; the build leaves this section out,')
            out.append('# so delete an entry once you are sure it is not needed.')
            out.append('')
            for en in gone:
                out.append('en: ' + en); out.append('tr: ' + old[en]); out.append('')
        path.write_text('\n'.join(out), encoding='utf-8', newline='\n')


def main():
    coll, per_file = collect()
    write_catalogues(coll)
    words = sum(len(re.findall(r'[A-Za-z]+', e)) for e in coll.order)
    print('%d entries, %d English words, %d comparisons skipped' % (len(coll.order), words, len(coll.comparisons)))
    if '--report' in sys.argv:
        rep = ['Comparisons against interface-looking text (check these still work when the text is translated):']
        rep += coll.comparisons
        rep += ['', 'Entries per file:']
        rep += ['%5d %s' % (v, k) for k, v in sorted(per_file.items(), key=lambda kv: -kv[1]) if v]
        (LANG / 'extract-report.txt').write_text('\n'.join(rep), encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main()
