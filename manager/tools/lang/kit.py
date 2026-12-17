#!/usr/bin/env python3
"""Translation kits: one spreadsheet (.xlsx) per language, for translators outside this repository.

  python tools/lang/catalogue.py kit <code> [--out <folder>] [--name <name in the language>] [--english <name in English>]
      Writes "Slotsloader Manager translation - <language> (<code>).xlsx": every interface text, with the current
      translation filled in (an existing language) or empty (a new one). Opens in Excel, Google Sheets, LibreOffice.
  python tools/lang/catalogue.py import <kit.xlsx>
      Reads a returned kit: adds the language to lang/languages.txt if it is new (or updates its names and credits),
      creates lang/<code>.txt for a new language, writes every translation in, and lists rows it could not use.

The app reads the same kit: Gear > Language > Add a translation file (LangKit.cs), so a translator sees their text
in place before sending it back. Needs openpyxl (pip install openpyxl).
"""
import datetime
import hashlib
import pathlib
import re
import sys

try:
    import openpyxl
    from openpyxl.styles import Alignment, Font, PatternFill
except ImportError:
    openpyxl = None

ROOT = pathlib.Path(__file__).resolve().parents[2]
LANG = ROOT / 'lang'
LANGUAGES = LANG / 'languages.txt'
PH = re.compile(r'\{\d+(?::[^}]*)?\}')

SHEET = 'Translate'
ABOUT = 'About'
README = 'Read me'
COLUMNS = ['ID', 'English', 'Translation', 'What {0}, {1} ... are', 'Where it shows', 'Your note']
ABOUT_ROWS = [('Language code', 'code'), ('Language name in the language itself', 'name'),
              ('Language name in English', 'english'), ('Translated by', 'credits')]

READ_ME = """Thank you for translating Slotsloader Manager!

1. Write your text in the Translation column of the "Translate" sheet. An empty cell shows the English text.
2. Keep every {0}, {1} and so on. The app puts a name, a number or another sentence there. Move them wherever your language needs them; the "What {0}, {1} ... are" column says what each one holds.
3. Keep a line break wherever the English has one (Excel: Alt+Enter, Google Sheets: Ctrl+Enter).
4. Keep these names as they are: Slotsloader, Slotsloader Manager, REFramework, Street Fighter 6, SF6, Steam, Nexus, PAK, ZIP, RAR, 7Z, Claude.
5. Buttons, tabs and small tags have little room: keep those short. "Where it shows" says what each text is.
6. Some texts are pieces the app joins (a word followed by an outfit name, a number followed by a word). Translate them so the joined text reads naturally.
7. Don't change the ID and English columns, and don't delete or sort rows away. You may filter, hide columns and add notes in "Your note".
8. Fill in the "About" sheet: the language code if it is empty (for example de, pt-BR, ko), the name of your language as it should appear in the Language menu, and your name for the credits.

See your text in the app: click the gear button at the top, then Language > Add a translation file..., and pick this file. The Manager restarts in your language. After changing the file, add it again. Anyone can use your file the same way: it shows in the Language menu with your name, and it stays through Manager updates.

When you're done, send the file back as .xlsx (Google Sheets: File > Download > Microsoft Excel)."""

REVIEW_NOTE = """This language already has a first draft. Please correct anything that sounds unnatural, wrong or too long for its place, and fill any empty cells."""

KINDS = [('Show()', 'message box'), ('Text =', 'label, button or window title'), ('Button(', 'button'),
         ('DrawText', 'text drawn on screen'), ('MeasureText', 'text drawn on screen'), ('SetToolTip', 'tooltip'),
         ('ToolTip', 'tooltip'), ('ToolStripMenuItem', 'menu item'), ('Items.Add', 'menu or list item'),
         ('Chip', 'small tag'), ('Neutral', 'small tag'), ('PlaceholderText', 'hint inside a text box'),
         ('Add()', 'line in a list or message'), ('Status', 'status bar text'), ('N()', 'a count: number and word')]


def entry_id(en):
    return hashlib.sha1(en.encode('utf-8')).hexdigest()[:8]


def need_openpyxl():
    if openpyxl is None:
        sys.exit('This needs openpyxl: pip install openpyxl')


# ---- lang/languages.txt ------------------------------------------------------------------------------------------

