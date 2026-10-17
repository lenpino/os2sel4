#!/usr/bin/env python3
"""Synthetic LX module for the S6a tests (not distributed).

Builds from scratch an LX DLL with the cases that hello.exe and reloc do not
cover: internal fixup with additive and source list, absolute entry and an
03h fixup towards it, import by name with bit 7 of LEN set, 8- and 32-bit
ordinals, 16-bit module, inter-object relatives, a fixup crossing a page,
bundles 01h, 04h, 00h and 03h with bit 80h, and resident and non-resident
names. Every format value comes from the LX specification cited in
docs/fuentes.md (§2.2, §2.4, §2.5, §2.7, §2.8, §2.11 to §2.14).

Usage: sintetico.py <output.dll> <output.h>. The .h defines the offsets of
every record and table, so that test_lx.c builds variants.
"""

import struct
import sys

PAGINA = 4096
H_SIZE = 0xB0

# SRC and FLAGS of the fixups (LX §2.12).
S_OFF32, S_REL32, S_LIST = 0x07, 0x08, 0x20
T_INTERNAL, T_ORDINAL, T_NAME, T_ENTRY = 0x00, 0x01, 0x02, 0x03
T_ADD, T_OFF32, T_ADD32, T_OBJ16, T_ORD8 = 0x04, 0x10, 0x20, 0x40, 0x80


def nombre(n: str, ordinal: int) -> bytes:
    """Entry of the resident or non-resident names (LX §2.7)."""
    return bytes([len(n)]) + n.encode() + struct.pack("<H", ordinal)


