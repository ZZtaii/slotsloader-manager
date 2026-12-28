"""SF6 OVERDRIVE MANAGER: More > Hitbox Colours (hitbox_colours.hpp: the Training Lab's box colours and fill alphas in
reframework\\data\\SF6_TrainingLab\\config.json, key "box_colours"), offline, on a fake game folder. Not shipped.

  python hitbox_colours_test.py --exe <SF6_OVERDRIVE_Manager.exe> [--work C:/t/hitboxcolourstest]

Everything is written under --work (refused outside C:/t/). Checks, through --hitbox-colours (no window): a folder without the
Training Lab is read as the defaults and nothing is written there; no --game is refused; a change adds "box_colours" and keeps
every other byte of the file (CRLF lines, odd spacing, a nested "hitbox" key of another setting); a second change replaces the
value; one kind reset keeps the others; Reset All gives the file back byte for byte; a kind set to its default writes nothing;
bad arguments write nothing; a file that is no settings file is refused and left as it is; a missing config.json is created
(from the old native_boxes.json's text when that one is there, which is left alone); bad values in the file read as the
defaults; the outline thickness (--hb-line, "outline", 1 to 6 pixels): kept beside the colour, removed alone, a thickness equal to
the display's own ("line_px") is not written, the display's own "line" / "line_px" stay the first of their name in the file, bad
values refused. Then the page's pictures (--shot --page hitboxes) are written, and they change nothing in the file."""
import argparse, json, os, shutil, subprocess, sys

