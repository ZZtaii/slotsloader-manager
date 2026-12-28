"""SF6 OVERDRIVE MANAGER's More > Uninstall (uninstall.hpp), offline, on fake game folders made from the All-in-One zip.
Not shipped.

  python -I uninstall_test.py --exe <build/SF6_OVERDRIVE_Manager.exe> --aio <SF6_ModSuite_AllInOne_v<x>.zip> [--work C:/t/uninstall_test]

Everything is written under --work (refused outside C:/t/). Each case: the All-in-One unpacked into <case>/game with a stand-in
StreetFighter6.exe and re_chunk_000.pak, game files, the loader's patch paks (synthetic, the loader's marker: costume / stage) above a
pak of another mod, the loader's state and logs, the updater's leftovers, a foreign Lua in autorun, a foreign plugin, another mod's
data, a fake Fluffy Mod Manager holding the suite, REFramework's own files and an empty folder. The exe runs --uninstall on it with
SF6_OVERDRIVE_PROFILE / SF6_MODSORTER_SETTINGS / SF6_MANAGER_FAKE_BIN under the case's folder (never the user's profile nor the real
Recycle Bin). Checks: the suite's footprint is gone, every foreign file is the same byte for byte, amd_ags_x64.dll holds the bytes the
former amd_ags_x64_real.dll held, the player data are kept or in the fake bin, the folders left empty are removed only when the
player data and REFramework both go; a pak of ours below another mod's becomes a marker-only pak; the proxy without the game's own is
deleted (verify in Steam); another program's amd_ags_x64.dll is never touched; another program's proxy behind ours
(amd_ags_x64_chain.dll) takes amd_ags_x64.dll back with AMD's library kept as amd_ags_x64_real.dll, or stays where it is without AMD's
library, and a chain file that cannot be renamed puts the proxy back; a file in use stays and a second run finishes; archives
only in the costume pak refuse the run until --uninstall-hollow-ok; the game running refuses it; the running Manager inside the game
folder is deleted once it has exited. Steam's check of the game files (--verify-steam) is never asked of Steam:
SF6_MANAGER_FAKE_STEAM=<case>/steam.txt in every run gets the address instead; checked: asked once after the run when ticked,
nothing when not ticked or refused; the scan's "others" (other mods there: the check starts Off) for each kind of other mod.
The page's rows as --uninstall's flags: --suite (the mods and the data stay), --everything (the suite, the mods, the data), --mods
alone (the suite stays, its paks too), --manager (the Manager's copy and shortcuts in the test profile); the player's own dinput8.dll
the install kept aside (dinput8.dll.before_overdrive) put back by REFramework's Remove; the progress the page draws (told from 0 to
the total, never backwards).
"""
import argparse, hashlib, json, os, shutil, struct, subprocess, sys, time, zipfile

FAILS = []
COSTUME_MARKER = "natives/stm/sf6_costume_slots.marker"
STEAM_URL = "steam://validate/1364780"
STAGE_MARKER = "natives/stm/sf6_stage_slots.marker"

OUR_PLUGINS = ["sf6core_native.dll", "SF6_CostumeSlotsNative.dll", "report_mod.dll", "SF6_ColorModNative.dll", "SF6_CRSMNative.dll",
               "profile_mod.dll", "SF6_CustomCombos.dll", "SF6_TrainingLab.dll"]
OUR_ROOT = ["SF6_SlotsClean.exe", "SF6_CrashReport.bat", "SF6_OVERDRIVE_Manager.exe", "README.txt", "modinfo.ini", "amd_ags_x64_real.dll",
            "SF6_CostumeLoader.log", "SF6_CostumeLoader.log.1", "SF6_StageSlots.log", "SF6_OVERDRIVE_Manager.exe.old",
            "SF6_SlotsClean.exe.old-1.73.4", "amd_ags_x64.dll.old-1.73.4", "re_chunk_000.pak.patch_003.pak.tmp"]
STATE = ["reframework/data/SF6_Costumes_Data/registry.json", "reframework/data/SF6_Costumes_Data/outfits.json",
         "reframework/data/SF6_Costumes_Data/build_cache.bin", "reframework/data/SF6_StageSlots_Data/registry.json"]
PLAYER = ["reframework/data/SF6_Costumes_Data", "reframework/data/SF6_CostumeSlots_data", "reframework/data/sf6core",
          "reframework/data/SF6_CustomTrials_data", "reframework/data/SF6_TrainingLab", "reframework/data/profile_mod.ini",
          "reframework/costume_mods", "reframework/stage_mods", "reframework/music_mods", "SF6_Manager_removed"]
MOD_DIRS = ["reframework\\costume_mods", "reframework\\costume_mods_nsfw", "reframework\\color_mods", "reframework\\stage_mods",
            "reframework\\title_mods", "reframework\\ui_mods", "reframework\\music_mods", "reframework\\sound_mods", "reframework\\vfx_mods", "SF6_Manager_removed"]
REF_ROOT = ["re2_fw_config.txt", "re2_framework_log.txt", "re2_framework_log.prev.txt", "reframework_crash.dmp",
            "reframework_accessed_files.txt"]


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        FAILS.append(what)


# ---- the loader's pak format (common/pak.hpp; the writer of costumes/tools/costume_loader_reference.py, uncompressed only) ----
def _rotl32(x, r):
    return ((x << r) | (x >> (32 - r))) & 0xFFFFFFFF


