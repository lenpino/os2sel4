#!/usr/bin/env python3
"""Disks, contrast and image checks of the H9c images (Spec H9, «H9c», R3;
D-318, precision of 11 December 2026; D-333; D-334).

Usage:
  h9c.py disco w|x PLANTILLA SALIDA
  h9c.py os2 --arranque1 COM1 --arranque2 COM1
  h9c.py nativo --arranque1 COM2 --arranque2 COM2 [--os2-1 COM1 --os2-2 COM1]
  h9c.py iguales --a COM2 --b COM2 (twice: boot 1 and boot 2 of A and B)
  h9c.py w COM1
  h9c.py x COM1
  h9c.py imagen IMG --modo plantilla|w|x [--manifiesto COM] [--igual IMG] [--comprobador BIN]
  h9c.py preparar DIR

preparar copies, for the ArcaOS session of R3, the images that os2sel4 wrote
in the last runs (out/discos-h9c/: h9c B over the template after boot 2,
h9c B over disk W, h9cn A and h9cn B over the template after boot 2), each
one into its own subdirectory of DIR with a VMDK descriptor, and a fresh copy
of the template for the slack probe (H9CHOL.EXE). It refuses an existing
DIR and prints the SHA-256 of every copy.

disco builds, from the H9 template, the disk W (LLENO.DAT takes every free
cluster of the template but LIBRES_W, so the cases of H9CR3.EXE run near a
full volume) or the disk X (CORRUPTO.TXT, 40 bytes with a chain of three
clusters, the corruption of copy X of H9c R1 on a file of its own).

os2 contrasts the manifest of H9COS2.EXE in B (lines «H9C …» on COM1, boot 1
and boot 2) with the ArcaOS oracle of H9c R1 (H9C-AF.TXT and H9C-V.TXT):
equal except the expected differences of R3 (case f not contrasted; the
replacement of NOMBRE-L.TXT refused with 5, D-334, 6; action of a failed
open). It also checks that what boot 2 reads back equals what boot 1 wrote.

nativo contrasts the native manifest (lines «H9CN …» on COM2) with the
oracle after the map of api/doscalls.toml, and, with --os2-1 and --os2-2,
with the OS/2 manifest of B after the map, every field (action only when
the open succeeded). iguales: native A = native B, every field.

w and x check the lines «H9CR3 …» of disks W and X against the values that
D-255 (1), D-334 (13, 14) and D-128 give (item 3 of R3).

imagen checks an image written by os2sel4: the host checker of
test/comprobador/ (none of its findings, except on disk X the crafted
chain); every file that a manifest says was written holds, in the image,
the content of the manifest; with --igual, the image equals another one
byte for byte.

Exits with 1 if a check fails. One line per check: «ok», «nota» or «FALLA».
"""

import argparse
import hashlib
import re
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
from sparse_image import write_image  # noqa: E402
import h9b_contrastar as h9b  # noqa: E402

RAIZ = Path(__file__).resolve().parent.parent
ORACULO = RAIZ / "docs/investigacion/h9/2026-12-13-h9c-r1"
PLANTILLA = RAIZ / "test/fixtures/h9/plantilla"
SECTOR = h9a.SECTOR
LIBRES_W = 60          # free clusters of disk W: 20 + 20 + 20 for the cases of H9CR3.EXE
TAM_CLUSTER = 2048
NADA = "0xEEEEEEEE"

# ---- disks


def entrada_libre(v, img):
    for i in range(v.nroot):
        o = v.root * SECTOR + 32 * i
        if img[o] in (0, 0xE5):
            return o
    raise ValueError("raíz llena")


def poner_fat(img, v, c, valor):
    for k in range(v.nfat):
        o = (v.fat1 + k * v.spf) * SECTOR + 2 * c
        img[o:o + 2] = struct.pack("<H", valor)


