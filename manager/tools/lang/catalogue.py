#!/usr/bin/env python3
"""Work on one language catalogue (lang/<code>.txt) in batches.

  python tools/lang/catalogue.py next  <code> [count]   print the next untranslated entries (id, where, English)
  python tools/lang/catalogue.py fill  <code> <file>    apply a batch file: one line per entry, "<id><TAB><text>"
  python tools/lang/catalogue.py check <code>           check placeholders, escapes and punctuation
  python tools/lang/catalogue.py stats <code>           how many entries are done
  python tools/lang/catalogue.py find  <code> <words>   show entries whose English or text contains the words (for consistency)
  python tools/lang/catalogue.py kit   <code> [--out <folder>] [--name <name>] [--english <name>]
                                                          a spreadsheet for a translator (tools/lang/kit.py);
                                                          code "new": a blank one for any language
  python tools/lang/catalogue.py import <kit.xlsx>        bring a returned spreadsheet in (a new language too);
                                                          empty cells keep the current text, --clear-empty empties them

A batch line may use \\n for a line break, as the catalogue does. A line "<id><TAB>=" keeps the English as it is
(for names and technical text that stay English). A later fill of the same id replaces the earlier text.
"""
import hashlib
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
if hasattr(sys.stdout, 'reconfigure'): sys.stdout.reconfigure(encoding='utf-8', errors='replace')
LANG = ROOT / 'lang'
PH = re.compile(r'\{\d+(?::[^}]*)?\}')


def entry_id(en):
    return hashlib.sha1(en.encode('utf-8')).hexdigest()[:8]


def load(code):
    path = LANG / (code + '.txt')
    lines = path.read_text(encoding='utf-8').split('\n')
    entries, comments = [], []
    for i, line in enumerate(lines):
        if line.startswith('#'):
            comments.append(line)
        elif line.startswith('en: '):
            entries.append({'en': line[4:], 'en_line': i, 'tr_line': None, 'tr': '', 'ctx': comments})
            comments = []
        elif (line.startswith('tr: ') or line == 'tr:') and entries and entries[-1]['tr_line'] is None:
            entries[-1]['tr_line'] = i
            entries[-1]['tr'] = line[4:] if len(line) > 3 else ''
        elif line.strip() == '':
            comments = [] if not comments or not comments[-1].startswith('# Obsolete') else comments
    return path, lines, entries


def short_ctx(e):
    out = []
    for c in e['ctx']:
        m = re.match(r'# [0-9a-f]{8}  (\S+)\s+(.*)', c)
        if m: out.append((m.group(1) + ' ' + m.group(2)).strip())
    words = len(re.findall(r'[A-Za-z]+', e['en']))
    snippet = ''
    if words <= 3:
        for c in e['ctx']:
            if c.startswith('#     '):
                snippet = c[6:]; break
    return out[:2], snippet


def cmd_next(code, count=120):
    _, _, entries = load(code)
    todo = [e for e in entries if e['tr'] == '']
    for e in todo[:count]:
        ctx, snippet = short_ctx(e)
        print('%s  [%s]' % (entry_id(e['en']), ' ; '.join(ctx)))
        if snippet: print('          code: ' + snippet)
        print('    ' + e['en'])
    print('-- %d shown, %d untranslated of %d' % (min(count, len(todo)), len(todo), len(entries)))


def cmd_fill(code, batch):
    path, lines, entries = load(code)
    by_id = {}
    for e in entries:
        by_id.setdefault(entry_id(e['en']), e)
    applied, unknown = 0, []
    for raw in pathlib.Path(batch).read_text(encoding='utf-8-sig').split('\n'):
        raw = raw.rstrip('\r')
        if not raw.strip() or raw.startswith('#'): continue
        if '\t' not in raw:
            unknown.append(raw[:60]); continue
        eid, text = raw.split('\t', 1)
        e = by_id.get(eid.strip())
        if not e:
            unknown.append(eid); continue
        text = e['en'] if text.strip() == '=' else text.strip()
        lines[e['tr_line']] = 'tr: ' + text
        e['tr'] = text
        applied += 1
    path.write_text('\n'.join(lines), encoding='utf-8', newline='\n')
    print('applied %d' % applied)
    if unknown: print('not found: ' + ', '.join(unknown[:20]))
    problems = check_entries(code, [e for e in entries if e['tr']])
    for p in problems[:40]: print(p)


