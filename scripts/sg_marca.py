#!/usr/bin/env python3
"""Disk of the interoperability test of Spec SG, R1 (third session, arcaos3.md):
the state that an interrupted move of a file between directories leaves
(docs/specs/SG.md, 4.6).

    python3 scripts/sg_marca.py IMAGE

IMAGE is a fresh copy of the H9 template, changed in place:
  - FAT1[1] has the bit «clean» (0x8000) at 0, and FAT2[1] is as it was;
  - \\SGM1\\PAIR.TXT and \\SGM2\\PAIR.TXT reach the same cluster; the second one,
    the new entry, has DIR_CrtTimeTenth one above the first;
  - \\SGM2\\DONE.TXT is a file whose move ended: only its DIR_CrtTimeTenth is 1.
Formats: misc/fatspec.pdf, p. 18 and 23 (docs/fuentes.md).
"""
import struct
import sys
from pathlib import Path

SECTOR = 512
DATE, TIME = 0x5D9C, 0x6000   # 28 December 2026, 12:00


def entry(name, attr, cluster, size, tenth=0):
    e = bytearray(32)
    e[0:11] = name.ljust(11).encode("ascii")
    e[11] = attr
    e[13] = tenth
    struct.pack_into("<HHHI", e, 22, TIME, DATE, cluster, size)
    return bytes(e)


def main(path):
    d = bytearray(Path(path).read_bytes())
    start = struct.unpack_from("<I", d, 0x1BE + 8)[0] * SECTOR
    spc, reserved, fats, roots = struct.unpack_from("<BHBH", d, start + 13)
    fatsz = struct.unpack_from("<H", d, start + 22)[0]
    fat1 = start + reserved * SECTOR
    fat2 = fat1 + fatsz * SECTOR
    root = fat1 + fats * fatsz * SECTOR
    data = root + roots * 32
    size = spc * SECTOR

    def clus(c):
        return data + (c - 2) * size

    free = [c for c in range(2, 200) if struct.unpack_from("<H", d, fat1 + 2 * c)[0] == 0][:4]
    m1, m2, pair, done = free
    for c in free:
        for f in (fat1, fat2):
            struct.pack_into("<H", d, f + 2 * c, 0xFFFF)
        d[clus(c):clus(c) + size] = bytes(size)
    slot = next(i for i in range(roots) if d[root + 32 * i] == 0)
    for k, (name, c) in enumerate((("SGM1", m1), ("SGM2", m2))):
        d[root + 32 * (slot + k):root + 32 * (slot + k + 1)] = entry(name, 0x10, c, 0)
    text = {pair: b"SG: one file with two names\r\n", done: b"SG: a file whose move ended\r\n"}
    for c, t in text.items():
        d[clus(c):clus(c) + len(t)] = t
    name = "PAIR    TXT"
    inside = {m1: [entry(name, 0x20, pair, len(text[pair]))],
              m2: [entry(name, 0x20, pair, len(text[pair]), 1), entry("DONE    TXT", 0x20, done, len(text[done]), 1)]}
    for c, files in inside.items():
        body = entry(".", 0x10, c, 0) + entry("..", 0x10, 0, 0) + b"".join(files)
        d[clus(c):clus(c) + len(body)] = body
    mark = struct.unpack_from("<H", d, fat1 + 2)[0]
    if mark != 0xFFFF:
        sys.exit(f"sg_marca: FAT[1] is {mark:#06x}, not 0xffff: not the template")
    struct.pack_into("<H", d, fat1 + 2, mark & ~0x8000)
    Path(path).write_bytes(d)
    print(f"sg_marca: clusters {free}; FAT1[1]={mark & ~0x8000:#06x}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
