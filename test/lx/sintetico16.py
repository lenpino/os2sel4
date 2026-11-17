#!/usr/bin/env python3
"""Synthetic LX module for the 16-bit fixups of Spec H6b, R2 (D-273); not
distributed.

Three objects: 1, 32-bit code (READ | EXEC | BIG, 2005h); 2, a 16:16 alias
code object (READ | EXEC | 16:16 Alias Required, 1005h); 3, data (READ |
WRITE | BIG, 2003h). Fixups (LX §3.12 of lx386_5.htm, row «Fixups de 16 bits
del LX» of docs/fuentes.md):
  R13_INT   page 1 of object 1: 13h (16:16 with the alias flag), internal
            target object 2, offset 0x10, with a 32-bit target offset so
            that the tests can push it to 64 KB
  R13_ORD   page 1 of object 1: 13h, import by ordinal 4 of module 1
  R06       page 1 of object 2: 06h (16:32), internal target object 1,
            offset 0x123
  R32       page 1 of object 3: 07h (32-bit offset), internal target object 3
Usage: sintetico16.py <output.dll> <output.h>. The .h defines the offsets of
every record and table (prefix S16_), so that test_lx.c builds variants.
"""

import struct
import sys

PAGINA = 4096
H_SIZE = 0xB0

S_PTR1616, S_PTR1632, S_OFF32, S_ALIAS = 0x03, 0x06, 0x07, 0x10
T_INTERNAL, T_ORDINAL, T_OFF32 = 0x00, 0x01, 0x10


def main() -> int:
    salida, cabecera = sys.argv[1], sys.argv[2]
    mapa = {}

    objetos = [
        # vsize, base, flags (LX §3.4), first page, pages
        (0x1000, 0x10000, 0x2005, 1, 1),
        (0x0040, 0x20000, 0x1005, 2, 1),
        (0x1000, 0x30000, 0x2003, 3, 1),
    ]
    tabla_obj = b"".join(struct.pack("<6I", v, b, f, p, n, 0) for v, b, f, p, n in objetos)

    paginas = [[], [], []]

    def reg(pagina, clave, datos):
        paginas[pagina].append((clave, datos))

    reg(0, "R13_INT", struct.pack("<BBHBI", S_PTR1616 | S_ALIAS, T_INTERNAL | T_OFF32, 0x0010, 2, 0x10))
    reg(0, "R13_ORD", struct.pack("<BBHBH", S_PTR1616 | S_ALIAS, T_ORDINAL, 0x0020, 1, 4))
    reg(1, "R06", struct.pack("<BBHBH", S_PTR1632, T_INTERNAL, 0x0008, 1, 0x0123))
    reg(2, "R32", struct.pack("<BBHBH", S_OFF32, T_INTERNAL, 0x0000, 3, 0x0040))

    mod_imp = bytes([8]) + b"KBDCALLS"
    proc_imp = b"\0"
    residentes = bytes([8]) + b"SINTET16" + struct.pack("<H", 0) + b"\0"
    entradas = b"\0"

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
    struct.pack_into("<II", h, 0x70, o_impmod, 1)
    struct.pack_into("<I", h, 0x78, o_impproc)
    struct.pack_into("<I", h, 0x80, o_datos)

    img = bytes(h) + tabla_obj + tabla_pag + residentes + entradas
    img += b"".join(struct.pack("<I", x) for x in inicio_pag) + registros + mod_imp + proc_imp
    img += datos
    assert len(img) == o_datos + 3 * PAGINA
    open(salida, "wb").write(img)

    mapa.update(O_OBJ=o_obj, O_FIXREC=o_fixrec)
    with open(cabecera, "w") as f:
        f.write("/* Generado por test/lx/sintetico16.py. */\n")
        for k, v in mapa.items():
            f.write(f"#define S16_{k} 0x{v:X}u\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
