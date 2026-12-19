# VFX colour tables (the Color Mod's live VFX colour, 19/12/2026): for every fighter, where each colour of its effects sits in the
# game's own files, read with REasy (MIT, https://github.com/seifhassine/REasy: its efx codec and RSZ reader, never shipped).
# Output: one text file per fighter, colormod/data/SF6_ColorModNative_data/vfx_colour/esfNNN.txt, read by
#   - the stage loader (stages/loader/vfx_mods.cpp, colour slots): it serves two private copies of the fighter's effects (P1, P2),
#     each the game's file with every colour of the table nudged (P1: each u8 ^ 1, each f32 + 0.001; P2: ^ 2, + 0.002; a provider's
#     colour: its red byte ^ page), only where the game's file still has the size and crc32 the table names: a game update that
#     changed a file leaves that file out, never a wrong copy;
#   - the Color Mod (colormod/src/vfx/colour_live.cpp): where each colour sits, the game's values it paints from.
# Format (common/vfx_colour_table.hpp reads it): ASCII, one record a line, fields split by one space
#   SF6 VFX COLOUR 1
#   fighter <n>
#   efx <natives path> <size> <crc32: 8 hex digits>
#   b <o0> <o1> <o2> <v0> <v1> <v2>        u8 triple: the file offsets of r g b, the game's values
#   f <o0> <o1> <o2> <v0> <v1> <v2>        f32 triple, values %.9g
#   prov <natives path> <size> <crc32>
#   p <offset of red> <the game's rgba: 8 hex digits, r the low byte> <parameter name>
# Which colours (recolor rules of 19/12, Terry against the Terry RED WHITE BLUE mod): an item's colour fields "<prefix>.r/.g/.b"
# (but shadowColor), a clip's colour tracks "<prefix>.r/.g/.b" with the same key frames, material parameters whose name is a colour
# ("Color_Bright", "InSide_Color"...), an effect script's rgba properties, the same inside nested effects; the fighter's effect
# providers' colour extern parameters (via.effect.script.EffectCustomExternParameter, Type 1), never the Drive's (*_style_*,
# *_hit_style: Drive Colors owns them). The positions are found by writing marker values with REasy and searching the written file.
# One more table, status.txt (its fighter is 999): the common effects a hit puts on its victim, the game's one file for both sides
# (epve_status_000_00's: psycho, fire, electricity..., and those only a fighter's own providers play). The Color
# Mod alone reads it and paints the game's own resources; the stage loader takes esf*.txt only. Which and why: hit_colour.hpp.
# Run after a game update:
#   python -I tools/vfx_colour/make_tables.py --reasy C:\t\reasy_312 [--game <SF6 folder>] [--out <dir>] [esf027 ... | status]
# Needs Python 3.12 with mmh3 and zstandard. Reads re_chunk_000.pak only (the stage loader reads that one too), never a patch pak.
import sys, os, re, io, json, zlib, time, struct, argparse, contextlib, collections, builtins

ap = argparse.ArgumentParser()
ap.add_argument("--reasy", required=True)
ap.add_argument("--game", default=r"C:\Program Files (x86)\Steam\steamapps\common\Street Fighter 6")
ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "colormod", "data",
                                              "SF6_ColorModNative_data", "vfx_colour"))
ap.add_argument("esf", nargs="*")
A = ap.parse_args()

import mmh3, zstandard
sys.path.append(A.reasy)


class _Sentinel:                                                       # Python 3.15 names REasy uses, for 3.12
    def __init__(self, n): self.n = n
    def __repr__(self): return self.n
    def __bool__(self): return False
builtins.sentinel = _Sentinel
class _FrozenDict(dict):
    def __hash__(self): return hash(frozenset(self.items()))
builtins.frozendict = _FrozenDict
with contextlib.redirect_stdout(io.StringIO()):
    from file_handlers.efx.codec import read_effect, write_effect
    from file_handlers.efx.model import Effect
    from file_handlers.rsz.rsz_file import RszFile
    from utils.type_registry import TypeRegistry
    from utils.hash_util import murmur3_hash

