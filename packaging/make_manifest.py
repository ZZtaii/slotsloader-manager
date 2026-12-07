"""Write manifest.json for a release folder: what the SF6 OVERDRIVE EDITION updater (updater/) and SF6 OVERDRIVE MANAGER read from
the latest GitHub release.

  manifest.json   the suite version, its tag, and per package zip of the folder (the all-in-one left out): the package's id, name and
                  version (its modinfo.ini), the zip's name, size and sha256, and the file that proves the package is installed (its
                  main DLL). Upload it to the release WITH the zips: the game reads
                  https://github.com/Wael3rd/SF6-ModSuite/releases/latest/download/manifest.json
                  A tool's zip (TOOLS: SF6 OVERDRIVE MANAGER, the Mod Sorter before 2.0.0, make_sorter_package.py) is no
                  package, the game never installs it: it is listed apart, under "tools" (id, name, version, zip, size,
                  sha256, the program in the zip), where the tool itself reads whether a newer one is out
                  (tools/sorter/suite_update.cpp). Older updaters ignore that key. The Manager keeps the Mod Sorter's id
                  "mod_sorter": a Mod Sorter 1.1.0 to 1.2.0 takes the zip's "file" out and writes it over its own exe, so it
                  updates itself into the Manager (its file keeps the name the player has).
                  Updater 10 on (suite 1.52.0), two optional keys per package, ignored by older updaters:
                  "offer_new": true for the packages of OFFER_NEW (offered to players who do not have them, not only updated),
                  "requires": {"native_core": "<version>"} from the zip's modinfo.ini ("Requires SF6 Native Core X or newer",
                  the line make_suite_packages.py writes from its *_MIN_CORE): the updater plans the core with it, or leaves
                  the package out. A requirement the release's own core does not meet stops the script.
                  REFramework's own zip (REFRAMEWORK_PREFIX, make_bundle.py --reframework) is no package either: never among
                  the packages, the in-game updater never installs REFramework. It is listed under "base" (id "reframework",
                  name, version from the zip's name, zip, size, sha256, proof "dinput8.dll"), a key no updater and no Mod
                  Sorter up to 1.2.0 reads (they look up "packages" and "tools" by name): only SF6 OVERDRIVE MANAGER 2.0.0 and
                  later read it, and install that zip's dinput8.dll and licence where the game folder has no dinput8.dll.

make_bundle.py calls it at its end, so every release folder gets one. Checked, the script stops: a zip that is no known package or two
zips of one package; a package's modinfo.ini without a version; an entry the updater would refuse (the same rules as
updater/src/update_logic.cpp classify_entry, kept in step by hand: a refused entry stops the player's whole update); two zips
of one tool, a tool's zip without its program at the root or without a version.

Usage: python make_manifest.py --release "<folder>" --version <suite version> [--out "<file>"]
"""
import argparse, hashlib, json, os, re, sys, zipfile

