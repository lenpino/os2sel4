#!/usr/bin/env python3
"""Disk of the contrast image sg (Spec SG; test/sg/image/README.md).

Usage: sg.py disco SALIDA

It writes a copy of the H9 template with what SG.EXE cannot make yet, because
DosCreateDir is a provisional entry: the directories of the groups, and those
that the groups a, b, e, f, g and h need for their files. The probes make every
file and give it its date and its attributes. \\SGA has three clusters, because
a subdirectory does not grow before R4 and group a leaves more than 64 entries.
"""

import hashlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h9c  # noqa: E402
import h10b  # noqa: E402

# (parent, name) in creation order. The group e makes other directories, only to
# rename them (R4): they are not here, and those cases differ.
DIRECTORIOS = (("", "SGA"), ("", "SGB"), ("", "SGE"), ("", "SGF"), ("", "SGG"), ("", "SGH"), ("", "SGI"), ("", "SGK"),
               ("SGA", "SUB"), ("SGB", "DIR"), ("SGE", "D"), ("SGE", "D2"), ("SGF", "DIR"), ("SGG", "DIR"),
               ("SGH", "SUB"))


def disco(salida):
    img, esperado = h9a.leer_plantilla(h10b.PLANTILLA)
    if hashlib.sha256(img).hexdigest() != esperado:
        print("sg: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    d = h10b.Disco(bytearray(img))
    for padre, nombre in DIRECTORIOS:
        d.directorio(padre, nombre)
    mas = d.cadena(2)
    h9c.poner_fat(d.img, d.v, d.dirs["SGA"], mas[0])
    for c in mas:
        o = d.v.lba_cluster(c) * h9a.SECTOR
        d.img[o:o + d.tam] = bytes(d.tam)
    Path(salida).write_bytes(d.img)
    print(f"sg: {salida} sha256={hashlib.sha256(d.img).hexdigest()}")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] != "disco":
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    sys.exit(disco(sys.argv[2]))
