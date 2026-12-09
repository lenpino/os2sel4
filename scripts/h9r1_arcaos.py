#!/usr/bin/env python3
"""Analysis of the image returned from ArcaOS (Spec H9, R1, points 3 to 5).

Usage: h9r1_arcaos.py BASE_IMG RETURNED_IMG OUT_DIR

Reads both images (never writes them) and prints:
  - the sectors that differ from the base, grouped in ranges and by zone;
  - sector 0 (raw, the signature and the four partition entries);
  - every non-zero sector of track 0 other than sector 0, raw;
  - the header of the boot sector of the first partition (bytes 0 to 0x3F
    and the signature; the boot code is not shown), and the fields that follow
    the order of BIOSPARAMETERBLOCK (cp2.inf, toc:10), read from offset 0x0B
    as observed in this image;
  - the root directory entries, raw;
  - the parts of the file «EA DATA. SF» that are neither 0x00 nor filler.
Writes the files of the root directory to OUT_DIR (the observed FAT16
layout of this image only: 16-bit entries, one root directory).
The field positions used here come from the observation of this image,
not from a specification; see the R1 report.
"""

import os
import struct
import sys

S = 512


def hexdump(d, base=0, skip_zero=True):
    out = []
    for o in range(0, len(d), 32):
        row = d[o:o + 32]
        if skip_zero and not any(row):
            continue
        txt = "".join(chr(x) if 32 <= x < 127 else "." for x in row)
        out.append(f"  {base + o:04x} {row.hex(' ')}  {txt}")
    return out


def ranges(ids):
    r = []
    for i in ids:
        if r and i == r[-1][1] + 1:
            r[-1][1] = i
        else:
            r.append([i, i])
    return r


