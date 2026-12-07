"""SF6 OVERDRIVE MANAGER on this PC (this_pc.hpp), run by the exe itself with its test flags, on a test profile only
(SF6_OVERDRIVE_PROFILE=<work>/profile: the install folder, the Desktop, the Start menu and the Startup folder are under it; nothing
is written into the user's profile). No window is opened; --tray-test shows the icon near the clock for a moment. Not shipped.

  python this_pc_test.py --exe <SF6_OVERDRIVE_Manager.exe> --work <folder> [--older <an older SF6_ModSorter_<v>.zip>]

--older: the exe of an older version (a Mod Sorter 1.x zip) put in place of the installed copy, to check that a newer download
replaces it.
"""
import argparse, ctypes, hashlib, json, os, shutil, subprocess, sys, zipfile

FAILS = []


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        FAILS.append(what)


def sha(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest()


def run(a, exe, *args, env=None):
    p = subprocess.run([exe] + list(args), capture_output=True, text=True, encoding="utf-8", timeout=120, env=env or a.env)
    lines = [l for l in p.stdout.splitlines() if l.strip()]
    js = [json.loads(l) for l in lines if l.startswith("{")]
    return p.returncode, (js[-1] if js else None), lines


def link(path):
    """A shortcut's target and arguments, as Windows reads them"""
    ps = ("$s=(New-Object -ComObject WScript.Shell).CreateShortcut($env:LNK_PATH); "
          "[Console]::OutputEncoding=[Text.Encoding]::UTF8; Write-Output $s.TargetPath; Write-Output $s.Arguments")
    p = subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", ps], capture_output=True, text=True,
                       encoding="utf-8", timeout=60, env=dict(os.environ, LNK_PATH=path))
    out = p.stdout.splitlines() + ["", ""]
    return out[0].strip(), out[1].strip()


def wait_process(pid, ms):
    """Waits for a process to end (its handle signalled); True when it has"""
    k = ctypes.windll.kernel32
    h = k.OpenProcess(0x00100000, False, pid)   # SYNCHRONIZE
    if not h:
        return True   # already gone
    r = k.WaitForSingleObject(h, ms)
    k.CloseHandle(h)
    return r == 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--older", default=None)
    a = ap.parse_args()
    shutil.rmtree(a.work, ignore_errors=True)
    os.makedirs(a.work)
    profile = os.path.join(a.work, "profile")
    a.env = dict(os.environ, SF6_OVERDRIVE_PROFILE=profile, SF6_MODSORTER_SETTINGS=os.path.join(a.work, "settings"))
    built = sha(a.exe)

    print("1. refused without a test profile")
    env = {k: v for k, v in a.env.items() if k != "SF6_OVERDRIVE_PROFILE"}
    rc, js, lines = run(a, a.exe, "--pc-remove", env=env)
    check(rc == 2 and lines and lines[-1].startswith("error:"), "--pc-remove without SF6_OVERDRIVE_PROFILE: %s" % (lines[-1] if lines else ""))

    print("2. INSTALL EVERYTHING's copy: the exe, the Desktop and Start menu shortcuts, Start with Windows")
    rc, js, _ = run(a, a.exe, "--pc-install", "--startup", "on")
    inst = js["exe"]
    check(rc == 0 and js["ok"] and js["installed"] and js["desktop"] and js["menu"] and js["startup"], "installed: %s" % json.dumps(js)[:160])
    check(inst.lower().startswith(profile.lower()) and inst.endswith(r"LocalAppData\Programs\SF6 OVERDRIVE Manager\SF6_OVERDRIVE_Manager.exe"),
          "the copy under the test profile's LocalAppData\\Programs")
    check(sha(inst) == built, "the copy is the exe, byte for byte")
    t, args = link(js["desktop_lnk"])
    check(t.lower() == inst.lower() and args == "", "Desktop shortcut -> the installed copy, no arguments")
    t, args = link(js["startup_lnk"])
    check(t.lower() == inst.lower() and args == "--tray", "Startup shortcut -> the installed copy with --tray (%r)" % args)

    print("3. Start with Windows off, on")
    rc, js, _ = run(a, a.exe, "--pc-startup", "off")
    check(rc == 0 and not js["startup"] and js["desktop"], "off: the Startup shortcut gone, the others kept")
    rc, js, _ = run(a, a.exe, "--pc-startup", "on")
    check(rc == 0 and js["startup"] and link(js["startup_lnk"])[1] == "--tray", "on again, with --tray")

    print("4. another copy started: hands over to the installed one, replacing it when older")
    if a.older:
        with zipfile.ZipFile(a.older) as z:
            open(inst, "wb").write(z.read("SF6_ModSorter.exe"))
        old_v = subprocess.run([inst, "--version"], capture_output=True, text=True, timeout=60).stdout.strip()
        rc, js, _ = run(a, a.exe, "--pc-handoff")
        check(rc == 0 and js["handoff"] == "replaced" and js["answer"] == js["this"] and sha(inst) == built,
              "installed %s replaced by this %s, then started (it answers %s)" % (old_v, js["this"], js["answer"]))
    rc, js, _ = run(a, a.exe, "--pc-handoff")
    check(rc == 0 and js["handoff"] == "started" and sha(inst) == built, "the same version installed: kept, started (%s)" % js["handoff"])
    rc, js, _ = run(a, inst, "--pc-handoff")
    check(rc == 0 and js["handoff"] == "none", "the installed copy itself: no hand-over (%s)" % js["handoff"])

    print("5. one instance at a time")
    rc, js, lines = run(a, a.exe, "--instance-test", "probe")
    check(lines == ["alone"], "nothing running: %s" % lines)
    hold = subprocess.Popen([a.exe, "--instance-test", "hold"], stdout=subprocess.PIPE, text=True, encoding="utf-8", env=a.env)
    first = hold.stdout.readline().strip()   # its window is up (an event: its line), the next one may start
    check(first == "ready", "the first one holds the instance: %r" % first)
    rc, js, lines = run(a, a.exe, "--instance-test", "probe")
    check(lines == ["forwarded"], "the next one: finds it and hands its files over (%s)" % lines)
    got = hold.stdout.readline().strip()
    hold.wait(timeout=60)
    check(got == r"received: show|C:\probe\a mod.zip", "the first one got them: %r" % got)

    print("6. Remove from this PC")
    rc, js, _ = run(a, a.exe, "--pc-remove")
    check(rc == 0 and js["ok"] and not js["deferred"] and not (js["installed"] or js["desktop"] or js["menu"] or js["startup"]),
          "from another copy: everything removed at once")
    check(not os.path.exists(os.path.dirname(inst)), "the install folder gone")
    rc, js, _ = run(a, a.exe, "--pc-install", "--startup", "on")
    rc, js, _ = run(a, inst, "--pc-remove")
    check(rc == 0 and js["ok"] and js["deferred"] and js["helper_pid"] > 0 and not (js["desktop"] or js["menu"] or js["startup"]),
          "from the installed copy: shortcuts removed, the copy left to a helper (pid %s)" % js["helper_pid"])
    check(wait_process(js["helper_pid"], 60000), "the helper ended (it waits for the copy's process to end)")
    check(not os.path.exists(os.path.dirname(inst)), "then the install folder is gone")

    print("7. the icon near the clock (added, removed at once)")
    rc, js, _ = run(a, a.exe, "--tray-test")
    check(rc == 0 and js and js["tray"], "Shell_NotifyIcon add + delete")

    print("\n%s" % ("ALL PASSED" if not FAILS else "%d FAILED:\n  " % len(FAILS) + "\n  ".join(FAILS)))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
