# An added outfit's weapon or prop must take the outfit's own colours (JP's cane, 02/01/2027).
#
# The costume scene names its weapons through battle_ud/<fd>vNN_model_parts.user, and that list names the colour list
# (<fd>_<folder>_ccvd.user) that colours them. This makes, for every outfit whose list names its own colour list, a mod with
# the game's own body and a changed colour 1 (no weapon), plus JP Outfit 3 with its cane, builds them in a lab and reads
# the pak: the slot's scene names the slot's list, never the game's, and that list names the slot's colour list only, which is
# in the pak with the mod's colour file. References to another outfit's colour list stay as the game has them.
#
#   python -I weapon_colours_test.py <costume_loader.exe> <paktool.exe> <re_chunk_000.pak> <loader data folder> <dlc folder or -> <work folder>
#
# The work folder must not exist or must hold this test's marker; the game's files are only read. Exit 0: all passed.
import json, os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

EXE, PAKTOOL, BASE, LDATA, DLC, WORK = [a if a == "-" else os.path.abspath(a) for a in sys.argv[1:7]]
MARK = os.path.join(WORK, "weapon_colours_test.marker")
if os.path.exists(WORK):
    if not os.path.exists(MARK): sys.exit("refused: %s exists and is not this test's" % WORK)
    d = os.path.join(WORK, "lab", "dlc")
    if os.path.lexists(d): os.rmdir(d)      # the link itself, never what it points at
    shutil.rmtree(WORK)
LAB, GAME = os.path.join(WORK, "lab"), os.path.join(WORK, "game")
os.makedirs(GAME); open(MARK, "w").close()
DATA = os.path.join(LAB, "reframework", "data", "SF6_Costumes_Data")
shutil.copytree(LDATA, os.path.join(DATA, "loader"))
if DLC != "-": subprocess.run(["cmd", "/c", "mklink", "/J", os.path.join(LAB, "dlc").replace("/", "\\"), DLC.replace("/", "\\")], check=True, capture_output=True)

def extract(pak, path):
    out = os.path.join(WORK, "x_%08x" % (abs(hash((pak, path))) & 0xFFFFFFFF))
    subprocess.run([PAKTOOL, "extract", pak, path, out], capture_output=True)
    if not os.path.exists(out): return None
    b = open(out, "rb").read(); os.remove(out); return b

def strings(b): return [m.decode("utf-16-le") for m in re.findall(rb"(?:[\x20-\x7e]\x00){6,}", b)]

NAMES = {7: "JP", 11: "Dee Jay", 12: "Lily", 20: "E. Honda", 21: "Jamie", 22: "Akuma", 26: "M. Bison", 28: "Mai", 30: "C. Viper", 33: "Yasmine"}
body = {}
for line in open(os.path.join(LDATA, "vanilla_costume_index.tsv"), encoding="utf-8", errors="replace"):
    m = re.search(r"natives/stm/product/model/esf/esf(\d{3})/(\d{3})/01/\S+\.mesh\.\d+$", line.strip().lower())
    if m: body.setdefault((int(m[1]), m[2]), m[0])

def lists_of(fd, n):
    p = "natives/stm/product/charparam/esf/%s/battle_ud/%sv%02d_model_parts.user.2" % (fd, fd, n)
    return p, extract(BASE, p)

jobs = [(f, n) for f in NAMES for n in range(6)]
with ThreadPoolExecutor(8) as ex: got = list(ex.map(lambda j: lists_of("esf%03d" % j[0], j[1]), jobs))
cases = []
for (f, n), (p, b) in zip(jobs, got):
    fd, folder = "esf%03d" % f, "%03d" % (n + 1)
    if b and any(s.lower().endswith("/%s_%s_ccvd.user" % (fd, folder)) for s in strings(b)) and (f, folder) in body:
        cases.append((f, folder, False))
cases.append((7, "003", True))

def changed(b):
    """Every enabled colour (1, then RGBA) turned red: 4 bytes each, the layout is kept."""
    b = bytearray(b); n = 0
    for o in range(0x40, len(b) - 8, 4):
        if b[o:o + 4] == b"\x01\0\0\0" and b[o + 7] == 0xFF and b[o + 4:o + 8] != b"\xff\xff\xff\xff":
            b[o + 4:o + 8] = b"\xff\0\0\xff"; n += 1
    return bytes(b), n

