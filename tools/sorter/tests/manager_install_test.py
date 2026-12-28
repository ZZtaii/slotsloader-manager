"""SF6 OVERDRIVE MANAGER's installs, end to end, on fake game folders (never the game's): the Home's install (everything, a part of
it, a folder that already has a REFramework, a Slotsloader Manager install) and the update of an older install, run by the exe
itself (--install-update, the zips read from the release folders: nothing downloaded); then the Manager's own update and the Mod
Sorters' (found in the release folders) update into the Manager (--install-self, copies of the exes). Not shipped.

  python manager_install_test.py --exe <build/update_tests/SF6_OVERDRIVE_Manager_testkeys.exe> --old <release folder> --new <release folder>
                                 --work <folder> [--sign <sf6sign.exe>] [--sorter-zip <an older SF6_ModSorter_<v>.zip>]...

The exe is the Manager's TEST build (tools/sorter/build.bat links it beside the real one): its updater trusts the test keys only
(updater/tests/test_keys.hpp). Every manifest written here is signed with the test active key (updater/tests/keys, through
build/sf6sign.exe), its .sig beside it, as the released Manager reads a manifest file only with a valid signature by a release key.
Part 3c: a dinput8.dll already there compared with the release's (--reframework ask|replace|keep): the very same bytes (nothing
said, nothing replaced), an older and a newer build (PE build times), Replace (the player's kept as dinput8.dll.before_overdrive) and
Keep, then the uninstall's REFramework Remove putting the player's back.
Part 9: what the signature check refuses (a manifest changed after its signature, no .sig, a key nobody trusts, an older signed
manifest after a newer one) and what it accepts (the standby key).

The release folders (a release's assets: its zips, the all-in-one, manifest.json) are only read; the new one's manifest is written
again under --work by make_manifest.py (so that it has the "base" entry). Everything is written under --work. Settings of the exe:
SF6_MODSORTER_SETTINGS=<work>/settings.
"""
import argparse, hashlib, json, os, shutil, struct, subprocess, sys, time, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, os.path.join(REPO, "packaging"))
from make_manifest import BUNDLE_PREFIX, REFRAMEWORK_PREFIX, TOOL_PREFIXES, KNOWN, write_manifest  # noqa: E402

OURS = "reframework/data/sf6_update_data/"
FAILS = []
TEST_KEYS = os.path.join(REPO, "updater", "tests", "keys")       # test key pairs only (keys/README.txt)
SIGN_TOOL = os.path.join(REPO, "build", "sf6sign.exe")


def sign(manifest, key="test_active"):
    """<manifest>.sig with a test key (the test build of the Manager trusts test_active and test_standby)"""
    p = subprocess.run([SIGN_TOOL, "sign", os.path.join(TEST_KEYS, key + ".priv"), manifest], capture_output=True, text=True)
    if p.returncode != 0:
        sys.exit("signing %s failed: %s" % (manifest, p.stdout + p.stderr))
    return manifest


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        FAILS.append(what)


def zips(release):
    return sorted(n for n in os.listdir(release)
                  if n.lower().endswith(".zip") and not n.startswith((BUNDLE_PREFIX, REFRAMEWORK_PREFIX) + TOOL_PREFIXES))


def proof_of(zip_path):
    with zipfile.ZipFile(zip_path) as z:
        names = {n.lower() for n in z.namelist()}
    return [i for i, p in KNOWN if p.lower() in names][0]


def unzip_payload(zip_path, game, only=None):
    """A zip's files over the game folder, as Fluffy Mod Manager or a copy by hand installs them (its modinfo.ini / README.txt left)"""
    with zipfile.ZipFile(zip_path) as z:
        for e in z.infolist():
            if e.filename in ("modinfo.ini", "README.txt") or (only and e.filename not in only):
                continue
            dst = os.path.join(game, *e.filename.rstrip("/").split("/"))
            if e.is_dir():
                os.makedirs(dst, exist_ok=True)
                continue
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, "wb") as f:
                f.write(z.read(e))


def new_game(work, name):
    g = os.path.join(work, name)
    shutil.rmtree(g, ignore_errors=True)
    os.makedirs(g)
    open(os.path.join(g, "StreetFighter6.exe"), "wb").close()
    return g


