"""SF6 OVERDRIVE MANAGER's two update rows as choices (Wael 17/12: a player had them Off with no way to turn them on but a file),
offline, on a fake game folder (never the game's):

- the suite's switch is "check_for_updates" of the game folder's state.json (the game's own offer reads it too): --suite-updates
  writes it as the row's arrows do, and keeps the file's other keys;
- the Manager's own switch is "self_updates" in its settings.ini; absent (every Manager before), it follows the game folder's
  switch, so an update changes nobody's choice; the suite's switch changed first writes it down as it was;
- looked up as the window does by itself (--unasked), a switch turned off fetches nothing (state "off").

No network: a look-up that is wanted reads a manifest file that does not exist (state "failed"), never GitHub.

  python update_switch_test.py --exe <build/SF6_OVERDRIVE_Manager.exe>
"""
import argparse, json, os, shutil, subprocess, sys

WORK = r"C:\t\update_switch_test"
FAILS = []


def check(ok, what):
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        FAILS.append(what)


def fresh():
    # destructive on the literal test folder only
    assert os.path.abspath(WORK).lower().startswith("c:\\t\\update_switch_test")
    if os.path.isdir(WORK):
        shutil.rmtree(WORK)
    game = os.path.join(WORK, "game")
    os.makedirs(os.path.join(game, "reframework", "plugins"))
    os.makedirs(os.path.join(game, "reframework", "data", "SF6_Update_data"))
    os.makedirs(os.path.join(WORK, "settings"))
    # one package of the suite there (its proof file): the suite counts as installed, so the switch is the game folder's
    with open(os.path.join(game, "reframework", "plugins", "sf6core_native.dll"), "wb") as f:
        f.write(b"stand-in")
    return game


def state_path(game):
    return os.path.join(game, "reframework", "data", "SF6_Update_data", "state.json")


def put_state(game, obj):
    with open(state_path(game), "w", encoding="utf-8") as f:
        json.dump(obj, f)


def read_state(game):
    with open(state_path(game), encoding="utf-8") as f:
        return json.load(f)


def self_setting():
    p = os.path.join(WORK, "settings", "settings.ini")
    if not os.path.isfile(p):
        return None
    with open(p, encoding="utf-8-sig") as f:
        for line in f:
            k, _, v = line.strip().partition("=")
            if k == "self_updates":
                return v
    return None


def look(a, game, *extra):
    """the look-up as the window does by itself; returns (suite line, Manager line)"""
    cmd = [a.exe, "--check-updates", "--unasked", "--game", game, "--manifest", os.path.join(WORK, "none.json")] + list(extra)
    env = dict(os.environ, SF6_MODSORTER_SETTINGS=os.path.join(WORK, "settings"))
    p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", timeout=120, env=env)
    lines = [json.loads(l) for l in p.stdout.splitlines() if l.startswith("{")]
    suite = next((l for l in lines if "state" in l), {})
    me = next((l for l in lines if "sorter" in l), {})
    return suite, me


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    a = ap.parse_args()

    # 1. no state.json, no setting: both on, both looked up
    game = fresh()
    s, m = look(a, game)
    check(s.get("auto") is True and s.get("state") == "failed", "nothing written: the suite's switch on, looked up")
    check(m.get("auto") is True and m.get("sorter") == "failed", "nothing written: the Manager's switch on (follows), looked up")

    # 2. the player's case: state.json says false, no setting yet (a Manager 2.5.0 player): both Off, as before
    game = fresh()
    put_state(game, {"check_for_updates": False, "ignored_suite_version": "1.70.0", "my_note": "keep me"})
    s, m = look(a, game)
    check(s.get("auto") is False and s.get("state") == "off", "state.json false: the suite's row Off, nothing fetched")
    check(m.get("auto") is False and m.get("sorter") == "off", "state.json false, no setting: the Manager's row follows it, Off")
    check(self_setting() is None, "a look-up writes no setting: an update changes nobody's choice")

    # 3. the suite's row turned on: state.json true, its other keys kept; the Manager's row stays as it showed (Off)
    s, m = look(a, game, "--suite-updates", "on")
    st = read_state(game)
    check(st.get("check_for_updates") is True, "--suite-updates on: state.json check_for_updates true")
    check(st.get("my_note") == "keep me" and st.get("ignored_suite_version") == "1.70.0", "state.json: the player's other keys kept")
    check(s.get("auto") is True and s.get("state") == "failed", "the suite's row on: looked up")
    check(self_setting() == "0", "the Manager's switch written down as it was (0) before the suite's changed")
    check(m.get("auto") is False and m.get("sorter") == "off", "the Manager's row still Off: changing one row never changes the other")

    # 4. the Manager's row turned on: its own setting; the suite's untouched
    s, m = look(a, game, "--self-updates", "on")
    check(self_setting() == "1" and m.get("auto") is True and m.get("sorter") == "failed", "--self-updates on: the Manager's row on, looked up")
    check(read_state(game).get("check_for_updates") is True and s.get("auto") is True, "the suite's switch untouched")

    # 5. the suite's row turned off again: the Manager's stays on
    s, m = look(a, game, "--suite-updates", "off")
    check(read_state(game).get("check_for_updates") is False and s.get("state") == "off", "--suite-updates off: state.json false, Off")
    check(self_setting() == "1" and m.get("auto") is True and m.get("sorter") == "failed", "the Manager's row stays on")

    # 6. the Manager's row off, the suite's on: each its own
    s, m = look(a, game, "--self-updates", "off", "--suite-updates", "on")
    check(m.get("auto") is False and m.get("sorter") == "off", "--self-updates off: the Manager's row Off, nothing fetched for it")
    check(s.get("auto") is True and s.get("state") == "failed", "the suite's row on: looked up")

    # 7. asked (F, More > Check for updates): looked up whatever the switches say, the switches reported as they are
    cmd = [a.exe, "--check-updates", "--game", game, "--manifest", os.path.join(WORK, "none.json")]
    env = dict(os.environ, SF6_MODSORTER_SETTINGS=os.path.join(WORK, "settings"))
    p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", timeout=120, env=env)
    me = next((json.loads(l) for l in p.stdout.splitlines() if l.startswith("{") and "sorter" in l), {})
    check(me.get("sorter") == "failed" and me.get("auto") is False, "asked: the Manager looked up though its switch is Off")

    # 8. no game folder's suite (nothing installed): no switch there, nothing written in the game folder
    game = fresh()
    os.remove(os.path.join(game, "reframework", "plugins", "sf6core_native.dll"))
    s, m = look(a, game)
    check(s.get("auto") is True and not os.path.isfile(state_path(game)), "nothing installed: no switch there, no state.json written")

    if os.path.isdir(WORK):
        shutil.rmtree(WORK)
    print("ALL PASSED" if not FAILS else "%d FAILED" % len(FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