EFX_V = 3474371
FGM = "natives/stm/product/vfx/character/fgm/"


# ---- the game's pak (re_chunk_000.pak) ------------------------------------------------------------------------------
def path_hash(p):
    p = p.replace("\\", "/")
    lo = mmh3.hash(p.lower().encode("utf-16-le"), 0xFFFFFFFF, signed=False)
    hi = mmh3.hash(p.upper().encode("utf-16-le"), 0xFFFFFFFF, signed=False)
    return (hi << 32) | lo

class Pak:
    def __init__(self, path):
        self.f = open(path, "rb")
        magic, major, minor, feat, count, fp = struct.unpack("<IBBhII", self.f.read(16))
        assert magic == 0x414B504B and major == 4, (path, hex(magic), major)
        tab = self.f.read(count * 48)
        self.e = {}
        for i in range(count):
            lo, hi, off, cs, ds, att, ck = struct.unpack_from("<IIqqqqq", tab, i * 48)
            self.e[(hi << 32) | lo] = (off, cs, ds, att)
    def exists(self, path): return path_hash(path) in self.e
    def get(self, path):
        h = path_hash(path)
        if h not in self.e: return None
        off, cs, ds, att = self.e[h]
        comp = att & 0xF
        self.f.seek(off)
        raw = self.f.read(cs)
        if comp == 0 or cs == ds: return raw
        if comp == 2: return zstandard.ZstdDecompressor().decompressobj().decompress(raw)
        if comp == 1: return zlib.decompressobj(-15).decompress(raw)
        raise ValueError("compression %d" % comp)

PAK = Pak(os.path.join(A.game, "re_chunk_000.pak"))


# ---- colours of an efx (the recolour walk, with marker values) --------------------------------------------------------
COLOUR_NAME = re.compile(r"(^|_)colou?r(_|$)|colou?r$", re.I)   # Color_Bright, InSide_Color, EM2_Color; never TriColorBlend_Use
SKIP_FIELDS = {"shadowColor"}

_names = {}
def material_names(path):
    """hash (signed, as the efx stores it) -> name, for the parameters of a material (its UTF-16 strings, hashed as ASCII)"""
    if path in _names: return _names[path]
    out = {}
    data = PAK.get("natives/stm/" + path.lower() + ".31") if path else None
    for s in re.findall(rb"(?:[\x20-\x7e]\x00){3,}", data or b""):
        t = s.decode("utf-16-le"); h = murmur3_hash(t.encode("ascii", "ignore"))
        out[h - (1 << 32) if h >= 1 << 31 else h] = t
    _names[path] = out
    return out

def prefixes(keys):
    pre = collections.defaultdict(set)
    for k in keys:
        if k[-2:] in (".r", ".g", ".b"): pre[k[:-2]].add(k[-1])
    return [p for p, s in pre.items() if s == {"r", "g", "b"}]

def do_fields(it, m):
    for p in prefixes(it.fields):
        if p.rpartition(".")[2] in SKIP_FIELDS: continue
        old = tuple(it.fields[p + "." + c] for c in "rgb")
        new = m.triple(old)
        for c, v in zip("rgb", new): it.fields[p + "." + c] = type(old[0])(v) if not isinstance(old[0], int) else int(v)

def do_tracks(tracks, m):
    named = {t.get("name"): t for t in tracks if isinstance(t, dict) and "keys" in t and isinstance(t.get("name"), str)}
    m.in_tracks = True
    try:
        for p in prefixes(named):
            r, g, b = (named[p + "." + c] for c in "rgb")
            fr = [[k.get("frame") for k in t["keys"]] for t in (r, g, b)]
            if not (fr[0] == fr[1] == fr[2]): continue
            for kr, kg, kb in zip(r["keys"], g["keys"], b["keys"]):
                old = (kr["value"], kg["value"], kb["value"])
                if not all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in old): continue
                nr, ng, nb = m.triple(old)
                kr["value"], kg["value"], kb["value"] = (type(old[0])(nr), type(old[1])(ng), type(old[2])(nb))
    finally:
        m.in_tracks = False

