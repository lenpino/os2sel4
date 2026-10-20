#!/usr/bin/env python3
"""Writes the data of EXEPACK.EXE (Spec S0, group E) as an assembly file.
Test data, not compatibility data.

Usage: datos.py <output.asm>             16 KB in four pages that compress
                                         differently (zeros, a repeated
                                         pattern, a pseudo-random sequence
                                         and a mix): EXEPACK.EXE
       datos.py --grande <output.asm>    64 KB in 16 varied pages for
                                         EXEPAKG.EXE (Spec S6a-2, R4): runs
                                         of many lengths, short and long
                                         repeats at near and far distances
                                         (up to the whole page), text,
                                         tables, sparse data, code-like
                                         bytes and noise, so that EXEPACK:2
                                         uses every token type and field
                                         range
"""

import sys


class Azar:
    """Fixed linear congruential sequence (reproducible)."""

    def __init__(self, x):
        self.x = x

    def __call__(self, n=256):
        self.x = (self.x * 1103515245 + 12345) & 0x7FFFFFFF
        return (self.x >> 16) % n


def pequeno():
    x = 12345
    datos = []
    for _ in range(4096):
        x = (x * 1103515245 + 12345) & 0x7FFFFFFF
        datos.append(x >> 16 & 0xFF)
    return bytes(4096) + b"ABCD" * 1024 + bytes(datos) + bytes(2048) + bytes(datos[:2048])


PALABRAS = ("the", "loader", "page", "object", "fixup", "entry", "module", "table", "record", "iterated",
            "compressed", "offset", "length", "token", "string", "of", "and", "a", "to", "in")


def grande():
    r = Azar(4242)
    paginas = []
    # 0: runs of every length from 1 to 90, alternating values.
    p = bytearray()
    n = 1
    while len(p) < 4096:
        p += bytes([n & 0xFF]) * n
        n = n % 90 + 1
    paginas.append(p)
    # 1: English-like text (repeats at many near distances).
    p = bytearray()
    while len(p) < 4096:
        p += PALABRAS[r(len(PALABRAS))].encode() + (b". " if r(9) == 0 else b" ")
    paginas.append(p)
    # 2: a 1000-byte random block, then a copy of it far away (offsets near 3000).
    bloque = bytes(r() for _ in range(1000))
    paginas.append(bloque + bytes(2048) + bloque)
    # 3: table of increasing doublewords.
    paginas.append(b"".join(((i * 0x01010101 + 7) & 0xFFFFFFFF).to_bytes(4, "little") for i in range(1024)))
    # 4: sparse: zeros with a random byte every 1 to 64 bytes.
    p = bytearray(4096)
    i = 0
    while i < 4096:
        p[i] = r()
        i += 1 + r(64)
    paginas.append(p)
    # 5: code-like: a few instruction sequences repeated with random immediates.
    secuencias = (b"\x55\x8b\xec\x83\xec", b"\x8b\x45\x08\x50\xe8", b"\x5d\xc2\x04\x00", b"\x89\x45\xfc\x33\xc0")
    p = bytearray()
    while len(p) < 4096:
        p += secuencias[r(4)] + bytes([r(), r()])
    paginas.append(p)
    # 6: pure noise (literals only).
    paginas.append(bytes(r() for _ in range(4096)))
    # 7: patterns of lengths 3 to 70 repeated at distances 1 to 4000.
    p = bytearray(bytes(r() for _ in range(64)))
    while len(p) < 4096:
        d = 1 + r(min(len(p), 4000))
        l = 3 + r(68)
        for _ in range(l):
            p.append(p[len(p) - d])
        p.append(r())
    paginas.append(p)
    # 8: zero page with a short header (long zero runs).
    paginas.append(b"HEADER-08" + bytes(4096))
    # 9: the same 16-byte pattern every 16 bytes with one changed byte.
    p = bytearray()
    base = bytes(r() for _ in range(16))
    for i in range(256):
        q = bytearray(base)
        q[i % 16] = i & 0xFF
        p += q
    paginas.append(p)
    # 10: first half random, second half the first with small changes (distance 2048).
    mitad = bytearray(r() for _ in range(2048))
    otra = bytearray(mitad)
    for _ in range(40):
        otra[r(2048)] = r()
    paginas.append(mitad + otra)
    # 11: UTF-16-like text (every other byte zero).
    paginas.append(b"".join(bytes([c, 0]) for c in b"".join(PALABRAS[r(20)].encode() + b" "
                                                                for _ in range(1200)))[:4096])
    # 12: runs of 200 to 300 (above the 255 of one repetition token).
    p = bytearray()
    while len(p) < 4096:
        p += bytes([r()]) * (200 + r(101))
    paginas.append(p)
    # 13: noise with copies of 3 to 18 bytes from 1 to 511 back (short tokens).
    p = bytearray(bytes(r() for _ in range(32)))
    while len(p) < 4096:
        if r(2):
            d, l = 1 + r(min(len(p), 511)), 3 + r(16)
            for _ in range(l):
                p.append(p[len(p) - d])
        else:
            p += bytes(r() for _ in range(1 + r(15)))
    paginas.append(p)
    # 14: noise with copies of 3 to 6 bytes from up to 4095 back (mid tokens).
    p = bytearray(bytes(r() for _ in range(32)))
    while len(p) < 4096:
        d, l = 1 + r(min(len(p), 4095)), 3 + r(4)
        for _ in range(l):
            p.append(p[len(p) - d])
        p += bytes(r() for _ in range(r(3)))
    paginas.append(p)
    # 15: everything mixed: text, runs, copies and noise.
    p = bytearray()
    while len(p) < 4096:
        k = r(4)
        if k == 0:
            p += PALABRAS[r(20)].encode() * (1 + r(3))
        elif k == 1:
            p += bytes([r()]) * (1 + r(40))
        elif k == 2 and len(p) > 8:
            d, l = 1 + r(len(p)), 3 + r(60)
            for _ in range(l):
                p.append(p[len(p) - d])
        else:
            p += bytes(r() for _ in range(1 + r(20)))
    paginas.append(p)
    return b"".join(bytes(q[:4096]) + bytes(4096 - len(q[:4096])) for q in paginas)


def lineas(datos):
    yield "; Generated by test/s0/exepack/datos.py: data of EXEPACK.EXE."
    yield ".386p"
    yield ".model flat"
    yield "_DATA segment dword public use32 'DATA'"
    yield "public _exepack_datos"
    yield "_exepack_datos label byte"
    for i in range(0, len(datos), 16):
        yield "    db " + ", ".join(f"0{b:02X}h" for b in datos[i:i + 16])
    yield "_DATA ends"
    yield "end"


if __name__ == "__main__":
    grande_ = sys.argv[1] == "--grande"
    salida = sys.argv[2] if grande_ else sys.argv[1]
    datos = grande() if grande_ else pequeno()
    assert len(datos) == (65536 if grande_ else 16384)
    with open(salida, "w") as f:
        f.write("\n".join(lineas(datos)) + "\n")
