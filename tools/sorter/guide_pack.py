#!/usr/bin/env python3
r"""Packs the player's guide for the Manager's Help section: build\guide.pack, linked into the exe as one RCDATA resource
(tools\sorter\res\manager.rc). Run by tools\sorter\build.bat; nothing of it is committed (build\ is git-ignored).

usage: python -I tools\sorter\guide_pack.py [<guide\site folder>] [<out file>] [--force]

Reads guide\site\lang\<code>.js (window.GUIDE_LANG["<code>"] = {...}: the JS wrapper is cut, the JSON kept, minified, deflated).
The pictures are NOT in the exe: the Manager downloads each one on demand from the guide's website (<base>/img/<id>.jpg, the files of
guide\site\img as they are) and keeps it only if its size and sha256 match what this pack says. So the pack holds one entry "imgs":
{"<id>": [sha256, size, width, height]} for every picture a language names with ok != false (width and height: the placeholder drawn
before the picture is there has its aspect ratio). No third-party module is needed.

Pack: "GPK1", u32 count, then per entry u16 name length, the name (UTF-8: "lang/<code>" or "imgs"), u32 offset (from the start
of the file), u32 stored size, u32 raw size (stored != raw: zlib), then the data. All little-endian. Skipped when the pack
is newer than every input and than this script."""
import glob
import hashlib
import json
import os
import re
import struct
import sys
import zlib

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    site = args[0] if args else os.path.join(REPO, "guide", "site")
    out = args[1] if len(args) > 1 else os.path.join(REPO, "build", "guide.pack")
    langs = sorted(glob.glob(os.path.join(site, "lang", "*.js")))
    if not langs:
        print("guide_pack: no lang\\*.js in %s" % site)
        return 1
    inputs = langs + [os.path.abspath(__file__)]
    ids = set()
    docs = {}
    for p in langs:
        text = open(p, encoding="utf-8").read()
        m = re.search(r'GUIDE_LANG\["([^"]+)"\]\s*=\s*', text)
        if not m:
            print("guide_pack: %s has no GUIDE_LANG assignment" % p)
            return 1
        body = text[m.end():].rstrip().rstrip(";")
        d = json.loads(body)
        docs[m.group(1)] = d
        for c in d["chapters"]:
            for pg in c["pages"]:
                for im in pg.get("img", []):
                    if im.get("ok") is not False:
                        ids.add(im["id"])
    imgs = {}
    for i in sorted(ids):
        f = os.path.join(site, "img", i + ".jpg")
        if not os.path.exists(f):
            print("guide_pack: picture %s.jpg is missing" % i)
            return 1
        imgs[i] = f
    inputs += list(imgs.values())
    if os.path.exists(out) and "--force" not in sys.argv and os.path.getmtime(out) >= max(os.path.getmtime(p) for p in inputs):
        print("guide_pack: %s is up to date" % out)
        return 0
    entries = []   # (name, stored, raw size)
    for code in sorted(docs):
        raw = json.dumps(docs[code], ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        entries.append(("lang/" + code, zlib.compress(raw, 9), len(raw)))
    info = {}
    for i, f in imgs.items():
        data = open(f, "rb").read()
        w, h = jpeg_size(data, f)
        info[i] = [hashlib.sha256(data).hexdigest(), len(data), w, h]
    raw = json.dumps(info, separators=(",", ":"), sort_keys=True).encode("utf-8")
    entries.append(("imgs", zlib.compress(raw, 9), len(raw)))
    head = 8 + sum(2 + len(n.encode("utf-8")) + 12 for n, _, _ in entries)
    off = head
    table = b""
    for n, st, rw in entries:
        nb = n.encode("utf-8")
        table += struct.pack("<H", len(nb)) + nb + struct.pack("<III", off, len(st), rw)
        off += len(st)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "wb") as fh:
        fh.write(b"GPK1" + struct.pack("<I", len(entries)) + table)
        for _, st, _ in entries:
            fh.write(st)
    print("guide_pack: %d languages (%d KB), %d pictures listed (not embedded) -> %s (%d KB)" %
          (len(docs), sum(len(st) for n, st, _ in entries if n.startswith("lang/")) // 1024, len(imgs), out, off // 1024))
    return 0


def jpeg_size(data, name):
    """Width and height of a JPEG: its first SOFn marker."""
    i = 2
    while i + 9 < len(data):
        if data[i] != 0xFF:
            i += 1
            continue
        m = data[i + 1]
        if m in (0xC0, 0xC1, 0xC2, 0xC3, 0xC5, 0xC6, 0xC7, 0xC9, 0xCA, 0xCB, 0xCD, 0xCE, 0xCF):
            return struct.unpack(">H", data[i + 7:i + 9])[0], struct.unpack(">H", data[i + 5:i + 7])[0]
        i += 2 + struct.unpack(">H", data[i + 2:i + 4])[0]
    raise SystemExit("guide_pack: %s is not a JPEG I can read" % name)


sys.exit(main())
