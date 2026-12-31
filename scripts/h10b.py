#!/usr/bin/env python3
"""Disk of the contrast image h10b (Spec H10, H10b; D-344, 7, and its
precisions of 18 December 2026; test/h10b/README.md).

Usage:
  h10b.py disco SALIDA
  h10b.py disco-nativo SALIDA

disco builds, from the H9 template (test/fixtures/h9/plantilla, checked
against its SHA-256), the FAT16 disk of h10b, which the image maps as C: and
as E:. It adds what the session of H10 R1 had before each probe ran
(docs/investigacion/h10/2026-12-17-r1/arcaos.md): the directory \\H10R1 with
the four binaries of R1 (out/s0/h10/, the same bytes that ran in ArcaOS).
The probes create every other file and, since R4 of Spec SG, every other
directory themselves. Every directory takes one cluster, with «.»
and «..»; every entry has the write date of D-325, as lib/files/fat16.c. It
prints one line per directory and file and the SHA-256 of the image.

disco-nativo builds the disk of h10bn: the same, with the directories that its
native client lists and does not create (test/h10bn/README.md). It is, byte
for byte, the disk that both images had before R4 of Spec SG.
"""

import hashlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h9c  # noqa: E402
from sparse_image import write_image  # noqa: E402

RAIZ = Path(__file__).resolve().parent.parent
PLANTILLA = RAIZ / "test/fixtures/h9/plantilla"
H10 = RAIZ / "out/s0/h10"
SONDAS = ("H10DIR.EXE", "H10FIND.EXE", "H10EXEC.EXE", "H10KID.EXE")
# The directories of disco-nativo, (parent, name) in creation order; the parent "" is the root.
DIRECTORIOS = (("H10R1", "A"), ("H10R1\\A", "SUB"), ("H10R1", "F"), ("H10R1\\F", "SUB"),
               ("", "H10A"), ("", "H10C"), ("H10C", "SUB"), ("", "H10F"))
ATTR_DIRECTORY = 0x10
ATTR_ARCHIVE = 0x20
FECHA_D325 = 0x0021


def nombre83(nombre):
    base, _, ext = nombre.partition(".")
    return (base.ljust(8) + ext.ljust(3)).encode("ascii")


def entrada(nombre, attr, cluster, size):
    e = bytearray(32)
    e[0:11] = nombre
    e[11] = attr
    e[22:24] = struct.pack("<H", 0)
    e[24:26] = struct.pack("<H", FECHA_D325)
    e[26:28] = struct.pack("<H", cluster)
    e[28:32] = struct.pack("<I", size)
    return e


class Disco:
    def __init__(self, img):
        self.img = img
        self.v = h9a.Volumen(bytes(img))
        self.tam = self.v.spc * h9a.SECTOR
        self.libres = [c for c in range(2, self.v.clusters + 2) if self.v.entrada(c) == 0]
        self.dirs = {"": 0}   # path -> first cluster (0: the root)

    def cadena(self, n):
        if len(self.libres) < n:
            raise SystemExit("h10b: el volumen no tiene espacio")
        c, self.libres = self.libres[:n], self.libres[n:]
        for a, b in zip(c, c[1:]):
            h9c.poner_fat(self.img, self.v, a, b)
        if c:
            h9c.poner_fat(self.img, self.v, c[-1], 0xFFFF)
        return c

    def libre_en(self, padre):
        """Offset of a free entry of the directory padre (one cluster, or the root)."""
        if self.dirs[padre] == 0:
            return h9c.entrada_libre(self.v, self.img)
        o = self.v.lba_cluster(self.dirs[padre]) * h9a.SECTOR
        for i in range(self.tam // 32):
            if self.img[o + 32 * i] in (0, 0xE5):
                return o + 32 * i
        raise SystemExit(f"h10b: el directorio «{padre}» está lleno")

    def directorio(self, padre, nombre):
        (c,) = self.cadena(1)
        o = self.v.lba_cluster(c) * h9a.SECTOR
        self.img[o:o + self.tam] = bytes(self.tam)
        self.img[o:o + 32] = entrada(b".          ", ATTR_DIRECTORY, c, 0)
        self.img[o + 32:o + 64] = entrada(b"..         ", ATTR_DIRECTORY, self.dirs[padre], 0)
        p = self.libre_en(padre)
        self.img[p:p + 32] = entrada(nombre83(nombre), ATTR_DIRECTORY, c, 0)
        ruta = f"{padre}\\{nombre}" if padre else nombre
        self.dirs[ruta] = c
        print(f"h10b: \\{ruta}\\ cluster={c}")

    def archivo(self, padre, nombre, datos):
        c = self.cadena((len(datos) + self.tam - 1) // self.tam)
        for k, x in enumerate(c):
            o = self.v.lba_cluster(x) * h9a.SECTOR
            trozo = datos[k * self.tam:(k + 1) * self.tam]
            self.img[o:o + len(trozo)] = trozo
        p = self.libre_en(padre)
        self.img[p:p + 32] = entrada(nombre83(nombre), ATTR_ARCHIVE, c[0] if c else 0, len(datos))
        print(f"h10b: \\{padre}\\{nombre} bytes={len(datos)} clusteres={c[0] if c else 0}..{c[-1] if c else 0}"
              f" sha256={hashlib.sha256(datos).hexdigest()}")


def disco(salida, directorios=()):
    img, esperado = h9a.leer_plantilla(PLANTILLA)
    if hashlib.sha256(img).hexdigest() != esperado:
        print("h10b: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    d = Disco(bytearray(img))
    d.directorio("", "H10R1")
    for nombre in SONDAS:
        d.archivo("H10R1", nombre, (H10 / nombre).read_bytes())
    for padre, nombre in directorios:
        d.directorio(padre, nombre)
    write_image(salida, d.img)
    print(f"h10b: {salida} sha256={hashlib.sha256(d.img).hexdigest()}")
    return 0


def main(argv):
    if len(argv) == 3 and argv[1] == "disco":
        return disco(argv[2])
    if len(argv) == 3 and argv[1] == "disco-nativo":
        return disco(argv[2], DIRECTORIOS)
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