def tree(root):
    out = {}
    for d, _, files in os.walk(root):
        for f in files:
            rel = os.path.relpath(os.path.join(d, f), root).replace("\\", "/")
            if rel.lower().startswith(OURS) or rel == "StreetFighter6.exe":
                continue
            out[rel.lower()] = hashlib.sha256(open(os.path.join(d, f), "rb").read()).hexdigest()
    return out


def run(a, game, *extra):
    cmd = [a.exe, "--install-update" if "--check" not in extra else "--check-updates", "--game", game, "--running", "0"]
    cmd += [x for x in extra if x != "--check"]
    p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", timeout=600, env=a.env)
    lines = [l for l in p.stdout.splitlines() if l.startswith("{")]
    return p.returncode, [json.loads(l) for l in lines]


def compared(out):
    """the --reframework comparison's line ({} when there is none)"""
    return next((l for l in out if "ref_compare" in l), {})


def fake_pe(stamp, tail=b""):
    """a stand-in dinput8.dll: an MZ header pointing at a PE header with that build time (TimeDateStamp)"""
    head = bytearray(0x40)
    head[0:2] = b"MZ"
    struct.pack_into("<I", head, 0x3C, 0x40)
    return bytes(head) + b"PE\0\0" + struct.pack("<HHI", 0x8664, 0, stamp) + b"\0" * 64 + tail


def installed_ids(game):
    return {i for i, p in KNOWN if os.path.isfile(os.path.join(game, *p.split("/")))}