def do_params(it, m):
    rows = it.extras.get("parameters")
    if not isinstance(rows, list): return
    names = material_names(it.extras.get("materialHandle", ""))
    for row in rows:
        if not isinstance(row, dict) or row.get("type") != 1: continue
        v = row.get("value")
        if not (isinstance(v, tuple) and len(v) >= 3): continue
        name = names.get(row.get("hash"))
        if name is None or not COLOUR_NAME.search(name): continue
        row["value"] = tuple(m.floats3(*v[:3])) + tuple(v[3:])

def do_props(it, m):
    rows = it.extras.get("properties")
    if not isinstance(rows, list): return
    for row in rows:
        if isinstance(row, dict) and "rgba" in row and isinstance(row["rgba"], int):
            x = row["rgba"] & 0xFFFFFFFF
            r, g, b, a = x & 255, (x >> 8) & 255, (x >> 16) & 255, x >> 24
            r, g, b = m.bytes3(r, g, b)
            y = r | g << 8 | b << 16 | a << 24
            row["rgba"] = y - ((1 << 32) if row["rgba"] < 0 and y >= 1 << 31 else 0)

def walk_extras(v, m):
    if isinstance(v, Effect): recolour(v, m); return
    if isinstance(v, dict):
        for x in v.values(): walk_extras(x, m)
    elif isinstance(v, list):
        if v and all(isinstance(t, dict) and "keys" in t for t in v): do_tracks(v, m)
        for x in v: walk_extras(x, m)

def recolour(e, m):
    for c in e.emitters + e.actions + e.fields:
        for it in c.items:
            do_fields(it, m); do_params(it, m); do_props(it, m)
            walk_extras({k: x for k, x in it.extras.items() if k not in ("parameters", "properties")}, m)

class Marker:
    """target None: every u8 triple outside clip tracks -> A1 B2 C3 (its components sit side by side), every f32 triple -> unique
    floats. target j: only the j-th u8 triple of the clip tracks (its components live in three key lists) -> A1 B2 C3."""
    def __init__(self, target=None):
        self.target = target; self.i = 0; self.f32 = []; self.in_tracks = False; self.n_track = 0
    def bytes3(self, r, g, b):
        if self.in_tracks:
            j = self.n_track; self.n_track += 1
            return (0xA1, 0xB2, 0xC3) if j == self.target else (r, g, b)
        if self.target is not None: return r, g, b
        return 0xA1, 0xB2, 0xC3
    def floats3(self, r, g, b):
        if self.target is not None: return r, g, b
        i = self.i; self.i += 1; self.f32.append(i)
        return 1e5 + i, 4e6 + i, 8e6 + i
    def triple(self, vals):
        if all(isinstance(x, int) and not isinstance(x, bool) for x in vals):
            return self.bytes3(*vals) if all(0 <= x <= 255 for x in vals) else vals
        return self.floats3(*[float(x) for x in vals])

def written(src, m):
    e = read_effect(src, EFX_V)
    recolour(e, m)
    return bytes(write_effect(e))

def stretches(w, d, run=24, far=256):
    """[(start in w, start in d, length)]: the stretches of w found in d, in order; None when they cannot be followed. REasy leaves
    out a clip's curve data (16 bytes per key, after the keys) and writes its header without it: 21 of the roster's 5548 efx (19/12)"""
    out, i, j = [], 0, 0
    while i < len(w):
        n = 0
        while i + n < len(w) and j + n < len(d) and w[i + n] == d[j + n]: n += 1
        if n: out.append((i, j, n)); i += n; j += n
        if i >= len(w): break
        for s in range(1, 2 * far):
            hit = None
            for a in range(max(0, s - far), min(s, far) + 1):
                x = w[i + a:i + a + run]
                if x and x == d[j + s - a:j + s - a + len(x)] and (len(x) == run or i + a + len(x) == len(w)): hit = (a, s - a); break
            if hit: break
        else: return None
        i += hit[0]; j += hit[1]
    return out