def nuevo_archivo(img, nombre, cadena, size):
    """A new root entry (attribute 0x20, the D-325 date) and its chain in every FAT."""
    v = h9a.Volumen(bytes(img))
    o = entrada_libre(v, img)
    e = bytearray(32)
    e[0:11] = nombre
    e[11] = 0x20
    # Write date and time of D-325, as lib/files/fat16.c (FECHA_D325 0x0021, HORA_D325 0).
    e[22:24] = struct.pack("<H", 0x0000)
    e[24:26] = struct.pack("<H", 0x0021)
    e[26:28] = struct.pack("<H", cadena[0] if cadena else 0)
    e[28:32] = struct.pack("<I", size)
    img[o:o + 32] = e
    for a, b in zip(cadena, cadena[1:]):
        poner_fat(img, v, a, b)
    if cadena:
        poner_fat(img, v, cadena[-1], 0xFFFF)


def disco(modo, plantilla, salida):
    img, esperado = h9a.leer_plantilla(Path(plantilla))
    if hashlib.sha256(img).hexdigest() != esperado:
        print("h9c: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    img = bytearray(img)
    v = h9a.Volumen(bytes(img))
    libres = [c for c in range(2, v.clusters + 2) if v.entrada(c) == 0]
    if modo == "w":
        cadena = libres[:len(libres) - LIBRES_W]
        nuevo_archivo(img, b"LLENO   DAT", cadena, len(cadena) * TAM_CLUSTER)
        texto = f"LLENO.DAT: {len(cadena)} clústeres ({cadena[0]} a {cadena[-1]}), libres {LIBRES_W}"
    else:
        cadena = libres[:3]
        contenido = b"os2sel4 H9c R3: CORRUPTO.TXT, 3 clusters\r\n"[:40]
        nuevo_archivo(img, b"CORRUPTOTXT", cadena, len(contenido))
        o = v.lba_cluster(cadena[0]) * SECTOR
        img[o:o + len(contenido)] = contenido
        texto = f"CORRUPTO.TXT: 40 bytes, cadena {cadena}"
    write_image(salida, img)
    print(f"h9c: {salida}: {texto}; sha256={hashlib.sha256(img).hexdigest()}")
    return 0


# ---- manifests

CAMPO = re.compile(r'(\w+)=("[^"]*"|\S+)')


def manifest_lines(ruta, prefijo):
    """The lines of the manifest with prefix prefijo, each split in at most three parts."""
    for bruta in Path(ruta).read_bytes().decode("latin-1").splitlines():
        linea = bruta.strip("\r").strip()
        if not linea.startswith(prefijo + " "):
            continue
        partes = linea.split(" ", 2)
        if len(partes) > 1 and partes[1] in ("OK", "FALLA"):
            continue   # «H9CN OK <config>» of h9cnper, not a line of the client
        yield linea, partes


def leer(ruta, prefijo):
    """{id: {field: value}}, the order of the ids, the count of lines and the number of «fin»."""
    casos, orden, lineas, fin = {}, [], 0, None
    for linea, partes in manifest_lines(ruta, prefijo):
        lineas += 1
        if partes[1] == "fin":
            fin = int(linea.split("=")[1])
            continue
        if partes[1] == "inicio":
            continue
        casos[partes[1]] = {k: v.strip('"') for k, v in CAMPO.findall(partes[2] if len(partes) > 2 else "")}
        orden.append(partes[1])
    return casos, orden, lineas, fin


class Res(h9b.Resultado):
    pass


def completo(res, nombre, ruta, prefijo):
    """The cases of a manifest that runs from «inicio», its first line, to
    «fin», its last one, with the count of «fin» and no repeated case
    (BUG-024: a manifest without «inicio», or with a case after «fin», fails)."""
    casos, orden, lineas, fin = leer(ruta, prefijo)
    kinds = [partes[1] if len(partes) > 1 else "" for _, partes in manifest_lines(ruta, prefijo)]
    for i in h9b.repetidos(orden):
        res.falla(f"{nombre}: el caso {i} aparece {orden.count(i)} veces")
    if not kinds or kinds[0] != "inicio":
        res.falla(f"{nombre}: la primera línea {prefijo} no es inicio")
    elif kinds[-1] != "fin":
        res.falla(f"{nombre}: la última línea {prefijo} no es fin")
    elif fin is None or fin != lineas:
        res.falla(f"{nombre}: {lineas} líneas {prefijo}, la línea fin dice {fin}")
    else:
        res.ok(f"{nombre}: {lineas} líneas, de inicio a fin")
    return casos


# The expected differences of R3 (Spec H9, «H9c»; instruction of R3, 2).
NO_CONTRASTADOS = ("f.", "v.dos_puntos", "v.ext_vacia", "v.sin_punto", "v.base_vacia", "v.ilegal_12",
                   "v.ilegal_16", "v.subdir")
DIFERENCIA_NOMBRE_L = ("e.reemplazo_nombre_l", "e.lectura_nombre_l", "v.nombre_l")
# The NOMBRE-L.TXT of the template (H9b R1, case 1): 42 bytes, word 0x14 = 1.
NOMBRE_L_PLANTILLA = "d3745c2916f5dd83f28fbd037f858d69a7186484443e0ed22d782d5396d6a9af"


def no_contrastado(i):
    return any(i == p or (p.endswith(".") and i.startswith(p)) for p in NO_CONTRASTADOS)


def comparar(res, nombre, a, b, sin_accion_fallida=True):
    for i in sorted(set(a) | set(b)):
        if i not in a or i not in b:
            res.falla(f"{nombre}: {i} falta en {'el primero' if i not in a else 'el segundo'}")
            continue
        campos = [c for c in a[i] if c != "action" and c != "name"]
        if not sin_accion_fallida or a[i].get("open") in ("0", "OK"):
            campos.append("action")
        if a[i].get("name") != b[i].get("name"):
            campos.append("name")
        distintos = [c for c in campos if a[i].get(c) != b[i].get(c)]
        if not distintos:
            res.ok(f"{nombre}: {i}")
        elif no_contrastado(i):
            res.nota(f"{nombre}: {i} no contrastado (caso f): "
                     + ", ".join(f"{c} {a[i].get(c)} / {b[i].get(c)}" for c in distintos))
        elif i in DIFERENCIA_NOMBRE_L:
            res.nota(f"{nombre}: {i} diferencia esperada (D-334, 6): "
                     + ", ".join(f"{c} {a[i].get(c)} / {b[i].get(c)}" for c in distintos))
        else:
            res.falla(f"{nombre}: {i}: " + ", ".join(f"{c} {a[i].get(c)} / {b[i].get(c)}" for c in distintos))


def oraculo():
    a, oa, la, fa = leer(ORACULO / "H9C-AF.TXT", "H9C")
    v, ov, lv, fv = leer(ORACULO / "H9C-V.TXT", "H9C")
    assert la == fa and lv == fv, "oráculo incompleto"
    return a, v


def nombre_l_esperado(res, nombre, casos):
    """D-334 (6): the replacement of NOMBRE-L.TXT is refused with 5, and the file keeps its 42 bytes."""
    e, r, v = casos.get("e.reemplazo_nombre_l"), casos.get("e.lectura_nombre_l"), casos.get("v.nombre_l")
    if e is not None:
        if e.get("open") in ("5", "ACCESS_DENIED") and e.get("writes") == "0":
            res.ok(f"{nombre}: e.reemplazo_nombre_l rechazado con {e.get('open')} (D-334, 6)")
        else:
            res.falla(f"{nombre}: e.reemplazo_nombre_l open={e.get('open')} writes={e.get('writes')}, "
                      "se esperaba el rechazo con 5 (D-334, 6)")
    for x, n in ((r, "e.lectura_nombre_l"), (v, "v.nombre_l")):
        if x is None:
            continue
        if x.get("size") == "42" and x.get("sha256") == NOMBRE_L_PLANTILLA:
            res.ok(f"{nombre}: {n} lee los 42 bytes de la plantilla")
        else:
            res.falla(f"{nombre}: {n} size={x.get('size')} sha256={x.get('sha256')}, se esperaba NOMBRE-L.TXT "
                      "de la plantilla")


def releido(res, nombre, uno, dos):
    """After the reboot, what boot 2 reads equals what boot 1 wrote (D-318)."""
    pares = (("a.escritura", "v.h9ca"), ("b.minusculas", "v.h9cb_minusculas"), ("b.minusculas", "v.h9cb_mayusculas"),
             ("d.cbfile", "v.h9cd"), ("e.reemplazo_varios", "v.varios"))
    for w, r in pares:
        if w not in uno or r not in dos:
            res.falla(f"{nombre}: falta {w} o {r}")
        elif uno[w].get("expected") == dos[r].get("size") and uno[w].get("sha256") == dos[r].get("sha256"):
            res.ok(f"{nombre}: {r} tras el reinicio = {w} (size {dos[r].get('size')})")
        else:
            res.falla(f"{nombre}: {r} size={dos[r].get('size')} sha256={dos[r].get('sha256')} / {w} "
                      f"expected={uno[w].get('expected')} sha256={uno[w].get('sha256')}")


def cmd_os2(args):
    res = Res()
    uno = completo(res, "OS/2 B, arranque 1", args.arranque1, "H9C")
    dos = completo(res, "OS/2 B, arranque 2", args.arranque2, "H9C")
    a, v = oraculo()
    comparar(res, "OS/2 B arranque 1 = oráculo", a, uno)
    comparar(res, "OS/2 B arranque 2 = oráculo", v, dos)
    nombre_l_esperado(res, "OS/2 B", {**uno, **dos})
    releido(res, "OS/2 B", uno, dos)
    for ruta, n in ((args.arranque1, "arranque 1"), (args.arranque2, "arranque 2")):
        h, _, _, _ = leer(ruta, "H9CR3")
        hijo = h.get("hijo", {})
        if hijo.get("exec") == "0" and hijo.get("terminate") == "0" and hijo.get("result") == "0":
            res.ok(f"OS/2 B, {n}: H9CR3 lanzó H9COS2.EXE (exec 0, terminate 0, result 0)")
        else:
            res.falla(f"OS/2 B, {n}: H9CR3 hijo {hijo}")
    return res.rc


class Mapa(h9b.Mapa):
    """The map of api/doscalls.toml for every API that H9COS2.EXE calls."""

    def traducir_h9c(self, caso):
        t = dict(caso)
        apis = {"open": "DosOpen", "read": "DosRead", "close": "DosClose", "write": "DosWrite",
                "seek": "DosSetFilePtr", "reset": "DosResetBuffer"}
        for campo, api in apis.items():
            if campo in t:
                t[campo] = self.apiret(api, t[campo])
        return t


def cmd_nativo(args):
    res = Res()
    mapa = Mapa()
    uno = completo(res, "nativo, arranque 1", args.arranque1, "H9CN")
    dos = completo(res, "nativo, arranque 2", args.arranque2, "H9CN")
    t1 = {i: mapa.traducir_h9c(c) for i, c in uno.items()}
    t2 = {i: mapa.traducir_h9c(c) for i, c in dos.items()}
    a, v = oraculo()
    comparar(res, "nativo arranque 1 tras el mapa = oráculo", a, t1)
    comparar(res, "nativo arranque 2 tras el mapa = oráculo", v, t2)
    nombre_l_esperado(res, "nativo", {**uno, **dos})
    releido(res, "nativo", uno, dos)
    if args.os2_1 and args.os2_2:
        o1 = completo(res, "OS/2 B, arranque 1", args.os2_1, "H9C")
        o2 = completo(res, "OS/2 B, arranque 2", args.os2_2, "H9C")
        comparar_todo(res, "nativo arranque 1 tras el mapa = OS/2 B", o1, t1)
        comparar_todo(res, "nativo arranque 2 tras el mapa = OS/2 B", o2, t2)
    return res.rc


def comparar_todo(res, nombre, a, b):
    """Every field, case f included; action only when the open succeeded."""
    for i in sorted(set(a) | set(b)):
        if i not in a or i not in b:
            res.falla(f"{nombre}: {i} falta en {'el primero' if i not in a else 'el segundo'}")
            continue
        campos = [c for c in a[i] if c != "action"]
        if a[i].get("open") == "0":
            campos.append("action")
        distintos = [c for c in campos if a[i].get(c) != b[i].get(c)]
        if distintos:
            res.falla(f"{nombre}: {i}: " + ", ".join(f"{c} {a[i].get(c)} / {b[i].get(c)}" for c in distintos))
        else:
            res.ok(f"{nombre}: {i}")


def cmd_iguales(args):
    res = Res()
    a = completo(res, "nativo A", args.a, "H9CN")
    b = completo(res, "nativo B", args.b, "H9CN")
    comparar_todo(res, "nativo A = nativo B", a, b)
    return res.rc


# ---- disks W and X (item 3 of R3)


def patron(k, n):
    return bytes((i * 7 + 3 + k * 31) & 0xFF for i in range(n))


def sha(b):
    return hashlib.sha256(b).hexdigest()


def esperado_w():
    """{id: {field: value}} that D-255 (1), D-334 (13, 14) and D-128 give for the cases of disk W."""
    def linea(n, write, pcb, pos, size, contenido, **extra):
        d = {"open": "0", "asked": str(n), "write": str(write), "pcb": pcb, "seek": "0", "pos": str(pos),
             "close": "0", "read": "0", "size": str(size), "sha256": sha(contenido)}
        d.update(extra)
        return d
    p5 = patron(5, 100)
    return {
        # Complete: pcbActual 40 000, the file and the position at 40 000.
        "w.completa": linea(40000, 0, "0x00009C40", 40000, 40000, patron(1, 40000)),
        # Device failure in the third chunk (29): pcbActual keeps the sentinel; the
        # first two chunks are in the file, the position at 32 768; crecer of the
        # third chunk had already rewritten the entry with 40 000 bytes and zeros.
        "w.falla": linea(40000, 29, NADA, 32768, 40000, patron(2, 32768) + bytes(7232)),
        # D-255 (1): the whole write does not fit; 0 and pcbActual 0, nothing changes.
        "w.no_cabe": linea(50000, 0, "0x00000000", 0, 0, b""),
        # A later chunk without space (112; the injected NO_MEMORY of the growth
        # of the third chunk): pcbActual keeps the sentinel; the first two
        # chunks stay in the file and the position reflects them (D-255, 4).
        "w.tarde": linea(40000, 112, NADA, 32768, 32768, patron(4, 32768)),
        "w.holgura_crear": linea(100, 0, "0x00000064", 100, 100, p5),
        # The volume is full. The growth inside the slack of the last cluster
        # takes no unit and writes its 1000 bytes; the one into a new cluster
        # is refused as D-255 (1), now at 1100 (Spec H10, «Maintenance before
        # H10e»; D-334, 16, precision of 24 December 2026). Before, both were
        # refused at 100.
        "w.holgura_dentro": linea(1000, 0, "0x000003E8", 1100, 1100, p5 + patron(5, 1000)),
        "w.holgura_fuera": linea(2000, 0, "0x00000000", 1100, 1100, p5 + patron(5, 1000)),
    }


def cmd_w(args):
    res = Res()
    casos = completo(res, "H9CR3, disco W", args.com1, "H9CR3")
    for i, e in esperado_w().items():
        o = casos.get(i)
        if o is None:
            res.falla(f"disco W: falta {i}")
            continue
        distintos = [c for c in e if o.get(c) != e[c]]
        if distintos:
            res.falla(f"disco W: {i}: " + ", ".join(f"{c} {o.get(c)} / esperado {e[c]}" for c in distintos))
        else:
            res.ok(f"disco W: {i}: write={o['write']} pcb={o['pcb']} pos={o['pos']} size={o['size']}")
    ll = casos.get("w.llenar", {})
    if ll.get("ultimo") == "112" and ll.get("creados", "0") != "0":
        res.ok(f"disco W: w.llenar: {ll['creados']} archivos de un clúster, el siguiente 112 (volumen lleno)")
    else:
        res.falla(f"disco W: w.llenar {ll}")
    return res.rc


def cmd_x(args):
    res = Res()
    casos = completo(res, "H9CR3, disco X", args.com1, "H9CR3")
    o = casos.get("x.corrupta", {})
    contenido = b"os2sel4 H9c R3: CORRUPTO.TXT, 3 clusters\r\n"[:40]
    e = {"open": "0", "asked": "100", "write": "26", "pcb": NADA, "seek": "0", "pos": "0", "close": "0",
         "read": "0", "size": "40", "sha256": sha(contenido)}
    distintos = [c for c in e if o.get(c) != e[c]]
    if distintos:
        res.falla("disco X: x.corrupta: " + ", ".join(f"{c} {o.get(c)} / esperado {e[c]}" for c in distintos))
    else:
        res.ok("disco X: x.corrupta: write=26, pcbActual con el centinela, posición 0, archivo sin cambio")
    return res.rc


# ---- images


def archivos(v):
    """{8.3 name: content} of the files of the root (not the label, not EA DATA. SF)."""
    out = {}
    for e, nombre, primero, size in v.raiz():
        if e[0] == 0xE5 or e[11] & 0x18:
            continue
        out[nombre.rstrip(".")] = v.leer(primero, size) if primero else b""
    return out


def cmd_imagen(args):
    res = Res()
    img = Path(args.img).read_bytes()
    res.nota(f"imagen {args.img}: sha256={sha(img)}")
    if args.igual:
        otra = Path(args.igual).read_bytes()
        if img == otra:
            res.ok(f"imagen idéntica byte a byte a {args.igual}")
        else:
            distintos = sum(1 for s in range(len(img) // SECTOR) if img[s * SECTOR:(s + 1) * SECTOR]
                            != otra[s * SECTOR:(s + 1) * SECTOR])
            res.falla(f"la imagen difiere de {args.igual} en {distintos} sectores")
    if args.comprobador:
        p = subprocess.run([args.comprobador, args.img], capture_output=True, text=True)
        salida = (p.stdout + p.stderr).strip()
        print("\n".join("       " + x for x in salida.splitlines()))
        hallazgos = [x for x in salida.splitlines() if not x.startswith("comprobador:")]
        if args.modo == "x":
            # The crafted chain of CORRUPTO.TXT, and nothing else.
            otros = [x for x in hallazgos if "CORRUPTO" not in x]
            if p.returncode == 1 and hallazgos and not otros:
                res.ok("comprobador: solo la cadena preparada de CORRUPTO.TXT")
            else:
                res.falla(f"comprobador: rc={p.returncode}, hallazgos ajenos a CORRUPTO.TXT: {otros}")
        elif p.returncode == 0:
            res.ok("comprobador del anfitrión: 0 hallazgos")
        else:
            res.falla(f"comprobador del anfitrión: rc={p.returncode}")
    v = h9a.Volumen(img)
    if not v.fats_iguales:
        res.falla("FAT1 distinta de FAT2")
    hay = archivos(v)
    if args.modo == "plantilla" and args.manifiesto:
        prefijo = "H9CN" if "H9CN " in Path(args.manifiesto).read_text(errors="replace") else "H9C"
        casos, _, _, _ = leer(args.manifiesto, prefijo)
        for caso, nombre in (("a.escritura", "H9CA.TXT"), ("b.minusculas", "H9CB.TXT"), ("d.cbfile", "H9CD.TXT"),
                             ("e.reemplazo_varios", "VARIOS.TXT")):
            c = casos.get(caso)
            if c is None:
                res.falla(f"el manifiesto no tiene {caso}")
            elif nombre not in hay:
                res.falla(f"{nombre} no está en la imagen")
            elif sha(hay[nombre]) == c["sha256"] and str(len(hay[nombre])) == c["expected"]:
                res.ok(f"imagen: {nombre} tiene el contenido de {caso} ({len(hay[nombre])} bytes)")
            else:
                res.falla(f"imagen: {nombre} {len(hay[nombre])} bytes sha256={sha(hay[nombre])} / {caso} "
                          f"expected={c['expected']} sha256={c['sha256']}")
        if sha(hay.get("NOMBRE-L.TXT", b"")) == NOMBRE_L_PLANTILLA:
            res.ok("imagen: NOMBRE-L.TXT sin cambio (D-334, 6)")
        else:
            res.falla("imagen: NOMBRE-L.TXT cambió")
    if args.modo == "w":
        for i, e in esperado_w().items():
            nombre = {"w.completa": "W1.TXT", "w.falla": "W2.TXT", "w.no_cabe": "W3.TXT", "w.tarde": "TARDE.TXT",
                      "w.holgura_fuera": "HOLGURA.TXT"}.get(i)   # its last case
            if nombre is None:
                continue
            if sha(hay.get(nombre, b"?")) == e["sha256"]:
                res.ok(f"imagen: {nombre} tiene el contenido esperado de {i} ({len(hay[nombre])} bytes)")
            else:
                res.falla(f"imagen: {nombre} no tiene el contenido esperado de {i}")
        libres = sum(1 for c in range(2, v.clusters + 2) if v.entrada(c) == 0)
        (res.ok if libres == 0 else res.falla)(f"imagen: {libres} clústeres libres al final")
    return res.rc


COPIAS_R3 = (("h9c-b", "h9c-B-plantilla-tras2.img"), ("h9c-b-w", "h9c-B-w-tras1.img"),
             ("h9cn-a", "h9cn-A-plantilla-tras2.img"), ("h9cn-b", "h9cn-B-plantilla-tras2.img"))


def preparar(d):
    d = Path(d)
    if d.exists():
        print(f"h9c: {d} ya existe; no se sobrescribe", file=sys.stderr)
        return 1
    origen = RAIZ / "out/discos-h9c"
    faltan = [f for _, f in COPIAS_R3 if not (origen / f).exists()]
    if faltan:
        print(f"h9c: faltan {faltan} en {origen}; ejecute scripts/test-h9c.sh B y scripts/test-h9cn.sh A|B",
              file=sys.stderr)
        return 1
    img, esperado = h9a.leer_plantilla(PLANTILLA)
    if sha(img) != esperado:
        print("h9c: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    d.mkdir(parents=True)
    for nombre, f in COPIAS_R3 + (("holgura", None),):
        sub = d / nombre
        sub.mkdir()
        ruta = sub / f"{nombre}.img"
        datos = img if f is None else (origen / f).read_bytes()
        ruta.write_bytes(datos)
        if h9a.vmdk(ruta, sub / f"{nombre}.vmdk") != 0:
            return 1
        print(f"h9c: {ruta} sha256={sha(datos)}" + ("" if f is None else f" (de out/discos-h9c/{f})"))
    return 0


def main(argv):
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="orden", required=True)
    d = sub.add_parser("disco")
    d.add_argument("modo", choices=("w", "x"))
    d.add_argument("plantilla")
    d.add_argument("salida")
    o = sub.add_parser("os2")
    o.add_argument("--arranque1", required=True)
    o.add_argument("--arranque2", required=True)
    n = sub.add_parser("nativo")
    n.add_argument("--arranque1", required=True)
    n.add_argument("--arranque2", required=True)
    n.add_argument("--os2-1")
    n.add_argument("--os2-2")
    g = sub.add_parser("iguales")
    g.add_argument("--a", required=True)
    g.add_argument("--b", required=True)
    w = sub.add_parser("w")
    w.add_argument("com1")
    x = sub.add_parser("x")
    x.add_argument("com1")
    i = sub.add_parser("imagen")
    i.add_argument("img")
    i.add_argument("--modo", choices=("plantilla", "w", "x"), required=True)
    i.add_argument("--manifiesto")
    i.add_argument("--igual")
    i.add_argument("--comprobador")
    r = sub.add_parser("preparar")
    r.add_argument("dir")
    a = ap.parse_args(argv)
    if a.orden == "preparar":
        return preparar(a.dir)
    if a.orden == "disco":
        return disco(a.modo, a.plantilla, a.salida)
    return {"os2": cmd_os2, "nativo": cmd_nativo, "iguales": cmd_iguales, "w": cmd_w, "x": cmd_x,
            "imagen": cmd_imagen}[a.orden](a)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