FAILS = []
REL = os.path.join("reframework", "data", "SF6_TrainingLab", "config.json")
OLD = os.path.join("reframework", "data", "native_boxes.json")
DLL = os.path.join("reframework", "plugins", "SF6_TrainingLab.dll")
SAMPLE = (b'{"display": 3,"enabled":true,"renderer":"gui","depth":1.2,  "line":0.006,\r\n'
          b'"note":"a \\"box_colours\\" in a string, and a brace } too",\r\n'
          b'\t"other":{"hitbox":true,"alpha":[1,2,{"rgb":"x"}]},"perfect_parry": 1,"hc_trials":10}\r\n')


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        FAILS.append(what)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--work", default=r"C:\t\hitboxcolourstest")
    a = ap.parse_args()
    work = os.path.abspath(a.work)
    if not work.lower().replace(chr(92), "/").startswith("c:/t/") or ".." in a.work:
        sys.exit("refused: --work must be under C:/t/")
    if os.path.isdir(work):
        shutil.rmtree(work)
    env = dict(os.environ, SF6_OVERDRIVE_PROFILE=os.path.join(work, "profile"), SF6_MODSORTER_SETTINGS=os.path.join(work, "settings"))
    os.makedirs(os.path.join(work, "profile"))

    def game(name, lab=True, config=SAMPLE):
        g = os.path.join(work, name)
        os.makedirs(os.path.join(g, "reframework", "plugins"))
        open(os.path.join(g, "StreetFighter6.exe"), "wb").close()
        if lab:
            open(os.path.join(g, DLL), "wb").close()
        if config is not None:
            os.makedirs(os.path.dirname(os.path.join(g, REL)))
            open(os.path.join(g, REL), "wb").write(config)
        return g

    def run(g, *args):
        cmd = [a.exe, "--hitbox-colours"] + (["--game", g] if g else []) + list(args)
        r = subprocess.run(cmd, capture_output=True, timeout=60, env=env)
        out = r.stdout.decode("utf-8", "replace").strip()
        try:
            return r.returncode, json.loads(out.splitlines()[-1])
        except Exception:
            return r.returncode, {"_text": out}

    def raw(g, rel=REL):
        p = os.path.join(g, rel)
        return open(p, "rb").read() if os.path.isfile(p) else None

    def files(g):
        return sorted(os.path.relpath(os.path.join(d, f), g) for d, _, fs in os.walk(g) for f in fs)

    # ---- no Training Lab in the folder: the defaults, nothing written ----
    g = game("game_nolab", lab=False, config=None)
    before = files(g)
    rc, j = run(g)
    check(rc == 0 and j.get("installed") is False and all(c.get("default") for c in j.get("colours", {}).values()) and len(j.get("colours", {})) == 12,
          "no Training Lab: read as the 12 defaults, installed false")
    rc, j = run(g, "--hb-set", "hitbox", "00FF00", "100")
    check(rc == 1 and j.get("save") == "not_installed" and files(g) == before, "no Training Lab: a change is refused (not_installed), no file made")
    rc, j = run(None, "--hb-set", "hitbox", "00FF00", "100")
    check(rc == 2 and "needs --game" in j.get("_text", ""), "no --game: refused (never a folder found otherwise)")

    # ---- a change keeps every other byte ----
    g = game("game")
    rc, j = run(g)
    check(rc == 0 and j.get("installed") is True and j.get("exists") is True and j.get("save") == "none"
          and all(c.get("default") for c in j["colours"].values()) and raw(g) == SAMPLE, "a read changes nothing; the other setting's nested \"hitbox\" is not taken for a colour")
    check(j["colours"]["hitbox"] == {"rgb": "FF0000", "alpha": 255, "outline": 1, "default": True} and j["colours"]["hurtbox"]["rgb"] == "398139"
          and j["colours"]["uniquebox"]["alpha"] == 10 and j.get("own_outline") == 1, "the defaults are the Training Lab's own (outline 1 pixel)")
    rc, j = run(g, "--hb-set", "hitbox", "00ff7f", "128", "--hb-set", "pushbox", "#102030", "0")
    want = b'{"box_colours": {"hitbox": {"rgb": "00FF7F", "alpha": 128}, "pushbox": {"rgb": "102030", "alpha": 0}}, ' + SAMPLE[1:]
    check(rc == 0 and j.get("save") == "ok" and raw(g) == want, "two kinds changed: \"box_colours\" added first, every other byte kept (CRLF, spacing)")
    check(j["colours"]["hitbox"] == {"rgb": "00FF7F", "alpha": 128, "outline": 1, "default": False}
          and j["colours"]["pushbox"] == {"rgb": "102030", "alpha": 0, "outline": 1, "default": False}
          and j["colours"]["hurtbox"]["default"] is True, "read back: the two kinds changed, the others at their defaults")
    try:
        json.loads(raw(g).decode("utf-8"))
        ok = True
    except Exception:
        ok = False
    check(ok, "the file is still valid JSON")
    check(files(g) == sorted([REL, DLL, "StreetFighter6.exe"]), "no temporary file left beside it")
    rc, j = run(g, "--hb-set", "throwbox", "FFFFFF", "255")
    check(rc == 0 and raw(g) == b'{"box_colours": {"hitbox": {"rgb": "00FF7F", "alpha": 128}, "pushbox": {"rgb": "102030", "alpha": 0}, '
          b'"throwbox": {"rgb": "FFFFFF", "alpha": 255}}, ' + SAMPLE[1:], "a third kind: the value replaced, the earlier kinds kept")
    rc, j = run(g, "--hb-reset", "pushbox", "--hb-reset", "throwbox")
    check(rc == 0 and raw(g) == b'{"box_colours": {"hitbox": {"rgb": "00FF7F", "alpha": 128}}, ' + SAMPLE[1:], "two kinds reset: only the changed one stays in the file")
    rc, j = run(g, "--hb-reset", "all")
    check(rc == 0 and j.get("save") == "ok" and raw(g) == SAMPLE, "Reset All: the key is gone, the file is back byte for byte")
    stamp = os.path.getmtime(os.path.join(g, REL))
    rc, j = run(g, "--hb-set", "hitbox", "FF0000", "255")
    check(rc == 0 and j.get("save") == "ok" and raw(g) == SAMPLE and os.path.getmtime(os.path.join(g, REL)) == stamp, "a kind set to its default: nothing to write, the file is not touched")

    # ---- the outline thickness ----
    rc, j = run(g, "--hb-line", "hurtbox", "3")
    check(rc == 0 and j.get("save") == "ok" and raw(g) == b'{"box_colours": {"hurtbox": {"rgb": "398139", "alpha": 64, "outline": 3}}, ' + SAMPLE[1:]
          and j["colours"]["hurtbox"] == {"rgb": "398139", "alpha": 64, "outline": 3, "default": False}, "a thickness alone: \"outline\" written after the kind's colour and alpha")
    text = raw(g).decode("utf-8")
    check(text.find('"line"') == text.find('"line":0.006') and '"line"' not in text[:text.find('"display"')],
          "the key holds no \"line\": the display's own \"line\" is still the first of its name (what the game's reader takes)")
    rc, j = run(g, "--hb-set", "hurtbox", "0000FF", "10")
    check(rc == 0 and raw(g) == b'{"box_colours": {"hurtbox": {"rgb": "0000FF", "alpha": 10, "outline": 3}}, ' + SAMPLE[1:], "the colour changed: the thickness is kept")
    rc, j = run(g, "--hb-line", "hurtbox", "6", "--hb-line", "hitbox", "2")
    check(rc == 0 and raw(g) == b'{"box_colours": {"hitbox": {"rgb": "FF0000", "alpha": 255, "outline": 2}, "hurtbox": {"rgb": "0000FF", "alpha": 10, "outline": 6}}, ' + SAMPLE[1:],
          "two thicknesses: 6 pixels, and a kind whose colour is the default")
    rc, j = run(g, "--hb-line", "hurtbox", "1")
    check(rc == 0 and raw(g) == b'{"box_colours": {"hitbox": {"rgb": "FF0000", "alpha": 255, "outline": 2}, "hurtbox": {"rgb": "0000FF", "alpha": 10}}, ' + SAMPLE[1:]
          and j["colours"]["hurtbox"]["outline"] == 1, "back to the display's own thickness (1): \"outline\" is taken out, the colour stays")
    rc, j = run(g, "--hb-reset", "hurtbox", "--hb-line", "hitbox", "1")
    check(rc == 0 and raw(g) == SAMPLE, "the last thickness back to the display's own: the key is gone, the file is back byte for byte")
    run(g, "--hb-line", "pushbox", "4")
    rc, j = run(g, "--hb-reset", "pushbox")
    check(rc == 0 and raw(g) == SAMPLE and j["colours"]["pushbox"]["outline"] == 1, "Reset takes the thickness back too")
    run(g, "--hb-line", "pushbox", "4", "--hb-line", "clash", "5")
    rc, j = run(g, "--hb-reset", "all")
    check(rc == 0 and raw(g) == SAMPLE, "Reset All takes every thickness back")
    for args, what in ((("--hb-line", "hitbox", "0"), "a thickness of 0"), (("--hb-line", "hitbox", "7"), "a thickness above 6"),
                       (("--hb-line", "hitbox", "thick"), "a thickness that is no number"), (("--hb-line", "nothing", "3"), "a thickness for an unknown kind")):
        rc, j = run(g, *args)
        check(rc == 1 and j.get("save") == "bad_argument" and raw(g) == SAMPLE, what + ": refused, nothing written")
    # the display's own thickness set by hand ("line_px"): what a kind without its own is drawn with
    own3 = b'{"renderer":"gui","line_px":3,"line":0.006}\r\n'
    g3 = game("game_px3", config=own3)
    rc, j = run(g3)
    check(rc == 0 and j.get("own_outline") == 3 and all(c["outline"] == 3 and c["default"] for c in j["colours"].values()) and raw(g3) == own3,
          "\"line_px\": 3 in the file: every kind is shown at 3 pixels, still at its default")
    rc, j = run(g3, "--hb-line", "hitbox", "3")
    check(rc == 0 and raw(g3) == own3, "a kind set to the display's own thickness: nothing written")
    rc, j = run(g3, "--hb-line", "hitbox", "1")
    check(rc == 0 and raw(g3) == b'{"box_colours": {"hitbox": {"rgb": "FF0000", "alpha": 255, "outline": 1}}, ' + own3[1:] and j["colours"]["hitbox"]["outline"] == 1
          and j["colours"]["hurtbox"]["outline"] == 3, "1 pixel there is a thickness of its own: written; the other kinds stay at 3")
    text = raw(g3).decode("utf-8")
    check(text.find('"line_px"') == text.find('"line_px":3'), "the display's own \"line_px\" is still the first of its name")
    gp = game("game_prim", config=b'{"renderer":"primitive"}')
    rc, j = run(gp)
    check(rc == 0 and j.get("own_outline") == 2, "the primitive renderer without \"line_px\": the display's own thickness is 2 pixels, as the game takes it")
    gz = game("game_px_odd", config=b'{"line_px": 40}')
    rc, j = run(gz)
    check(rc == 0 and j.get("own_outline") == 6, "a \"line_px\" past the gauge (40): shown as 6")

    # ---- bad arguments ----
    for args, what in ((("--hb-set", "nothing", "FF0000", "10"), "an unknown kind"), (("--hb-set", "hitbox", "GG0000", "10"), "a colour that is no RRGGBB"),
                       (("--hb-set", "hitbox", "FF0000", "256"), "an alpha above 255"), (("--hb-set", "hitbox", "FF0000", "-1"), "an alpha below 0"),
                       (("--hb-reset", "nothing"), "a reset of an unknown kind")):
        rc, j = run(g, *args)
        check(rc == 1 and j.get("save") == "bad_argument" and raw(g) == SAMPLE, what + ": refused, nothing written")

    # ---- a file that is no settings file ----
    junk = b"this is not a settings file\r\n"
    g = game("game_junk", config=junk)
    rc, j = run(g, "--hb-set", "hitbox", "00FF00", "100")
    check(rc == 1 and j.get("save") == "not_settings" and raw(g) == junk, "a file without an object: refused (not_settings), left as it is")

    # ---- no config.json yet ----
    g = game("game_new", config=None)
    rc, j = run(g, "--hb-set", "hurtbox", "0A0B0C", "200")
    check(rc == 0 and j.get("save") == "ok" and raw(g) == b'{"box_colours": {"hurtbox": {"rgb": "0A0B0C", "alpha": 200}}}\n', "no config.json: made with the key alone")
    rc, j = run(g, "--hb-reset", "hurtbox")
    check(rc == 0 and raw(g) is not None and b"box_colours" not in raw(g), "reset there: the key is gone")
    g = game("game_old", config=None)
    old = b'{"display": 2, "p2": true}\r\n'
    os.makedirs(os.path.join(g, "reframework", "data"))
    open(os.path.join(g, OLD), "wb").write(old)
    rc, j = run(g, "--hb-set", "clash", "ABCDEF", "64")
    check(rc == 0 and raw(g) == b'{"box_colours": {"clash": {"rgb": "ABCDEF", "alpha": 64}}, ' + old[1:] and raw(g, OLD) == old,
          "no config.json but the old native_boxes.json: its keys go into the new file with the colours (as the Training Lab would copy it), the old file is left alone")

    # ---- bad values in the file ----
    bad = (b'{"box_colours": {"hitbox": {"rgb": "12", "alpha": 300, "outline": 9}, "hurtbox": {"rgb": 5, "alpha": "x", "outline": "2"}, "pushbox": {"rgb": "0000FF"},'
           b' "throwbox": 7, "nothing": {"rgb": "FFFFFF"}, "clash": {"alpha": 12.4}, "proximity": {"outline": 4}}, "display": 1}')
    g = game("game_bad", config=bad)
    rc, j = run(g)
    c = j.get("colours", {})
    check(rc == 0 and c.get("hitbox", {}).get("default") is True and c.get("hurtbox", {}).get("default") is True and c.get("throwbox", {}).get("default") is True,
          "bad values (short colour, alpha or outline out of range, wrong types): the kind keeps its default")
    check(c.get("pushbox") == {"rgb": "0000FF", "alpha": 64, "outline": 1, "default": False} and c.get("clash") == {"rgb": "E69138", "alpha": 12, "outline": 1, "default": False}
          and c.get("proximity") == {"rgb": "5B5B5B", "alpha": 64, "outline": 4, "default": False} and raw(g) == bad,
          "a kind with one good value takes it, the others stay at their defaults; the file is not rewritten by a read")

    # ---- the page's pictures ----
    g = os.path.join(work, "game")
    run(g, "--hb-set", "hurtbox", "123456", "200", "--hb-line", "hurtbox", "4", "--hb-line", "throwbox", "6")
    kept = raw(g)
    for name, args in (("more.png", ["--page", "more", "--select", "2"]), ("list.png", ["--page", "hitboxes"]),
                       ("panel.png", ["--page", "hitboxes", "--select", "1", "--hb-row", "0"]),
                       ("thickness.png", ["--page", "hitboxes", "--select", "1", "--hb-row", "4"]),
                       ("reset_all.png", ["--page", "hitboxes", "--hb-row", "6"]),
                       ("small_ru.png", ["--page", "hitboxes", "--select", "5", "--hb-row", "3", "--size", "900x580", "--lang", "ru"]),
                       ("not_installed.png", ["--page", "hitboxes", "--game", os.path.join(work, "game_nolab")])):
        shot = os.path.join(work, name)
        cmd = [a.exe, "--shot", shot] + args + ([] if "--game" in args else ["--game", g]) + ["--running", "0"]
        subprocess.run(cmd, capture_output=True, timeout=180, env=env)
        check(os.path.isfile(shot) and os.path.getsize(shot) > 1000, "picture written: " + shot)
    check(raw(g) == kept, "the pictures changed nothing in the file")
    print("FAILED %d" % len(FAILS) if FAILS else "all passed")
    sys.exit(1 if FAILS else 0)


main()
