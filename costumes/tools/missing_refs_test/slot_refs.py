# Every resource a costume pak's outfits name, checked offline: is it there when the game asks for it?
#
# For each outfit of outfits.json: its scene, every .user file of our pak the scene names (model parts, physics, colours,
# again for the .user files those name), every material file of our pak they name: each reference to a mesh, material
# file, texture, chain or .user file must be in our pak or in the game's (base pak, DLC paks). A reference the game's own
# outfit (the one the slot is made from) also leaves unresolved is the game's and is only counted. Then every option of
# costume_options.json, as the runtime swaps it on that outfit (its files, the textures its material files name), and
# the base copies.
#
# Independent of the loader's code: it reads the pak through paktool (hashes, extract) and the bytes it gets.
# Usage: python -I slot_refs.py <paktool.exe> <our pak> <game's re_chunk_000.pak> <game's dlc folder, or -> <outfits.json>
#        [<costume_options.json>]
# Exit 0: nothing missing; 1: something missing (listed); 2: usage / read error.
import json, os, re, shutil, subprocess, sys, tempfile

SUFFIX = {"mesh": "230110883", "mdf2": "31", "tex": "241101895", "chain": "52", "user": "2", "scn": "20"}


def mm3(data, seed=0xFFFFFFFF):
    c1, c2, h, n = 0xCC9E2D51, 0x1B873593, seed, len(data)
    r = n & 3
    for i in range(0, n - r, 4):
        k = int.from_bytes(data[i:i + 4], "little")
        k = (k * c1) & 0xFFFFFFFF; k = ((k << 15) | (k >> 17)) & 0xFFFFFFFF; k = (k * c2) & 0xFFFFFFFF
        h ^= k; h = ((h << 13) | (h >> 19)) & 0xFFFFFFFF; h = (h * 5 + 0xE6546B64) & 0xFFFFFFFF
    k, t = 0, data[n - r:]
    if r >= 3: k ^= t[2] << 16
    if r >= 2: k ^= t[1] << 8
    if r >= 1:
        k ^= t[0]; k = (k * c1) & 0xFFFFFFFF; k = ((k << 15) | (k >> 17)) & 0xFFFFFFFF; k = (k * c2) & 0xFFFFFFFF; h ^= k
    h ^= n; h ^= h >> 16; h = (h * 0x85EBCA6B) & 0xFFFFFFFF; h ^= h >> 13; h = (h * 0xC2B2AE35) & 0xFFFFFFFF; h ^= h >> 16
    return h


def pak_hash(p):
    return (mm3(p.upper().encode("utf-16-le")) << 32) | mm3(p.lower().encode("utf-16-le"))


def resource_path(ref):
    """'@Product/Model/x.mesh' -> 'natives/stm/product/model/x.mesh.230110883', else None (as the loader's resource_path)"""
    s = ref.lstrip("@/").lower()
    if not s.startswith("product/"): return None
    dot, sl = s.rfind("."), s.rfind("/")
    if dot < 0 or dot < sl: return None
    ext = s[dot + 1:]
    return "natives/stm/" + s + "." + SUFFIX[ext] if ext in SUFFIX else None


def strings(b):
    return [m.decode("utf-16-le") for m in re.findall(rb"(?:[\x20-\x7e]\x00){6,}", b)]


def bound_textures(b):
    """The textures a material file (.mdf2.31) binds: 100-byte material headers after a 16-byte header (count at +6), each
    with its texture count at +20 and its texture table at +60, 32 bytes per texture, the path's offset at +16. Only these
    are loaded: a file rebound to an option's copies keeps the old paths as unused strings. Unreadable so: every .tex string."""
    def u(o, n, signed=False): return int.from_bytes(b[o:o + n], "little", signed=signed)
    out = []
    try:
        if b[:4] != b"MDF\x00": raise ValueError
        count = u(6, 2, True)
        if count < 0 or 16 + 100 * count > len(b): raise ValueError
        for i in range(count):
            mh = 16 + 100 * i
            tc, th = u(mh + 20, 4, True), u(mh + 60, 8)
            if tc < 0 or tc > 4096 or (tc > 0 and (th < 16 or th + 32 * tc > len(b))): raise ValueError
            for k in range(tc):
                po = u(th + 32 * k + 16, 8)
                if po == 0: continue
                if po >= len(b) or po & 1: raise ValueError
                end = po
                while end + 1 < len(b) and (b[end] or b[end + 1]): end += 2
                s = b[po:end].decode("utf-16-le")
                if s: out.append(s)
        return out
    except (ValueError, UnicodeDecodeError):
        return [s for s in strings(b) if s.lower().endswith(".tex")]


