"""What an update in place may and may not change in a v4 pak (in_place_test.ps1).

  python pak_region.py <pak> [--upto N]
  python pak_region.py --common <old pak> <new pak>

--common: the bytes of the ranges both tables still use (below the old pak's size) are the same in both paks: what an update in place
may not change (what it leaves out is given back to the disk and reads as zeros). Prints "common=<bytes> same=True|False" and exits
0 when the same.

Prints one line: "size=<bytes> first=<first data offset> count=<entries> table=<sha256 of header + table bytes>
region=<sha256 of the bytes from the first data offset up to N (default: the end)>". The first data offset is the smallest
offset of an entry with data. An update in place never writes below the old size outside the header and the rows, so
`region` up to the old size is the same before and after it.
"""
import argparse, hashlib, struct

HDR = struct.Struct("<IBBhII")
ENT = struct.Struct("<IIqqqqq")
CHUNK = 64 << 20


def live_ranges(path):
    with open(path, "rb") as f:
        head = f.read(HDR.size)
        magic, major, minor, feat, count, fp = HDR.unpack(head)
        table = f.read(count * ENT.size)
        f.seek(0, 2)
        size = f.tell()
    rs = sorted({(e[2], e[2] + e[3]) for e in (ENT.unpack_from(table, i * ENT.size) for i in range(count)) if e[3] > 0})
    out = []
    for a, b in rs:
        if out and a <= out[-1][1]:
            out[-1][1] = max(out[-1][1], b)
        else:
            out.append([a, b])
    return out, size


def common(old, new):
    ro, so = live_ranges(old)
    rn, sn = live_ranges(new)
    i = j = 0
    both = []
    while i < len(ro) and j < len(rn):
        a, b = max(ro[i][0], rn[j][0]), min(ro[i][1], rn[j][1])
        if a < b:
            both.append((a, min(b, so)))
        if ro[i][1] < rn[j][1]:
            i += 1
        else:
            j += 1
    same, total = True, 0
    with open(old, "rb") as fo, open(new, "rb") as fn:
        for a, b in both:
            while a < b:
                k = min(CHUNK, b - a)
                fo.seek(a); fn.seek(a)
                x, y = fo.read(k), fn.read(k)
                if x != y:
                    same = False
                a += k
                total += k
    print(f"common={total} same={same}")
    raise SystemExit(0 if same else 1)


def main():
    import sys
    if len(sys.argv) == 4 and sys.argv[1] == "--common":
        common(sys.argv[2], sys.argv[3])
    ap = argparse.ArgumentParser()
    ap.add_argument("pak")
    ap.add_argument("--upto", type=int, default=-1)
    a = ap.parse_args()
    with open(a.pak, "rb") as f:
        head = f.read(HDR.size)
        magic, major, minor, feat, count, fp = HDR.unpack(head)
        table = f.read(count * ENT.size)
        f.seek(0, 2)
        size = f.tell()
        first = size
        for i in range(count):
            lo, hi, off, cs, ds, attr, ck = ENT.unpack_from(table, i * ENT.size)
            if cs > 0 and off < first:
                first = off
        upto = size if a.upto < 0 else min(a.upto, size)
        h = hashlib.sha256()
        f.seek(first)
        left = max(0, upto - first)
        while left:
            b = f.read(min(CHUNK, left))
            if not b:
                break
            h.update(b)
            left -= len(b)
    print(f"size={size} first={first} count={count} table={hashlib.sha256(head + table).hexdigest()} region={h.hexdigest()}")


if __name__ == "__main__":
    main()
