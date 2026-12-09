#!/usr/bin/env python3
"""Clean template of H9a (Spec H9, section «H9a», «Plantilla»; D-329, D-330).

Usage:
  h9a_plantilla.py ceros RUTA_IMG
  h9a_plantilla.py vmdk RUTA_IMG RUTA_VMDK
  h9a_plantilla.py conocidos DIR

ceros creates a raw image of SECTORES sectors of 512 bytes, all zero: the
same size as the H9 R1 image (16 cylinders of 255 heads and 63 sectors).
vmdk writes a VMDK descriptor of type monolithicFlat for that file, with the
geometry 255/16/63 that VirtualBox left in the R1 descriptor (R1 report,
section 8.3). conocidos writes the known files that are copied to the
volume from the host (D-330): their content is generated here, never taken
from ArcaOS.
"""

import sys
from pathlib import Path

SECTOR = 512
SECTORES = 16 * 255 * 63
GEOMETRIA = (255, 16, 63)

# Known files: name -> content. All plain ASCII with CRLF line ends, so
# that TYPE shows them in ArcaOS.
#  - H9A.TXT: one short line, fits in one cluster.
#  - VARIOS.TXT: 700 numbered lines of 32 bytes (22 400 bytes), several
#    clusters; every line differs, so a lost or reordered cluster shows.
#  - NOMBRE-LARGO-H9A.TXT: not an 8.3 name, so that COPY to FAT keeps the
#    long name in «EA DATA. SF» (observed in R1 for CHK-HPFS2.TXT).


def conocidos_contenido():
    varios = b"".join(f"os2sel4 H9a VARIOS linea {i:05d}\r\n".encode() for i in range(1, 701))
    assert len(varios) == 700 * 32
    return {
        "H9A.TXT": b"os2sel4 H9a R1: archivo conocido corto\r\n",
        "VARIOS.TXT": varios,
        "NOMBRE-LARGO-H9A.TXT": b"os2sel4 H9a R1: archivo con nombre largo\r\n",
    }


def ceros(ruta):
    ruta = Path(ruta)
    if ruta.exists():
        print(f"h9a_plantilla: {ruta} ya existe; no se sobrescribe", file=sys.stderr)
        return 1
    with open(ruta, "wb") as f:
        f.truncate(SECTORES * SECTOR)
    print(f"h9a_plantilla: {ruta} sectores={SECTORES} (ceros)")
    return 0


def vmdk(img, ruta):
    img = Path(img)
    if img.stat().st_size != SECTORES * SECTOR:
        print(f"h9a_plantilla: {img} no tiene {SECTORES} sectores", file=sys.stderr)
        return 1
    c, h, s = GEOMETRIA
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
ddb.geometry.cylinders = "{c}"
ddb.geometry.heads = "{h}"
ddb.geometry.sectors = "{s}"
""")
    print(f"h9a_plantilla: {ruta} -> {img.name} geometria={c}/{h}/{s}")
    return 0


def conocidos(d):
    d = Path(d)
    d.mkdir(parents=True, exist_ok=True)
    for nombre, datos in conocidos_contenido().items():
        (d / nombre).write_bytes(datos)
        print(f"h9a_plantilla: {d / nombre} bytes={len(datos)}")
    return 0


def main(a):
    if len(a) == 2 and a[0] == "ceros":
        return ceros(a[1])
    if len(a) == 3 and a[0] == "vmdk":
        return vmdk(a[1], a[2])
    if len(a) == 2 and a[0] == "conocidos":
        return conocidos(a[1])
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