def main() -> int:
    salida, cabecera = sys.argv[1], sys.argv[2]
    mapa = {}

    objetos = [
        # vsize, base, flags (LX §2.4), first page, pages
        (0x2000, 0x10000, 0x2005, 1, 2),
        (0x1000, 0x20000, 0x2003, 3, 1),
    ]
    tabla_obj = b"".join(struct.pack("<6I", v, b, f, p, n, 0) for v, b, f, p, n in objetos)

    residentes = nombre("SINTETICO", 0) + nombre("Exportada", 1) + nombre("Absoluta", 2) + b"\0"
    no_residentes = nombre("NoResidente", 6) + nombre("exportada", 7) + b"\0"

    # Entry table (LX §2.8): one bundle per ordinal.
    entradas = b"".join([
        struct.pack("<BBH", 1, 0x03, 1) + struct.pack("<BI", 0x01, 0x100),        # 1: object 1
        struct.pack("<BBH", 1, 0x03, 0) + struct.pack("<BI", 0x01, 0xCAFE0000),   # 2: absolute
        struct.pack("<BBH", 1, 0x01, 1) + struct.pack("<BH", 0x01, 0x0123),       # 3: 16 bits
        struct.pack("<BBH", 1, 0x04, 0) + struct.pack("<BHI", 0x01, 1, 77),       # 4: forwarder by ordinal
        struct.pack("<BB", 1, 0x00),                                              # 5: unused
        struct.pack("<BBH", 1, 0x83, 2) + struct.pack("<BI", 0x00, 0x10),         # 6: 32 bits with 80h
        struct.pack("<BBH", 1, 0x04, 0) + struct.pack("<BHI", 0x00, 2, 1),        # 7: forwarder by name
        b"\0",
    ])

    # Fixups per logical page (LX §2.12). Every record is noted in the map.
    paginas = [[], [], []]

    def reg(pagina, clave, datos):
        paginas[pagina].append((clave, datos))

    reg(0, "R_LISTA", struct.pack("<BBBBHH", S_OFF32 | S_LIST, T_INTERNAL | T_ADD, 3, 2, 0x0020, 0x0005)
        + struct.pack("<3H", 0x0010, 0x0020, 0x0030))
    reg(0, "R_ABS", struct.pack("<BBHBI", S_OFF32, T_ENTRY | T_ADD | T_ADD32, 0x0040, 2, 0x10))
    reg(0, "R_ENTRADA", struct.pack("<BBHB", S_REL32, T_ENTRY, 0x0050, 1))
    reg(0, "R_ORD8", struct.pack("<BBHBB", S_OFF32, T_ORDINAL | T_ORD8, 0x0060, 1, 0x2A))
    reg(0, "R_NOMBRE", struct.pack("<BBHBH", S_OFF32, T_NAME, 0x0070, 2, 1))
    reg(0, "R_ORD32", struct.pack("<BBHHI", S_OFF32, T_ORDINAL | T_OFF32 | T_OBJ16, 0x0080, 1, 0x12345))
    reg(0, "R_REL_ADD", struct.pack("<BBHBII", S_REL32, T_INTERNAL | T_ADD | T_ADD32 | T_OFF32, 0x0090, 1,
                                    0x1800, 0xFFFFFFF0))
    reg(0, "R_CRUCE1", struct.pack("<BBHBH", S_OFF32, T_INTERNAL, 0x0FFE, 2, 0x0100))
    reg(1, "R_CRUCE2", struct.pack("<BBHBH", S_OFF32, T_INTERNAL, 0xFFFE, 2, 0x0100))
    reg(2, "R_REL_OBJ", struct.pack("<BBHBH", S_REL32, T_INTERNAL, 0x0004, 1, 0x0200))

    mod_imp = b"".join(bytes([len(n)]) + n for n in (b"MODA", b"MODB"))
    proc_imp = b"\0" + bytes([0x80 | 6]) + b"Nombre"  # first entry null; bit 7 set

    # Layout: header, loader section, fixup section, non-resident names and
    # data pages. Offsets relative to the header, which is at 0 (no MZ).
    off = H_SIZE
    o_obj = off; off += len(tabla_obj)
    o_pag = off; off += 8 * 3
    o_res = off; off += len(residentes)
    o_ent = off; off += len(entradas)
    loader = off - o_obj
    o_fixpag = off; off += 4 * 4
    o_fixrec = off
    registros = b""
    inicio_pag = []
    for p in paginas:
        inicio_pag.append(len(registros))
        for clave, datos in p:
            mapa[clave] = o_fixrec + len(registros)
            registros += datos
    inicio_pag.append(len(registros))
    off += len(registros)
    o_impmod = off; off += len(mod_imp)
    o_impproc = off; off += len(proc_imp)
    tam_fixups = off - o_fixpag
    o_nonres = off; off += len(no_residentes)
    o_datos = off

    tabla_pag = b"".join(struct.pack("<IHH", i * PAGINA, PAGINA, 0x00) for i in range(3))
    datos = b"".join(bytes([0x10 * (i + 1)]) * PAGINA for i in range(3))

    h = bytearray(H_SIZE)
    h[0:2] = b"LX"
    struct.pack_into("<HHI", h, 0x08, 0x02, 0x01, 0)        # CPU 386, OS/2, version
    struct.pack_into("<I", h, 0x10, 0x00008000)             # DLL
    struct.pack_into("<I", h, 0x14, 3)                      # pages
    struct.pack_into("<II", h, 0x28, PAGINA, 0)             # page size, offset
    struct.pack_into("<II", h, 0x30, tam_fixups, 0)
    struct.pack_into("<II", h, 0x38, loader, 0)
    struct.pack_into("<II", h, 0x40, o_obj, len(objetos))
    struct.pack_into("<II", h, 0x48, o_pag, 0)
    struct.pack_into("<II", h, 0x58, o_res, o_ent)
    struct.pack_into("<II", h, 0x68, o_fixpag, o_fixrec)
    struct.pack_into("<II", h, 0x70, o_impmod, 2)
    struct.pack_into("<I", h, 0x78, o_impproc)
    struct.pack_into("<I", h, 0x80, o_datos)
    struct.pack_into("<II", h, 0x88, o_nonres, len(no_residentes))

    img = bytes(h) + tabla_obj + tabla_pag + residentes + entradas
    img += b"".join(struct.pack("<I", x) for x in inicio_pag) + registros + mod_imp + proc_imp
    img += no_residentes + datos
    assert len(img) == o_datos + 3 * PAGINA
    open(salida, "wb").write(img)

    mapa.update(O_OBJ=o_obj, O_PAG=o_pag, O_RES=o_res, O_ENT=o_ent, O_FIXPAG=o_fixpag, O_FIXREC=o_fixrec,
                O_IMPMOD=o_impmod, O_IMPPROC=o_impproc, O_NONRES=o_nonres, O_DATOS=o_datos,
                TAM_FIXUPS=tam_fixups)
    with open(cabecera, "w") as f:
        f.write("/* Generado por test/lx/sintetico.py. */\n")
        for k, v in mapa.items():
            f.write(f"#define SIN_{k} 0x{v:X}u\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