def efx_table(src):
    """[(kind 'b' / 'f', (o0, o1, o2), (v0, v1, v2))], or None when REasy's copy of the file cannot be laid over it"""
    base = bytes(write_effect(read_effect(src, EFX_V)))                       # the file as REasy writes it back
    if base == src: at = lambda o, n: o
    else:
        st = stretches(base, src)
        if st is None: return None
        def at(o, n):
            for i, j, k in st:
                if i <= o and o + n <= i + k: return o - i + j
            return None
    m = Marker()
    out = written(src, m)
    if len(out) != len(base): return None
    tri = []
    for i in m.f32:
        offs = []
        for mark in (1e5, 4e6, 8e6):
            pat = struct.pack("<f", mark + i); o = out.find(pat)
            if o < 0 or out.find(pat, o + 1) >= 0: offs = None; break
            offs.append(o)
        if offs: tri.append(("f", tuple(offs), tuple(struct.unpack_from("<f", base, o)[0] for o in offs)))
    o = out.find(b"\xA1\xB2\xC3")
    while o >= 0:
        if base[o:o + 3] != b"\xA1\xB2\xC3": tri.append(("b", (o, o + 1, o + 2), tuple(base[o:o + 3])))
        o = out.find(b"\xA1\xB2\xC3", o + 3)
    for j in range(m.n_track):
        w = written(src, Marker(j))
        if len(w) != len(base): continue
        d = [k for k in range(len(w)) if w[k] != base[k]]
        offs = []
        for mk in (0xA1, 0xB2, 0xC3):
            c = [k for k in d if w[k] == mk]
            offs.append(c[0] if len(c) == 1 else None)
        if None not in offs: tri.append(("b", tuple(offs), tuple(base[k] for k in offs)))
    cnt = collections.Counter(k for t in tri for k in t[1])        # a byte two triples claim is nobody's
    tri = [t for t in tri if all(cnt[k] == 1 for k in t[1])]
    if base == src: return tri
    put = [(k, tuple(at(o, 4 if k == "f" else 1) for o in of), v) for k, of, v in tri]        # in the game's file
    return [t for t in put if None not in t[1]]


# ---- the fighter's files ----------------------------------------------------------------------------------------------
# A style provider (epvs_<esf>_style_<n>) that plays one of the Drive's effects (efd_10_drive_*) is Drive Colors' (its rule:
# colormod/src/vfx/providers.cpp decide_target), and so is every *_hit_style: never in the table. The others are the fighter's
# own: Ken's style_1009 sets the colours of his OD fire (Color / SubColor / AColor, 19/12), the efx's own being overridden.
PROVIDERS = ("epvs_%s_skill_%s.pfb.17", "epv_%s_skill_%s.user.2", "epvs_%s_demo_%s.pfb.17", "epvs_%s_buff_%s.pfb.17",
             "epve_%s_hit_%s.pfb.17", "epve_%s_buff_%s.pfb.17", "epvs_%s_style_%s.pfb.17")
def drive_owned(name, data):
    n = name.rsplit("/", 1)[-1].lower()
    if "_hit_style" in n: return True
    return "_style_" in n and b"e\x00f\x00d\x00_\x001\x000\x00_\x00d\x00r\x00i\x00v\x00e\x00" in data.lower()
def nums(esf):
    """the numbers a fighter's file names take: 3 digits (older fighters: 4 digits below 1000, epve_esf001_hit_0000), 4 digits
    (esf030: 3030...), 5 for the special versions (esf101: epve_esf101_buff_10111)"""
    n = int(esf[3:])
    return ["%03d" % i for i in range(1000)] + ["%04d" % i for i in range(10000)] + \
           (["%05d" % i for i in range(n * 100, n * 100 + 100)] if n >= 100 else [])