def make(c):
    f, folder, weapon = c
    fd = "esf%03d" % f
    base = "natives/stm/product/model/esf/%s/%s/" % (fd, folder)
    name = "Colours %s %s%s" % (fd, folder, " with weapon" if weapon else "")
    files = {body[(f, folder)]: None, base + "%s_%s_cmd_001.user.2" % (fd, folder): "colour"}
    if weapon: files[base + "30/%s_%s_30.mesh.230110883" % (fd, folder)] = None
    for p, kind in files.items():
        b = extract(BASE, p)
        if b is None: return (c, name, "missing in the game: " + p)
        if kind: b, n = changed(b)
        if weapon: b = b if kind else b[:-4] + b"\0\0\0\0" if b[-4:] == b"\0\0\0\0" else b
        out = os.path.join(LAB, "reframework", "costume_mods", NAMES[f], name, p)
        os.makedirs(os.path.dirname(out), exist_ok=True); open(out, "wb").write(b)
    return (c, name, None)

with ThreadPoolExecutor(8) as ex: made = list(ex.map(make, cases))
r = subprocess.run([EXE, LAB, "--base-pak", BASE], capture_output=True)
open(os.path.join(WORK, "out.txt"), "wb").write(r.stdout + r.stderr)
paks = [x for x in os.listdir(LAB) if re.match(r"re_chunk_000\.pak\.patch_\d+\.pak$", x)]
bad = 0
def result(name, ok, detail=""):
    global bad
    bad += not ok; print("%-58s %s  %s" % (name, "PASS" if ok else "FAIL", detail))
result("loader ran", r.returncode == 0 and len(paks) == 1, "%d %s" % (r.returncode, paks))
if bad: sys.exit(1)
PAK = os.path.join(LAB, paks[0])
outfits = {o["label"]: o for o in json.load(open(os.path.join(DATA, "outfits.json"), encoding="utf-8"))["outfits"]}
log = open(os.path.join(LAB, "SF6_CostumeLoader.log"), encoding="utf-8", errors="replace").read()
for c, name, err in made:
    f, folder, weapon = c
    fd = "esf%03d" % f
    if err: result(name, False, err); continue
    if name not in outfits: result(name, False, "no outfit"); continue
    new = "%03d" % (outfits[name]["costume_no"] + 1)
    lst = "natives/stm/product/charparam/esf/%s/battle%s/%sv%02d_model_parts.user.2" % (fd, new, fd, int(folder) - 1)
    b = extract(PAK, lst)
    if not b: result(name, False, "slot %s has no weapon list of its own" % new); continue
    refs = [s.lower() for s in strings(b) if "ccvd" in s.lower()]
    game = [s.lower() for s in strings(extract(BASE, lst.replace("/battle%s/" % new, "/battle_ud/"))) if "ccvd" in s.lower()]
    want = [s.replace("/%s/%s/" % (fd, folder), "/%s/%s/" % (fd, new)) for s in game]
    own = [s for s in refs if "/%s/%s/" % (fd, new) in s]
    there = bool(own) and extract(PAK, "natives/stm/" + own[0].lstrip("@") + ".2") is not None
    rel = "natives/stm/product/model/esf/%s/%s/%s_%s_cmd_001.user.2" % (fd, folder, fd, folder)
    mod_cmd = open(os.path.join(LAB, "reframework", "costume_mods", NAMES[f], name, rel), "rb").read()
    cmd = extract(PAK, "natives/stm/product/model/esf/%s/%s/%s_%s_cmd_001.user.2" % (fd, new, fd, folder))
    result(name, refs == want and there and cmd is not None and cmd == mod_cmd, "slot %s, %d of %d references are the slot's" % (new, len(own), len(refs)))
    scene = "%sv%02d" % (fd, outfits[name]["costume_no"])
    sb = extract(PAK, "natives/stm/product/charparam/esf/%s/%s.scn.20" % (fd, scene))
    s = [x.lower() for x in strings(sb or b"") if "model_parts.user" in x.lower()]
    result("  its scene names the slot's list", bool(s) and all("/battle%s/" % new in x for x in s), "%s, %d" % (scene, len(s)))
m = re.search(r"\d+ slots checked, (\d+) left out", log)
result("no slot left out", bool(m) and m[1] == "0", m[0] if m else "")
d = os.path.join(LAB, "dlc")
if os.path.lexists(d): os.rmdir(d)
print("%d FAILED" % bad if bad else "all passed"); sys.exit(1 if bad else 0)