def _murmur3(data):
    c1, c2 = 0xCC9E2D51, 0x1B873593
    h1, n = 0xFFFFFFFF, len(data)
    for i in range(0, n - n % 4, 4):
        k1 = int.from_bytes(data[i:i + 4], "little")
        k1 = _rotl32((k1 * c1) & 0xFFFFFFFF, 15)
        h1 ^= (k1 * c2) & 0xFFFFFFFF
        h1 = (_rotl32(h1, 13) * 5 + 0xE6546B64) & 0xFFFFFFFF
    tail = data[n - n % 4:]
    if tail:
        k1 = int.from_bytes(tail, "little")
        k1 = _rotl32((k1 * c1) & 0xFFFFFFFF, 15)
        h1 ^= (k1 * c2) & 0xFFFFFFFF
    h1 ^= n
    h1 ^= h1 >> 16; h1 = (h1 * 0x85EBCA6B) & 0xFFFFFFFF
    h1 ^= h1 >> 13; h1 = (h1 * 0xC2B2AE35) & 0xFFFFFFFF
    return h1 ^ (h1 >> 16)


def write_pak(path, entries):
    """entries: [(game path, bytes)]: a v4 pak, every entry stored"""
    off = 16 + 48 * len(entries)
    table, blob = b"", b""
    for p, d in entries:
        table += struct.pack("<IIqqqqq", _murmur3(p.lower().encode("utf-16-le")), _murmur3(p.upper().encode("utf-16-le")), off, len(d), len(d), 0, 0)
        blob += d
        off += len(d)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(struct.pack("<IBBhII", 0x414B504B, 4, 0, 0, len(entries), 0) + table + blob)


def pak_count(path):
    with open(path, "rb") as f:
        return struct.unpack("<IBBhII", f.read(16))[4]


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode("utf-8"))


