"""SF6 OVERDRIVE MANAGER: "keep the mods already in the folders only in the pak" (keep_pak_existing), offline, on a fake game folder.
Not shipped.

  python keep_existing_test.py --exe <SF6_OVERDRIVE_Manager.exe> [--work C:/t/keepall]

Everything is written under --work (refused outside C:/t/); the exe gets SF6_OVERDRIVE_PROFILE / SF6_MODSORTER_SETTINGS /
SF6_MANAGER_FAKE_BIN under it and --game <fake folder>. Checks: with 3 archives in costume_mods (one already in
overdrive_installed.json), a mod's own folder (natives tree) holding an archive, a .cache folder holding an archive, a small archive
and an archive in costume_mods_nsfw, --keep-existing-count counts and writes nothing; --keep-existing records exactly the others
(same JSON format as keep_pak_installed: path, size, mtime as a decimal string, sha256), the first line byte for byte, nothing else
touched; a second run records 0."""
import argparse, hashlib, json, os, shutil, subprocess, sys

FAILS = []


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        FAILS.append(what)


def filetime(p):
    return os.stat(p).st_mtime_ns // 100 + 116444736000000000


def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def snapshot(root):
    out = {}
    for d, _, fs in os.walk(root):
        for n in fs:
            p = os.path.join(d, n)
            out[p] = (os.path.getsize(p), filetime(p), sha(p))
    return out


def record(game, rel):
    p = os.path.join(game, "reframework", *rel.split("/"))
    return '{"path":%s,"size":%d,"mtime":"%d","sha256":"%s"}' % (json.dumps(rel), os.path.getsize(p), filetime(p), sha(p))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--work", default=r"C:\t\keepall")
    a = ap.parse_args()
    work = os.path.abspath(a.work)
    if not work.lower().replace(chr(92), "/").startswith("c:/t/") or ".." in a.work:
        sys.exit("refused: --work must be under C:/t/")
    root = os.path.join(work, "ke")
    if not root.lower().replace(chr(92), "/").startswith("c:/t/"):
        sys.exit("refused")
    if os.path.isdir(root):
        shutil.rmtree(root)
    game = os.path.join(root, "game")
    cm = os.path.join(game, "reframework", "costume_mods")
    nsfw = os.path.join(game, "reframework", "costume_mods_nsfw")
    data = os.path.join(game, "reframework", "data", "SF6_Costumes_Data")
    for d in (os.path.join(cm, "Ryu"), os.path.join(cm, "Ken"), os.path.join(cm, "Loose Mod", "natives", "stm"), os.path.join(cm, ".cache", "x_1"),
              os.path.join(nsfw, "Chun-Li"), data, os.path.join(root, "profile"), os.path.join(root, "bin")):
        os.makedirs(d)

    def blob(path, n, seed):
        with open(path, "wb") as f:
            f.write(hashlib.sha256(seed.encode()).digest() * (n // 32))

    blob(os.path.join(cm, "Ryu", "A_known.zip"), 1300000, "a")
    blob(os.path.join(cm, "Ryu", "B_new.zip"), 1500000, "b")
    blob(os.path.join(cm, "Ken", "C_new.rar"), 1700000, "c")
    blob(os.path.join(cm, "Ken", "small.zip"), 200000, "s")
    blob(os.path.join(cm, "Loose Mod", "natives", "stm", "file.bin"), 100000, "l")
    blob(os.path.join(cm, "Loose Mod", "inside.zip"), 1400000, "i")           # in a mod's own folder: never
    blob(os.path.join(cm, ".cache", "x_1", "cached.zip"), 1400000, "k")        # the cache: never
    blob(os.path.join(nsfw, "Chun-Li", "D_nsfw.7z"), 1600000, "d")
    first = record(game, "costume_mods/Ryu/A_known.zip")
    json_path = os.path.join(data, "overdrive_installed.json")
    with open(json_path, "wb") as f:
        f.write(('{"version":1,"archives":[%s]}' % first).encode())

    env = dict(os.environ, SF6_OVERDRIVE_PROFILE=os.path.join(root, "profile"), SF6_MODSORTER_SETTINGS=os.path.join(root, "settings"),
               SF6_MANAGER_FAKE_BIN=os.path.join(root, "bin"))

    def run(flag):
        p = subprocess.run([a.exe, flag, "--game", game], capture_output=True, text=True, encoding="utf-8", timeout=120, env=env)
        return p.returncode, p.stdout.strip()

    before = snapshot(os.path.join(game, "reframework"))
    json_before = open(json_path, "rb").read()
    rc, out = run("--keep-existing-count")
    check(rc == 0 and out.endswith("keep_existing 3"), "--keep-existing-count says 3 (B, C, D): %r" % out)
    check(open(json_path, "rb").read() == json_before, "the count wrote nothing")
    rc, out = run("--keep-existing")
    check(rc == 0 and out.endswith("keep_existing 3"), "--keep-existing records 3: %r" % out)
    now = open(json_path, "rb").read().decode()
    want = '{"version":1,"archives":[%s,%s,%s,%s]}' % (first, record(game, "costume_mods/Ken/C_new.rar"), record(game, "costume_mods/Ryu/B_new.zip"),
                                                      record(game, "costume_mods_nsfw/Chun-Li/D_nsfw.7z"))
    got = json.loads(now)
    check(now.startswith('{"version":1,"archives":[' + first + ","), "the known record is first and unchanged, the file keeps its compact format")
    check(sorted(r["path"] for r in got["archives"]) == sorted(["costume_mods/Ryu/A_known.zip", "costume_mods/Ryu/B_new.zip",
          "costume_mods/Ken/C_new.rar", "costume_mods_nsfw/Chun-Li/D_nsfw.7z"]), "exactly those archives are recorded: " + ", ".join(r["path"] for r in got["archives"]))
    check(sorted(now) == sorted(want), "every record holds path, size, mtime (decimal string) and sha256 of the file, as keep_pak_installed writes them")
    check(all(list(r.keys()) == ["path", "size", "mtime", "sha256"] and isinstance(r["mtime"], str) and isinstance(r["size"], int) for r in got["archives"]),
          "fields and types as keep_pak_installed")
    after = snapshot(os.path.join(game, "reframework"))
    changed = [p for p in after if p != json_path and before.get(p) != after[p]] + [p for p in before if p not in after]
    check(not changed, "no mod file, loose folder or .cache file touched (%d files)" % len(before))
    rc, out = run("--keep-existing")
    check(rc == 0 and out.endswith("keep_existing 0") and open(json_path, "rb").read().decode() == now, "a second run records 0 and leaves the file as it is")
    print("\n%d failed" % len(FAILS))
    sys.exit(1 if FAILS else 0)


main()