BUNDLE_PREFIX = "SF6_ModSuite_AllInOne_"
# zips of a release that are no package (in the all-in-one, never among the manifest's packages): the zip's prefix, the tool's
# id in the manifest (the tool looks itself up by it), its program at the zip's root
# SF6 OVERDRIVE MANAGER (2.0.0 on) keeps the Mod Sorter's id; a folder holds the zip of one of them at most
TOOLS = [("SF6_OVERDRIVE_Manager_", "mod_sorter", "SF6_OVERDRIVE_Manager.exe"), ("SF6_ModSorter_", "mod_sorter", "SF6_ModSorter.exe")]
TOOL_PREFIXES = tuple(t[0] for t in TOOLS)
# REFramework_SF6_<tag>.zip, the official REFramework build as its own asset (make_bundle.py --reframework): no package, not listed
REFRAMEWORK_PREFIX = "REFramework_"
REFRAMEWORK_NAME = re.compile(r"^REFramework_SF6_v?(\d{1,6}(?:\.\d{1,6}){0,3})\.zip$")
REFRAMEWORK_PROOF = "dinput8.dll"       # at the zip's root: the file the Manager installs, and that proves REFramework is there
FORMAT = "sf6suite-manifest-1"
# The players' release notes (packaging/release_notes.json): the manifest carries them under "notes" (the updater gives them to
# the Native Core's News tab and the update box's Details page; older updaters ignore the key). This release must have its own.
NOTES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "release_notes.json")
NOTES_FORMAT = "sf6suite-notes-1"
# One release's notes, all its lines together. The Native Core up to 0.9.29 makes a release's text in the OverDrive Changelog
# tab in one piece, and the game faults on a long one: 1.50.0's notes (14 lines, 2 246 characters) left the News screen
# stuck for every player who opened the tab (23/11/2026; fixed in 0.9.30). Players on an older core still read the latest
# manifest's notes, so the limit stays. 1 541 characters (1.46.0) is the longest that was shown without a fault.
NOTES_MAX_LINE = 300
NOTES_MAX_RELEASE = 1600
# id, the file that proves the package is installed: the same table as updater/src/update_logic.cpp known_packages()
KNOWN = [
    ("slots_loader", "reframework/plugins/SF6_CostumeSlotsNative.dll"),
    ("color_mod", "reframework/plugins/SF6_ColorModNative.dll"),
    ("native_core", "reframework/plugins/sf6core_native.dll"),
    ("recording_manager", "reframework/plugins/SF6_CRSMNative.dll"),
    ("profile_mod", "reframework/plugins/profile_mod.dll"),
    ("custom_combos", "reframework/plugins/SF6_CustomCombos.dll"),   # 1.37.0 on (an older updater skips an id it does not know)
    ("training_lab", "reframework/plugins/SF6_TrainingLab.dll"),     # 1.52.0 on (updater 9; an older one skips it)
]
# The packages the in-game updater (10 and later) offers to the players who do not have them yet: "offer_new": true in every
# manifest while the id is here (a package new in an earlier release is still offered: the first updater able to install it came
# later). The player's Ignore, or removing the package, is remembered (state.json declined_new / seen_installed): never offered
# again. Training Lab (1.52.0) is the first.
OFFER_NEW = {"training_lab"}
# What a package's modinfo.ini says it needs (make_suite_packages.py writes it from its *_MIN_CORE): "requires" in the manifest
NEEDS_CORE = re.compile(r"Requires SF6 Native Core (\d{1,6}(?:\.\d{1,6}){0,3}(?:-[A-Za-z0-9.]+)?) or newer")
ROOT_FILES = {"amd_ags_x64.dll", "amd_ags_x64_real.dll", "sf6_slotsclean.exe"}
MOD_FOLDERS = {"costume_mods", "costume_mods_nsfw", "color_mods", "stage_mods", "title_mods", "ui_mods"}
RESERVED = re.compile(r"^(con|prn|aux|nul|clock\$|conin\$|conout\$|com[0-9]|lpt[0-9])$", re.I)
VERSION = re.compile(r"^\d{1,6}(\.\d{1,6}){0,3}(-[A-Za-z0-9.]+)?$")
ASSET = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_.\-]{0,95}\.zip$")


def entry_ok(name):
    """The updater's classify_entry, as a yes / no (modinfo.ini and README.txt at the root: yes, they are skipped)."""
    if not name or len(name) > 200:
        return False
    p = name.replace("\\", "/")
    is_dir = p.endswith("/")
    p = p.rstrip("/") if is_dir else p
    if not p or p.startswith("/"):
        return False
    seg = p.split("/")
    if len(seg) > 8:
        return False
    for s in seg:
        if s in ("", ".", "..") or s[-1] in ". " or s[0] == " " or any(ord(c) < 32 or c in ':<>"|?*' for c in s):
            return False
        if RESERVED.match(s.split(".")[0]):
            return False
    ls = [s.lower() for s in seg]
    if len(seg) == 1:
        return not is_dir and (ls[0] in ("modinfo.ini", "readme.txt") or ls[0] in ROOT_FILES)
    if ls[0] != "reframework":
        return False
    if len(seg) == 2:
        return is_dir
    if ls[1] == "plugins":
        return not is_dir and len(seg) == 3 and ls[2].endswith(".dll")
    if ls[1] == "data":
        if len(seg) >= 3 and ls[2] == "sf6_update_data":
            return False
        return is_dir or (len(seg) >= 4 and ls[-1] != "identity.json" and ".old-" not in ls[-1])
    if ls[1] in MOD_FOLDERS:
        return len(seg) == 3
    return False


def vtuple(v):
    """A version's numbers, for a compare (its -suffix sorts before the release, as in update_logic.cpp)."""
    base, _, pre = v.partition("-")
    n = [int(x) for x in base.split(".")]
    return tuple(n + [0] * (4 - len(n))) + ((0, pre) if pre else (1, ""),)