def read_languages():
    langs = {}
    if not LANGUAGES.exists(): return langs
    for line in LANGUAGES.read_text(encoding='utf-8-sig').split('\n'):
        line = line.rstrip('\r')
        if not line.strip() or line.startswith('#'): continue
        parts = (line.split('\t') + ['', '', '', ''])[:4]
        langs[parts[0].strip()] = {'code': parts[0].strip(), 'name': parts[1].strip(), 'english': parts[2].strip(),
                                   'credits': parts[3].strip()}
    return langs


def write_languages(langs):
    text = LANGUAGES.read_text(encoding='utf-8-sig') if LANGUAGES.exists() else ''
    head = [l for l in text.split('\n') if l.startswith('#')]
    body = ['\t'.join([l['code'], l['name'], l['english'], l['credits']]).rstrip('\t') for l in langs.values()]
    LANGUAGES.write_text('\n'.join(head + body) + '\n', encoding='utf-8', newline='\n')


# ---- the catalogue -----------------------------------------------------------------------------------------------

def read_catalogue(code):
    """Active entries in order: [{'en', 'tr', 'ctx': [comment lines]}], obsolete ones left out."""
    path = LANG / (code + '.txt')
    entries, ctx, obsolete = [], [], False
    for raw in path.read_text(encoding='utf-8-sig').split('\n'):
        line = raw.rstrip('\r')
        if line.startswith('# Obsolete'): obsolete = True
        if line.startswith('#'): ctx.append(line); continue
        if line.startswith('en: '):
            if not obsolete: entries.append({'en': line[4:], 'tr': '', 'ctx': ctx})
            ctx = []
        elif (line.startswith('tr: ') or line == 'tr:') and entries and not obsolete and 'done' not in entries[-1]:
            entries[-1]['tr'] = line[4:] if len(line) > 3 else ''
            entries[-1]['done'] = True
    return entries


def any_catalogue():
    for p in sorted(LANG.glob('*.txt')):
        if p.name not in ('languages.txt', 'extract-report.txt'): return p.stem
    sys.exit('No catalogue in lang/: run tools/lang/extract_strings.py first.')


def unescape(s):
    out, i = [], 0
    while i < len(s):
        ch = s[i]
        if ch != '\\' or i + 1 >= len(s): out.append(ch); i += 1; continue
        n = s[i + 1]; i += 2
        if n == 'n': out.append('\n')
        elif n == 'r': out.append('\r')
        elif n == 't': out.append('\t')
        elif n == '"': out.append('"')
        elif n == "'": out.append("'")
        elif n == '\\': out.append('\\')
        elif n == 'u' and re.fullmatch(r'[0-9A-Fa-f]{4}', s[i:i + 4]): out.append(chr(int(s[i:i + 4], 16))); i += 4
        else: out.append('\\' + n)
    return ''.join(out)


def escape(s):
    """Back to the catalogue's C# escapes (line breaks as they are: \\r\\n stays \\r\\n)."""
    return s.replace('\\', '\\\\').replace('\r', '\\r').replace('\n', '\\n').replace('\t', '\\t').replace('"', '\\"')


def lines_of(s):
    return s.replace('\r\n', '\n').replace('\r', '\n')


def cell_text(s):
    # Excel refuses control characters other than tab and line break: show those escaped
    s = lines_of(s)   # a cell shows plain line breaks; import puts \r\n back where the English has it
    return re.sub(r'[\x00-\x08\x0b\x0c\x0e-\x1f]', lambda m: '\\u%04x' % ord(m.group(0)), s)


def describe(e):
    hints, kinds, files = [], [], []
    for c in e['ctx']:
        m = re.match(r'# [0-9a-f]{8}  (\S+?):\d+\s+(.*)$', c)
        if not m: continue
        f, rest = m.group(1), m.group(2)
        where, _, hint = rest.partition('  | ')
        if hint and hint not in hints: hints.append(hint)
        kind = next((k for key, k in KINDS if key in where), '')
        if kind and kind not in kinds: kinds.append(kind)
        f = re.sub(r'\.cs$', '', f)
        f = re.sub(r'^MainForm', '', f) or 'main window'
        f = re.sub(r'(?<=[a-z])(?=[A-Z])', ' ', f).lower()
        if f not in files: files.append(f)
    where = ', '.join(kinds) + (' · ' if kinds else '') + ', '.join(files[:3])
    return '; '.join(hints), where


# ---- kit -------------------------------------------------------------------------------------------------------

