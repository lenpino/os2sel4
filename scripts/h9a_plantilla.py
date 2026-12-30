#!/usr/bin/env python3
"""Clean template of H9a (Spec H9, section «H9a», «Plantilla»; D-329, D-330).

Usage:
  h9a_plantilla.py ceros RUTA_IMG
  h9a_plantilla.py vmdk RUTA_IMG RUTA_VMDK
  h9a_plantilla.py conocidos DIR
  h9a_plantilla.py extraer RUTA_IMG DIR_PLANTILLA
  h9a_plantilla.py reconstruir DIR_PLANTILLA RUTA_IMG
  h9a_plantilla.py comprobar DIR_PLANTILLA DIR_CONOCIDOS

ceros creates a raw image of SECTORES sectors of 512 bytes, all zero: the
same size as the H9 R1 image (16 cylinders of 255 heads and 63 sectors).
vmdk writes a VMDK descriptor of type monolithicFlat for that file, with the
geometry 255/16/63 that VirtualBox left in the R1 descriptor (R1 report,
section 8.3). conocidos writes the known files that are copied to the
volume from the host (D-330): their content is generated here, never taken
from ArcaOS.

extraer reads the image returned from ArcaOS (never writes it) and writes
the sparse template to DIR_PLANTILLA: the sectors that are not all zero,
after zeroing bytes 0x3E to 0x1FD (the boot code) of the boot sector of the
partition. It also writes the SHA-256 of the reconstructed image and the
list of authorized sectors (Spec H9, H9a, «Prueba integrada», 1).
reconstruir writes the full image from the template and checks its SHA-256.
comprobar checks the template: the reconstruction and its SHA-256, that
every sector belongs to a known zone and carries no boot code, that the
known files are intact, that «EA DATA. SF» is present, and that the
authorized sectors are free and zero. Exits with 0 if everything holds.

The field positions used here (partition entry, BPB, directory entry)
come from the observation of the R1 images (R1 report, sections 6.4, 8 and
9; SG244592.PDF, section 3.8.4, for the division of sector 0), not from a
complete specification.
"""

import hashlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sparse_image import write_image  # noqa: E402

SECTOR = 512
SECTORES = 16 * 255 * 63
GEOMETRIA = (255, 16, 63)

# Boot code of the boot sector of the partition: zeroed in the template
# (D-329, 1; Spec H9, H9a, «Plantilla», 2). The signature stays.
CODIGO_ARRANQUE = (0x3E, 0x1FE)
# Sector 0: code area (bytes 0 to 445), then the partition table at 446 and
# the signature at 510 (SG244592.PDF, 3.8.4). R1 saw only two non-zero
# bytes in the code area, at 444 and 445 (0x33 0xCC), of unknown meaning;
# the check allows exactly those positions.
MBR_CODIGO_PERMITIDO = (444, 446)
LBA_LVM = 62

# Authorized sectors: the 16 consecutive free clusters starting at the first
# free cluster at or after AUTORIZADOS_DESDE. Far from the used clusters, so
# that a later copy of known files does not need them.
AUTORIZADOS_DESDE = 1024
AUTORIZADOS_CLUSTERES = 16

# Known file on the volume -> known file in the repository. COPY in 4OS2
# shortened the long name to NOMBRE-L.TXT (H9a R1 report).
NOMBRES_EN_VOLUMEN = {
    "H9A.TXT": "H9A.TXT",
    "VARIOS.TXT": "VARIOS.TXT",
    "NOMBRE-L.TXT": "NOMBRE-LARGO-H9A.TXT",
}
EA_DATA = b"EA DATA  SF"  # «EA DATA. SF» in 8.3 form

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


# ---- volume layout (as observed in R1 and in this image)

def sector(img, lba):
    return img[lba * SECTOR:(lba + 1) * SECTOR]


