#!/usr/bin/env python3
"""Disk of the contrast image sg (Spec SG; test/sg/image/README.md).

Usage: sg.py disco SALIDA

It writes a copy of the H9 template with what SG.EXE cannot make yet, because
DosCreateDir and DosSetPathInfo are provisional entries: the directories of the
groups, and one read-only file in \\SGB and \\SGI, with the date that the probes
give (15 June 1995, 10:20:30). \\SGA has three clusters, because a subdirectory
does not grow before R4 and group a leaves more than 64 entries.
"""

import hashlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h9c  # noqa: E402
import h10b  # noqa: E402

FECHA, HORA = 0x1ECF, 0x528F


def fechar(d, padre, nombre, attr):
    """The attributes attr and the date of the probes in the entry nombre of padre."""
    o = d.v.lba_cluster(d.dirs[padre]) * h9a.SECTOR
    e = next(o + 32 * i for i in range(d.tam // 32) if bytes(d.img[o + 32 * i:o + 32 * i + 11]) == h10b.nombre83(nombre))
    d.img[e + 11] = attr
    struct.pack_into("<HH", d.img, e + 22, HORA, FECHA)


def disco(salida):
    img, esperado = h9a.leer_plantilla(h10b.PLANTILLA)
    if hashlib.sha256(img).hexdigest() != esperado:
        print("sg: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    d = h10b.Disco(bytearray(img))
    for nombre in ("SGA", "SGB", "SGF", "SGI", "SGK"):
        d.directorio("", nombre)
    mas = d.cadena(2)
    h9c.poner_fat(d.img, d.v, d.dirs["SGA"], mas[0])
    for c in mas:
        o = d.v.lba_cluster(c) * h9a.SECTOR
        d.img[o:o + d.tam] = bytes(d.tam)
    d.directorio("SGA", "SUB")
    d.directorio("SGB", "DIR")
    d.directorio("SGF", "DIR")
    fechar(d, "SGF", "DIR", 0x10)
    for padre in ("SGB", "SGI"):
        d.archivo(padre, "RO.TXT", b"0123456789")
        fechar(d, padre, "RO.TXT", 0x01)
    Path(salida).write_bytes(d.img)
    print(f"sg: {salida} sha256={hashlib.sha256(d.img).hexdigest()}")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] != "disco":
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    sys.exit(disco(sys.argv[2]))
