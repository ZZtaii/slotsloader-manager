"""Sign a release folder's manifest.json: manifest.json.sig beside it, the detached Ed25519 signature of its exact bytes that the
players' updater (updater 11 on: the Native Core, the Slots Loader's plugin) and SF6 OVERDRIVE MANAGER check before reading it
(updater/src/update_sign.hpp). make_bundle.py calls it right after it writes manifest.json, so every release folder gets both.

  1. The programs of the folder (its .dll / .exe, and those inside its zips): none may hold a TEST public key
     (updater/tests/test_keys.hpp: a test build's updater, which would trust anyone holding the test keys): the script stops. A
     program that carries the updater (its User-Agent) without both release public keys (updater/src/manifest_keys.hpp) is said:
     its updater does not check signatures (built before updater 11), and the players who have only it stay on the unchecked path.
  2. build\\sf6sign.exe sign <the active private key> manifest.json  -> manifest.json.sig (written again when there is one)
  3. build\\sf6sign.exe verify manifest.json manifest.json.sig      against the release keys compiled into the tool: anything but
     "valid" stops the script (no release without a valid signature: a manifest without one offers nothing to signed clients).

The private key: %USERPROFILE%\\.sf6_admin\\manifest_key_active.priv (SF6_MANIFEST_KEY=<file>, or --key, for another one: the standby
key once the active one is lost). It is read by sf6sign.exe only, never by this script, never copied.
The tool: build\\sf6sign.exe ("build.bat sign"); refused when older than the signature's sources (a stale tool would check
against old keys).

Usage: python sign_manifest.py --release "<folder>" [--key "<private file>"]
"""
import argparse, io, os, re, subprocess, sys, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
TOOL = os.path.join(REPO, "build", "sf6sign.exe")
TOOL_SOURCES = ("tools/sign/sf6sign.cpp", "updater/src/update_sign.cpp", "updater/src/update_sign.hpp", "updater/src/manifest_keys.hpp",
                "common/third_party/monocypher/monocypher.c", "common/third_party/monocypher/monocypher-ed25519.c")
RELEASE_KEYS = os.path.join(REPO, "updater", "src", "manifest_keys.hpp")
TEST_KEYS = os.path.join(REPO, "updater", "tests", "test_keys.hpp")
DEFAULT_KEY = os.path.join(os.path.expanduser("~"), ".sf6_admin", "manifest_key_active.priv")
UPDATER_MARK = "SF6ModSuite-Updater/".encode("utf-16-le")      # update_net.cpp's User-Agent: a program that carries the updater


def keys_of(header):
    """{name: 32 bytes} of a keys header's { "name", { 0x.., ... } } entries"""
    out = {}
    for name, body in re.findall(r'\{\s*"(\w+)",\s*\{([^}]*)\}', open(header, encoding="utf-8").read()):
        b = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", body))
        if len(b) == 32:
            out[name] = b
    return out


def programs(release):
    """(label, bytes) of every .dll / .exe of the folder, loose or inside its zips"""
    for n in sorted(os.listdir(release)):
        p = os.path.join(release, n)
        low = n.lower()
        if low.endswith((".dll", ".exe")):
            yield n, open(p, "rb").read()
        elif low.endswith(".zip"):
            with zipfile.ZipFile(p) as z:
                for e in z.infolist():
                    if e.filename.lower().endswith((".dll", ".exe")):
                        yield "%s!%s" % (n, e.filename), z.read(e)


def scan(release):
    """Stops on a program holding a test key; returns the programs whose updater does not hold the release keys"""
    rel, test = keys_of(RELEASE_KEYS), keys_of(TEST_KEYS)
    if sorted(rel) != ["active", "standby"] or len(set(rel.values())) != 2:
        sys.exit("sign_manifest: %s does not hold the two release keys" % RELEASE_KEYS)
    if len(test) < 3:
        sys.exit("sign_manifest: %s: the test keys not found" % TEST_KEYS)
    unchecked = []
    for label, data in programs(release):
        for name, k in test.items():
            if k in data:
                sys.exit("sign_manifest: %s holds the TEST key %s: a test build, never released" % (label, name))
        if UPDATER_MARK in data and not all(k in data for k in rel.values()):
            unchecked.append(label)
    return unchecked


def run(cmd):
    p = subprocess.run(cmd, capture_output=True, text=True)
    return p.returncode, (p.stdout + p.stderr).strip()


def sign(release, key=None):
    manifest = os.path.join(release, "manifest.json")
    sig = manifest + ".sig"
    key = key or os.environ.get("SF6_MANIFEST_KEY") or DEFAULT_KEY
    if not os.path.isfile(manifest):
        sys.exit("sign_manifest: no manifest.json in " + release)
    if not os.path.isfile(TOOL):
        sys.exit("sign_manifest: %s is missing: run build.bat sign" % TOOL)
    for s in TOOL_SOURCES:
        if os.path.getmtime(os.path.join(REPO, *s.split("/"))) > os.path.getmtime(TOOL):
            sys.exit("sign_manifest: %s is older than %s: run build.bat sign" % (TOOL, s))
    if not os.path.isfile(key):
        sys.exit("sign_manifest: no private key at %s" % key)
    for label in scan(release):
        print("  note: %s carries an updater that does not check signatures (built before updater 11)" % label)
    rc, said = run([TOOL, "sign", key, manifest])
    print("  " + said.replace("\n", "\n  "))
    if rc != 0 or not os.path.isfile(sig):
        sys.exit("sign_manifest: signing failed")
    rc, said = run([TOOL, "verify", manifest, sig])
    print("  " + said)
    if rc != 0 or not said.startswith("valid:"):
        os.remove(sig)
        sys.exit("sign_manifest: the signature does not verify against the release keys: manifest.json.sig removed, nothing to publish")
    print("manifest.json.sig: %s (%d bytes), verified" % (sig, os.path.getsize(sig)))
    return sig


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--release", required=True)
    ap.add_argument("--key", help="the private key file (default: SF6_MANIFEST_KEY, else %s)" % DEFAULT_KEY)
    a = ap.parse_args()
    sign(a.release, a.key)


if __name__ == "__main__":
    main()
