"""The updater's end-to-end run, outside the game (not shipped): a fake game folder holding a fresh install of one release, updated by the
updater's own code (update_e2e.exe) from local copies of the next release's zips, must end identical to a fresh install of that next
release. The manifests are written again here and signed with the TEST active key (updater/tests/keys/test_active.priv, through
build/sf6sign.exe): update_e2e.exe is built with SF6UP_TEST_KEYS and trusts the test keys only, as a player's updater trusts the
release keys only. Then the refusals: a manifest changed after its signature, one without its .sig, one signed by a key nobody
trusts, and the older release's own signed manifest replayed over the updated folder: each refused, the folder unchanged.
--fetch: one real HTTPS fetch of a public release asset, checked against the digest the GitHub API reports, and the real latest
release's manifest with its manifest.json.sig, checked against the RELEASE keys as a player's updater checks it: signed releases must
read "signed by the active / standby release key", releases without a .sig "no manifest" (what every updater 11 offers for them:
nothing).

Both release folders are only read. Everything is written under --work.

Usage: python run_e2e.py --old <release folder> --new <release folder> --work <folder> [--exe <update_e2e.exe>] [--sign <sf6sign.exe>]
                         [--fetch]
"""
import argparse, json, os, shutil, subprocess, sys, urllib.request, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "packaging"))
from make_manifest import BUNDLE_PREFIX, REFRAMEWORK_PREFIX, TOOL_PREFIXES, write_manifest  # noqa: E402

OURS = "reframework/data/SF6_Update_data/"      # the updater's own state and log: not part of an install
TEST_KEYS = os.path.join(HERE, "keys")           # the test key pairs (keys/README.txt): never a release key


def packages(release):
    return sorted(n for n in os.listdir(release)
                  if n.lower().endswith(".zip") and not n.startswith((BUNDLE_PREFIX, REFRAMEWORK_PREFIX) + TOOL_PREFIXES))


def fresh_install(release, game, skip=()):
    """Every package zip's payload over an empty folder, as Fluffy Mod Manager or a copy by hand installs it (its own modinfo.ini and
    README.txt at the zip's root left out); the zips named in skip left out."""
    shutil.rmtree(game, ignore_errors=True)
    os.makedirs(game)
    for n in packages(release):
        if n in skip:
            continue
        with zipfile.ZipFile(os.path.join(release, n)) as z:
            for e in z.infolist():
                if e.filename in ("modinfo.ini", "README.txt"):
                    continue
                dst = os.path.join(game, *e.filename.rstrip("/").split("/"))
                if e.is_dir():
                    os.makedirs(dst, exist_ok=True)
                    continue
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                with open(dst, "wb") as f:
                    f.write(z.read(e))


def tree(root):
    out = {}
    for d, dirs, files in os.walk(root):
        rel = os.path.relpath(d, root).replace("\\", "/")
        rel = "" if rel == "." else rel + "/"
        if rel.startswith(OURS):
            continue
        for x in dirs:
            if (rel + x + "/") != OURS:
                out[rel + x + "/"] = None
        for x in files:
            out[rel + x] = open(os.path.join(d, x), "rb").read()
    out.pop(OURS, None)
    return out


def run(cmd):
    print("$", " ".join(os.path.basename(c) if i == 0 else c for i, c in enumerate(cmd)))
    p = subprocess.run(cmd, capture_output=True, text=True)
    sys.stdout.write(p.stdout)
    if p.stderr:
        sys.stdout.write(p.stderr)
    return p.returncode


def sign(tool, manifest, key="test_active"):
    """<manifest>.sig with a test key"""
    p = subprocess.run([tool, "sign", os.path.join(TEST_KEYS, key + ".priv"), manifest], capture_output=True, text=True)
    if p.returncode != 0:
        sys.exit("signing %s failed: %s" % (manifest, p.stdout + p.stderr))
    return manifest + ".sig"


