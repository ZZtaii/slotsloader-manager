"""Drive palette (colormod/src/vfx/data.cpp, section 1) checked against the game's .efx files.

python -X utf8 tools/vfx_colour/drive_palette.py --reasy <REasy folder> [--write]

The table came from func/DriveColors.lua, which kept only the colours stored with alpha 255. Many Drive colours are
stored with another alpha (the green start of the Drive Rush hit's green -> yellow gradients: alpha 107), so the scan
never found them and they kept the game's green (19/12). This tool:
  - adds to each drive_* / parry_* file's list the colours it lacks (every non-grey u8 colour the file stores with an
    alpha byte; smoke_* files keep their hand-picked list: their dust colours stay);
  - lists, per file, the (r, g, b, a) quads stored with a != 255 for the colours of the list (s_<file>_a arrays).
The scan matches such a quad exactly (4 bytes, as strict as "r g b then 255") and the writes keep the alpha.
--write rewrites data.cpp's arrays in place; without it, prints the differences.
"""
import os, re, sys, argparse

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DATA = os.path.join(ROOT, "colormod", "src", "vfx", "data.cpp")
MT = os.path.join(HERE, "make_tables.py")

ap = argparse.ArgumentParser()
ap.add_argument("--reasy", required=True)
ap.add_argument("--write", action="store_true")
args = ap.parse_args()

sys.argv = [MT, "--reasy", args.reasy]
src = open(MT, encoding="utf-8").read()
src = src[:src.index("# ---- the fighter's files")]
G = {"__name__": "mt", "__file__": MT}
exec(compile(src, MT, "exec"), G)
PAK, efx_table, EFX_V = G["PAK"], G["efx_table"], G["EFX_V"]
BASE = "natives/stm/product/vfx/character/cmn/effecteditor/"

cpp = open(DATA, encoding="utf-8").read()
ARR = re.compile(r"static const RGB s_(efd_10_\w+)\[\] = \{ (.*?) \};\n(?:static const RGBA s_\1_a\[\] = \{ .*? \};\n)?")
out, changed = cpp, []
for m in list(ARR.finditer(cpp)):
    name = m.group(1)
    have = [tuple(map(int, t)) for t in re.findall(r"\{(\d+),(\d+),(\d+)\}", m.group(2))]
    data = PAK.get(BASE + name + ".efx.%d" % EFX_V)
    if data is None: sys.exit("not in the pak: " + name)
    quads = set()
    for k, o, v in efx_table(data):
        if k != "b" or o[2] != o[0] + 2 or o[0] + 3 >= len(data): continue
        quads.add(v + (data[o[0] + 3],))
    cols = list(have)
    if not name.startswith("efd_10_smoke"):
        cols += sorted({q[:3] for q in quads if q[:3] not in have and not (q[0] == q[1] == q[2])})
    cols = sorted(set(cols))
    alpha = sorted(q for q in quads if q[:3] in set(cols) and q[3] != 255)
    line = "static const RGB s_%s[] = { %s };\n" % (name, ", ".join("{%d,%d,%d}" % c for c in cols))
    if alpha: line += "static const RGBA s_%s_a[] = { %s };\n" % (name, ", ".join("{%d,%d,%d,%d}" % q for q in alpha))
    if line != m.group(0):
        changed.append((name, sorted(set(cols) - set(have)), alpha))
        out = out.replace(m.group(0), line)
    out = re.sub(r"ENTRY(?:_A)?\(%s\)" % name, ("ENTRY_A(%s)" if alpha else "ENTRY(%s)") % name, out)
for name, added, alpha in changed:
    print(name, "added", added, "alpha quads", len(alpha))
if args.write and out != cpp:
    open(DATA, "w", encoding="utf-8", newline="\n").write(out)
    print("data.cpp written")
