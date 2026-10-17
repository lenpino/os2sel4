#!/usr/bin/env python3
"""S6a test 3: rewrites an LX with all its pages as iterated.

Test script, not distributed. Every 00h page becomes 01h with records per
LX §2.17 (figure 3-26): #ITERATIONS DW, DATA LENGTH DW (at most half the page
size), DATA. Runs of 8 or more equal bytes go in a repeated record; the rest,
in single-iteration records. A page that fits in one record is written as a
single record. The records stay in the same section as the normal pages and
OBJECT ITER PAGES OFF is set equal to DATA PAGES OFFSET (note of LX §2.2).

Usage: iterar.py <input> <output>. Prints a summary per page.
"""

import struct
import sys

# Headers (LX §2.1, §2.2) and page table (LX §2.5).
MZ_LFANEW = 0x3C
H_NPAGES, H_SHIFT, H_PAGE_TBL, H_ITER_PAGES, H_DATA_PAGES = 0x14, 0x2C, 0x48, 0x4C, 0x80
PAGINA = 4096
MAX_DATOS = PAGINA // 2
P_LEGAL, P_ITER = 0x00, 0x01
TIRADA = 8


def registros(datos: bytes, uno_solo: bool) -> list[tuple[int, bytes]]:
    if uno_solo:
        assert len(datos) <= MAX_DATOS
        return [(1, datos)]
    regs, literal, i = [], bytearray(), 0
    while i < len(datos):
        j = i
        while j < len(datos) and datos[j] == datos[i]:
            j += 1
        if j - i >= TIRADA:
            if literal:
                regs += [(1, bytes(literal[k:k + MAX_DATOS])) for k in range(0, len(literal), MAX_DATOS)]
                literal.clear()
            regs.append((j - i, datos[i:i + 1]))
            i = j
        else:
            literal += datos[i:j]
            i = j
    if literal:
        regs += [(1, bytes(literal[k:k + MAX_DATOS])) for k in range(0, len(literal), MAX_DATOS)]
    return regs


def main() -> int:
    entrada, salida = sys.argv[1], sys.argv[2]
    b = bytearray(open(entrada, "rb").read())
    h = struct.unpack_from("<I", b, MZ_LFANEW)[0] if b[:2] == b"MZ" else 0
    npaginas = struct.unpack_from("<I", b, h + H_NPAGES)[0]
    shift = struct.unpack_from("<I", b, h + H_SHIFT)[0]
    tabla = h + struct.unpack_from("<I", b, h + H_PAGE_TBL)[0]
    datos_off = struct.unpack_from("<I", b, h + H_DATA_PAGES)[0]
    assert shift == 0, "el script asume PAGE OFFSET SHIFT = 0"

    nuevo = bytearray()
    tipos = []
    for i in range(npaginas):
        off, tam, flags = struct.unpack_from("<IHH", b, tabla + 8 * i)
        assert flags == P_LEGAL
        datos = bytes(b[datos_off + off:datos_off + off + tam])
        regs = registros(datos, uno_solo=tam <= MAX_DATOS)
        cuerpo = b"".join(struct.pack("<HH", n, len(d)) + d for n, d in regs)
        struct.pack_into("<IHH", b, tabla + 8 * i, len(nuevo), len(cuerpo), P_ITER)
        nuevo += cuerpo
        tipos.append((len(regs), max(n for n, _ in regs)))
        print(f"página {i + 1}: {tam} bytes -> {len(regs)} registros, {len(cuerpo)} bytes, "
              f"máximo de iteraciones {tipos[-1][1]}")
    struct.pack_into("<I", b, h + H_ITER_PAGES, datos_off)
    del b[datos_off:]
    b += nuevo
    open(salida, "wb").write(b)

    # What test 3 asks for: a one-record page, a multi-record page and a
    # repeated record.
    assert any(n == 1 for n, _ in tipos), "falta una página de un solo registro"
    assert any(n > 1 for n, _ in tipos), "falta una página de varios registros"
    assert any(rep > 1 for _, rep in tipos), "falta un registro repetido"
    return 0


if __name__ == "__main__":
    sys.exit(main())
