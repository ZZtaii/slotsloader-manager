"""fight_swap_check.py: every mesh a runtime option swaps in game must have as many materials as the slot's mesh it
replaces. Offline, on a game (or lab) folder the costume loader built. Not shipped.

Run 8 (11/12): Akuma Heihachi's "C3" / "Mask" versions swapped the hair (5 materials -> 1) and the body (11 -> 14) over the
parts the fight had loaded; every fight crashed in app.battle.CharacterShaderLight.LateUpdate just after the swap (the
fighter page and the Training popup, which have no such lights, drew them). Aloha Ryu's C2 (its head: 9 materials of other
names over 9) loads in a fight. The loader's rule since then (merge_versions, materials_differ): a version with another
number of materials at a part is never a choice, it is an outfit of its own. This check reads what the loader wrote: reframework/data/SF6_Costumes_Data/costume_options.json (each
slot's options and their files) and the costume pak it names; each option file of kind "mesh" and the slot's mesh at its
target are taken out of the pak (paktool extract) and their materials counted (the SF6 mesh header, as the loader's
slotcheck::mesh_materials reads it; other names with the same number are shown, not refused). The slot's base copies (what
an option turned off puts back) are checked the same way. Run 9 (12/12): Leon as Luke's hair options (3 materials over the
game's 4) crashed the same way; the loader checks every option mesh and base copy at build time since then
(fight_unsafe_mesh, fight_safe_options: such an option is an outfit of its own), and this check must find none.

  python -I fight_swap_check.py --game <folder> --paktool build\\paktool.exe --work <empty folder for the meshes taken out>
                                [--base-pak <the game's re_chunk_000.pak, when --game is a lab without it>]

A slot's mesh the costume pak has not (a game outfit's slot: the game's own mesh) is read from the game's pak. Prints one line per option mesh (ok / FAIL) and "fight swaps: N checked, M refused"; exit 1 when one is refused, 2 when the
files cannot be read.
"""
import argparse, json, os, struct, subprocess, sys


def mesh_materials(b):
    """The materials a mesh uses, in order (SF6 mesh: name table + material index table); None if not readable."""
    if len(b) < 152 or b[:4] != b"MESH":
        return None
    name_count = struct.unpack_from("<h", b, 20)[0]
    lods, mat_idx, name_offs = (struct.unpack_from("<q", b, o)[0] for o in (32, 112, 144))
    if name_count <= 0 or lods <= 0 or mat_idx <= 0 or name_offs <= 0:
        return None
    if lods + 2 > len(b) or name_offs + 8 * name_count > len(b):
        return None
    mcount = b[lods + 1]
    if mat_idx + 2 * mcount > len(b):
        return None
    names = []
    for i in range(name_count):
        o = struct.unpack_from("<q", b, name_offs + 8 * i)[0]
        if o <= 0 or o >= len(b):
            return None
        e = b.index(b"\0", o) if b"\0" in b[o:] else len(b)
        names.append(b[o:e].decode("latin-1"))
    out = []
    for k in range(mcount):
        idx = struct.unpack_from("<h", b, mat_idx + 2 * k)[0]
        if idx < 0 or idx >= name_count:
            return None
        out.append(names[idx])
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", required=True)
    ap.add_argument("--paktool", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--base-pak", default="")
    ap.add_argument("--mesh-suffix", default="230110883")
    a = ap.parse_args()
    opts_path = os.path.join(a.game, "reframework", "data", "SF6_Costumes_Data", "costume_options.json")
    with open(opts_path, encoding="utf-8-sig") as f:
        d = json.load(f)
    pak = os.path.join(a.game, d.get("pak", ""))
    if not d.get("pak") or not os.path.isfile(pak):
        print("costume pak not found:", pak)
        return 2
    paks = [pak, a.base_pak or os.path.join(a.game, "re_chunk_000.pak")]   # the costume pak first, then the game's
    os.makedirs(a.work, exist_ok=True)
    names = {}   # (mod key, option id) -> option name
    for m in d.get("mods", []):
        for g in m.get("groups", []):
            for o in g.get("options", []):
                names[(m.get("key"), o.get("id"))] = o.get("name", "")
    cache = {}

    def materials(path):
        if path in cache:
            return cache[path]
        full = "natives/stm/" + path + "." + a.mesh_suffix
        out = os.path.join(a.work, "%04d.mesh" % len(cache))
        mm = None
        for p in paks:
            if not os.path.isfile(p):
                continue
            subprocess.run([a.paktool, "extract", p, full, out], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if os.path.isfile(out):
                with open(out, "rb") as f:
                    mm = mesh_materials(f.read())
                break
        cache[path] = mm
        return mm

    checked = refused = unread = 0
    for s in d.get("slots", []):
        where = "%s/%s %s" % (s.get("fighter_dir"), s.get("folder"), s.get("label") or s.get("name"))
        # each option's meshes, then the base copies (what an option turned off puts back: swapped the same way)
        swaps = [(oid, fe) for oid, files in (s.get("options") or {}).items() for fe in files]
        swaps += [(None, fe) for fe in (s.get("base") or [])]
        for oid, fe in swaps:
            if fe.get("kind") != "mesh" or not fe.get("target") or not fe.get("path") or fe["path"] == fe["target"]:
                continue
            checked += 1
            was, now = materials(fe["target"]), materials(fe["path"])
            who = 'option "%s" (%s)' % (names.get((s.get("mod"), oid), "?"), oid) if oid else "base copy"
            what = "%s, %s, %s" % (where, who, fe["target"].rsplit("/", 1)[-1])
            if was is None or now is None:
                unread += 1
                print("UNREAD", what, "(the slot's mesh)" if was is None else "(the option's mesh)")
            elif len(was) != len(now):
                refused += 1
                print("FAIL  ", what, ": %d materials over the slot's %d" % (len(now), len(was)))
            else:
                print("ok    ", what, ": %d materials%s" % (len(now), "" if was == now else " (other names)"))
    print("fight swaps: %d checked, %d refused, %d not readable" % (checked, refused, unread))
    return 1 if refused else 2 if unread else 0


if __name__ == "__main__":
    sys.exit(main())
