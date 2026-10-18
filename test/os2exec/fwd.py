#!/usr/bin/env python3
"""Synthetic FWD.DLL for the os2exec tests (Spec S6b, R3; not distributed).

One code object and three entries: 1 is a 32-bit entry, 2 a forwarder by
ordinal towards NOMB.1 and 3 a 16-bit entry (bundle 01h), which wlink does
not emit. Format values from the LX specification cited in docs/fuentes.md
(§2.2, §2.4, §2.5, §2.7, §2.8, §2.11, §2.13 and §2.14).

Usage: fwd.py <output.dll>
"""

import struct
import sys

PAGINA = 4096
H_SIZE = 0xB0
BASE = 0x1E400000


def main() -> int:
    tabla_obj = struct.pack("<6I", 0x100, BASE, 0x2005, 1, 1, 0)
    residentes = bytes([3]) + b"FWD" + struct.pack("<H", 0) + b"\0"
    entradas = b"".join([
        struct.pack("<BBH", 1, 0x03, 1) + struct.pack("<BI", 0x01, 0x10),      # 1: 32 bits
        struct.pack("<BBH", 1, 0x04, 0) + struct.pack("<BHI", 0x01, 1, 1),     # 2: forwarder NOMB.1
        struct.pack("<BBH", 1, 0x01, 1) + struct.pack("<BH", 0x01, 0x20),      # 3: 16 bits
        b"\0",
    ])
    mod_imp = bytes([4]) + b"NOMB"
    proc_imp = b"\0"

    off = H_SIZE
    o_obj = off; off += len(tabla_obj)
    o_pag = off; off += 8
    o_res = off; off += len(residentes)
    o_ent = off; off += len(entradas)
    loader = off - o_obj
    o_fixpag = off; off += 4 * 2
    o_fixrec = off
    o_impmod = off; off += len(mod_imp)
    o_impproc = off; off += len(proc_imp)
    tam_fixups = off - o_fixpag
    o_datos = off

    h = bytearray(H_SIZE)
    h[0:2] = b"LX"
    struct.pack_into("<HHI", h, 0x08, 0x02, 0x01, 0)        # CPU 386, OS/2, version
    struct.pack_into("<I", h, 0x10, 0x00008000)             # DLL, no entry routine
    struct.pack_into("<I", h, 0x14, 1)                      # pages
    struct.pack_into("<II", h, 0x28, PAGINA, 0)             # page size, offset shift
    struct.pack_into("<II", h, 0x30, tam_fixups, 0)
    struct.pack_into("<II", h, 0x38, loader, 0)
    struct.pack_into("<II", h, 0x40, o_obj, 1)
    struct.pack_into("<II", h, 0x48, o_pag, 0)
    struct.pack_into("<II", h, 0x58, o_res, o_ent)
    struct.pack_into("<II", h, 0x68, o_fixpag, o_fixrec)
    struct.pack_into("<II", h, 0x70, o_impmod, 1)
    struct.pack_into("<I", h, 0x78, o_impproc)
    struct.pack_into("<I", h, 0x80, o_datos)

    img = bytes(h) + tabla_obj + struct.pack("<IHH", 0, 0x100, 0x00) + residentes + entradas
    img += struct.pack("<2I", 0, 0) + mod_imp + proc_imp + bytes(range(256))
    assert len(img) == o_datos + 0x100
    open(sys.argv[1], "wb").write(img)
    return 0


if __name__ == "__main__":
    sys.exit(main())
