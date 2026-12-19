"""SF6 OVERDRIVE MANAGER: the VFX category (a fighter's effect files, natives/stm/product/vfx/character/fgm/esfNNN/), offline, on
SYNTHETIC archives (small fake files at the same paths) and a fake game folder. Not shipped.

  python vfx_mods_test.py --exe <SF6_OVERDRIVE_Manager.exe> [--work C:/t/vfxtest]

Everything is written under --work (refused outside C:/t/). Checks: --classify of a VFX zip (mixed-case folder names, then lower
case) says category vfx, its character from esfNNN and reframework\\vfx_mods\\<Character>\\<archive>; two characters in one zip:
archive at the top of vfx_mods; modinfo.ini / pictures / readme beside the effects are ignored; a zip with a colour file AND
fighter effects is colours AND a VFX entry (also_vfx: installed twice); a zip of common effects only (cmn, textures, materials...)
is a VFX mod in vfx_mods\\common; a zip with effects and one other VFX file stays VFX; --shot --install puts two VFX mods of one character side by side
(no Replace box: both archives kept as downloaded) and the Installed page lists them."""
import argparse, json, os, shutil, subprocess, sys, zipfile

FAILS = []


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        FAILS.append(what)


def make_zip(path, names):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as z:
        for n in names:
            z.writestr(n, b"fake" if not n.endswith(".png") else b"\x89PNG\r\n\x1a\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--work", default=r"C:\t\vfxtest")
    a = ap.parse_args()
    work = os.path.abspath(a.work)
    if not work.lower().replace(chr(92), "/").startswith("c:/t/") or ".." in a.work:
        sys.exit("refused: --work must be under C:/t/")
    if os.path.isdir(work):
        shutil.rmtree(work)
    dl, game = os.path.join(work, "dl"), os.path.join(work, "game")
    for d in (dl, game, os.path.join(work, "profile")):
        os.makedirs(d)
    open(os.path.join(game, "StreetFighter6.exe"), "wb").close()
    env = dict(os.environ, SF6_OVERDRIVE_PROFILE=os.path.join(work, "profile"), SF6_MODSORTER_SETTINGS=os.path.join(work, "settings"),
               SF6_MANAGER_FAKE_BIN=os.path.join(work, "bin"))
    os.makedirs(os.path.join(work, "bin"))
    base = "natives/stm/product/vfx/character/fgm/"
    mai1 = os.path.join(dl, "Mai Purple VFX.zip")
    mai2 = os.path.join(dl, "Mai Green VFX.zip")
    terry = os.path.join(dl, "Terry Red VFX.zip")
    both = os.path.join(dl, "Mai and Terry VFX.zip")
    mixed = os.path.join(dl, "Mai colours and VFX.zip")
    common = os.path.join(dl, "Hit sparks common.zip")
    other = os.path.join(dl, "Mai VFX plus one more.zip")
    make_zip(mai1, ["Mai Purple VFX/modinfo.ini", "Mai Purple VFX/preview.png", "Mai Purple VFX/readme.txt"] + ["Mai Purple VFX/" + base + "esf028/EffectEditor/efd_10_esf028_2800_%02d.efx.3474371" % i for i in range(3)])
    make_zip(mai2, [base + "esf028/effecteditor/efd_10_esf028_2800_00.efx.3474371"])
    make_zip(terry, [base + "esf027/effecteditor/efd_10_esf027_2700_00.efx.3474371", base + "esf027/effecteditor/efd_10_esf027_2700_01.efx.3474371"])
    make_zip(both, [base + "esf027/effecteditor/a.efx.1", base + "esf028/effecteditor/b.efx.1"])
    make_zip(mixed, [base + "esf028/effecteditor/a.efx.1", "natives/stm/product/vfx/character/cmn/effecteditor/c.efx.1", "natives/stm/product/vfx/resource/texture/t.tex.241101895",
                     "natives/stm/product/character/esf/esf028_001_cmd_001.user.2"])
    common_names = ["natives/stm/product/vfx/character/cmn/effecteditor/efd_10_hit_000_00.efx.3474371", "natives/stm/Product/VFX/Resource/Texture/spark.tex.241101895",
                    "natives/stm/product/vfx/resource/material/spark.mdf2.31", "natives/stm/product/vfx/resource/mesh/spark.mesh.230110883"]
    make_zip(common, common_names)
    make_zip(other, [base + "esf028/effecteditor/a.efx.1", "natives/stm/product/vfx/other/thing.efx.1"])

    def classify(p):
        out = os.path.join(work, "out.txt")   # --classify writes its JSON only to a redirected stdout
        with open(out, "w", encoding="utf-8") as f:
            subprocess.run([a.exe, "--classify", p, "--game", "none"], stdout=f, stderr=subprocess.DEVNULL, timeout=120, env=env)
        txt = open(out, encoding="utf-8").read().strip()
        return json.loads(txt.splitlines()[-1]) if txt else {}

    j = classify(mai1)
    check(j.get("category") == "vfx" and j.get("character") == "Mai", "mixed-case folders + modinfo / picture / readme: vfx, Mai")
    check(j.get("destination") == "reframework\\vfx_mods\\Mai\\Mai Purple VFX.zip", "destination vfx_mods\\Mai: %r" % j.get("destination"))
    j = classify(terry)
    check(j.get("category") == "vfx" and j.get("character") == "Terry" and j.get("fighters") == [27], "lower-case folders: vfx, Terry (esf027)")
    j = classify(both)
    check(j.get("category") == "vfx" and j.get("destination") == "reframework\\vfx_mods\\" + "Mai and Terry VFX.zip", "two characters: archive at the top of vfx_mods: %r" % j.get("destination"))
    j = classify(mixed)
    check(j.get("category") == "colours" and j.get("also_vfx") == "reframework\\vfx_mods\\Mai\\Mai colours and VFX.zip",
          "colour file + effect files: colours AND a VFX entry (%s, %s)" % (j.get("category"), j.get("also_vfx")))
    j = classify(common)
    check(j.get("category") == "vfx" and j.get("fighters") == [] and j.get("destination") == "reframework\\vfx_mods\\common\\Hit sparks common.zip",
          "common effects only (cmn, texture, material, mesh): vfx, vfx_mods\\common (%s, %r)" % (j.get("category"), j.get("destination")))
    j = classify(other)
    check(j.get("category") == "vfx" and j.get("character") == "Mai", "one other VFX file beside the effects: still VFX, Mai (%s)" % j.get("category"))

    # install two VFX mods of one character into the fake game, through the window's own install (a shot)
    shot = os.path.join(work, "add.png")
    subprocess.run([a.exe, "--shot", shot, "--items", mai1, mai2, terry, mixed, common, "--install", "--game", game], capture_output=True, timeout=180, env=env)
    for z, who in ((mai1, "Mai"), (mai2, "Mai"), (terry, "Terry")):
        p = os.path.join(game, "reframework", "vfx_mods", who, os.path.basename(z))
        check(os.path.isfile(p) and open(p, "rb").read() == open(z, "rb").read(), "installed as downloaded: vfx_mods\\%s\\%s" % (who, os.path.basename(z)))
    for rel, z in (("color_mods/Mai/Mai colours and VFX.zip", mixed), ("vfx_mods/Mai/Mai colours and VFX.zip", mixed), ("vfx_mods/common/Hit sparks common.zip", common)):
        p = os.path.join(game, "reframework", *rel.split("/"))
        check(os.path.isfile(p) and open(p, "rb").read() == open(z, "rb").read(), "installed as downloaded: " + rel)
    shot2 = os.path.join(work, "installed.png")
    subprocess.run([a.exe, "--shot", shot2, "--page", "installed", "--category", "7", "--game", game], capture_output=True, timeout=180, env=env)
    check(os.path.isfile(shot2) and os.path.getsize(shot2) > 1000, "Installed page shot written: " + shot2)
    print("FAILED %d" % len(FAILS) if FAILS else "all passed")
    sys.exit(1 if FAILS else 0)


main()