class Volumen:
    """FAT16 layout of the partition in entry 0 of sector 0."""

    def __init__(self, img):
        m = sector(img, 0)
        self.p_lba, self.p_n = struct.unpack("<II", m[454:462])
        bs = sector(img, self.p_lba)
        (bps, self.spc, res, self.nfat, self.nroot, cs, _media, self.spf, _spt, _heads,
         _hidden, cl) = struct.unpack("<HBHBHHBHHHII", bs[11:36])
        if bps != SECTOR:
            raise ValueError(f"bytes por sector {bps}")
        total = cs or cl
        self.fat1 = self.p_lba + res
        self.root = self.fat1 + self.nfat * self.spf
        self.nroot_sec = (self.nroot * 32 + SECTOR - 1) // SECTOR
        self.data = self.root + self.nroot_sec
        self.clusters = (total - res - self.nfat * self.spf - self.nroot_sec) // self.spc
        fat = img[self.fat1 * SECTOR:(self.fat1 + self.spf) * SECTOR]
        self.fat = fat
        self.fats_iguales = all(
            img[(self.fat1 + k * self.spf) * SECTOR:(self.fat1 + (k + 1) * self.spf) * SECTOR] == fat
            for k in range(self.nfat))
        self.img = img

    def entrada(self, c):
        return struct.unpack("<H", self.fat[2 * c:2 * c + 2])[0]

    def cadena(self, c):
        out = []
        while 2 <= c < 0xFFF8 and len(out) <= self.clusters:
            out.append(c)
            c = self.entrada(c)
        return out

    def lba_cluster(self, c):
        return self.data + (c - 2) * self.spc

    def raiz(self):
        """Yields (raw 32-byte entry, 8.3 name, first cluster, size)."""
        for i in range(self.nroot):
            o = self.root * SECTOR + 32 * i
            e = self.img[o:o + 32]
            if e[0] == 0:
                return
            nombre = e[:8].decode("latin-1").rstrip() + "." + e[8:11].decode("latin-1").rstrip()
            yield e, nombre, struct.unpack("<H", e[26:28])[0], struct.unpack("<I", e[28:32])[0]

    def leer(self, c, size):
        return b"".join(sector(self.img, self.lba_cluster(k) + j)
                        for k in self.cadena(c) for j in range(self.spc))[:size]

    def libres_desde(self, desde, n):
        """First run of n consecutive free clusters starting at or after desde."""
        c = desde
        while c + n <= self.clusters + 2:
            if all(self.entrada(c + k) == 0 for k in range(n)):
                return c
            c += 1
        raise ValueError("no hay clústeres libres suficientes")


def autorizados(v):
    c = v.libres_desde(AUTORIZADOS_DESDE, AUTORIZADOS_CLUSTERES)
    return v.lba_cluster(c), AUTORIZADOS_CLUSTERES * v.spc, c


# ---- template files

def rangos(ids):
    r = []
    for i in ids:
        if r and i == r[-1][0] + r[-1][1]:
            r[-1][1] += 1
        else:
            r.append([i, 1])
    return r


