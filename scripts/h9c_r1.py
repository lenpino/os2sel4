#!/usr/bin/env python3
"""Copies and analysis of the H9c R1 probe in ArcaOS (Spec H9, «H9c», R1; D-333, 4, 6 and 9).

Usage:
  h9c_r1.py preparar DIR
  h9c_r1.py alargar RUTA_IMG
  h9c_r1.py analizar RUTA_IMG [MANIFIESTO]

preparar reconstructs the H9 template (test/fixtures/h9/plantilla/) four
times in DIR: copia-af/h9c-af.img (cases a to f), copia-g/h9c-g.img (case
g), copia-x/h9c-x.img (the crafted copy) and h9c-reconstruida.img (a
read-only reference, never attached), with a VMDK descriptor beside each
copy. It refuses to overwrite an existing DIR. On copia-x it then applies
alargar.

alargar lengthens the cluster chain of H9A.TXT (40 bytes, one cluster) by
the two first free clusters of the volume, in every FAT copy, and fills
those clusters with a known text, so that a read beyond the size would show
in the hash. The directory entry (size 40) does not change. Only for the
crafted copy: the chain is then longer than the file size, the fourth
unconfirmed choice of lib/files/fat16.c (row «H9b R2: rules of
lib/files/fat16.c» of docs/fuentes.md).

analizar reads an image returned from ArcaOS (never writes it) and prints,
against the template: the sectors that changed, by zone; every directory
entry of the root and of its subdirectories, field by field (name bytes and
case, attribute, byte 0x0C, creation, access and write dates and times,
word 0x14, first cluster, size); every chain and whether its length fits
the size; whether the FAT copies are equal; clusters in use that no entry
reaches, and clusters reached twice; the SHA-256 and the count of zero
bytes of each file; and, with MANIFIESTO (the output of H9COS2.EXE), the
SHA-256 of each file read back against the content in the image.

This is the analysis of R1, read from the template and the positions of
docs/fuentes.md (rows «Directory entry of 32 bytes», «FAT16 entries» and
«Regions of the volume»). It is not the host consistency checker of R2
(D-333, 6), which is written in R2 on its own from misc/fatspec.pdf.
"""

import hashlib
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402

RAIZ = Path(__file__).resolve().parent.parent
PLANTILLA = RAIZ / "test/fixtures/h9/plantilla"
SECTOR = h9a.SECTOR
EXTRA = 2                      # clusters added to the chain of H9A.TXT
NOMBRE_ALARGADO = b"H9A     TXT"