def main():
    if len(sys.argv) < 6:
        print("usage: slot_refs.py <paktool.exe> <our pak> <base pak> <dlc folder or -> <outfits.json> [<costume_options.json>]")
        return 2
    paktool, ours, base, dlc, outfits_json = sys.argv[1:6]
    options_json = sys.argv[6] if len(sys.argv) > 6 else None
    tmp = tempfile.mkdtemp(prefix="slot_refs_")
    game_paks = [base]
    if dlc != "-" and os.path.isdir(dlc):
        game_paks += [os.path.join(dlc, f) for f in sorted(os.listdir(dlc)) if f.lower().endswith(".pak")]

    def hashes(pak):
        out = subprocess.run([paktool, "hashes", pak], capture_output=True, text=True)
        if out.returncode != 0: raise SystemExit("cannot read " + pak)
        return {int(x, 16) for x in out.stdout.split()}

    ours_h = hashes(ours)
    game_h = [(p, hashes(p)) for p in game_paks]
    cache = {}

    def where(p):
        h = pak_hash(p)
        if h in ours_h: return ours
        for gp, hs in game_h:
            if h in hs: return gp
        return None

    def load(p, game_only=False):
        key = (p, game_only)
        if key in cache: return cache[key]
        src = None
        if game_only:
            h = pak_hash(p)
            src = next((gp for gp, hs in game_h if h in hs), None)
        else:
            src = where(p)
        data = None
        if src:
            o = os.path.join(tmp, "x.bin")
            if os.path.exists(o): os.remove(o)
            subprocess.run([paktool, "extract", src, p, o], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if os.path.exists(o):
                with open(o, "rb") as f: data = f.read()
        cache[key] = data
        return data

    def walk(scene, game_only):
        """(missing refs: {path: [container]}, containers, refs counted)"""
        exists = (lambda p: any(pak_hash(p) in hs for _, hs in game_h)) if game_only else (lambda p: where(p) is not None)
        in_ours = (lambda p: False) if game_only else (lambda p: pak_hash(p) in ours_h)
        missing, seen, queue, n = {}, {scene}, [scene], 0
        while queue:
            c = queue.pop(0)
            data = load(c, game_only)
            if data is None:
                missing.setdefault(c, []).append("(the outfit)"); continue
            is_mdf = ".mdf2." in c
            for s in (bound_textures(data) if is_mdf else strings(data)):
                p = resource_path(s)
                if not p or (is_mdf and ".tex." not in p): continue
                n += 1
                if not exists(p):
                    if c.rsplit("/", 1)[-1] not in missing.setdefault(p, []): missing[p].append(c.rsplit("/", 1)[-1])
                    continue
                # what the game reads further: our .user and material files (the game's own name the game's own files)
                if p not in seen and (".user." in p or ".mdf2." in p) and (game_only or in_ours(p)):
                    seen.add(p); queue.append(p)
        return missing, seen, n

    with open(outfits_json, encoding="utf-8") as f:
        outfits = json.load(f).get("outfits", [])
    bad = 0
    for o in outfits:
        fd, cno, based = o["fighter_dir"], o["costume_no"], o.get("based_on", 0)
        scn = lambda no: "natives/stm/product/charparam/esf/%s/%s%s%02d.scn.20" % (fd, fd, "v" if no < 100 else "a", no % 100)
        miss, files, n = walk(scn(cno), False)
        game_miss, _, _ = walk(scn(based), True)
        own = {p: c for p, c in miss.items() if p not in game_miss}
        print("outfit %s/v%02d (%s): %d files read, %d references, %d missing%s" % (
            fd, cno, o.get("label", ""), len(files), n, len(own),
            "" if len(own) == len(miss) else " (and %d the game's own outfit leaves unresolved too)" % (len(miss) - len(own))))
        for p, cs in sorted(own.items()):
            print("  MISSING %s  (named by %s)" % (p[len("natives/stm/"):], ", ".join(cs)))
        bad += len(own)

    if options_json and os.path.exists(options_json):
        with open(options_json, encoding="utf-8") as f:
            opts = json.load(f)
        for s in opts.get("slots", []):
            fd, cno = s["fighter_dir"], s["costume_no"]
            sets = list(s.get("options", {}).items()) + [("base copies", s.get("base", []))]
            for oid, files in sets:
                problems = []
                for rf in files:
                    p = resource_path(rf["path"])
                    if not p: continue
                    if not where(p): problems.append("file " + rf["path"]); continue
                    if rf.get("kind") == "material":
                        for t in bound_textures(load(p) or b""):
                            tp = resource_path(t)
                            if tp and ".tex." in tp and not where(tp): problems.append(rf["path"].rsplit("/", 1)[-1] + " names " + t)
                print("option %s of %s/v%02d: %d files, %d missing" % (oid, fd, cno, len(files), len(problems)))
                for x in problems[:8]: print("  MISSING " + x)
                bad += len(problems)
    print("RESULT: %s" % ("nothing missing" if not bad else "%d missing" % bad))
    shutil.rmtree(tmp, ignore_errors=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
