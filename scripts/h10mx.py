#!/usr/bin/env python3
"""Disk of the contrast image h10mx (Spec H10, «Maintenance after H10c», item
3; D-203, precisions of 21 and 22 December 2026; test/h10mx/README.md).

Usage:
  h10mx.py disco SALIDA

disco builds, from the H9 template (test/fixtures/h9/plantilla, checked
against its SHA-256), the FAT16 disk of h10mx, which the image maps as C: and
as E:. It writes the directories and files with the class Disco of
scripts/h10b.py, so its lines start with «h10b:».

\\H10PC holds what the two ArcaOS sessions before H10c had before H10EXE2 and
H10EXE3 ran (docs/investigacion/h10/2026-12-20-pre-h10c/arcaos.md and
2026-12-21-pre-h10c-2/arcaos.md): the binaries of out/s0/h10pc/ and
out/s0/h10pc2/ that the two probes run, the same bytes that ran in ArcaOS,
with H10EXE3M.EXE (out/s0/h10mx/) in place of H10EXE3.EXE, and the
directories that the probes create with DosCreateDir, which is a provisional
entry in os2sel4 (precision 7 of D-344): X, MJ, Y, MK, MK\\H10MK.DLL, MT, MV
and MW. The probes create every other file themselves.

\\H10MX holds the cases of H10MX.EXE: BIN\\PROG.EXE (H10KID.EXE of
out/s0/h10/), the directory D\\PROG.EXE, M\\PROG.EXE (128 bytes, «LX» and
zeros: 193), L\\PROG.EXE (H10KID.EXE with the mark of the injected read
failure at the start of its second sector, as E:\\FALLA.EXE of
scripts/h10a.py: 21) and W\\PROG.EXE (H10KID.EXE, which H10MX.EXE opens for
writing: 32). It prints one line per directory and file and the SHA-256 of
the image.
"""

import hashlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h10a  # noqa: E402
import h10b  # noqa: E402

RAIZ = Path(__file__).resolve().parent.parent
S0 = RAIZ / "out/s0"
# (parent, name) in creation order; the parent "" is the root.
DIRECTORIOS = (("", "H10PC"), ("H10PC", "MA"), ("H10PC", "MF"), ("H10PC", "MS"),
               ("H10PC", "X"), ("H10PC", "MJ"), ("H10PC", "Y"), ("H10PC", "MK"), ("H10PC\\MK", "H10MK.DLL"),
               ("H10PC", "MT"), ("H10PC", "MV"), ("H10PC", "MW"),
               ("", "H10MX"), ("H10MX", "BIN"), ("H10MX", "D"), ("H10MX\\D", "PROG.EXE"),
               ("H10MX", "M"), ("H10MX", "L"), ("H10MX", "W"))
# (directory, name, source) of the probes and of what they run.
SONDAS = (("H10PC", "H10EXE2.EXE", "h10pc/H10EXE2.EXE"), ("H10PC", "H10EXE3M.EXE", "h10mx/H10EXE3M.EXE"),
          ("H10PC", "H10XD.EXE", "h10pc/H10XD.EXE"), ("H10PC", "H10XI.EXE", "h10pc/H10XI.EXE"),
          ("H10PC", "H10XC.EXE", "h10pc/H10XC.EXE"), ("H10PC", "H10XS.EXE", "h10pc/H10XS.EXE"),
          ("H10PC", "H10XJ.EXE", "h10pc/H10XJ.EXE"), ("H10PC", "H10XK.EXE", "h10pc2/H10XK.EXE"),
          ("H10PC", "H10XT.EXE", "h10pc2/H10XT.EXE"), ("H10PC", "H10XV.EXE", "h10pc2/H10XV.EXE"),
          ("H10PC", "H10XW.EXE", "h10pc2/H10XW.EXE"),
          ("H10PC\\MA", "H10MA.DLL", "h10pc/MA/H10MA.DLL"), ("H10PC\\MF", "H10MF.DLL", "h10pc/MF/H10MF.DLL"),
          ("H10PC\\MS", "H10MS.DLL", "h10pc/MS/H10MS.DLL"))


def disco(salida):
    img, esperado = h9a.leer_plantilla(h10b.PLANTILLA)
    if hashlib.sha256(img).hexdigest() != esperado:
        print("h10mx: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    kid = (S0 / "h10/H10KID.EXE").read_bytes()
    falla = bytearray(kid)
    if len(falla) < 2 * h9a.SECTOR:
        raise SystemExit("h10mx: H10KID.EXE es menor que dos sectores")
    falla[h9a.SECTOR:h9a.SECTOR + len(h10a.MARCA)] = h10a.MARCA
    d = h10b.Disco(bytearray(img))
    for padre, nombre in DIRECTORIOS:
        d.directorio(padre, nombre)
    for padre, nombre, fuente in SONDAS:
        d.archivo(padre, nombre, (S0 / fuente).read_bytes())
    d.archivo("H10MX\\BIN", "PROG.EXE", kid)
    d.archivo("H10MX\\M", "PROG.EXE", b"LX" + bytes(126))
    d.archivo("H10MX\\L", "PROG.EXE", bytes(falla))
    d.archivo("H10MX\\W", "PROG.EXE", kid)
    Path(salida).write_bytes(d.img)
    print(f"h10mx: {salida} sha256={hashlib.sha256(d.img).hexdigest()}")
    return 0


def main(argv):
    if len(argv) == 3 and argv[1] == "disco":
        return disco(argv[2])
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