def texto_extra(cluster, n):
    linea = f"os2sel4 H9c R1: cluster {cluster:05d} beyond the size of H9A.TXT\r\n".encode()
    return (linea * (n // len(linea) + 1))[:n]


def poner_fat(img, v, c, valor):
    for k in range(v.nfat):
        o = (v.fat1 + k * v.spf) * SECTOR + 2 * c
        img[o:o + 2] = struct.pack("<H", valor)


def alargar_bytes(img):
    """Returns (new image, chain) with the chain of H9A.TXT lengthened."""
    img = bytearray(img)
    v = h9a.Volumen(bytes(img))
    entrada = [x for x in v.raiz() if x[0][:11] == NOMBRE_ALARGADO]
    if len(entrada) != 1:
        raise ValueError("H9A.TXT no está una sola vez en la raíz")
    _, _, primero, size = entrada[0]
    cadena = v.cadena(primero)
    if len(cadena) != 1 or size > v.spc * SECTOR:
        raise ValueError(f"H9A.TXT no ocupa un solo clúster: {cadena}")
    libres = [c for c in range(2, v.clusters + 2) if v.entrada(c) == 0][:EXTRA]
    nueva = cadena + libres
    for a, b in zip(nueva, nueva[1:]):
        poner_fat(img, v, a, b)
    poner_fat(img, v, nueva[-1], 0xFFFF)
    for c in libres:
        o = v.lba_cluster(c) * SECTOR
        n = v.spc * SECTOR
        if any(img[o:o + n]):
            raise ValueError(f"el clúster libre {c} no es cero")
        img[o:o + n] = texto_extra(c, n)
    return bytes(img), nueva


def preparar(d):
    d = Path(d)
    if d.exists():
        print(f"h9c_r1: {d} ya existe; no se sobrescribe", file=sys.stderr)
        return 1
    img, esperado = h9a.leer_plantilla(PLANTILLA)
    if hashlib.sha256(img).hexdigest() != esperado:
        print("h9c_r1: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    d.mkdir(parents=True)
    (d / "h9c-reconstruida.img").write_bytes(img)
    print(f"h9c_r1: {d / 'h9c-reconstruida.img'} sha256={esperado}")
    for nombre in ("af", "g", "x"):
        sub = d / f"copia-{nombre}"
        sub.mkdir()
        ruta = sub / f"h9c-{nombre}.img"
        datos = img
        if nombre == "x":
            datos, cadena = alargar_bytes(img)
            print(f"h9c_r1: {ruta}: cadena de H9A.TXT {cadena}, tamaño 40 sin cambio")
        ruta.write_bytes(datos)
        if h9a.vmdk(ruta, sub / f"h9c-{nombre}.vmdk") != 0:
            return 1
        print(f"h9c_r1: {ruta} sha256={hashlib.sha256(datos).hexdigest()}")
    return 0


def alargar(ruta):
    ruta = Path(ruta)
    datos, cadena = alargar_bytes(ruta.read_bytes())
    ruta.write_bytes(datos)
    print(f"h9c_r1: {ruta}: cadena de H9A.TXT {cadena}; sha256={hashlib.sha256(datos).hexdigest()}")
    return 0


# ---- analysis

def fecha(v):
    return f"{1980 + (v >> 9):04d}-{(v >> 5) & 0xF:02d}-{v & 0x1F:02d}"


def hora(v):
    return f"{v >> 11:02d}:{(v >> 5) & 0x3F:02d}:{2 * (v & 0x1F):02d}"


def zona(v, lba):
    if lba == 0:
        return "MBR"
    if lba < v.p_lba:
        return f"antes de la partición (LBA {lba})"
    if lba == v.p_lba:
        return "sector de arranque"
    if lba < v.fat1:
        return "reservado"
    if lba < v.root:
        return f"FAT{1 + (lba - v.fat1) // v.spf}"
    if lba < v.data:
        return "raíz"
    if lba < v.p_lba + v.p_n:
        return "datos"
    return "después de la partición"


def entradas(v, datos, donde):
    """Yields (where, index, raw entry) of the used entries of a directory."""
    for i in range(len(datos) // 32):
        e = datos[32 * i:32 * i + 32]
        if e[0] == 0:
            return
        yield donde, i, e


def nombre_83(e):
    base = e[:8].rstrip(b" ")
    ext = e[8:11].rstrip(b" ")
    return (base + (b"." + ext if ext else b"")).decode("latin-1")


def describir(e):
    (attr, ntres, decimas, ctime, cdate, adate, w14, wtime, wdate, primero,
     size) = struct.unpack("<BBBHHHHHHHI", e[11:32])
    caso = ("mayúsculas" if not any(0x61 <= b <= 0x7A for b in e[:11]) else "contiene minúsculas")
    return (f"name={e[:11]!r} ({caso}) attr=0x{attr:02X} byte0C=0x{ntres:02X} "
            f"creacion={fecha(cdate)} {hora(ctime)}+{decimas}/100s acceso={fecha(adate)} "
            f"escritura={fecha(wdate)} {hora(wtime)} palabra14=0x{w14:04X} "
            f"primero={primero} size={size}"), attr, primero, size


def leer_cadena(v, cadena):
    return b"".join(h9a.sector(v.img, v.lba_cluster(k) + j) for k in cadena for j in range(v.spc))


def analizar(ruta, manifiesto=None):
    img = Path(ruta).read_bytes()
    ref, _ = h9a.leer_plantilla(PLANTILLA)
    v = h9a.Volumen(img)
    vr = h9a.Volumen(ref)
    print(f"# h9c_r1 analizar {ruta}")
    print(f"sha256={hashlib.sha256(img).hexdigest()}")

    # Sectors that changed against the template, by zone.
    cambios = {}
    for lba in range(len(img) // SECTOR):
        if h9a.sector(img, lba) != h9a.sector(ref, lba):
            cambios.setdefault(zona(v, lba), []).append(lba)
    print(f"sectores distintos de la plantilla: {sum(len(x) for x in cambios.values())}")
    for z, lbas in cambios.items():
        rangos = ", ".join(f"{a}" if n == 1 else f"{a}-{a + n - 1}" for a, n in h9a.rangos(lbas))
        print(f"  {z}: {len(lbas)} ({rangos})")

    # FAT copies.
    print(f"FAT1 = FAT2: {'sí' if v.fats_iguales else 'NO'}")
    if not v.fats_iguales:
        f2 = img[(v.fat1 + v.spf) * SECTOR:(v.fat1 + 2 * v.spf) * SECTOR]
        dif = [i // 2 for i in range(0, len(v.fat), 2) if v.fat[i:i + 2] != f2[i:i + 2]]
        print(f"  entradas distintas: {dif[:40]}{' ...' if len(dif) > 40 else ''}")
    print(f"FAT[0]=0x{v.entrada(0):04X} FAT[1]=0x{v.entrada(1):04X} "
          f"(plantilla 0x{vr.entrada(0):04X} 0x{vr.entrada(1):04X})")

    # Directory entries, root first, then subdirectories.
    plantilla = {e[:11]: e for _, _, e in entradas(vr, ref[vr.root * SECTOR:vr.data * SECTOR], "raíz")}
    pendientes = [("raíz", img[v.root * SECTOR:v.data * SECTOR])]
    alcanzados = {}
    archivos = {}
    usadas_raiz = 0
    while pendientes:
        donde, datos = pendientes.pop(0)
        print(f"directorio {donde}:")
        for _, i, e in entradas(v, datos, donde):
            if donde == "raíz":
                usadas_raiz += 1
            if e[0] == 0xE5:
                print(f"  [{i}] libre (0xE5)")
                continue
            texto, attr, primero, size = describir(e)
            if donde == "raíz":
                previa = plantilla.get(e[:11])
                estado = "nueva" if previa is None else ("igual" if previa == e else "cambiada")
            else:
                estado = "subdirectorio"
            print(f"  [{i}] {estado}: {texto}")
            if donde == "raíz" and estado == "cambiada":
                campos = [f"0x{k:02X}" for k in range(11, 32) if previa[k] != e[k]]
                print(f"       bytes distintos de la plantilla: {', '.join(campos)}")
            if e[11] == 0x0F or nombre_83(e) in (".", ".."):
                continue
            cadena = v.cadena(primero) if primero else []
            for c in cadena:
                alcanzados.setdefault(c, []).append(f"{donde}/{nombre_83(e)}")
            fin = v.entrada(cadena[-1]) if cadena else None
            if attr & 0x10:
                print(f"       cadena {cadena} (directorio; fin 0x{fin:04X})" if cadena else "       sin cadena")
                pendientes.append((f"{donde}/{nombre_83(e)}", leer_cadena(v, cadena)))
                continue
            necesarios = -(-size // (v.spc * SECTOR))
            ajuste = "coincide" if len(cadena) == necesarios else f"NO coincide ({necesarios} necesarios)"
            fin_txt = f"0x{fin:04X}" if fin is not None else "-"
            print(f"       cadena {h9a.rangos(cadena)} clusteres={len(cadena)} {ajuste}; fin {fin_txt}")
            contenido = leer_cadena(v, cadena)[:size]
            cola = leer_cadena(v, cadena)[size:]
            print(f"       sha256={hashlib.sha256(contenido).hexdigest()} ceros={contenido.count(0)} "
                  f"cola_del_ultimo_cluster: {len(cola)} bytes, {cola.count(0)} ceros")
            archivos[nombre_83(e).upper()] = contenido
            if contenido and contenido.count(0) == len(contenido):
                print("       contenido: todo cero")
            elif contenido:
                print(f"       primeros bytes: {contenido[:48]!r}")
    print(f"entradas usadas en la raíz: {usadas_raiz} de {v.nroot}")

    # Clusters in use that no entry reaches, and clusters reached twice.
    usados = [c for c in range(2, v.clusters + 2) if v.entrada(c) != 0]
    perdidos = [c for c in usados if c not in alcanzados]
    dobles = {c: q for c, q in alcanzados.items() if len(q) > 1}
    print(f"clústeres en uso: {len(usados)}; sin entrada que los alcance: {h9a.rangos(perdidos)}; "
          f"alcanzados dos veces: {dobles or 'ninguno'}")

    if manifiesto:
        print(f"manifiesto {manifiesto}:")
        for l in Path(manifiesto).read_text(errors="replace").splitlines():
            m = re.match(r'H9C (\S+) name="([^"]*)" chunk=\d+ open=0 .* size=(\d+) .*sha256=([0-9a-f]{64})', l)
            if not m:
                continue
            ident, nombre, size, sha = m.groups()
            nombre = nombre.replace("\\x5C", "\\").split("\\")[-1].upper()
            c = archivos.get(nombre)
            if c is None:
                print(f"  {ident}: {nombre} no está en la imagen como archivo")
            else:
                igual = hashlib.sha256(c).hexdigest() == sha and len(c) == int(size)
                print(f"  {ident}: {nombre} size={size} {'igual' if igual else 'DISTINTO'} a la imagen")
    return 0


def main(a):
    if len(a) == 2 and a[0] == "preparar":
        return preparar(a[1])
    if len(a) == 2 and a[0] == "alargar":
        return alargar(a[1])
    if len(a) in (2, 3) and a[0] == "analizar":
        return analizar(*a[1:])
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