def provider_names(esf):
    d = FGM + esf + "/effectprovider/"
    out = [d + pat % (esf, a) for a in nums(esf) for pat in PROVIDERS if PAK.exists(d + pat % (esf, a))]
    if PAK.exists(d + "epv_%s_demo.pfb.17" % esf): out.append(d + "epv_%s_demo.pfb.17" % esf)
    return out

def strings(d): return [s.decode("utf-16-le") for s in re.findall(rb"(?:[\x20-\x7e]\x00){8,}", d)]

def efx_names(esf, provs):
    base = FGM + esf + "/effecteditor/"
    names = {"efd_10_%s_%s_%02d.efx" % (esf, a, b) for a in nums(esf) for b in range(100)
             if PAK.exists(base + "efd_10_%s_%s_%02d.efx.%d" % (esf, a, b, EFX_V))}
    for a in {n.split("_")[3] for n in names}:                   # a family that has some: its 3-digit ones too (2760_200,
        names |= {"efd_10_%s_%s_%03d.efx" % (esf, a, b) for b in range(1000)    # Rashid's 1404_010)
                  if PAK.exists(base + "efd_10_%s_%s_%03d.efx.%d" % (esf, a, b, EFX_V))}
    rx = re.compile(r"(?i)product/vfx/character/fgm/%s/effecteditor/([a-z0-9_]+\.efx)" % esf)
    for pn in provs:
        for s in strings(PAK.get(pn) or b""):
            f = s.rsplit("/", 1)[-1]
            if f.lower().startswith("efd_10_%s_" % esf) and f.lower().endswith(".efx"): names.add(f)
    todo, seen, out = list(names), set(), {}
    while todo:
        n = todo.pop()
        if n.lower() in seen: continue
        seen.add(n.lower())
        d = PAK.get(base + n + ".%d" % EFX_V)
        if not d: continue
        out[n.lower()] = d
        for s in strings(d):
            m = rx.search(s)
            if m and m.group(1).lower() not in seen: todo.append(m.group(1))
    return out

_reg = []
def registry():
    if not _reg:
        with contextlib.redirect_stdout(io.StringIO()):
            _reg.append(TypeRegistry(os.path.join(A.reasy, "resources", "data", "dumps", "rszsf6.json")))
    return _reg[0]

def provider_rows(path, data):
    """[(offset of red, the game's rgba, name)] of the provider's colour extern parameters: found by writing red ^ 1 with REasy"""
    reg = registry()
    r = RszFile(); r.filepath = path; r.type_registry = reg; r.game_version = "SF6"
    with contextlib.redirect_stdout(io.StringIO()): r.read(data)
    rows = []
    for idx, f in r.parsed_elements.items():
        if not f or reg.get_type_info(r.instance_infos[idx].type_id).get("name") != "via.effect.script.EffectCustomExternParameter":
            continue
        if getattr(f.get("Type"), "value", None) != 1 or "Color" not in f: continue
        c = f["Color"]
        name = str(getattr(f.get("Name"), "value", f.get("Name"))).rstrip("\x00")
        orig = c.r | c.g << 8 | c.b << 16 | c.a << 24
        c.r ^= 1
        w = bytes(r.build())
        c.r ^= 1
        if len(w) != len(data): return None
        d = [k for k in range(len(w)) if w[k] != data[k]]
        if len(d) != 1 or data[d[0]] != (orig & 255): return None
        rows.append((d[0], orig, name))
    return rows


def crc(d): return "%08x" % (zlib.crc32(d) & 0xFFFFFFFF)

def fighters():
    """every fighter folder with effect providers (E. Honda, esf020, has no epv_esf020_style.user: any of these)"""
    marks = ("epv_%s_style.user.2", "epv_%s_demo.pfb.17", "epve_%s_hit_style.pfb.17")
    return ["esf%03d" % n for n in range(1, 1000)
            if any(PAK.exists(FGM + "esf%03d/effectprovider/" % n + m % ("esf%03d" % n)) for m in marks)]