def make_kit(code, out_dir, name=None, english=None):
    """code 'new': a blank kit for any language; the translator fills in the code on the About sheet."""
    need_openpyxl()
    langs = read_languages()
    blank = code == 'new'
    info = dict(langs.get(code) or {'code': '' if blank else code, 'name': '', 'english': '', 'credits': ''})
    if name: info['name'] = name
    if english: info['english'] = english
    source = code if not blank and (LANG / (code + '.txt')).exists() else any_catalogue()
    entries = read_catalogue(source)
    existing = source == code

    wb = openpyxl.Workbook()
    ws = wb.active; ws.title = SHEET
    head_font, grey = Font(bold=True), PatternFill('solid', fgColor='EDEDED')
    todo_fill = PatternFill('solid', fgColor='FFF4C2')
    wrap = Alignment(wrap_text=True, vertical='top')
    ws.append(COLUMNS)
    for c in ws[1]: c.font = head_font; c.fill = PatternFill('solid', fgColor='D9D9D9')
    widths = [11, 60, 60, 34, 30, 28]
    for i, w in enumerate(widths): ws.column_dimensions['ABCDEF'[i]].width = w
    filled = 0
    for e in entries:
        hint, where = describe(e)
        tr = e['tr'] if existing else ''
        if tr: filled += 1
        row = [entry_id(e['en']), cell_text(unescape(e['en'])), cell_text(unescape(tr)), hint, where, '']
        ws.append(row)
        r = ws.max_row
        for col, cell in enumerate(ws[r]):
            cell.alignment = wrap
            if isinstance(cell.value, str): cell.data_type = 's'   # text that starts with = stays text
            if col in (0, 1): cell.fill = grey
            if col == 2:
                cell.number_format = '@'
                if not tr: cell.fill = todo_fill
            if col >= 3: cell.font = Font(color='595959')
    ws.freeze_panes = 'A2'
    ws.auto_filter.ref = 'A1:F%d' % ws.max_row

    about = wb.create_sheet(ABOUT)
    about.column_dimensions['A'].width = 40; about.column_dimensions['B'].width = 50
    about.append(['Slotsloader Manager translation']); about['A1'].font = Font(bold=True, size=13)
    about.append([])
    for label, key in ABOUT_ROWS:
        about.append([label, info.get(key, '')])
        about.cell(row=about.max_row, column=1).font = head_font
        about.cell(row=about.max_row, column=2).data_type = 's'
    about.append([])
    about.append(['Made', '%s, %d texts, %d with a translation' % (datetime.date.today().isoformat(), len(entries), filled)])
    about.append(['Fill in the code (for example de, pt-BR, ko, zh-Hant), the names and your credits above.' if blank else 'Fill in the names and your credits above.'])

    readme = wb.create_sheet(README)
    readme.column_dimensions['A'].width = 120
    text = READ_ME + ('\n\n' + REVIEW_NOTE if filled else '')
    for para in text.split('\n'):
        readme.append([para])
        readme.cell(row=readme.max_row, column=1).alignment = Alignment(wrap_text=True, vertical='top')
    readme['A1'].font = Font(bold=True, size=13)
    wb.move_sheet(README, offset=-2)
    wb.active = 0

    label = info['english'] or info['name'] or code
    out = pathlib.Path(out_dir) / ('Slotsloader Manager translation - new language.xlsx' if blank else 'Slotsloader Manager translation - %s (%s).xlsx' % (label, code))
    out.parent.mkdir(parents=True, exist_ok=True)
    wb.save(out)
    print('%s: %d texts, %d already translated' % (out, len(entries), filled))
    return out


# ---- import ----------------------------------------------------------------------------------------------------

def read_kit(path):
    need_openpyxl()
    wb = openpyxl.load_workbook(path, read_only=True, data_only=True)
    if SHEET not in wb.sheetnames: sys.exit('No "%s" sheet in %s: is this a translation kit?' % (SHEET, path))
    info = {'code': '', 'name': '', 'english': '', 'credits': ''}
    if ABOUT in wb.sheetnames:
        labels = dict(ABOUT_ROWS)
        for row in wb[ABOUT].iter_rows(values_only=True):
            if row and row[0] in labels and len(row) > 1 and row[1] is not None:
                info[labels[row[0]]] = str(row[1]).strip()
    rows = list(wb[SHEET].iter_rows(values_only=True))
    head = [str(h or '').strip() for h in rows[0]]
    try:
        ci, ce, ct = head.index('ID'), head.index('English'), head.index('Translation')
    except ValueError:
        sys.exit('The "%s" sheet needs the ID, English and Translation columns.' % SHEET)
    items = []
    for n, row in enumerate(rows[1:], start=2):
        get = lambda i: '' if i >= len(row) or row[i] is None else str(row[i])
        items.append((n, get(ci).strip(), get(ce), get(ct)))
    return info, items


