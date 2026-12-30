#!/usr/bin/env python3
"""Disk of the h10a images (Spec H10, H10a; D-343, 8, and its precision of
17 December 2026; test/h10a/README.md).

Usage:
  h10a.py disco SALIDA

disco builds, from the H9 template (test/fixtures/h9/plantilla, checked
against its SHA-256), the FAT16 disk of h10a: the template plus, in its root
and in this order, the programs of E: of out/s0/h10a/ (H10AUNO.EXE,
H10ADLL.DLL, H10ADOS.EXE and H10ANOD.EXE), WTOUCH.EXE of N4
(out/s0/sub/WTOUCH.EXE, unchanged), CARGALAT.EXE (out/s0/, the other process
«Q» of the measurements of h10am) and H10AX.EXE (out/s0/h10a/, the child of
their loads), MALO.EXE (a text, not an LX module) and FALLA.EXE: a
copy of H10ADOS.EXE whose second sector starts with the 16 bytes of the read
mark of servers/files/disco.c (OS2_FILES_FALLA_LECTURA), so that the device
refuses its read in the middle of the load. Every file takes consecutive
free clusters. It prints one line per file and the SHA-256 of the image,
which every run must leave unchanged: H10a only reads the disk.
"""

import hashlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h9c  # noqa: E402
from sparse_image import write_image  # noqa: E402

RAIZ = Path(__file__).resolve().parent.parent
PLANTILLA = RAIZ / "test/fixtures/h9/plantilla"
S0 = RAIZ / "out/s0"
MARCA = b"H10A-FALLA-LEER!"
MALO = b"os2sel4 H10a: MALO.EXE no es un modulo LX\r\n"


def nombre83(nombre):
    base, _, ext = nombre.partition(".")
    return (base.ljust(8) + ext.ljust(3)).encode("ascii")


def archivos():
    dos = (S0 / "h10a/H10ADOS.EXE").read_bytes()
    falla = bytearray(dos)
    if len(falla) < 2 * h9a.SECTOR:
        raise SystemExit("h10a: H10ADOS.EXE es menor que dos sectores")
    falla[h9a.SECTOR:h9a.SECTOR + len(MARCA)] = MARCA
    return [
        ("H10AUNO.EXE", (S0 / "h10a/H10AUNO.EXE").read_bytes()),
        ("H10ADLL.DLL", (S0 / "h10a/H10ADLL.DLL").read_bytes()),
        ("H10ADOS.EXE", dos),
        ("H10ANOD.EXE", (S0 / "h10a/H10ANOD.EXE").read_bytes()),
        ("WTOUCH.EXE", (S0 / "sub/WTOUCH.EXE").read_bytes()),
        ("CARGALAT.EXE", (S0 / "CARGALAT.EXE").read_bytes()),
        ("H10AX.EXE", (S0 / "h10a/H10AX.EXE").read_bytes()),
        ("MALO.EXE", MALO),
        ("FALLA.EXE", bytes(falla)),
    ]


def disco(salida):
    img, esperado = h9a.leer_plantilla(PLANTILLA)
    if hashlib.sha256(img).hexdigest() != esperado:
        print("h10a: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    img = bytearray(img)
    v = h9a.Volumen(bytes(img))
    tam_cluster = v.spc * h9a.SECTOR
    libres = [c for c in range(2, v.clusters + 2) if v.entrada(c) == 0]
    for nombre, datos in archivos():
        n = (len(datos) + tam_cluster - 1) // tam_cluster
        cadena, libres = libres[:n], libres[n:]
        if len(cadena) < n:
            print("h10a: el volumen no tiene espacio", file=sys.stderr)
            return 1
        h9c.nuevo_archivo(img, nombre83(nombre), cadena, len(datos))
        for k, c in enumerate(cadena):
            o = v.lba_cluster(c) * h9a.SECTOR
            trozo = datos[k * tam_cluster:(k + 1) * tam_cluster]
            img[o:o + len(trozo)] = trozo
        print(f"h10a: {nombre} bytes={len(datos)} clusteres={cadena[0] if cadena else 0}..{cadena[-1] if cadena else 0}"
              f" sha256={hashlib.sha256(datos).hexdigest()}")
    write_image(salida, img)
    print(f"h10a: {salida} sha256={hashlib.sha256(img).hexdigest()}")
    return 0


def main(argv):
    if len(argv) == 3 and argv[1] == "disco":
        return disco(argv[2])
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