def make(esf, out_dir):
    t0 = time.time()
    st = collections.Counter()
    provs = provider_names(esf)
    files = efx_names(esf, provs)
    lines = ["SF6 VFX COLOUR 1", "fighter %d" % int(esf[3:])]
    for n in sorted(files):
        src = files[n]
        try:
            with contextlib.redirect_stdout(io.StringIO()): tri = efx_table(src)
        except Exception as e:
            st["efx REasy cannot read"] += 1; continue
        if tri is None: st["efx without an exact round trip"] += 1; continue
        if not tri: continue
        lines.append("efx %s%s/effecteditor/%s.%d %d %s" % (FGM, esf, n, EFX_V, len(src), crc(src)))
        for k, o, v in tri:
            vs = " ".join(("%d" % x) if k == "b" else ("%.9g" % x) for x in v)
            lines.append("%s %d %d %d %s" % (k, o[0], o[1], o[2], vs))
        st["efx"] += 1; st["colours"] += len(tri)
    for pn in provs:
        d = PAK.get(pn)
        if drive_owned(pn, d): st["style providers left to Drive Colors"] += 1; continue
        try:
            rows = provider_rows(pn, d)
        except Exception:
            st["providers REasy cannot read"] += 1; continue
        if rows is None: st["providers left (no exact one-byte change)"] += 1; continue
        if not rows: continue
        lines.append("prov %s %d %s" % (pn, len(d), crc(d)))
        for o, rgba, name in rows:
            if not name or not all(33 <= ord(ch) < 127 for ch in name):    # the table is ASCII, a name one word
                st["provider colours without a plain name (left)"] += 1; continue
            lines.append("p %d %08x %s" % (o, rgba, name))
            st["provider colours"] += 1
        st["providers"] += 1
    p = os.path.join(out_dir, esf + ".txt")
    if len(lines) > 2: open(p, "w", encoding="ascii", newline="\n").write("\n".join(lines) + "\n")
    elif os.path.exists(p): os.remove(p)                          # no colour: no table (the fighter has no colour slot)
    print("%s: %d efx found, %s, %.0f s" % (esf, len(files), dict(st), time.time() - t0), flush=True)


CMN = "natives/stm/product/vfx/character/cmn/"
def make_status(out_dir):
    names = {s.rsplit("/", 1)[-1].lower() for s in strings(PAK.get(CMN + "effectprovider/epve_status_000_00.pfb.17"))
             if s.lower().endswith(".efx")} | {"efd_10_hit_010_03.efx", "efd_10_hit_011_00.efx", "efd_10_status_000_01.efx", "efd_10_status_000_06.efx"}
    lines, left, n = ["SF6 VFX COLOUR 1", "fighter 999"], [], 0
    for name in sorted(names):
        p = CMN + "effecteditor/%s.%d" % (name, EFX_V)
        src = PAK.get(p)
        if src is None: continue                                      # a short name of a longer one
        with contextlib.redirect_stdout(io.StringIO()): tri = efx_table(src)
        if not tri: left.append(name); continue
        lines.append("efx %s %d %s" % (p, len(src), crc(src)))
        for k, o, v in tri:
            lines.append("%s %d %d %d %s" % (k, o[0], o[1], o[2], " ".join(("%d" % x) if k == "b" else ("%.9g" % x) for x in v)))
        n += len(tri)
    open(os.path.join(out_dir, "status.txt"), "w", encoding="ascii", newline="\n").write("\n".join(lines) + "\n")
    print("status: %d efx, %d colours, left: %s" % (sum(l.startswith("efx ") for l in lines), n, left or "none"), flush=True)


if __name__ == "__main__":
    os.makedirs(A.out, exist_ok=True)
    for esf in (A.esf or fighters() + ["status"]):
        make_status(A.out) if esf == "status" else make(esf, A.out)