def sha(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def snapshot(root, only=None):
    """{relative path: sha256} of every file under root (only: those paths)"""
    out = {}
    for d, _, files in os.walk(root):
        for n in files:
            p = os.path.join(d, n)
            r = os.path.relpath(p, root).replace("\\", "/")
            if only is None or r in only:
                out[r] = sha(p)
    return out


def safe_rmtree(path):
    full = os.path.abspath(path)
    if not full.lower().startswith("c:\\t\\uninstall_test\\") and not full.lower().startswith("c:\\t\\"):
        sys.exit("refused to delete outside C:/t/: " + full)
    if os.path.exists(full):
        shutil.rmtree(full)


class Case:
    def __init__(self, a, name, template):
        self.a, self.name = a, name
        self.dir = os.path.join(a.work, name)
        safe_rmtree(self.dir)
        self.game = os.path.join(self.dir, "game")
        shutil.copytree(template, self.game)
        self.fluffy = os.path.join(self.dir, "fluffy")
        self.bin = os.path.join(self.dir, "bin")
        self.steam = os.path.join(self.dir, "steam.txt")   # what the Manager would have asked Steam (never Steam itself)
        self.env = dict(os.environ, SF6_OVERDRIVE_PROFILE=os.path.join(self.dir, "profile"),
                        SF6_MODSORTER_SETTINGS=os.path.join(self.dir, "settings"), SF6_MANAGER_FAKE_BIN=self.bin,
                        SF6_MANAGER_FAKE_STEAM=self.steam)
        g = self.game
        # the game's own files (stand-ins) and another mod's things: never touched
        put(os.path.join(g, "StreetFighter6.exe"), b"MZ stand-in")
        put(os.path.join(g, "re_chunk_000.pak"), b"base pak")
        put(os.path.join(g, "steam_api64.dll"), b"steam")
        put(os.path.join(g, "config.ini"), b"[game]")
        write_pak(os.path.join(g, "re_chunk_000.pak.patch_001.pak"), [("natives/stm/othermod/a.tex", b"foreign mod pak")])
        put(os.path.join(g, "reframework", "autorun", "OtherScript.lua"), b"-- another mod")
        put(os.path.join(g, "reframework", "plugins", "OtherPlugin.dll"), b"MZ another plugin")
        put(os.path.join(g, "reframework", "data", "OtherMod", "save.json"), b"{}")
        put(os.path.join(g, "reframework", "data", "ZenMode_config.json"), b"{\"third\":\"party\"}")
        # REFramework's own files and an empty folder of its
        for n in REF_ROOT:
            put(os.path.join(g, n), b"refw")
        os.makedirs(os.path.join(g, "reframework", "fonts"), exist_ok=True)
        # the loader's paks (stage 002, costume 003) above the foreign 001, its state, logs, temp pak
        write_pak(os.path.join(g, "re_chunk_000.pak.patch_002.pak"), [(STAGE_MARKER, b"stg"), ("natives/stm/stage/x.tex", b"s" * 64)])
        write_pak(os.path.join(g, "re_chunk_000.pak.patch_003.pak"), [(COSTUME_MARKER, b"cos"), ("natives/stm/costume/y.mesh", b"c" * 64)])
        put(os.path.join(g, "re_chunk_000.pak.patch_003.pak.tmp"), b"cut short")
        for s in STATE:
            put(os.path.join(g, s), b"{}")
        for n in ["SF6_CostumeLoader.log", "SF6_CostumeLoader.log.1", "SF6_StageSlots.log"]:
            put(os.path.join(g, n), b"log")
        # the updater's and the Manager's leftovers
        put(os.path.join(g, "reframework", "plugins", "SF6_CRSMNative.dll.old-2.2.18"), b"old copy")
        put(os.path.join(g, "SF6_SlotsClean.exe.old-1.73.4"), b"old copy")
        shutil.copyfile(os.path.join(g, "amd_ags_x64.dll"), os.path.join(g, "amd_ags_x64.dll.old-1.73.4"))
        put(os.path.join(g, "SF6_OVERDRIVE_Manager.exe.old"), b"old manager")
        put(os.path.join(g, "reframework", "autorun", "SF6_CostumeSlots.lua.old"), b"-- the suite's old script")
        put(os.path.join(g, "reframework", "data", "SF6_Update_data", "update.log"), b"update log")
        put(os.path.join(g, "reframework", "data", "SF6_Update_data", "downloads", "previous_version", "x.zip"), b"zip")
        # the player's data and mods
        put(os.path.join(g, "reframework", "costume_mods", "Ryu", "Cool.zip"), b"user mod")
        put(os.path.join(g, "reframework", "stage_mods", "Stage.zip"), b"stage mod")
        put(os.path.join(g, "reframework", "music_mods", "track.mp3"), b"music")
        put(os.path.join(g, "reframework", "data", "SF6_CostumeSlots_data", "settings.json"), b"{\"choice\":1}")
        put(os.path.join(g, "reframework", "data", "SF6_TrainingLab", "config.json"), b"{}")
        put(os.path.join(g, "reframework", "data", "profile_mod.ini"), b"[profile]")
        put(os.path.join(g, "SF6_Manager_removed", "1_1", "orig.txt"), b"x")
        put(os.path.join(g, "SF6_Manager_removed", "1_1", "Old.zip"), b"held mod")
        # Fluffy Mod Manager holding the suite as one of its mods
        put(os.path.join(g, "reframework", "data", "SF6_Costumes_Data", "fluffy_location.txt"), self.fluffy)
        put(os.path.join(self.fluffy, "Games", "SF6", "Mods", "SF6 Mod Suite", "reframework", "plugins", "SF6_CostumeSlotsNative.dll"), b"copy")
        put(os.path.join(self.fluffy, "Games", "SF6", "ArchiveList.bin"), b"ARCH\0\0\0\0re_chunk_000.pak\0")
        self.real_bytes = sha(os.path.join(g, "amd_ags_x64_real.dll"))

    def foreign(self):
        """every file of the game folder that is not the suite's, and Fluffy's folder"""
        own_prefixes = ["reframework/plugins/" + p.lower() for p in OUR_PLUGINS] + [r.lower() for r in OUR_ROOT] + \
                       ["reframework/data/sf6_", "reframework/data/sf6core/", "reframework/data/profile_mod", "reframework/costume_mods",
                        "reframework/costume_mods_nsfw", "reframework/color_mods", "reframework/stage_mods", "reframework/title_mods",
                        "reframework/ui_mods", "reframework/music_mods", "reframework/sound_mods", "reframework/vfx_mods", "sf6_manager_removed/",
                        "re_chunk_000.pak.patch_002.pak", "re_chunk_000.pak.patch_003.pak", "amd_ags_x64.dll",
                        "reframework/autorun/sf6_costumeslots.lua.old", "dinput8.dll", "reframework_license.txt"] + \
                       [r.lower() for r in REF_ROOT]
        snap = snapshot(self.game)
        mine = {k: v for k, v in snap.items() if not any(k.lower().startswith(p) for p in own_prefixes)}
        for k, v in snapshot(self.fluffy).items():
            mine["<fluffy>/" + k] = v
        return mine

    def run(self, *args, exe=None):
        cmd = [exe or self.a.exe, "--uninstall", self.game] + list(args)
        p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", timeout=300, env=self.env)
        line = (p.stdout or "").strip().splitlines()
        try:
            return p.returncode, json.loads(line[-1]) if line else {}
        except ValueError:
            return p.returncode, {"raw": p.stdout + p.stderr}

    def scan(self):
        p = subprocess.run([self.a.exe, "--uninstall-scan", self.game], capture_output=True, text=True, encoding="utf-8", timeout=120, env=self.env)
        return json.loads(p.stdout.strip().splitlines()[-1])

    def steam_lines(self):
        if not os.path.isfile(self.steam):
            return []
        with open(self.steam, encoding="utf-8") as f:
            return [l.strip() for l in f if l.strip()]

    def steam_after_run(self, out):
        """Steam asked once, after the run's last step in its log"""
        try:
            with open(out.get("log", ""), encoding="utf-8", errors="replace") as f:
                log = f.read().splitlines()
        except OSError:
            return False
        done = max((i for i, l in enumerate(log) if l.strip().startswith("done")), default=-1)
        asked = [i for i, l in enumerate(log) if "Steam's check of the game files asked" in l]
        return len(asked) == 1 and asked[0] > done >= 0

    def there(self, rel):
        return os.path.exists(os.path.join(self.game, rel))

    def in_bin(self, name):
        return os.path.isdir(self.bin) and any(n.endswith("_" + name) for n in os.listdir(self.bin))


def common_checks(c, out, before_foreign, keep_data, remove_ref):
    tag = c.name
    check(out.get("ok") is True and not out.get("errors"), "%s: ok, no error (%s)" % (tag, out.get("errors") or out.get("refused") or out.get("raw", "")))
    check(c.foreign() == before_foreign, "%s: every foreign file is the same byte for byte" % tag)
    gone = [p for p in OUR_PLUGINS if c.there("reframework/plugins/" + p)] + [r for r in OUR_ROOT if c.there(r)] + [s for s in STATE if c.there(s)]
    gone += [r for r in ["re_chunk_000.pak.patch_002.pak", "re_chunk_000.pak.patch_003.pak", "reframework/plugins/SF6_CRSMNative.dll.old-2.2.18",
                         "reframework/autorun/SF6_CostumeSlots.lua.old", "reframework/data/SF6_Update_data"] if c.there(r)]
    check(not gone, "%s: the suite's programs, paks, state, logs and leftovers are gone %s" % (tag, gone))
    ags = os.path.join(c.game, "amd_ags_x64.dll")
    check(os.path.exists(ags) and sha(ags) == c.real_bytes and out.get("ags") == "restored",
          "%s: amd_ags_x64.dll is the former amd_ags_x64_real.dll (ags %s)" % (tag, out.get("ags")))
    check(out.get("fluffy") == "SF6 Mod Suite", "%s: Fluffy's copy of the suite named (%r)" % (tag, out.get("fluffy")))
    check(out.get("other_mods") == 2, "%s: two other REFramework mods found (%r)" % (tag, out.get("other_mods")))
    data_there = [p for p in PLAYER if c.there(p)]
    if keep_data:
        check(len(data_there) == len(PLAYER), "%s: the player data are kept %s" % (tag, sorted(set(PLAYER) - set(data_there))))
        check(c.there("reframework/costume_mods/Ryu/Cool.zip") and c.there("reframework/data/SF6_CostumeSlots_data/settings.json"),
              "%s: a mod and a setting are still in place" % tag)
        check(not os.path.isdir(c.bin), "%s: nothing in the bin" % tag)
    else:
        check(not data_there, "%s: the player data left the game folder %s" % (tag, data_there))
        missing = [os.path.basename(p) for p in PLAYER if not c.in_bin(os.path.basename(p))]
        check(not missing, "%s: ... and are in the (fake) Recycle Bin %s" % (tag, missing))
    ref = [r for r in ["dinput8.dll", "REFramework_LICENSE.txt"] if c.there(r)]
    check(not ref if remove_ref else len(ref) == 2, "%s: REFramework %s %s" % (tag, "removed" if remove_ref else "kept", ref))
    full = remove_ref and not keep_data
    refroot = [r for r in REF_ROOT if c.there(r)]
    check(not refroot if full else len(refroot) == len(REF_ROOT), "%s: REFramework's own root files %s %s" % (tag, "deleted" if full else "kept", refroot))
    check(c.there("reframework/fonts") != full, "%s: the empty folder %s" % (tag, "removed" if full else "left"))
    check(c.there("reframework/autorun/OtherScript.lua") and c.there("reframework/plugins/OtherPlugin.dll"), "%s: the folders that hold something stay" % tag)
    check(out.get("ref") == ("removed" if remove_ref else "kept"), "%s: the result says REFramework %s (%r)" % (tag, "removed" if remove_ref else "kept", out.get("ref")))
    rec = out.get("recycled", [])
    nm = len([r for r in rec if r in MOD_DIRS])
    check(out.get("recycled_mods") == nm and out.get("recycled_data") == len(rec) - nm and (not rec if keep_data else nm >= 4 and len(rec) > nm),
          "%s: mod folders / data in the bin counted (%r, %r of %d)" % (tag, out.get("recycled_mods"), out.get("recycled_data"), len(rec)))
    pr = out.get("progress", {})
    check(pr.get("steady") is True and pr.get("calls", 0) >= 3 and pr.get("done") == pr.get("total") and pr.get("total", 0) > 10,
          "%s: the progress went from 0 to its total, never back (%s)" % (tag, pr))
    log = out.get("log", "")
    check(bool(log) and os.path.isfile(log) and not os.path.abspath(log).lower().startswith(os.path.abspath(c.game).lower()),
          "%s: the steps are logged outside the game folder (%s)" % (tag, log))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--aio", required=True)
    ap.add_argument("--work", default=r"C:\t\uninstall_test")
    a = ap.parse_args()
    a.work = os.path.abspath(a.work)
    a.exe = os.path.abspath(a.exe)
    if not a.work.lower().startswith("c:\\t\\"):
        sys.exit("--work must be under C:/t/")
    os.makedirs(a.work, exist_ok=True)
    template = os.path.join(a.work, "_aio")
    safe_rmtree(template)
    with zipfile.ZipFile(a.aio) as z:
        z.extractall(template)

    print("[1] keep the data, keep REFramework")
    c = Case(a, "keep_keepref", template)
    s = c.scan()
    check(s.get("any") and s.get("proxy_ours") and s.get("ags_real") and s.get("dinput8") and s.get("our_paks") == 2 and not s.get("hollow_at_risk"),
          "scan: suite found, the proxy ours, the game's own beside it, REFramework, two paks of ours (%s)" % s)
    check(len(s.get("other_mods", [])) == 2 and s.get("fluffy") == "SF6 Mod Suite", "scan: other mods and Fluffy's copy (%s)" % s)
    check(s.get("others") is True and s.get("foreign_paks") == 1, "scan: other mods there: Steam's check starts Off (%s)" % s)
    mods = [m for m in MOD_DIRS if c.there(m.replace("\\", "/"))]
    check(s.get("suite") is True and s.get("data") is True and s.get("ref_backup") is False and s.get("mods") == mods and len(mods) >= 4,
          "scan: the page's rows: the suite, the mod folders there, the data (%s)" % s)
    before = c.foreign()
    rc, out = c.run("--suite", "--keep-reframework")
    common_checks(c, out, before, True, False)
    check(out.get("steam") == "none" and not c.steam_lines(), "keep_keepref: not ticked: Steam is not asked")
    s = c.scan()
    check(s.get("any") is True and s.get("suite") is False and s.get("data") is True and s.get("mods") == mods,
          "keep_keepref: the suite's row says not installed, the mods and the data still show (%s)" % s)
    rc2, out2 = c.run("--suite", "--keep-reframework")
    check(out2.get("ok") is True and not out2.get("removed") and c.foreign() == before, "keep_keepref: a second run changes nothing (%s)" % out2.get("removed"))

    print("[2] delete the data, remove REFramework (everything)")
    c = Case(a, "delete_removeref", template)
    before = c.foreign()
    rc, out = c.run("--everything", "--remove-reframework", "--verify-steam")
    common_checks(c, out, before, False, True)
    check(not c.scan().get("any"), "delete_removeref: nothing of the suite is found any more")
    check(out.get("steam") == "opened" and c.steam_lines() == [STEAM_URL] and c.steam_after_run(out),
          "delete_removeref: ticked: Steam's check asked once, after the run (%s, %s)" % (out.get("steam"), c.steam_lines()))

    print("[3] delete the data, keep REFramework")
    c = Case(a, "delete_keepref", template)
    before = c.foreign()
    rc, out = c.run("--everything", "--keep-reframework")
    common_checks(c, out, before, False, False)

    print("[4] keep the data, remove REFramework")
    c = Case(a, "keep_removeref", template)
    before = c.foreign()
    rc, out = c.run("--suite", "--remove-reframework")
    common_checks(c, out, before, True, True)

    print("[5] nothing foreign: everything gone, reframework\\ too")
    c = Case(a, "alone", template)
    for r in ["reframework/autorun/OtherScript.lua", "reframework/plugins/OtherPlugin.dll", "reframework/data/OtherMod/save.json",
              "reframework/data/ZenMode_config.json"]:
        os.remove(os.path.join(c.game, r))
    os.rmdir(os.path.join(c.game, "reframework", "data", "OtherMod"))
    rc, out = c.run("--everything", "--remove-reframework")
    check(out.get("ok") is True and not c.there("reframework"), "alone: reframework\\ removed (%s)" % out.get("errors"))
    left = sorted(os.listdir(c.game))
    want = sorted(["StreetFighter6.exe", "re_chunk_000.pak", "re_chunk_000.pak.patch_001.pak", "steam_api64.dll", "config.ini", "amd_ags_x64.dll"])
    check(left == want, "alone: only the game's files are left %s" % left)

    print("[6] a pak of another mod above ours: ours become marker-only paks")
    c = Case(a, "foreign_above", template)
    write_pak(os.path.join(c.game, "re_chunk_000.pak.patch_004.pak"), [("natives/stm/othermod/b.tex", b"above")])
    write_pak(os.path.join(c.game, "re_chunk_000.pak.patch_005.pak"), [(COSTUME_MARKER, b"cos"), ("natives/stm/c/z.mesh", b"z" * 32)])
    b4 = sha(os.path.join(c.game, "re_chunk_000.pak.patch_004.pak"))
    rc, out = c.run("--suite", "--keep-reframework")
    p2, p3 = os.path.join(c.game, "re_chunk_000.pak.patch_002.pak"), os.path.join(c.game, "re_chunk_000.pak.patch_003.pak")
    check(out.get("ok") is True and os.path.isfile(p2) and os.path.isfile(p3) and pak_count(p2) == 1 and pak_count(p3) == 1,
          "foreign_above: 002 and 003 are marker-only paks (%s)" % out.get("errors"))
    check(sha(os.path.join(c.game, "re_chunk_000.pak.patch_004.pak")) == b4 and not c.there("re_chunk_000.pak.patch_005.pak"),
          "foreign_above: the foreign 004 is untouched, our 005 above it deleted")
    rc, out = c.run("--suite", "--keep-reframework")
    check(out.get("ok") is True and pak_count(p2) == 1 and pak_count(p3) == 1, "foreign_above: a second run keeps the marker-only paks")

    print("[7] the proxy without the game's own library")
    c = Case(a, "no_real", template)
    os.remove(os.path.join(c.game, "amd_ags_x64_real.dll"))
    rc, out = c.run("--suite", "--keep-reframework", "--verify-steam")
    check(out.get("ok") is True and out.get("ags") == "deleted" and not c.there("amd_ags_x64.dll"),
          "no_real: the proxy deleted (ags %s)" % out.get("ags"))
    check(out.get("steam") == "opened" and c.steam_lines() == [STEAM_URL], "no_real: Steam's check asked: it puts the game's file back")

    print("[8] another program's amd_ags_x64.dll: never touched")
    c = Case(a, "foreign_ags", template)
    shutil.copyfile(os.path.join(c.game, "dinput8.dll"), os.path.join(c.game, "amd_ags_x64.dll"))
    os.remove(os.path.join(c.game, "amd_ags_x64.dll.old-1.73.4"))
    fa, fr = sha(os.path.join(c.game, "amd_ags_x64.dll")), sha(os.path.join(c.game, "amd_ags_x64_real.dll"))
    rc, out = c.run("--suite", "--keep-reframework")
    check(out.get("ags") == "foreign" and sha(os.path.join(c.game, "amd_ags_x64.dll")) == fa and sha(os.path.join(c.game, "amd_ags_x64_real.dll")) == fr,
          "foreign_ags: amd_ags_x64.dll and amd_ags_x64_real.dll untouched (ags %s)" % out.get("ags"))
    check(not c.there("reframework/plugins/sf6core_native.dll"), "foreign_ags: the rest is uninstalled")

    print("[9] a file in use stays; a second run finishes")
    c = Case(a, "in_use", template)
    held = open(os.path.join(c.game, "reframework", "plugins", "SF6_TrainingLab.dll"), "rb")   # no FILE_SHARE_DELETE: it cannot be deleted
    held2 = open(os.path.join(c.game, "reframework", "data", "SF6_Update_data", "update.log"), "rb")
    rc, out = c.run("--suite", "--keep-reframework", "--verify-steam")
    check(out.get("steam") == "opened" and c.steam_lines() == [STEAM_URL], "in_use: partly done: Steam's check still asked once")
    check(rc == 1 and out.get("ok") is False and any("SF6_TrainingLab.dll" in x for x in out.get("in_use", []))
          and any("update.log" in x for x in out.get("in_use", [])), "in_use: the run says which files stayed %s" % out.get("in_use"))
    check(not c.there("reframework/plugins/sf6core_native.dll") and sha(os.path.join(c.game, "amd_ags_x64.dll")) == c.real_bytes,
          "in_use: everything else went")
    held.close()
    held2.close()
    rc, out = c.run("--suite", "--keep-reframework")
    check(out.get("ok") is True and not c.there("reframework/plugins/SF6_TrainingLab.dll") and not c.there("reframework/data/SF6_Update_data"),
          "in_use: the second run removes them (%s)" % out.get("errors"))

    print("[10] archives only in the costume pak: refused until --uninstall-hollow-ok")
    c = Case(a, "hollow", template)
    data = os.path.join(c.game, "reframework", "data", "SF6_Costumes_Data")
    put(os.path.join(data, "hollow_archives.txt"), "costume_mods/Ryu/Gone.zip|123|abc\n")
    snap = snapshot(c.game)
    s = c.scan()
    check(s.get("hollow_at_risk") and s.get("hollow") == ["costume_mods/Ryu/Gone.zip"], "hollow: the scan finds it at risk (%s)" % s.get("hollow"))
    rc, out = c.run("--suite", "--keep-reframework", "--verify-steam")
    check(out.get("refused") == "hollow archives" and snapshot(c.game) == snap, "hollow: refused, nothing changed (%s)" % out.get("refused"))
    check(out.get("steam") == "none" and not c.steam_lines(), "hollow: refused: Steam is not asked")
    rc, out = c.run("--suite", "--keep-reframework", "--uninstall-hollow-ok")
    check(out.get("ok") is True and out.get("hollow") == 1 and not c.there("re_chunk_000.pak.patch_003.pak"), "hollow: done with the player's word")
    check(not c.scan().get("hollow_at_risk"), "hollow: no longer at risk once the costume pak is gone")

    print("[11] refusals: the game running, no game folder, the choices missing")
    c = Case(a, "refusals", template)
    snap = snapshot(c.game)
    rc, out = c.run("--everything", "--remove-reframework", "--running", "1", "--verify-steam")
    check(out.get("refused") == "game running" and snapshot(c.game) == snap, "refusals: the game running changes nothing")
    check(out.get("steam") == "none" and not c.steam_lines(), "refusals: the game running: Steam is not asked")
    p = subprocess.run([a.exe, "--uninstall", os.path.join(c.dir, "fluffy"), "--suite", "--keep-reframework"], capture_output=True, text=True, env=c.env)
    check('"refused":"not a game folder"' in p.stdout, "refusals: not a game folder")
    p = subprocess.run([a.exe, "--uninstall", c.game, "--suite"], capture_output=True, text=True, env=c.env)
    check(p.returncode == 2 and "needs" in p.stdout and snapshot(c.game) == snap, "refusals: the suite needs the REFramework choice")
    p = subprocess.run([a.exe, "--uninstall", c.game, "--keep-reframework"], capture_output=True, text=True, env=c.env)
    check(p.returncode == 2 and "needs --suite" in p.stdout and snapshot(c.game) == snap, "refusals: a row is required")
    env = {k: v for k, v in c.env.items() if k != "SF6_OVERDRIVE_PROFILE"}
    p = subprocess.run([a.exe, "--uninstall", c.game, "--manager"], capture_output=True, text=True, env=env)
    check(p.returncode == 2 and "SF6_OVERDRIVE_PROFILE" in p.stdout, "refusals: --manager only with a test profile")
    p = subprocess.run([a.exe, "--uninstall", c.game, "--keep-data"], capture_output=True, text=True, env=c.env)
    check(p.returncode == 2 and "needs" in p.stdout and snapshot(c.game) == snap, "refusals: --keep-data still reads as --suite")
    p = subprocess.run([a.exe, "--uninstall", "--suite", "--keep-reframework"], capture_output=True, text=True, env=c.env)
    check(p.returncode == 2 and "needs the game folder" in p.stdout, "refusals: the folder is required")

    print("[12] the running Manager inside the game folder: deleted once it has exited")
    c = Case(a, "self", template)
    me = os.path.join(c.game, "SF6_OVERDRIVE_Manager.exe")
    shutil.copyfile(a.exe, me)
    rc, out = c.run("--suite", "--keep-reframework", exe=me)
    check(out.get("manager_deferred") is True, "self: its deletion waits for its exit (%s)" % out.get("errors"))
    for _ in range(60):
        if not os.path.exists(me):
            break
        time.sleep(0.5)
    check(not os.path.exists(me), "self: the exe is gone after its exit")

    print("[13] the scan's \"others\" (Steam's check starts Off with other mods), kind by kind")
    c = Case(a, "others", template)
    g = c.game
    for r in ["reframework/autorun/OtherScript.lua", "reframework/plugins/OtherPlugin.dll", "re_chunk_000.pak.patch_001.pak",
              "reframework/data/SF6_Costumes_Data/fluffy_location.txt"]:
        os.remove(os.path.join(g, r))
    s = c.scan()
    check(s.get("others") is False and s.get("foreign_paks") == 0 and s.get("fluffy_backups") == 0 and not s.get("other_mods") and not s.get("fluffy"),
          "others: only the suite: Steam's check starts On (%s)" % s)
    def others_with(rel, data, what):
        p = os.path.join(g, rel)
        if rel.endswith(".pak"):
            write_pak(p, data)
        else:
            put(p, data)
        s = c.scan()
        check(s.get("others") is True, "others: %s: Starts Off (%s)" % (what, s))
        os.remove(p)
    others_with("reframework/autorun/Another.lua", b"--", "a Lua script of another mod")
    others_with("reframework/plugins/Another.dll", b"MZ", "a plugin of another mod")
    others_with("re_chunk_000.pak.patch_004.pak", [("natives/stm/other/c.tex", b"x")], "a pak that is not ours")
    others_with("CrashReport_FMMBACKUP.exe", b"MZ", "a Fluffy backup at the game's root")
    others_with("reframework/data/SF6_Costumes_Data/fluffy_location.txt", c.fluffy, "the suite in Fluffy Mod Manager")
    check(c.scan().get("others") is False, "others: all taken away: On again")
    rc, out = c.run("--suite", "--keep-reframework")
    check(out.get("ok") is True and out.get("steam") == "none" and not c.steam_lines(), "others: not ticked: Steam is not asked")

    print("[14] the mods alone: the suite stays, its paks and the data too")
    c = Case(a, "mods_only", template)
    before = c.foreign()
    keep = {r: sha(os.path.join(c.game, r)) for r in ["re_chunk_000.pak.patch_002.pak", "re_chunk_000.pak.patch_003.pak", "amd_ags_x64.dll",
                                                     "amd_ags_x64_real.dll", "dinput8.dll", "reframework/plugins/sf6core_native.dll"]}
    mods = [m for m in MOD_DIRS if c.there(m.replace("\\", "/"))]
    rc, out = c.run("--mods", "--verify-steam")
    check(out.get("ok") is True and out.get("recycled_mods") == len(mods) and out.get("recycled") == mods and out.get("recycled_data") == 0
          and not out.get("removed"), "mods_only: the %d mod folders in the bin, nothing deleted (%s)" % (len(mods), out.get("errors") or out.get("recycled")))
    check(all(not c.there(m.replace("\\", "/")) for m in mods) and all(c.in_bin(m.split("\\")[-1]) for m in mods), "mods_only: the mod folders are in the bin")
    check(all(os.path.isfile(os.path.join(c.game, r)) and sha(os.path.join(c.game, r)) == h for r, h in keep.items()),
          "mods_only: the suite's paks, proxy, plugins and REFramework are the same")
    check(c.there("reframework/data/SF6_CostumeSlots_data/settings.json") and c.there("reframework/data/profile_mod.ini"), "mods_only: the data stay")
    check(c.foreign() == before, "mods_only: every foreign file is the same byte for byte")
    check(out.get("ref") == "none" and out.get("ags") == "none" and out.get("steam") == "none" and not c.steam_lines(),
          "mods_only: REFramework and amd_ags not looked at, Steam not asked without the suite (%s %s %s)" % (out.get("ref"), out.get("ags"), out.get("steam")))
    pr = out.get("progress", {})
    check(pr.get("steady") is True and pr.get("total") == len(mods) and pr.get("done") == len(mods), "mods_only: the progress counts the folders (%s)" % pr)
    s = c.scan()
    check(s.get("suite") is True and not s.get("mods") and s.get("data") is True, "mods_only: the scan: the suite and the data, no mods (%s)" % s)

    print("[15] the player's own REFramework, kept aside by the install, put back")
    c = Case(a, "ref_backup", template)
    theirs = os.path.join(c.game, "dinput8.dll.before_overdrive")
    put(theirs, b"MZ the player's own REFramework")
    h = sha(theirs)
    check(c.scan().get("ref_backup") is True, "ref_backup: the scan sees it")
    rc, out = c.run("--suite", "--remove-reframework")
    check(out.get("ok") is True and out.get("ref") == "restored" and sha(os.path.join(c.game, "dinput8.dll")) == h and not os.path.exists(theirs),
          "ref_backup: dinput8.dll is the player's again, the copy gone (%s, %s)" % (out.get("ref"), out.get("errors")))
    check(c.there("REFramework_LICENSE.txt") and all(c.there(r) for r in REF_ROOT), "ref_backup: REFramework's other files stay")
    c = Case(a, "ref_backup_all", template)
    theirs = os.path.join(c.game, "dinput8.dll.before_overdrive")
    put(theirs, b"MZ the player's own REFramework")
    h = sha(theirs)
    rc, out = c.run("--everything", "--remove-reframework")
    check(out.get("ok") is True and out.get("ref") == "restored" and sha(os.path.join(c.game, "dinput8.dll")) == h,
          "ref_backup_all: everything: the player's put back (%s)" % out.get("ref"))
    check(all(c.there(r) for r in REF_ROOT) and c.there("reframework/fonts"), "ref_backup_all: REFramework stays: its root files and folders too")
    c = Case(a, "ref_backup_keep", template)
    theirs = os.path.join(c.game, "dinput8.dll.before_overdrive")
    put(theirs, b"MZ the player's own REFramework")
    ours = sha(os.path.join(c.game, "dinput8.dll"))
    rc, out = c.run("--suite", "--keep-reframework")
    check(out.get("ok") is True and out.get("ref") == "kept" and sha(os.path.join(c.game, "dinput8.dll")) == ours and os.path.exists(theirs),
          "ref_backup_keep: Keep leaves both (%s)" % out.get("ref"))

    print("[16] the Manager off this PC (the test profile only)")
    c = Case(a, "manager", template)
    prof = os.path.join(c.dir, "profile")
    inst = os.path.join(prof, "LocalAppData", "Programs", "SF6 OVERDRIVE Manager", "SF6_OVERDRIVE_Manager.exe")
    links = [os.path.join(prof, d, "SF6 OVERDRIVE MANAGER.lnk") for d in ["Desktop", os.path.join("StartMenu", "Programs"), "Startup"]]
    for f in [inst] + links:
        put(f, b"stand-in")
    snap = snapshot(c.game)
    rc, out = c.run("--manager")
    check(rc == 0 and out.get("manager") == "removed" and not os.path.exists(os.path.dirname(inst)) and not any(os.path.exists(l) for l in links),
          "manager: alone: its copy and shortcuts removed (%s)" % out)
    check(snapshot(c.game) == snap, "manager: alone: the game folder untouched")
    for f in [inst] + links:
        put(f, b"stand-in")
    rc, out = c.run("--suite", "--keep-reframework", "--manager")
    check(out.get("ok") is True and out.get("manager") == "removed" and not os.path.exists(inst) and not c.there("reframework/plugins/sf6core_native.dll"),
          "manager: with the suite: both done, the Manager last (%s)" % out.get("manager"))

    print("[17] another program's proxy behind ours (amd_ags_x64_chain.dll): it takes amd_ags_x64.dll back, AMD's library stays")
    def ags_case(name, chain=True, real=True):
        c = Case(a, name, template)
        g = c.game
        if chain:   # another program's proxy: a DLL that is neither the loader's nor AMD's
            shutil.copyfile(os.path.join(g, "dinput8.dll"), os.path.join(g, "amd_ags_x64_chain.dll"))
        if real == "other":
            shutil.copyfile(os.path.join(g, "reframework", "plugins", "sf6core_native.dll"), os.path.join(g, "amd_ags_x64_real.dll"))
        elif not real:
            os.remove(os.path.join(g, "amd_ags_x64_real.dll"))
        return c, (sha(os.path.join(g, "amd_ags_x64_chain.dll")) if chain else None)
    def logged(out, text):
        try:
            with open(out.get("log", ""), encoding="utf-8", errors="replace") as f:
                return text in f.read()
        except OSError:
            return False
    c, _ = ags_case("chain_others", chain=False)
    g = c.game
    for r in ["reframework/autorun/OtherScript.lua", "reframework/plugins/OtherPlugin.dll", "re_chunk_000.pak.patch_001.pak",
              "reframework/data/SF6_Costumes_Data/fluffy_location.txt"]:
        os.remove(os.path.join(g, r))
    check(c.scan().get("others") is False, "chain_others: only the suite: Steam's check starts On")
    shutil.copyfile(os.path.join(g, "dinput8.dll"), os.path.join(g, "amd_ags_x64_chain.dll"))
    check(c.scan().get("others") is True, "chain_others: a chain file is another mod: Steam's check starts Off")
    os.remove(os.path.join(g, "amd_ags_x64_chain.dll"))
    shutil.copyfile(os.path.join(g, "dinput8.dll"), os.path.join(g, "amd_ags_x64.dll"))
    check(c.scan().get("others") is True, "chain_others: another program's amd_ags_x64.dll too")

    c, fc = ags_case("chain")
    rc, out = c.run("--suite", "--keep-reframework")
    ags, real = os.path.join(c.game, "amd_ags_x64.dll"), os.path.join(c.game, "amd_ags_x64_real.dll")
    check(out.get("ok") is True and out.get("ags") == "chained" and sha(ags) == fc and not c.there("amd_ags_x64_chain.dll"),
          "chain: amd_ags_x64.dll holds the former chain file's bytes, no chain file left (ags %s, %s)" % (out.get("ags"), out.get("errors")))
    check(c.there("amd_ags_x64_real.dll") and sha(real) == c.real_bytes and "amd_ags_x64_real.dll" in out.get("kept", []),
          "chain: amd_ags_x64_real.dll (AMD's) kept: the chain file forwards to it")
    check(not c.there("amd_ags_x64.dll.uninstall-old") and not c.there("reframework/plugins/sf6core_native.dll")
          and logged(out, "put back amd_ags_x64_chain.dll -> amd_ags_x64.dll"), "chain: the loader's proxy deleted, the rest uninstalled, logged")
    pr = out.get("progress", {})
    check(pr.get("steady") is True and pr.get("done") == pr.get("total") and pr.get("total", 0) > 10, "chain: the progress counted (%s)" % pr)
    s = c.scan()
    check(s.get("suite") is False and s.get("proxy_ours") is False, "chain: the scan says the suite is gone (AMD's library kept is not the suite) (%s)" % s)
    rc, out = c.run("--suite", "--keep-reframework")
    check(out.get("ok") is True and out.get("ags") == "foreign" and sha(ags) == fc and sha(real) == c.real_bytes,
          "chain: a second run leaves another program's amd_ags_x64.dll and AMD's library (ags %s)" % out.get("ags"))

    for name, real_kind in [("chain_no_real", False), ("chain_other_real", "other")]:
        c, fc = ags_case(name, real=real_kind)
        real = os.path.join(c.game, "amd_ags_x64_real.dll")
        fr = sha(real) if real_kind else None
        rc, out = c.run("--suite", "--keep-reframework", "--verify-steam")
        check(out.get("ok") is True and out.get("ags") == "deleted" and not c.there("amd_ags_x64.dll") and not c.there("amd_ags_x64.dll.uninstall-old"),
              "%s: without AMD's library the proxy alone is deleted (Steam's check puts the game's back) (ags %s, %s)" % (name, out.get("ags"), out.get("errors")))
        check(sha(os.path.join(c.game, "amd_ags_x64_chain.dll")) == fc and "amd_ags_x64_chain.dll" in out.get("kept", []),
              "%s: the chain file stays as it is (in the slot it would stop the game)" % name)
        check((sha(real) == fr) if real_kind else not c.there("amd_ags_x64_real.dll"), "%s: amd_ags_x64_real.dll as it was" % name)
        check(out.get("steam") == "opened" and c.steam_lines() == [STEAM_URL], "%s: Steam's check asked" % name)

    c, fc = ags_case("chain_in_use")
    ags = os.path.join(c.game, "amd_ags_x64.dll")
    ours = sha(ags)
    held = open(os.path.join(c.game, "amd_ags_x64_chain.dll"), "rb")   # no FILE_SHARE_DELETE: it cannot be renamed
    rc, out = c.run("--suite", "--keep-reframework")
    held.close()
    check(out.get("ok") is False and out.get("ags") == "failed" and sha(ags) == ours and sha(os.path.join(c.game, "amd_ags_x64_chain.dll")) == fc
          and sha(os.path.join(c.game, "amd_ags_x64_real.dll")) == c.real_bytes and not c.there("amd_ags_x64.dll.uninstall-old"),
          "chain_in_use: the chain file held: the loader's proxy put back in place, nothing lost (ags %s)" % out.get("ags"))
    rc, out = c.run("--suite", "--keep-reframework")
    check(out.get("ok") is True and out.get("ags") == "chained" and sha(ags) == fc and not c.there("amd_ags_x64_chain.dll"),
          "chain_in_use: a second run finishes (ags %s, %s)" % (out.get("ags"), out.get("errors")))

    c, _ = ags_case("no_chain", chain=False)
    rc, out = c.run("--suite", "--keep-reframework")
    check(out.get("ok") is True and out.get("ags") == "restored" and sha(os.path.join(c.game, "amd_ags_x64.dll")) == c.real_bytes
          and not c.there("amd_ags_x64_real.dll") and not c.there("amd_ags_x64_chain.dll"),
          "no_chain: AMD's library put back as before, no chain file made (ags %s)" % out.get("ags"))

    if FAILS:
        print("\n%d FAIL(S):" % len(FAILS))
        for f in FAILS:
            print("  " + f)
        sys.exit(1)
    print("\nALL PASSED")


if __name__ == "__main__":
    main()