def extraer(ruta_img, d):
    img = bytearray(Path(ruta_img).read_bytes())
    if len(img) != SECTORES * SECTOR:
        print(f"h9a_plantilla: {ruta_img} no tiene {SECTORES} sectores", file=sys.stderr)
        return 1
    v = Volumen(bytes(img))
    a, z = CODIGO_ARRANQUE
    o = v.p_lba * SECTOR
    img[o + a:o + z] = bytes(z - a)
    img = bytes(img)
    usados = [i for i in range(SECTORES) if any(sector(img, i))]
    d = Path(d)
    d.mkdir(parents=True, exist_ok=True)
    (d / "sectores.bin").write_bytes(b"".join(sector(img, i) for i in usados))
    lineas = [f"# Sparse template of H9a (scripts/h9a_plantilla.py). Every other sector is zero.",
              f"# Line «LBA N»: N sectors from LBA, stored in that order in sectores.bin.",
              f"sectores {SECTORES}"]
    lineas += [f"{lba} {n}" for lba, n in rangos(usados)]
    (d / "indice.txt").write_text("\n".join(lineas) + "\n")
    (d / "sha256.txt").write_text(hashlib.sha256(img).hexdigest() + "  imagen reconstruida\n")
    lba, n, c = autorizados(v)
    (d / "autorizados.txt").write_text(
        "# Authorized sectors of the integrated test of H9a (Spec H9, H9a, «Prueba integrada», 1):\n"
        f"# the {AUTORIZADOS_CLUSTERES} consecutive free clusters from the first free cluster at or after\n"
        f"# {AUTORIZADOS_DESDE}. Expected content: zero. LBA is absolute; relative is from the\n"
        "# start of the partition.\n"
        f"particion {v.p_lba} {v.p_n}\n"
        f"cluster {c} {AUTORIZADOS_CLUSTERES}\n"
        f"absoluto {lba} {n}\n"
        f"relativo {lba - v.p_lba} {n}\n")
    print(f"h9a_plantilla: {d} sectores_no_cero={len(usados)} rangos={len(rangos(usados))} "
          f"sha256={hashlib.sha256(img).hexdigest()} autorizados={lba}+{n}")
    return 0


def leer_plantilla(d):
    d = Path(d)
    datos = (d / "sectores.bin").read_bytes()
    lineas = [l.split() for l in (d / "indice.txt").read_text().splitlines()
              if l.strip() and not l.startswith("#")]
    assert lineas[0][0] == "sectores"
    total = int(lineas[0][1])
    img = bytearray(total * SECTOR)
    o = 0
    for lba, n in ((int(a), int(b)) for a, b in lineas[1:]):
        img[lba * SECTOR:(lba + n) * SECTOR] = datos[o:o + n * SECTOR]
        o += n * SECTOR
    if o != len(datos):
        raise ValueError("sectores.bin no coincide con indice.txt")
    esperado = (d / "sha256.txt").read_text().split()[0]
    return bytes(img), esperado


def leer_autorizados(d):
    campos = {l.split()[0]: tuple(int(x) for x in l.split()[1:])
              for l in (Path(d) / "autorizados.txt").read_text().splitlines()
              if l.strip() and not l.startswith("#")}
    return campos


def reconstruir(d, ruta):
    img, esperado = leer_plantilla(d)
    h = hashlib.sha256(img).hexdigest()
    if h != esperado:
        print(f"h9a_plantilla: SHA-256 {h} distinto del registrado {esperado}", file=sys.stderr)
        return 1
    write_image(ruta, img)
    print(f"h9a_plantilla: {ruta} sha256={h}")
    return 0