def refused(exe, game, manifest, reports, assets, what, want=""):
    """update_e2e update on a fresh copy of `game`: must fail (and say `want`), the folder unchanged"""
    before = tree(game)
    p = subprocess.run([exe, "update", "--game", game, "--manifest", manifest, "--reports", reports, "--assets", assets], capture_output=True, text=True)
    said = (p.stdout + p.stderr).strip().splitlines()
    ok = p.returncode != 0 and tree(game) == before and (not want or any(want in l for l in said))
    print("%s: %s (%s)" % (what, "refused, the folder unchanged" if ok else "NOT REFUSED AS EXPECTED", said[0] if said else "no output"))
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--old", required=True)
    ap.add_argument("--new", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--exe", default=os.path.join(REPO, "build", "update_tests", "update_e2e.exe"))
    ap.add_argument("--sign", default=os.path.join(REPO, "build", "sf6sign.exe"))
    ap.add_argument("--fetch", action="store_true")
    a = ap.parse_args()
    os.makedirs(a.work, exist_ok=True)
    old_v = os.path.basename(a.old.rstrip("/\\")).split("_")[-1]
    new_v = os.path.basename(a.new.rstrip("/\\")).split("_")[-1]
    game, expected, assets = (os.path.join(a.work, x) for x in ("game", "expected", "assets"))
    m_new = write_manifest(a.new, new_v, os.path.join(a.work, "manifest_%s.json" % new_v))
    m_old = write_manifest(a.old, old_v, os.path.join(a.work, "manifest_%s.json" % old_v))
    sign(a.sign, m_new)
    sign(a.sign, m_old)
    # A package new in the release (none of its id in the old one) is installed by the updater only when its entry says
    # "offer_new" (update_logic.cpp make_plan, updater 10; make_manifest.py OFFER_NEW): the expected tree is a fresh install of the
    # new release without the others.
    old_ids = {p["id"] for p in json.load(open(m_old, encoding="utf-8"))["packages"]}
    new_pkgs = json.load(open(m_new, encoding="utf-8"))["packages"]
    added = sorted(p["asset"] for p in new_pkgs if p["id"] not in old_ids and not p.get("offer_new"))
    offered_new = sorted(p["asset"] for p in new_pkgs if p["id"] not in old_ids and p.get("offer_new"))
    print("== a fresh %s install, and a fresh %s install to compare with" % (old_v, new_v))
    for n in added:
        print("  new in %s, not installed by the updater, left out of the comparison: %s" % (new_v, n))
    for n in offered_new:
        print("  new in %s, offered as new (offer_new): installed by the update, compared: %s" % (new_v, n))
    fresh_install(a.old, game)
    fresh_install(a.new, expected, skip=added)
    before = tree(game)
    shutil.rmtree(assets, ignore_errors=True)
    os.makedirs(assets)
    for n in packages(a.new):
        shutil.copyfile(os.path.join(a.new, n), os.path.join(assets, n))     # the local copies the "download" takes
    print("== the update")
    rc = run([a.exe, "update", "--game", game, "--manifest", m_new, "--reports", m_old, "--assets", assets])
    after = tree(game)
    want = tree(expected)
    diff = sorted(set(after) ^ set(want)) + sorted(k for k in set(after) & set(want) if after[k] != want[k])
    changed = sorted(k for k in set(before) & set(after) if before[k] != after[k])
    print("files changed by the update: %d" % len(changed))
    for k in changed:
        print("  " + k)
    print("tree identical to a fresh %s install: %s" % (new_v, "yes (%d files and folders)" % len(want) if not diff else "NO"))
    for k in diff[:30]:
        print("  differs: " + k)
    ok = rc == 0 and not diff
    print("== a zip that is not the release's (one byte changed, same size): the update stops, nothing changes")
    game2, assets2 = os.path.join(a.work, "game_bad"), os.path.join(a.work, "assets_bad")
    fresh_install(a.old, game2)
    before2 = tree(game2)
    shutil.rmtree(assets2, ignore_errors=True)
    shutil.copytree(assets, assets2)
    # a zip the update downloads: one this release changes (an unchanged package is never fetched), the Color Mod's when it is one
    kept = set(packages(a.old))
    victim = os.path.join(assets2, max((n for n in packages(a.new) if n not in added), key=lambda n: (n not in kept, "ColorMod" in n)))
    data = bytearray(open(victim, "rb").read())
    data[len(data) // 2] ^= 0xFF
    open(victim, "wb").write(bytes(data))
    rc_bad = run([a.exe, "update", "--game", game2, "--manifest", m_new, "--reports", m_old, "--assets", assets2])
    same = tree(game2) == before2
    print("game folder unchanged after the refused zip: %s" % ("yes" if same else "NO"))
    ok = ok and rc_bad != 0 and same
    print("== the manifest's signature (the test keys): what an updater 11 refuses")
    game3 = os.path.join(a.work, "game_sig")
    fresh_install(a.old, game3)
    bad = os.path.join(a.work, "sig_cases")
    shutil.rmtree(bad, ignore_errors=True)
    os.makedirs(bad)
    text = open(m_new, "rb").read()
    tampered = os.path.join(bad, "tampered.json")       # one byte of the signed text changed, its .sig kept
    open(tampered, "wb").write(text.replace(b'"suite"', b'"suite" ', 1))
    shutil.copyfile(m_new + ".sig", tampered + ".sig")
    nosig = os.path.join(bad, "nosig.json")
    shutil.copyfile(m_new, nosig)
    unknown = os.path.join(bad, "unknown.json")
    shutil.copyfile(m_new, unknown)
    sign(a.sign, unknown, "test_unknown")
    ok = refused(a.exe, game3, tampered, m_old, assets, "a manifest changed after its signature", "signature refused") and ok
    ok = refused(a.exe, game3, nosig, m_old, assets, "a manifest without its .sig", "no signature") and ok
    ok = refused(a.exe, game3, unknown, m_old, assets, "a manifest signed by a key nobody trusts", "signature refused") and ok
    # the folder updated above: its state.json remembers the new suite; the old release's signed manifest is refused there
    ok = refused(a.exe, game, m_old, m_new, assets, "the older release's signed manifest over the updated folder", "older") and ok
    print("== the main DLLs' versions, as the host reads them")
    ok = run([a.exe, "versions", "--game", game]) == 0 and ok      # and what each file says without being loaded: the same
    if a.fetch:
        print("== a real fetch (GitHub, HTTPS, redirects, sha256)")
        tag = "v" + new_v
        api = json.load(urllib.request.urlopen("https://api.github.com/repos/Wael3rd/SF6-ModSuite/releases/tags/" + tag, timeout=30))
        asset = min((x for x in api["assets"] if x["name"].endswith(".zip")), key=lambda x: x["size"])
        digest = (asset.get("digest") or "").split(":")[-1]
        print("GitHub API: %s, %d bytes, digest %s" % (asset["name"], asset["size"], digest or "(none)"))
        url = "https://github.com/Wael3rd/SF6-ModSuite/releases/download/%s/%s" % (tag, asset["name"])
        out = os.path.join(a.work, "fetch", asset["name"])
        os.makedirs(os.path.dirname(out), exist_ok=True)
        rc2 = run([a.exe, "fetch", "--url", url, "--size", str(asset["size"]), "--sha256", digest, "--out", out])
        ok = ok and rc2 == 0 and bool(digest)
        print("== the real latest release's manifest and its signature, against the release keys")
        latest = json.load(urllib.request.urlopen("https://api.github.com/repos/Wael3rd/SF6-ModSuite/releases/latest", timeout=30))
        has_sig = any(x["name"] == "manifest.json.sig" for x in latest["assets"])
        p = subprocess.run([a.exe, "manifest"], capture_output=True, text=True)
        sys.stdout.write(p.stdout)
        want = "signed by the" if has_sig else "no manifest:"
        seen = want in p.stdout
        print("%s %s: %s" % (latest["tag_name"], "has manifest.json.sig" if has_sig else "has no manifest.json.sig (released before signing)",
                             "read as expected" if seen else "NOT AS EXPECTED"))
        ok = ok and seen
        # the same for one release by its tag, as the Manager reads a release the server announced
        tag_sig = any(x["name"] == "manifest.json.sig" for x in api["assets"])
        p = subprocess.run([a.exe, "manifest", "--tag", tag], capture_output=True, text=True)
        sys.stdout.write(p.stdout)
        seen = ("signed by the" if tag_sig else "no manifest:") in p.stdout
        print("%s by its tag: %s" % (tag, "read as expected" if seen else "NOT AS EXPECTED"))
        ok = ok and seen
    print("E2E", "PASSED" if ok else "FAILED")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