def main(base_path, img_path, out_dir):
    b = open(base_path, "rb").read()
    v = open(img_path, "rb").read()
    n = len(v) // S
    sec = lambda d, i: d[i * S:(i + 1) * S]

    print("== sectors that differ from the base")
    dif = [i for i in range(n) if sec(b, i) != sec(v, i)]
    r = ranges(dif)
    print(f"  sectors={n} differing={len(dif)} ranges={len(r)} last_differing={dif[-1] if dif else None}")
    m = sec(v, 0)
    p_lba, p_n = struct.unpack("<II", m[454:462])
    zones = [("track 0", 0, p_lba - 1)]
    print("  by zone:")
    for name, a, z in zones:
        print(f"    {name} (LBA {a} to {z}): {sum(1 for i in dif if a <= i <= z)}")
    print(f"    partition (LBA {p_lba} to {p_lba + p_n - 1}): {sum(1 for i in dif if p_lba <= i < p_lba + p_n)}")
    print("  first ranges: " + " ".join(f"{a}-{z}" if a != z else f"{a}" for a, z in r[:12]))

    print("== sector 0")
    print(f"  signature(510..511)={m[510:512].hex()} non_zero_bytes(0..445)={sum(1 for x in m[:446] if x)}")
    print("\n".join(hexdump(m)))
    for k in range(4):
        e = m[446 + 16 * k:462 + 16 * k]
        lba, cnt = struct.unpack("<II", e[8:16])
        c0 = e[3] | ((e[2] & 0xC0) << 2)
        c1 = e[7] | ((e[6] & 0xC0) << 2)
        print(f"  entry {k}: {e.hex(' ')}  status={e[0]:#04x} type={e[4]:#04x} "
              f"chs_start={c0}/{e[1]}/{e[2] & 63} chs_end={c1}/{e[5]}/{e[6] & 63} lba={lba} sectors={cnt}")

    print("== track 0, other non-zero sectors")
    for i in range(1, p_lba):
        if any(sec(v, i)):
            print(f"  LBA {i} (base equal: {sec(b, i) == sec(v, i)})")
            print("\n".join(hexdump(sec(v, i))))

    print(f"== boot sector of the partition (LBA {p_lba})")
    bs = sec(v, p_lba)
    # Only the header and the signature: the rest of the sector is IBM boot
    # code, which is not reproduced (D-04).
    print("\n".join(hexdump(bs[:0x40], skip_zero=False)))
    print(f"  bytes 0x40 to 0x1FD: not shown (boot code); signature(510..511)={bs[510:512].hex()}")
    names = ["usBytesPerSector", "bSectorsPerCluster", "usReservedSectors", "cFATs", "cRootEntries",
             "cSectors", "bMedia", "usSectorsPerFAT", "usSectorsPerTrack", "cHeads", "cHiddenSectors",
             "cLargeSectors"]
    vals = struct.unpack("<HBHBHHBHHHII", bs[11:36])
    bpb = dict(zip(names, vals))
    print("  from offset 0x0B, in the order of BIOSPARAMETERBLOCK: "
          + " ".join(f"{k}={v_:#x}" if k == "bMedia" else f"{k}={v_}" for k, v_ in bpb.items()))
    print(f"  oem(3..10)={bs[3:11]!r} byte(0x24)={bs[0x24]:#04x} byte(0x26)={bs[0x26]:#04x} "
          f"dword(0x27)={struct.unpack('<I', bs[0x27:0x2B])[0]:08X} text(0x2B..0x35)={bs[0x2B:0x36]!r} "
          f"text(0x36..0x3D)={bs[0x36:0x3E]!r}")

    bps, spc, res, nf, nroot = (bpb[k] for k in names[:5])
    spf = bpb["usSectorsPerFAT"]
    tot = bpb["cSectors"] or bpb["cLargeSectors"]
    P = p_lba * S
    fat0 = P + res * bps
    root = fat0 + nf * spf * bps
    rootsec = (nroot * 32 + bps - 1) // bps
    data = root + rootsec * bps
    clus = (tot - res - nf * spf - rootsec) // spc
    print(f"  computed: clusters={clus} fat1_lba={fat0 // S} fat2_lba={(fat0 + spf * bps) // S} "
          f"root_lba={root // S} data_lba={data // S}")
    fat = v[fat0:fat0 + spf * bps]
    print(f"  FAT1 equal to FAT2: {fat == v[fat0 + spf * bps:fat0 + 2 * spf * bps]}")
    print("  FAT1, first 48 bytes: " + fat[:48].hex(" "))
    ent = lambda c: struct.unpack("<H", fat[2 * c:2 * c + 2])[0]

    def chain(c):
        out = []
        while 2 <= c < 0xFFF8 and len(out) <= clus:
            out.append(c)
            c = ent(c)
        return out

    print("== root directory entries (raw, 32 bytes each)")
    os.makedirs(out_dir, exist_ok=True)
    ea = None
    for i in range(nroot):
        e = v[root + 32 * i:root + 32 * i + 32]
        if e[0] == 0:
            break
        c = struct.unpack("<H", e[26:28])[0]
        size = struct.unpack("<I", e[28:32])[0]
        word = lambda o: struct.unpack("<H", e[o:o + 2])[0]
        fd, ft = word(0x18), word(0x16)
        print(f"  {e[:11]!r} {e.hex(' ')}")
        print(f"      byte(0x0B)={e[11]:#04x} word(0x14)={word(0x14)} word(0x16)={ft:#06x} "
              f"word(0x18)={fd:#06x} as FDATE/FTIME={1980 + (fd >> 9)}-{(fd >> 5) & 15:02d}-{fd & 31:02d} "
              f"{ft >> 11:02d}:{(ft >> 5) & 63:02d}:{2 * (ft & 31):02d} cluster={c} size={size}")
        d = b"".join(v[data + (k - 2) * spc * bps:data + (k - 1) * spc * bps] for k in chain(c))[:size]
        name = (e[:8].decode("latin-1").strip() + "." + e[8:11].decode("latin-1").strip()).replace(" ", "_")
        open(os.path.join(out_dir, name), "wb").write(d)
        if e[:11] == b"EA DATA  SF":  # «EA DATA. SF» in 8.3 form
            ea = d
    used = sum(1 for c in range(2, clus + 2) if ent(c))
    print(f"  clusters used={used} free={clus - used}")

    if ea is not None:
        print("== «EA DATA. SF»: rows that are neither all 0x00, all 0xFF, all 0xF6 nor a run of 03 00")
        for o in range(0, len(ea), 32):
            row = ea[o:o + 32]
            if set(row) <= {0x00} or set(row) <= {0xFF} or set(row) <= {0xF6} or row == bytes([3, 0]) * 16:
                continue
            print("\n".join(hexdump(row, base=o, skip_zero=False)))

    # Sectors past the last cluster that FAT uses: what the earlier formats
    # of the same volume left behind.
    last = max((c for c in range(2, clus + 2) if ent(c)), default=1)
    end = (data + (last - 1) * spc * bps) // S
    rest = [i for i in dif if i >= end]
    tag = lambda t: sum(1 for i in rest if t in sec(v, i))
    print(f"== differing sectors from LBA {end} (after the last used FAT cluster, {last})")
    print(f"  count={len(rest)} containing b'HPFS'={tag(b'HPFS')} containing b'JFS'={tag(b'JFS')}")
    serial = bytes.fromhex("524a4e53")
    print(f"== bytes {serial.hex(' ')} (the serial 534E:4A52 seen by DIR E:) in the image: "
          f"{v.count(serial)}; reversed: {v.count(serial[::-1])}; in the base: {b.count(serial)}")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    sys.exit(main(*sys.argv[1:]))