def shaped(en, cell):
    """The cell as a catalogue tr: value. Text kept as the English is the English exactly; otherwise the English's
    leading and trailing line breaks and spaces, and its kind of line break (\\r\\n or \\n), are kept."""
    real_en = unescape(en)
    text = lines_of(cell).strip()
    if not text: return ''
    if text == lines_of(real_en).strip(): return en
    core = lines_of(real_en)
    lead = core[:len(core) - len(core.lstrip())]
    trail = core[len(core.rstrip()):]
    text = lead + text + trail
    if '\r\n' in real_en: text = text.replace('\n', '\r\n')
    return escape(text)


def import_kit(path, clear_empty=False):
    info, items = read_kit(path)
    code = info['code']
    if not re.fullmatch(r'[a-z]{2,3}(-[A-Za-z0-9]{2,8})*', code or ''):
        sys.exit('The About sheet needs a language code such as de, pt-BR or ko (found "%s").' % code)
    if code == 'en': sys.exit('English is the source language: nothing to import.')
    langs = read_languages()
    new = code not in langs
    old = langs.get(code, {'code': code, 'name': '', 'english': '', 'credits': ''})
    for k in ('name', 'english', 'credits'):
        if info[k]: old[k] = info[k]
    if not old['name']: sys.exit('The About sheet needs the language name as it should appear in the menu.')
    langs[code] = old
    cat = LANG / (code + '.txt')
    if not cat.exists():
        template = LANG / (any_catalogue() + '.txt')
        text = template.read_text(encoding='utf-8')
        text = re.sub(r'(?m)^tr: .*$', 'tr: ', text)
        text = re.sub(r'(?m)^# Slotsloader Manager interface text: .*$',
                      '# Slotsloader Manager interface text: %s (%s)' % (old['english'] or old['name'], code), text, count=1)
        cut = text.find('\n# Obsolete')
        if cut >= 0: text = text[:cut + 1]
        cat.write_text(text, encoding='utf-8', newline='\n')
    write_languages(langs)

    lines = cat.read_text(encoding='utf-8').split('\n')
    by_en, by_id, en_now = {}, {}, None
    for i, line in enumerate(lines):
        if line.startswith('# Obsolete'): break
        if line.startswith('en: '): en_now = line[4:]
        elif (line.startswith('tr: ') or line == 'tr:') and en_now is not None:
            by_en.setdefault(en_now, i); by_id.setdefault(entry_id(en_now), (en_now, i)); en_now = None
    applied, cleared, gone, bad = 0, 0, [], []
    for n, eid, en_cell, tr_cell in items:
        en = escape(en_cell)
        target = by_en.get(en)
        if target is None and eid in by_id: en, target = by_id[eid]
        if target is None:
            if tr_cell.strip(): gone.append(n)
            continue
        tr = shaped(en, tr_cell)
        if not tr and not clear_empty: continue   # an empty cell keeps what the catalogue has (--clear-empty empties it)
        if tr and sorted(set(PH.findall(tr)) - set(PH.findall(en))):
            bad.append('row %d: %s not in the English' % (n, ', '.join(sorted(set(PH.findall(tr)) - set(PH.findall(en))))))
            continue
        before = lines[target]
        lines[target] = 'tr: ' + tr
        if lines[target] != before:
            if tr: applied += 1
            else: cleared += 1
    cat.write_text('\n'.join(lines), encoding='utf-8', newline='\n')
    total = sum(1 for l in lines if l.startswith('tr: ') and len(l) > 4)
    print('%s %s (%s): %d texts changed, %d emptied; %d of %d have text now' %
          ('Added' if new else 'Updated', old['name'], code, applied, cleared, total, len(by_en)))
    if gone: print('Rows whose English is no longer in the app (skipped): ' + ', '.join(map(str, gone[:40])))
    for b in bad: print('Skipped ' + b)
    print('Next: python tools/lang/catalogue.py check %s, then build.' % code)


if __name__ == '__main__':
    print(__doc__)