def comprobaciones(d, dir_conocidos):
    """Returns a list of (ok, message)."""
    out = []
    ok = lambda c, m: out.append((bool(c), m))
    img, esperado = leer_plantilla(d)
    h = hashlib.sha256(img).hexdigest()
    ok(h == esperado, f"la reconstrucción tiene el SHA-256 registrado ({h})")
    ok(len(img) == SECTORES * SECTOR, f"la reconstrucción tiene {SECTORES} sectores")
    v = Volumen(img)

    m = sector(img, 0)
    a, z = MBR_CODIGO_PERMITIDO
    ok(not any(m[:a]) and m[510:512] == b"\x55\xaa",
       "sector 0: bytes 0 a 443 en cero (sin código de arranque) y firma 0x55AA")
    bs = sector(img, v.p_lba)
    a2, z2 = CODIGO_ARRANQUE
    ok(not any(bs[a2:z2]) and bs[510:512] == b"\x55\xaa",
       f"sector de arranque de la partición (LBA {v.p_lba}): bytes 0x3E a 0x1FD en cero y firma 0x55AA")
    ok(v.fats_iguales, f"las {v.nfat} FAT son iguales")

    # Every non-zero sector must belong to a known zone.
    zonas = {0: "MBR", LBA_LVM: "LVM", v.p_lba: "sector de arranque"}
    for i in range(v.fat1, v.root):
        zonas[i] = "FAT"
    for i in range(v.root, v.data):
        zonas[i] = "directorio raíz"
    conocidos_repo = {n: (Path(dir_conocidos) / n).read_bytes() for n in NOMBRES_EN_VOLUMEN.values()}
    vistos, ea = set(), None
    usados = set()
    for e, nombre, c, size in v.raiz():
        cad = v.cadena(c)
        usados.update(cad)
        for k in cad:
            for j in range(v.spc):
                zonas[v.lba_cluster(k) + j] = nombre
        if e[:11] == EA_DATA:
            ea = v.leer(c, size)
            ok(e[11] == 0x27, f"«EA DATA. SF»: atributos 0x27, como en R1 (0x{e[11]:02x})")
            continue
        repo = NOMBRES_EN_VOLUMEN.get(nombre)
        ok(repo is not None, f"{nombre}: es un archivo conocido")
        if repo is not None:
            vistos.add(nombre)
            ok(v.leer(c, size) == conocidos_repo[repo],
               f"{nombre}: contenido idéntico a test/fixtures/h9/conocidos/{repo}")
    ok(vistos == set(NOMBRES_EN_VOLUMEN), "los tres archivos conocidos están en el volumen")
    huerfanos = [c for c in range(2, v.clusters + 2) if v.entrada(c) and c not in usados]
    ok(not huerfanos, f"todo clúster ocupado pertenece a una entrada del directorio raíz ({len(huerfanos)} sin dueño)")
    fuera = [i for i in range(SECTORES) if any(sector(img, i)) and i not in zonas]
    ok(not fuera, f"todo sector distinto de cero está en una zona conocida ({len(fuera)} fuera; primeros {fuera[:4]})")
    ok(ea is not None and b".LONGNAME" in ea and b"NOMBRE-LARGO-H9A.TXT" in ea,
       "«EA DATA. SF» existe y contiene .LONGNAME con NOMBRE-LARGO-H9A.TXT (D-330)")

    au = leer_autorizados(d)
    lba, n = au["absoluto"]
    c0, nc = au["cluster"]
    ok(au["particion"] == (v.p_lba, v.p_n) and au["relativo"] == (lba - v.p_lba, n),
       "autorizados.txt: partición y LBA relativo coherentes con el MBR")
    ok(v.lba_cluster(c0) == lba and nc * v.spc == n, "autorizados.txt: LBA y número de sectores de los clústeres")
    ok(all(v.entrada(c) == 0 for c in range(c0, c0 + nc)), f"clústeres {c0} a {c0 + nc - 1} libres en la FAT")
    ok(v.data <= lba and lba + n <= v.p_lba + v.p_n and not any(i in zonas for i in range(lba, lba + n)),
       f"LBA {lba} a {lba + n - 1}: en el área de datos, fuera de FAT, directorios, MBR y LVM")
    ok(not any(img[lba * SECTOR:(lba + n) * SECTOR]), f"LBA {lba} a {lba + n - 1}: contenido cero")
    return out


def comprobar(d, dir_conocidos):
    res = comprobaciones(d, dir_conocidos)
    for bien, m in res:
        print(("ok     " if bien else "FALLA  ") + m)
    return 0 if all(b for b, _ in res) else 1


def main(a):
    if len(a) == 2 and a[0] == "ceros":
        return ceros(a[1])
    if len(a) == 3 and a[0] == "vmdk":
        return vmdk(a[1], a[2])
    if len(a) == 2 and a[0] == "conocidos":
        return conocidos(a[1])
    if len(a) == 3 and a[0] == "extraer":
        return extraer(a[1], a[2])
    if len(a) == 3 and a[0] == "reconstruir":
        return reconstruir(a[1], a[2])
    if len(a) == 3 and a[0] == "comprobar":
        return comprobar(a[1], a[2])
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
