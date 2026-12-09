#!/usr/bin/env python3
"""Disk images of the H9 R1 probe (Spec H9, R1).

Usage:
  h9_imagen.py base RUTA
  h9_imagen.py vmdk RUTA_IMG RUTA_VMDK
  h9_imagen.py comprobar RUTA_IMG RUTA_BASE FUENTE

base creates a raw image of SECTORES sectors of 512 bytes (16 cylinders of
255 heads and 63 sectors, about 125.5 MiB): zeros, except LBA 1024 to 1087,
which carry the host pattern (source 0). vmdk writes a VMDK descriptor of
type monolithicFlat for that raw file (for Fusion and VirtualBox; the extent
is the base name, so the descriptor goes next to the image). comprobar
checks an image after a run of the probe: LBA 2048 to 2111 must carry the
pattern of FUENTE (1 the probe in A, 2 the probe in B), and every other
sector must be equal to RUTA_BASE. Exits with 0 if everything matches.

The pattern is the one of test/h9/arch/x86_64/sonda.c: «OS2SEL4H», «9», the
source, the LBA in little endian (4 bytes), then (j * 7 + lba * 13 + source
* 101) mod 256 for byte j.
"""

import sys
from pathlib import Path

SECTOR = 512
CILINDROS, CABEZAS, SECTORES_PISTA = 16, 255, 63
SECTORES = CILINDROS * CABEZAS * SECTORES_PISTA
LBA_HOST, N_HOST = 1024, 64
LBA_PROBE, N_PROBE = 2048, 64


def patron(lba, fuente):
    b = bytearray(SECTOR)
    b[0:8] = b"OS2SEL4H"
    b[8] = ord("9")
    b[9] = fuente
    b[10:14] = lba.to_bytes(4, "little")
    for j in range(14, SECTOR):
        b[j] = (j * 7 + lba * 13 + fuente * 101) & 0xFF
    return bytes(b)


def base(ruta):
    with open(ruta, "wb") as f:
        f.truncate(SECTORES * SECTOR)
        for lba in range(LBA_HOST, LBA_HOST + N_HOST):
            f.seek(lba * SECTOR)
            f.write(patron(lba, 0))
    print(f"h9_imagen: {ruta} sectores={SECTORES} patron_anfitrion={LBA_HOST}..{LBA_HOST + N_HOST - 1}")
    return 0


def vmdk(img, ruta):
    img = Path(img)
    if img.stat().st_size != SECTORES * SECTOR:
        print(f"h9_imagen: {img} no tiene {SECTORES} sectores", file=sys.stderr)
        return 1
    Path(ruta).write_text(f"""# Disk DescriptorFile
version=1
CID=fffffffe
parentCID=ffffffff
createType="monolithicFlat"

# Extent description
RW {SECTORES} FLAT "{img.name}" 0

# The Disk Data Base
#DDB

ddb.virtualHWVersion = "4"
ddb.adapterType = "ide"
ddb.geometry.cylinders = "{CILINDROS}"
ddb.geometry.heads = "{CABEZAS}"
ddb.geometry.sectors = "{SECTORES_PISTA}"
""")
    print(f"h9_imagen: {ruta} -> {img.name}")
    return 0


def comprobar(img, ruta_base, fuente):
    datos, ref = Path(img).read_bytes(), Path(ruta_base).read_bytes()
    fallos = 0
    if len(datos) != len(ref):
        print(f"FALLA  tamaño {len(datos)} distinto del de la base {len(ref)}")
        return 1
    escritos = [lba for lba in range(LBA_PROBE, LBA_PROBE + N_PROBE)
                if datos[lba * SECTOR:(lba + 1) * SECTOR] == patron(lba, fuente)]
    if len(escritos) == N_PROBE:
        print(f"ok     LBA {LBA_PROBE} a {LBA_PROBE + N_PROBE - 1}: patrón de la fuente {fuente} en los {N_PROBE} sectores")
    else:
        fallos += 1
        print(f"FALLA  LBA {LBA_PROBE} a {LBA_PROBE + N_PROBE - 1}: {len(escritos)} de {N_PROBE} con el patrón de la fuente {fuente}")
    otros = [lba for lba in range(SECTORES) if not LBA_PROBE <= lba < LBA_PROBE + N_PROBE
             and datos[lba * SECTOR:(lba + 1) * SECTOR] != ref[lba * SECTOR:(lba + 1) * SECTOR]]
    if otros:
        fallos += 1
        print(f"FALLA  {len(otros)} sectores fuera de la zona de la sonda distintos de la base; primeros {otros[:8]}")
    else:
        print(f"ok     los otros {SECTORES - N_PROBE} sectores son iguales a la base (incluido el patrón del anfitrión)")
    return 1 if fallos else 0


def main(a):
    if len(a) == 2 and a[0] == "base":
        return base(a[1])
    if len(a) == 3 and a[0] == "vmdk":
        return vmdk(a[1], a[2])
    if len(a) == 4 and a[0] == "comprobar" and a[3] in ("1", "2"):
        return comprobar(a[1], a[2], int(a[3]))
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