def modinfo_of(z):
    info = {}
    for line in z.read("modinfo.ini").decode("utf-8", "replace").splitlines():
        m = re.match(r"\s*([A-Za-z]+)\s*=\s*(.*)$", line)
        if m:
            info[m.group(1).lower()] = m.group(2).strip()
    return info


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for c in iter(lambda: f.read(1 << 20), b""):
            h.update(c)
    return h.hexdigest()


def build_manifest(release, version):
    if not VERSION.match(version):
        sys.exit("make_manifest: %s is not a version" % version)
    names = sorted(n for n in os.listdir(release)
                   if n.lower().endswith(".zip") and not n.startswith((BUNDLE_PREFIX, REFRAMEWORK_PREFIX) + TOOL_PREFIXES))
    if not names:
        sys.exit("make_manifest: no package zip in " + release)
    packages, seen = [], {}
    for n in names:
        if not ASSET.match(n):
            sys.exit("make_manifest: %s: not a name the updater accepts" % n)
        path = os.path.join(release, n)
        with zipfile.ZipFile(path) as z:
            entries = z.namelist()
            bad = [e for e in entries if not entry_ok(e)]
            if bad:
                sys.exit("make_manifest: %s: the updater would refuse %s" % (n, bad[:5]))
            lower = {e.lower() for e in entries}
            ids = [(i, proof) for i, proof in KNOWN if proof.lower() in lower]
            if len(ids) != 1:
                sys.exit("make_manifest: %s ships %s: one package's main DLL expected" % (n, [p for _, p in ids] or "no main DLL"))
            pid, proof = ids[0]
            if pid in seen:
                sys.exit("make_manifest: %s and %s are both %s" % (seen[pid], n, pid))
            seen[pid] = n
            info = modinfo_of(z)
        v = info.get("version", "")
        if not VERSION.match(v):
            sys.exit("make_manifest: %s: its modinfo.ini has no version" % n)
        entry = {"id": pid, "name": info.get("name") or pid, "version": v, "asset": n,
                 "size": os.path.getsize(path), "sha256": sha256(path), "proof": proof}
        if pid in OFFER_NEW:
            entry["offer_new"] = True
        need = NEEDS_CORE.search(info.get("description", ""))
        if need and pid != "native_core":
            entry["requires"] = {"native_core": need.group(1)}
        packages.append(entry)
    order = [i for i, _ in KNOWN]
    packages.sort(key=lambda p: order.index(p["id"]))
    # every requirement met by the release itself: else updater 10 would never install that package
    have = {p["id"]: p["version"] for p in packages}
    for p in packages:
        for dep, least in p.get("requires", {}).items():
            if dep not in have or vtuple(have[dep]) < vtuple(least):
                sys.exit("make_manifest: %s %s needs %s %s or newer, the release has %s" % (p["id"], p["version"], dep, least, have.get(dep, "none")))
    m = {"format": FORMAT, "suite": version, "tag": "v" + version, "packages": packages}
    tools = build_tools(release)
    if tools:
        m["tools"] = tools
    base = build_base(release, packages, tools)
    if base:
        m["base"] = base
    m["notes"] = build_notes(version)
    return m


def build_base(release, packages, tools):
    """REFramework's zip of the folder, as SF6 OVERDRIVE MANAGER reads it ("base"): [] when the folder has none."""
    names = sorted(n for n in os.listdir(release) if n.lower().endswith(".zip") and n.startswith(REFRAMEWORK_PREFIX))
    if not names:
        return []
    if len(names) > 1:
        sys.exit("make_manifest: %s are both REFramework" % " and ".join(names))
    n = names[0]
    m = REFRAMEWORK_NAME.match(n)
    if not m or not ASSET.match(n):
        sys.exit("make_manifest: %s: not REFramework_SF6_v<version>.zip" % n)
    if n.lower() in {p["asset"].lower() for p in packages} | {t["asset"].lower() for t in tools}:
        sys.exit("make_manifest: %s is a package's or a tool's zip too" % n)
    path = os.path.join(release, n)
    with zipfile.ZipFile(path) as z:
        if REFRAMEWORK_PROOF not in z.namelist():
            sys.exit("make_manifest: %s: no %s at its root" % (n, REFRAMEWORK_PROOF))
    return [{"id": "reframework", "name": "REFramework", "version": m.group(1), "asset": n,
             "size": os.path.getsize(path), "sha256": sha256(path), "proof": REFRAMEWORK_PROOF}]