def check_entries(code, entries):
    out = []
    cjk = code in ('ja', 'zh-Hans', 'zh-Hant')
    for e in entries:
        en, tr = e['en'], e['tr']
        if not tr: continue
        eid = entry_id(en)
        a, b = sorted(PH.findall(en)), sorted(PH.findall(tr))
        if a != b:
            missing = [p for p in a if p not in b]
            extra = [p for p in b if p not in a]
            if extra or any(b.count(p) > 1 for p in b):
                out.append('%s  placeholders differ: en %s, text %s' % (eid, a, b))
            elif missing:
                out.append('%s  (warning) placeholder dropped %s: fine only for an English plural ending' % (eid, missing))
        if en.count('\\n') != tr.count('\\n') and tr != en:
            out.append('%s  (warning) line breaks: en %d, text %d' % (eid, en.count('\\n'), tr.count('\\n')))
        if '—' in tr and not (code == 'zh-Hans' and '——' in tr and '—' not in tr.replace('——', '')):   # Chinese writes its dash doubled
            out.append('%s  em-dash in the text: use another mark' % eid)
        if re.search(r'(?<!\\)"', tr.replace('\\"', '')) and '\\"' in en:
            out.append('%s  (warning) quote marks: the English escapes them as \\"' % eid)
        if cjk and tr != en and re.search(r'[A-Za-z]{4,} [a-z]{3,} [a-z]{3,}', tr):
            out.append('%s  (warning) looks like English words left in: %s' % (eid, tr[:60]))
        if tr.startswith(' ') or tr.endswith(' '):
            out.append('%s  leading or trailing space' % eid)
    return out


def cmd_check(code):
    _, _, entries = load(code)
    probs = check_entries(code, entries)
    for p in probs: print(p)
    done = sum(1 for e in entries if e['tr'])
    print('-- %d problems or warnings; %d of %d entries have text' % (len(probs), done, len(entries)))


def cmd_stats(code):
    _, lines, entries = load(code)
    cut = next((i for i, l in enumerate(lines) if l.startswith('# Obsolete')), len(lines))
    entries = [e for e in entries if e['en_line'] < cut]   # the Obsolete section is not in the app
    done = sum(1 for e in entries if e['tr'])
    print('%s: %d of %d entries have text' % (code, done, len(entries)))


def cmd_find(code, words):
    _, _, entries = load(code)
    w = words.lower()
    for e in entries:
        if w in e['en'].lower() or w in e['tr'].lower():
            print('%s  %s\n          %s' % (entry_id(e['en']), e['en'][:110], e['tr'][:110] or '(empty)'))


if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) < 2: print(__doc__); sys.exit(1)
    if a[0] in ('kit', 'import'):
        sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
        import kit
        def opt(name, default=None):
            return a[a.index(name) + 1] if name in a and a.index(name) + 1 < len(a) else default
        if a[0] == 'kit': kit.make_kit(a[1], opt('--out', str(ROOT / 'out' / 'translation-kits')), opt('--name'), opt('--english'))
        else: kit.import_kit(a[1], '--clear-empty' in a)
        sys.exit(0)
    if a[0] == 'next': cmd_next(a[1], int(a[2]) if len(a) > 2 else 120)
    elif a[0] == 'fill': cmd_fill(a[1], a[2])
    elif a[0] == 'check': cmd_check(a[1])
    elif a[0] == 'stats': cmd_stats(a[1])
    elif a[0] == 'find': cmd_find(a[1], ' '.join(a[2:]))
    else: print(__doc__); sys.exit(1)
