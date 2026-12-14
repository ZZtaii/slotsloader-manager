"""SF6 OVERDRIVE MANAGER: the red line of a mod whose files are gone (overdrive_needs_reinstall.json "gone"), offline, on a fake game folder.
Not shipped.

  python lost_mods_test.py --exe <SF6_OVERDRIVE_Manager.exe> [--work C:/t/mgr_lost]

Everything is written under --work (refused outside C:/t/); the exe gets SF6_OVERDRIVE_PROFILE / SF6_MODSORTER_SETTINGS /
SF6_MANAGER_FAKE_BIN under it and --game <fake folder>. Checks: --lost-list with no json lists nothing; with gone and not-gone entries
only the gone ones are listed, named as the json says (one entry without "name": the file name cleaned; an older loader's entry without
"gone" counts as gone unless its reason is a read that failed); --reinstall-lost with the same
sha256 places the file over the emptied archive and rewrites its record; a differing sha256 without --yes asks and places nothing; with
--yes it places; no record (unknown) places. The pak rebuild the window asks after a reinstall (pak_build_request) is not run here."""
import argparse, hashlib, json, os, shutil, subprocess, sys

FAILS = []


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        FAILS.append(what)


def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def filetime(p):
    return os.stat(p).st_mtime_ns // 100 + 116444736000000000


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--work", default=r"C:\t\mgr_lost")
    a = ap.parse_args()
    work = os.path.abspath(a.work)
    if not work.lower().replace(chr(92), "/").startswith("c:/t/") or ".." in a.work:
        sys.exit("refused: --work must be under C:/t/")
    if os.path.isdir(work):
        shutil.rmtree(work)
    game = os.path.join(work, "game")
    cm = os.path.join(game, "reframework", "costume_mods")
    data = os.path.join(game, "reframework", "data", "SF6_Costumes_Data")
    for d in (os.path.join(cm, "Elena"), os.path.join(cm, "Ken"), data, os.path.join(work, "profile"), os.path.join(work, "bin"), os.path.join(work, "dl")):
        os.makedirs(d)
    env = dict(os.environ, SF6_OVERDRIVE_PROFILE=os.path.join(work, "profile"), SF6_MODSORTER_SETTINGS=os.path.join(work, "settings"),
               SF6_MANAGER_FAKE_BIN=os.path.join(work, "bin"))

    def run(*args):
        p = subprocess.run([a.exe, *args, "--game", game], capture_output=True, text=True, encoding="utf-8", timeout=120, env=env)
        lines = [l for l in p.stdout.strip().splitlines() if l.strip()]
        return p.returncode, (json.loads(lines[-1]) if lines and lines[-1].startswith("{") else p.stdout.strip())

    # 1. no json at all: nothing listed
    rc, out = run("--lost-list")
    check(rc == 0 and out == {"lost": []}, "no overdrive_needs_reinstall.json: nothing listed (%r)" % (out,))

    # 2. gone and not gone entries; one gone entry without "name"
    needs = {"version": 1, "mods": [
        {"archive": "costume_mods/Elena/Elena Lucha Libre Outfit.rar", "mod": "Elena Lucha Libre Outfit.rar", "name": "Elena Lucha Libre Outfit",
         "why": "hollow files not in the previous pak", "gone": True},
        {"archive": "costume_mods/Ken/Ken Suit-1591-1-0-17099.zip", "mod": "Ken Suit-1591-1-0-17099.zip", "why": "x", "gone": True},
        {"archive": "costume_mods/Ken/Not Gone.zip", "mod": "Not Gone.zip", "name": "Not Gone", "why": "x", "gone": False},
        {"archive": "costume_mods/Ken/Old Read.zip", "mod": "Old Read.zip", "why": "its files could not be read"},
        {"archive": "costume_mods/Ken/Old Gone-2229-1-0-1740120120.rar", "mod": "Old Gone-2229-1-0-1740120120.rar", "why": "hollow files not in the previous pak"}]}
    with open(os.path.join(data, "overdrive_needs_reinstall.json"), "w", encoding="utf-8") as f:
        json.dump(needs, f)
    rc, out = run("--lost-list")
    names = [m["name"] for m in out["lost"]] if isinstance(out, dict) else []
    check(rc == 0 and names == ["Elena Lucha Libre Outfit", "Ken Suit", "Old Gone"],
          "only the gone mods are listed (an older loader's entry without gone: gone unless a read failed), named by the json or the cleaned file name: %r" % (names,))
    check(isinstance(out, dict) and [m["archive"] for m in out["lost"]] == ["costume_mods/Elena/Elena Lucha Libre Outfit.rar",
          "costume_mods/Ken/Ken Suit-1591-1-0-17099.zip", "costume_mods/Ken/Old Gone-2229-1-0-1740120120.rar"], "their archive paths are the json's")

    # 3. reinstall, same sha: the emptied archive (zeros) is replaced, the record is rewritten
    original = os.path.join(work, "dl", "Elena Lucha Libre Outfit.rar")
    with open(original, "wb") as f:
        f.write(hashlib.sha256(b"elena").digest() * 40000)
    arch = os.path.join(cm, "Elena", "Elena Lucha Libre Outfit.rar")
    with open(arch, "wb") as f:
        f.write(b"\0" * os.path.getsize(original))   # emptied: same size, zeros
    rec = {"path": "costume_mods/Elena/Elena Lucha Libre Outfit.rar", "size": os.path.getsize(original), "mtime": "1", "sha256": sha(original)}
    inst = os.path.join(data, "overdrive_installed.json")
    with open(inst, "w") as f:
        json.dump({"version": 1, "archives": [rec]}, f)
    rc, out = run("--reinstall-lost", "costume_mods/Elena/Elena Lucha Libre Outfit.rar", original)
    check(rc == 0 and out.get("verdict") == "same" and out.get("asked") is False and out.get("placed") is True and out.get("record_updated") is True,
          "same sha256: placed and recorded (%r)" % (out,))
    check(sha(arch) == sha(original), "the archive on the disk is the picked file again")
    r = json.load(open(inst))["archives"][0]
    check(r["sha256"] == sha(original) and r["size"] == os.path.getsize(arch) and r["mtime"] == str(filetime(arch)) and isinstance(r["mtime"], str),
          "its record holds the new file's size, mtime (decimal string) and sha256")
    check(not os.path.exists(arch + ".reinstall.tmp"), "no temporary file left")

    # 4. differing sha, no --yes: asked, nothing placed
    other = os.path.join(work, "dl", "other.rar")
    with open(other, "wb") as f:
        f.write(hashlib.sha256(b"other").digest() * 40000)
    with open(arch, "wb") as f:
        f.write(b"\0" * 1000)   # emptied again
    zero = sha(arch)
    rec["sha256"] = sha(original)
    with open(inst, "w") as f:
        json.dump({"version": 1, "archives": [rec]}, f)
    rc, out = run("--reinstall-lost", "costume_mods/Elena/Elena Lucha Libre Outfit.rar", other)
    check(rc == 0 and out.get("verdict") == "differs" and out.get("asked") is True and out.get("placed") is False and out.get("record_updated") is False,
          "different sha256 without --yes: asks, places nothing (%r)" % (out,))
    check(sha(arch) == zero and json.load(open(inst))["archives"][0]["sha256"] == sha(original), "the archive and its record are untouched")

    # 5. differing sha, --yes: placed
    rc, out = run("--reinstall-lost", "costume_mods/Elena/Elena Lucha Libre Outfit.rar", other, "--yes")
    check(rc == 0 and out.get("verdict") == "differs" and out.get("placed") is True and out.get("record_updated") is True, "different sha256 with --yes: placed (%r)" % (out,))
    check(sha(arch) == sha(other) and json.load(open(inst))["archives"][0]["sha256"] == sha(other), "the picked file and its new record are there")

    # 6. unknown (no record): placed
    ken = os.path.join(cm, "Ken", "Ken Suit-1591-1-0-17099.zip")
    with open(ken, "wb") as f:
        f.write(b"\0" * 5000)
    pick = os.path.join(work, "dl", "Ken Suit.zip")
    with open(pick, "wb") as f:
        f.write(hashlib.sha256(b"ken").digest() * 100)
    rc, out = run("--reinstall-lost", "costume_mods/Ken/Ken Suit-1591-1-0-17099.zip", pick)
    check(rc == 0 and out.get("verdict") == "unknown" and out.get("asked") is False and out.get("placed") is True and out.get("record_updated") is True,
          "no record: placed and recorded (%r)" % (out,))
    recs = {r["path"]: r for r in json.load(open(inst))["archives"]}
    check(sha(ken) == sha(pick) and recs.get("costume_mods/Ken/Ken Suit-1591-1-0-17099.zip", {}).get("sha256") == sha(pick) and len(recs) == 2,
          "its record was added, the other kept")

    # 7. a path outside costume_mods is refused
    rc, out = run("--reinstall-lost", "../evil.zip", pick, "--yes")
    check(rc != 0 and isinstance(out, dict) and out.get("placed") is False, "a path that is not a costume_mods archive is refused (%r)" % (out,))

    shutil.rmtree(work)
    print("\n%d failed" % len(FAILS))
    sys.exit(1 if FAILS else 0)


main()