def build_notes(version):
    """release_notes.json as the manifest carries it; the release's own version must be there."""
    with open(NOTES, encoding="utf-8") as f:
        n = json.load(f)
    if n.get("format") != NOTES_FORMAT or not isinstance(n.get("releases"), list):
        sys.exit("make_manifest: %s: not %s" % (NOTES, NOTES_FORMAT))
    rels = n["releases"]
    if not any(r.get("version") == version for r in rels):
        sys.exit("make_manifest: release_notes.json has no entry for %s: write the players' notes first" % version)
    bad = notes_faults(rels)
    if bad:
        sys.exit("make_manifest: release_notes.json: " + "; ".join(bad))
    return {"format": NOTES_FORMAT, "releases": rels}


def notes_faults(rels):
    """What is wrong with the releases' notes, one text per fault (none: []): a line too long or not plain ASCII, a release
    whose lines together pass NOTES_MAX_RELEASE."""
    bad = []
    for r in rels:
        total = 0
        for k in ("new", "fixed", "modified"):
            for line in r.get(k, []):
                if not isinstance(line, str) or len(line) > NOTES_MAX_LINE or any(ord(c) > 126 for c in line):
                    bad.append("%s %s: a line over %d characters or not plain ASCII: %r" % (r.get("version"), k, NOTES_MAX_LINE, line))
                else:
                    total += len(line)
        if total > NOTES_MAX_RELEASE:
            bad.append("%s: %d characters in all, over the %d a release may hold (older cores fault on a longer text): shorten its lines"
                       % (r.get("version"), total, NOTES_MAX_RELEASE))
    return bad


def check_notes_file():
    """release_notes.json checked on its own: make_suite_packages.py calls it before it builds anything."""
    with open(NOTES, encoding="utf-8") as f:
        n = json.load(f)
    if n.get("format") != NOTES_FORMAT or not isinstance(n.get("releases"), list):
        sys.exit("release_notes.json: not %s" % NOTES_FORMAT)
    bad = notes_faults(n["releases"])
    if bad:
        sys.exit("release_notes.json: " + "; ".join(bad))
    return len(n["releases"])


def build_tools(release):
    """The tools' zips of the folder, as the manifest lists them (update_logic.cpp parse_manifest, "tools")."""
    tools = []
    for tid in dict.fromkeys(t[1] for t in TOOLS):
        found = [(n, exe) for prefix, i, exe in TOOLS if i == tid
                 for n in sorted(os.listdir(release)) if n.lower().endswith(".zip") and n.startswith(prefix)]
        if not found:
            continue
        if len(found) > 1:
            sys.exit("make_manifest: %s are both %s" % (" and ".join(n for n, _ in found), tid))
        n, exe = found[0]
        if not ASSET.match(n):
            sys.exit("make_manifest: %s: not a name the updater accepts" % n)
        path = os.path.join(release, n)
        with zipfile.ZipFile(path) as z:
            if exe not in z.namelist():
                sys.exit("make_manifest: %s: no %s at its root" % (n, exe))
            info = modinfo_of(z)
        v = info.get("version", "")
        if not VERSION.match(v):
            sys.exit("make_manifest: %s: its modinfo.ini has no version" % n)
        tools.append({"id": tid, "name": info.get("name") or tid, "version": v, "asset": n,
                      "size": os.path.getsize(path), "sha256": sha256(path), "file": exe})
    return tools


def write_manifest(release, version, out=None):
    m = build_manifest(release, version)
    out = out or os.path.join(release, "manifest.json")
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        json.dump(m, f, indent=2)
        f.write("\n")
    print("manifest: %s (%d packages, suite %s)" % (out, len(m["packages"]), version))
    for p in m["packages"]:
        extra = "".join([" new" if p.get("offer_new") else ""] + [" needs %s %s" % kv for kv in p.get("requires", {}).items()])
        print("  %-18s %-8s %-36s %9d %s%s" % (p["id"], p["version"], p["asset"], p["size"], p["sha256"][:16], extra))
    for p in m.get("tools", []):
        print("  %-18s %-8s %-36s %9d %s  (tool)" % (p["id"], p["version"], p["asset"], p["size"], p["sha256"][:16]))
    for p in m.get("base", []):
        print("  %-18s %-8s %-36s %9d %s  (base)" % (p["id"], p["version"], p["asset"], p["size"], p["sha256"][:16]))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--release", required=True)
    ap.add_argument("--version", required=True, help="the suite version (the release tag without its v)")
    ap.add_argument("--out", default=None)
    a = ap.parse_args()
    write_manifest(a.release, a.version, a.out)


if __name__ == "__main__":
    main()
