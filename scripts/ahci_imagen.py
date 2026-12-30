#!/usr/bin/env python3
"""Disk image of the AHCI probe (Spec SB, 4.3 and 4.4).

Usage:
  ahci_imagen.py base RUTA
  ahci_imagen.py comprobar RUTA

base writes a raw image of the size of scripts/h9_imagen.py: zeros, except LBA
1024 to 9215, with the pattern of the host (source 0). comprobar builds the image
that a whole run must leave, and compares every sector: the probe writes only
between LBA 16384 and 41087, with its three sources. Exits with 0 if it is equal.

The layout and the pattern are those of test/ahci/ahci.h and command.c.
"""

import sys

from h9_imagen import SECTOR, SECTORES, patron

LBA_HOST, N_HOST = 1024, 8192
LBA_WRITE, N_WRITE = 16384, 24704
REPETICIONES, TAMANOS = 64, (512, 4096, 16384, 65536)
SERIE = REPETICIONES * sum(TAMANOS) // SECTOR
# First sector, sectors and source: by polling, by interrupt, and step 5.
ESCRITOS = ((LBA_WRITE, SERIE, 1), (LBA_WRITE + 12288, SERIE, 2), (LBA_WRITE + 24576, 128, 3))


def base(ruta):
    with open(ruta, "wb") as f:
        f.truncate(SECTORES * SECTOR)
        f.seek(LBA_HOST * SECTOR)
        for lba in range(LBA_HOST, LBA_HOST + N_HOST):
            f.write(patron(lba, 0))
    print(f"ahci_imagen: {ruta} sectores={SECTORES} patron_anfitrion={LBA_HOST}..{LBA_HOST + N_HOST - 1}")
    return 0


def esperado(lba):
    if LBA_HOST <= lba < LBA_HOST + N_HOST:
        return patron(lba, 0)
    for desde, n, fuente in ESCRITOS:
        if desde <= lba < desde + n:
            return patron(lba, fuente)
    return bytes(SECTOR)


def comprobar(ruta):
    dentro, fuera, total = [], [], 0
    with open(ruta, "rb") as f:
        for lba in range(SECTORES):
            total += 1
            if f.read(SECTOR) != esperado(lba):
                (dentro if LBA_WRITE <= lba < LBA_WRITE + N_WRITE else fuera).append(lba)
        sobra = f.read(1)
    for distintos, que in ((dentro, f"los {N_WRITE} sectores del rango de la sonda tienen lo esperado"),
                           (fuera, f"los otros {SECTORES - N_WRITE} sectores no cambiaron")):
        if distintos:
            print(f"FALLA  {que}: {len(distintos)} distintos, primeros {distintos[:8]}")
        else:
            print(f"ok     {que}")
    if sobra:
        print("FALLA  la imagen creció")
    return 1 if dentro or fuera or sobra else 0


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) == 2 and a[0] in ("base", "comprobar"):
        sys.exit(base(a[1]) if a[0] == "base" else comprobar(a[1]))
    sys.exit(__doc__)