def main():
    global SIGN_TOOL
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--old", required=True)
    ap.add_argument("--new", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--sorter-zip", action="append", default=[], help="an older SF6_ModSorter_<v>.zip to update into the Manager")
    ap.add_argument("--sign", default=SIGN_TOOL, help="sf6sign.exe (build.bat sign)")
    a = ap.parse_args()
    SIGN_TOOL = a.sign
    os.makedirs(a.work, exist_ok=True)
    a.env = dict(os.environ, SF6_MODSORTER_SETTINGS=os.path.join(a.work, "settings"))
    man = os.path.join(a.work, "manifest_new.json")
    new_version = json.load(open(os.path.join(a.new, "manifest.json"), encoding="utf-8"))["suite"]
    write_manifest(a.new, new_version, man)
    sign(man)
    m = json.load(open(man, encoding="utf-8"))
    check(bool(m.get("base")), "the new manifest has REFramework under \"base\"")
    src = ["--manifest", man, "--assets", a.new]
    refw = os.path.join(a.new, m["base"][0]["asset"])
    bundle = [n for n in os.listdir(a.new) if n.startswith(BUNDLE_PREFIX)]

    print("1. nothing installed, INSTALL EVERYTHING")
    g = new_game(a.work, "fresh_all")
    rc, out = run(a, g, "--check", *src)
    check(out[0]["state"] == "not_installed" and len(out[0]["packages"]) == len(m["packages"]), "the check reads the release, writes nothing")
    check(not os.path.exists(os.path.join(g, "reframework")), "nothing written by the check")
    rc, out = run(a, g, "--choose", "all", *src)
    r = out[-1]
    check(rc == 0 and r["installed"] and r["count"] == len(m["packages"]) + 1, "installed: %d zips (the packages and REFramework)" % r["count"])
    check(installed_ids(g) == {p["id"] for p in m["packages"]}, "every package's main DLL is there")
    if bundle:
        want = {}
        with zipfile.ZipFile(os.path.join(a.new, bundle[0])) as z:
            for e in z.infolist():
                if e.is_dir() or e.filename.lower() in ("modinfo.ini", "readme.txt", "sf6_modsorter.exe", "sf6_overdrive_manager.exe", "sf6_crashreport.bat"):
                    continue
                want[e.filename.lower()] = hashlib.sha256(z.read(e)).hexdigest()
        check(tree(g) == want, "the game folder holds exactly the all-in-one's files (%d), byte for byte" % len(want))
    fresh_tree = tree(g)
    rc, out = run(a, g, "--check", *src)
    check(out[0]["state"] == "current" and out[0]["reframework_present"], "then: up to date, REFramework there")
    rc, out = run(a, g, "--choose", "all", *src)
    check(rc == 0 and out[-1]["nothing"], "a second INSTALL EVERYTHING: nothing left to install")

    print("2. a part of it: Slots Loader and Training Lab chosen")
    g = new_game(a.work, "fresh_part")
    rc, out = run(a, g, "--choose", "slots_loader,training_lab", *src)
    check(rc == 0 and out[-1]["installed"], "installed")
    check(installed_ids(g) == {"slots_loader", "training_lab", "native_core"}, "the two, and the Native Core they need: %s" % sorted(installed_ids(g)))
    check(os.path.isfile(os.path.join(g, "dinput8.dll")), "REFramework installed (required)")

    print("3. a REFramework of the player's already there (another build): left as it is")
    g = new_game(a.work, "own_refw")
    own = b"not praydog's release: a nightly or a fork" * 100
    open(os.path.join(g, "dinput8.dll"), "wb").write(own)
    rc, out = run(a, g, "--check", *src)
    check(out[0]["reframework_present"], "the check sees it")
    rc, out = run(a, g, "--choose", "color_mod", *src)
    check(rc == 0 and out[-1]["installed"], "installed")
    check(open(os.path.join(g, "dinput8.dll"), "rb").read() == own, "its dinput8.dll untouched")
    check(not os.path.exists(os.path.join(g, "REFramework_LICENSE.txt")), "nothing of REFramework added")
    check(installed_ids(g) == {"color_mod", "native_core"}, "Color Mod and the Native Core: %s" % sorted(installed_ids(g)))

    print("3b. a release without REFramework (the public ones before the Manager): INSTALL EVERYTHING leaves nothing out where one is there")
    nob = os.path.join(a.work, "manifest_nobase.json")
    mj = json.load(open(man, encoding="utf-8"))
    mj.pop("base", None)
    with open(nob, "w", encoding="utf-8") as f:
        json.dump(mj, f, indent=1)
    sign(nob)
    src_nob = ["--manifest", nob, "--assets", a.new]
    g = new_game(a.work, "nobase_own")
    open(os.path.join(g, "dinput8.dll"), "wb").write(own)
    rc, out = run(a, g, "--choose", "all", *src_nob)
    r = out[-1]
    check(rc == 0 and r["installed"] and not r["left_out"], "installed, nothing left out (left out: %s)" % "; ".join(r["left_out"]))
    check(open(os.path.join(g, "dinput8.dll"), "rb").read() == own, "its dinput8.dll untouched")
    g = new_game(a.work, "nobase_none")
    rc, out = run(a, g, "--choose", "all", *src_nob)
    r = out[-1]
    check(rc == 0 and r["installed"] and r["left_out"] == ["reframework: the release has none"],
          "no REFramework anywhere: said left out (%s)" % "; ".join(r["left_out"]))

    print("3c. a dinput8.dll there, compared with the release's (--reframework)")
    with zipfile.ZipFile(refw) as z:
        ours = z.read("dinput8.dll")
    g = new_game(a.work, "ref_same")
    open(os.path.join(g, "dinput8.dll"), "wb").write(ours)
    rc, out = run(a, g, "--choose", "color_mod", "--reframework", "ask", *src)
    check(compared(out).get("ref_compare") == "same" and out[-1].get("installed") and not out[-1].get("ref_replaced"),
          "the same build: nothing asked, the install goes on (%s)" % compared(out))
    check(open(os.path.join(g, "dinput8.dll"), "rb").read() == ours and not os.path.exists(os.path.join(g, "dinput8.dll.before_overdrive")),
          "the same build: nothing replaced, no copy")
    old = fake_pe(1577836800, b"an older build")        # 2020-01-01
    g = new_game(a.work, "ref_older")
    open(os.path.join(g, "dinput8.dll"), "wb").write(old)
    rc, out = run(a, g, "--choose", "color_mod", "--reframework", "ask", *src)
    c0 = compared(out)
    check(out[-1] is c0 and c0.get("ref_compare") == "differs" and c0.get("order") == "theirs_older" and c0.get("theirs") == "2020-01-01"
          and c0.get("ours", "") > "2020-01-01", "an older build: said older, by build dates (%s)" % c0)
    check(installed_ids(g) == set() and open(os.path.join(g, "dinput8.dll"), "rb").read() == old, "ask: it stops there, nothing installed")
    rc, out = run(a, g, "--choose", "color_mod", "--reframework", "replace", *src)
    r = out[-1]
    check(rc == 0 and r.get("installed") and r.get("ref_replaced") is True, "replace: installed, REFramework replaced (%s)" % r.get("why"))
    check(open(os.path.join(g, "dinput8.dll"), "rb").read() == ours and open(os.path.join(g, "dinput8.dll.before_overdrive"), "rb").read() == old
          and os.path.isfile(os.path.join(g, "REFramework_LICENSE.txt")) and not os.path.exists(os.path.join(g, "dinput8.dll.before_overdrive.tmp")),
          "replace: the release's dinput8.dll and licence in, the player's kept as dinput8.dll.before_overdrive")
    p = subprocess.run([a.exe, "--uninstall", g, "--suite", "--remove-reframework", "--running", "0"], capture_output=True, text=True,
                       encoding="utf-8", timeout=300, env=a.env)
    u = json.loads(p.stdout.strip().splitlines()[-1])
    check(u.get("ok") is True and u.get("ref") == "restored" and open(os.path.join(g, "dinput8.dll"), "rb").read() == old
          and not os.path.exists(os.path.join(g, "dinput8.dll.before_overdrive")), "then the uninstall's Remove puts the player's back (%s)" % u.get("ref"))
    newer = fake_pe(int(time.time()) - 86400, b"a nightly")
    g = new_game(a.work, "ref_newer")
    open(os.path.join(g, "dinput8.dll"), "wb").write(newer)
    rc, out = run(a, g, "--choose", "color_mod", "--reframework", "keep", *src)
    check(compared(out).get("ref_compare") == "differs" and compared(out).get("order") == "theirs_newer", "a newer build: said newer (%s)" % compared(out))
    check(rc == 0 and out[-1].get("installed") and not out[-1].get("ref_replaced") and open(os.path.join(g, "dinput8.dll"), "rb").read() == newer
          and not os.path.exists(os.path.join(g, "dinput8.dll.before_overdrive")), "keep: installed, its dinput8.dll untouched, no copy")
    odd = b"no PE at all" * 10
    g = new_game(a.work, "ref_unknown")
    open(os.path.join(g, "dinput8.dll"), "wb").write(odd)
    rc, out = run(a, g, "--choose", "color_mod", "--reframework", "ask", *src)
    check(compared(out).get("ref_compare") == "differs" and compared(out).get("order") == "unknown" and out[-1] is compared(out),
          "no build time to read: cannot tell, nothing installed (%s)" % compared(out))

    print("4. an older install (every package of the old release, its REFramework): the update")
    g = new_game(a.work, "old_all")
    for n in zips(a.old):
        unzip_payload(os.path.join(a.old, n), g)
    old_refw = [n for n in os.listdir(a.old) if n.startswith(REFRAMEWORK_PREFIX)]
    if old_refw:
        unzip_payload(os.path.join(a.old, old_refw[0]), g, only={"dinput8.dll"})
    before = tree(g)
    rc, out = run(a, g, "--check", *src)
    check(out[0]["state"] == "available" and out[0]["lines"], "an update is offered: %s" % ", ".join("%s %s -> %s" % (l["name"], l["from"], l["to"]) for l in out[0]["lines"]))
    rc, out = run(a, g, *src)
    check(rc == 0 and out[-1]["installed"], "UPDATE (the update the check offers) installed")
    # the update installs no REFramework (the old install has its own): its licence aside, as INSTALL EVERYTHING's files
    expect = {k: v for k, v in fresh_tree.items() if k != "reframework_license.txt"}
    got = {k: v for k, v in tree(g).items() if ".old-" not in k}
    check(got == expect, "the files end as a fresh install of the new release (no old copy left)")
    check(not any(".old-" in k for k in tree(g)) and before != tree(g), "the old copies deleted at once (the game is closed)")
    rc, out = run(a, g, "--check", *src)
    check(out[0]["state"] == "current", "then up to date")

    print("5. an older part install (Slots Loader and Native Core of the old release): INSTALL from the Home, everything chosen")
    g = new_game(a.work, "old_part")
    same = 0   # a part whose zip the new release ships unchanged (1.73.7: the Slots Loader) is current: not installed again
    for n in zips(a.old):
        if proof_of(os.path.join(a.old, n)) in ("slots_loader", "native_core"):
            unzip_payload(os.path.join(a.old, n), g)
            same += os.path.isfile(os.path.join(a.new, n)) and open(os.path.join(a.old, n), "rb").read() == open(os.path.join(a.new, n), "rb").read()
    rc, out = run(a, g, "--choose", "all", *src)
    check(rc == 0 and out[-1]["installed"] and out[-1]["count"] == len(m["packages"]) + 1 - same,
          "installed: %d zips (%d updated, %d already current, the rest and REFramework new)" % (out[-1]["count"], 2 - same, same))
    got = {k: v for k, v in tree(g).items() if ".old-" not in k}
    check(got == fresh_tree, "the files end as INSTALL EVERYTHING's")

    print("5b. mods gone from an install (an antivirus, an install cut short): said missing, put back; those left out on the list are not")
    dll = lambda g, i: os.path.join(g, *dict(KNOWN)[i].split("/"))
    g = new_game(a.work, "missing")
    rc, out = run(a, g, "--choose", "all", *src)
    rc, out = run(a, g, "--check", *src)
    check(out[0]["state"] == "current" and out[0]["missing"] == [], "everything there: nothing missing")
    for i in ("color_mod", "profile_mod"):
        os.remove(dll(g, i))
    rc, out = run(a, g, "--check", *src)
    check(out[0]["state"] == "current" and sorted(out[0]["missing"]) == ["color_mod", "profile_mod"], "two DLLs gone: %s" % out[0]["missing"])
    rc, out = run(a, g, "--choose", "color_mod,profile_mod", *src)
    check(rc == 0 and out[-1]["installed"] and out[-1]["count"] == 2, "the two installed again (%d zips)" % out[-1]["count"])
    check({k: v for k, v in tree(g).items() if ".old-" not in k} == fresh_tree, "the files end as INSTALL EVERYTHING's")
    g = new_game(a.work, "left_out")
    rc, out = run(a, g, "--choose", "slots_loader,training_lab", *src)
    rc, out = run(a, g, "--check", *src)
    check(out[0]["missing"] == [], "a part chosen on the list: what was left out is not missing")
    os.remove(dll(g, "training_lab"))
    rc, out = run(a, g, "--check", *src)
    check(out[0]["missing"] == ["training_lab"], "a chosen one gone: missing (%s)" % out[0]["missing"])
    rc, out = run(a, g, "--choose", "all", *src)
    os.remove(dll(g, "color_mod"))
    rc, out = run(a, g, "--check", *src)
    check(out[0]["missing"] == ["color_mod"], "chosen since: no longer left out (%s)" % out[0]["missing"])

    print("6. the game running: refused, nothing written")
    g = new_game(a.work, "running")
    p = subprocess.run([a.exe, "--install-update", "--game", g, "--running", "1", "--choose", "all"] + src, capture_output=True, text=True,
                       encoding="utf-8", timeout=120, env=a.env)
    r = json.loads([l for l in p.stdout.splitlines() if l.startswith("{")][-1])
    check(p.returncode == 1 and not r["installed"] and r["why"] == "the game is running", "refused: %s" % r["why"])
    check(sorted(os.listdir(g)) == ["StreetFighter6.exe"], "the folder unchanged")

    print("7. the Slotsloader Manager installed the Slots Loader (an older one): left to it, nothing added")
    g = new_game(a.work, "slm")
    for n in zips(a.old):
        if proof_of(os.path.join(a.old, n)) in ("slots_loader", "native_core"):
            unzip_payload(os.path.join(a.old, n), g)
    plugin = os.path.join(g, "reframework", "plugins", "SF6_CostumeSlotsNative.dll")
    lst = os.path.join(g, "reframework", "data", "SF6_Costumes_Data")
    os.makedirs(lst, exist_ok=True)
    json.dump({"format": "sf6-manager-installs-1", "mods": [{"name": "Slotsloader", "enabled": True, "files": [
        {"path": "reframework/plugins/SF6_CostumeSlotsNative.dll", "size": os.path.getsize(plugin),
         "sha256": hashlib.sha256(open(plugin, "rb").read()).hexdigest()}]}]}, open(os.path.join(lst, "manager_installs.json"), "w"))
    plugin_before = open(plugin, "rb").read()
    rc, out = run(a, g, "--check", *src)
    check(out[0]["manager_mode"], "Manager mode seen")
    check(len(out[0]["missing"]) == len(m["packages"]) - 2, "the mods it does not have are named (%s)" % ", ".join(out[0]["missing"]))
    rc, out = run(a, g, "--choose", "all", *src)
    r = out[-1]
    check(rc == 0 and r["installed"], "installed: %d zip(s); left out: %s" % (r["count"], "; ".join(r["left_out"])))
    check(open(plugin, "rb").read() == plugin_before, "the Slotsloader Manager's Slots Loader untouched")
    check(installed_ids(g) == {"slots_loader", "native_core"}, "no package added to its install")
    check(r["count"] == 2 and os.path.isfile(os.path.join(g, "dinput8.dll")), "the Native Core updated (not the Manager's) and REFramework added")

    print("8. the Manager's own update, and the Mod Sorters before it updating themselves into the Manager")
    # a release whose "tools" entry is a Manager zip (the exe built here, zipped as make_sorter_package.py does); the exes updated
    # are copies under --work, given a fake game folder (never the game Steam finds)
    rel = os.path.join(a.work, "self_rel")
    shutil.rmtree(rel, ignore_errors=True)
    os.makedirs(rel)
    g = new_game(a.work, "self_game")

    def tool_manifest(version):
        zp = os.path.join(rel, "SF6_OVERDRIVE_Manager_%s.zip" % version)
        with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("modinfo.ini", "name=SF6 Mod Sorter\nversion=%s\n" % version)
            z.write(a.exe, "SF6_OVERDRIVE_Manager.exe")
        t = dict(m)
        t["tools"] = [{"id": "mod_sorter", "name": "SF6 Mod Sorter", "version": version, "asset": os.path.basename(zp),
                       "size": os.path.getsize(zp), "sha256": hashlib.sha256(open(zp, "rb").read()).hexdigest(),
                       "file": "SF6_OVERDRIVE_Manager.exe"}]
        mp = os.path.join(rel, "manifest_%s.json" % version)
        with open(mp, "w", encoding="utf-8") as f:
            json.dump(t, f)
        return sign(mp)

    built = hashlib.sha256(open(a.exe, "rb").read()).hexdigest()

    def self_update(exe, manifest, want):
        p = subprocess.run([exe, "--install-self", "--game", g, "--manifest", manifest, "--assets", rel], capture_output=True, text=True,
                           encoding="utf-8", timeout=300, env=a.env)
        said = [l for l in p.stdout.splitlines() if l.startswith("installed:") or l.startswith("error:")]
        same = hashlib.sha256(open(exe, "rb").read()).hexdigest() == built
        return p.returncode == 0 and bool(said) and said[-1].endswith(want) and same, said

    me = os.path.join(a.work, "self_mgr", "SF6_OVERDRIVE_Manager.exe")
    shutil.rmtree(os.path.dirname(me), ignore_errors=True)
    os.makedirs(os.path.dirname(me))
    shutil.copyfile(a.exe, me)
    ok, said = self_update(me, tool_manifest("9.9.9"), "9.9.9")
    check(ok and os.path.isfile(me + ".old"), "the Manager replaced by a newer one (%s), its old exe kept as .old" % "; ".join(said))
    m200 = tool_manifest("2.0.0")
    sorters = a.sorter_zip + [os.path.join(r, n) for r in (a.old, a.new) for n in sorted(os.listdir(r))
                              if n.startswith("SF6_ModSorter_") and n.endswith(".zip")]
    for zpath in sorted({os.path.basename(z): z for z in sorters}.values(), key=os.path.basename):   # one run per version
        n = os.path.basename(zpath)
        exe = os.path.join(a.work, "self_" + n[:-4], "SF6_ModSorter.exe")
        shutil.rmtree(os.path.dirname(exe), ignore_errors=True)
        os.makedirs(os.path.dirname(exe))
        with zipfile.ZipFile(zpath) as z:
            open(exe, "wb").write(z.read("SF6_ModSorter.exe"))
        ok, said = self_update(exe, m200, "2.0.0")
        check(ok, "%s updates itself into the Manager 2.0.0, its exe name kept (%s)" % (n, "; ".join(said)))
    check(sorted(os.listdir(g)) == ["StreetFighter6.exe"], "the game folder given unchanged")
    # the Manager's own update from a manifest without its signature: refused, the exe unchanged
    unsigned = tool_manifest("9.9.9")
    os.remove(unsigned + ".sig")
    me2 = os.path.join(a.work, "self_mgr2", "SF6_OVERDRIVE_Manager.exe")
    shutil.rmtree(os.path.dirname(me2), ignore_errors=True)
    os.makedirs(os.path.dirname(me2))
    shutil.copyfile(a.exe, me2)
    p = subprocess.run([me2, "--install-self", "--game", g, "--manifest", unsigned, "--assets", rel], capture_output=True, text=True,
                       encoding="utf-8", timeout=300, env=a.env)
    said = [l for l in p.stdout.splitlines() if l.startswith("installed:") or l.startswith("error:")]
    check(p.returncode != 0 and not os.path.isfile(me2 + ".old") and hashlib.sha256(open(me2, "rb").read()).hexdigest() == built,
          "its own update from an unsigned manifest: refused, the exe unchanged (%s)" % "; ".join(said))

    print("9. the manifest's signature")
    sig_dir = os.path.join(a.work, "sig_cases")
    shutil.rmtree(sig_dir, ignore_errors=True)
    os.makedirs(sig_dir)
    text = open(man, "rb").read()

    def case(name, data, key=None, sig_from=None):
        path = os.path.join(sig_dir, name + ".json")
        open(path, "wb").write(data)
        if key:
            sign(path, key)
        elif sig_from:
            shutil.copyfile(sig_from, path + ".sig")
        return path

    def look(path, game_name):
        g = new_game(a.work, game_name)
        rc, out = run(a, g, "--check", "--manifest", path, "--assets", a.new)
        return rc, out[0], not os.path.exists(os.path.join(g, "reframework"))

    rc, o, clean = look(case("standby", text, key="test_standby"), "sig_standby")
    check(o["state"] == "not_installed" and len(o["packages"]) == len(m["packages"]), "signed by the standby key: read")
    for name, data, key, sig_from, what in [
            ("tampered", text.replace(b'"suite"', b'"suite" ', 1), None, man + ".sig", "a manifest changed after its signature"),
            ("nosig", text, None, None, "a manifest without its .sig"),
            ("unknown", text, "test_unknown", None, "a manifest signed by a key nobody trusts")]:
        rc, o, clean = look(case(name, data, key, sig_from), "sig_" + name)
        check(rc == 1 and o["state"] == "failed" and "manifest.json.sig" in o["why"] and not o["packages"] and clean,
              "%s: refused, nothing read, nothing written (%s)" % (what, o["why"]))
    older = json.loads(text)
    older["suite"], older["tag"] = "1.0.0", "v1.0.0"
    rc, o, clean = look(case("older", json.dumps(older).encode("utf-8"), key="test_active"), "sig_older")
    check(rc == 1 and o["state"] == "failed" and "older" in o["why"] and clean,
          "an older signed manifest after %s: refused (%s)" % (new_version, o["why"]))
    st = open(os.path.join(a.work, "settings", "settings.ini"), encoding="utf-8").read()
    check("highest_verified_suite=%s" % new_version in st, "the Manager remembers %s in its own settings.ini" % new_version)

    print("\n%s" % ("ALL PASSED" if not FAILS else "%d FAILED:\n  " % len(FAILS) + "\n  ".join(FAILS)))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
