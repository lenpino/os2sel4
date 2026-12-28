#!/usr/bin/env python3
"""Disk and checks of the native client of Spec SG, R2 (D-352; test/sgn/README.md).

Usage:
  sgn.py disco SALIDA
  sgn.py comprobar --serial COM2 --antes IMG --despues IMG [--comprobador BIN]
  sgn.py comparar MANIFIESTO_A MANIFIESTO_B

disco adds to the H9 template the directory \\SUB with one file per case.
comprobar checks every line «SGN …» of one boot against the values that this
script derives from the image, checks that the image after the boot differs only
in what the client removed or created, and runs the host checker of
test/comprobador/. comparar checks that the manifests of A and B are equal.
"""

import argparse
import datetime
import hashlib
import re
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h10b  # noqa: E402
import h10bi  # noqa: E402

CAMPO = re.compile(r'(\w+)=("(?:[^"\\]|\\.)*"|\S+)')
CLUSTER = 2048
BIG = 300 * CLUSTER   # its chain is in two sectors of the FAT
# Neutral attributes and validity (idl/core/files.toml).
RO, HID, SYS, ARC, DIR = 1, 2, 4, 8, 0x10
CREATED, ACCESSED, WRITTEN = 1, 2, 4
MODE_R, MODE_W = 1, 2
OPEN, REPLACE, CREATE = 1, 2, 4


def ns(*t):
    return int((datetime.datetime(*t) - datetime.datetime(1970, 1, 1)).total_seconds()) * 10**9


def fat(y, m, d, hh=0, mm=0, s=0):
    return (y - 1980) << 9 | m << 5 | d, hh << 11 | mm << 5 | s // 2


def suma(nombre):
    """The checksum of a short name (misc/fatspec.pdf, p. 28)."""
    s = 0
    for b in nombre:
        s = ((s & 1) << 7) + (s >> 1) + b & 0xFF
    return s


def sitio(d, nombre):
    """Offset of the entry nombre (11 bytes) of \\SUB."""
    o = d.v.lba_cluster(d.dirs["SUB"]) * h9a.SECTOR
    return next(o + 32 * i for i in range(d.tam // 32) if bytes(d.img[o + 32 * i:o + 32 * i + 11]) == nombre)


def disco(salida):
    img, esperado = h9a.leer_plantilla(h10b.PLANTILLA)
    if hashlib.sha256(img).hexdigest() != esperado:
        print("sgn: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    d = h10b.Disco(bytearray(img))
    d.directorio("", "SUB")
    for nombre in ("RO.TXT", "EA.TXT", "DATES.TXT", "NODATE.TXT"):
        d.archivo("SUB", nombre, b"0123456789")
    d.archivo("SUB", "BIG.DAT", bytes(BIG))
    d.img[sitio(d, h10b.nombre83("RO.TXT")) + 11] = 0x21
    struct.pack_into("<H", d.img, sitio(d, h10b.nombre83("EA.TXT")) + 0x14, 5)
    e = sitio(d, h10b.nombre83("DATES.TXT"))
    d.img[e + 11] = 0x26
    d.img[e + 13] = 150
    struct.pack_into("<HH", d.img, e + 14, *reversed(fat(2000, 2, 29, 23, 59, 58)))
    struct.pack_into("<H", d.img, e + 18, fat(2107, 12, 31)[0])
    struct.pack_into("<HH", d.img, e + 22, *reversed(fat(2026, 12, 28, 19, 34, 50)))
    struct.pack_into("<HH", d.img, sitio(d, h10b.nombre83("NODATE.TXT")) + 22, 0, 0x5C5F)   # 31 February 2026
    # «Long name.txt»: one long-name entry, then the short one.
    corto = b"LONGNA~1TXT"
    largo = "Long name.txt".encode("utf-16-le")
    o = d.libre_en("SUB")
    e = bytearray(32)
    e[0], e[11], e[13] = 0x41, 0x0F, suma(corto)
    largo = (largo + b"\0\0").ljust(26, b"\xff")
    e[1:11], e[14:26], e[28:32] = largo[0:10], largo[10:22], largo[22:26]
    d.img[o:o + 32] = e
    d.archivo("SUB", "LONGNA~1.TXT", b"0123456789")
    Path(salida).write_bytes(d.img)
    print(f"sgn: {salida} sha256={hashlib.sha256(d.img).hexdigest()}")
    return 0


def manifiesto(ruta):
    return [x.rstrip("\r") for x in Path(ruta).read_bytes().decode("latin-1").splitlines() if x.startswith("SGN ")
            and not x.startswith(("SGN OK", "SGN FALLA"))]


def stat(name, st="OK", attr=0, valid=0, size=0, allocated=0, created=0, accessed=0, written=0, what="stat"):
    return (f'SGN {what} name="{name}" st={st} attr=0x{attr:x} valid={valid} size={size} allocated={allocated} '
            f"created={created} accessed={accessed} written={written}")


def esperadas(tam_cliente):
    d325 = ns(1980, 1, 1)
    out = ["SGN inicio",
           stat("/disk", attr=DIR),
           stat("/disk/SUB", attr=DIR, valid=WRITTEN, written=d325),
           stat("/disk/SUB/RO.TXT", attr=RO | ARC, valid=WRITTEN, size=10, allocated=CLUSTER, written=d325),
           stat("/disk/SUB/DATES.TXT", attr=HID | SYS | ARC, valid=CREATED | ACCESSED | WRITTEN, size=10,
                allocated=CLUSTER, created=ns(2000, 2, 29, 23, 59, 58) + 1500000000, accessed=ns(2107, 12, 31),
                written=ns(2026, 12, 28, 19, 34, 50)),
           stat("/disk/SUB/NODATE.TXT", attr=ARC, size=10, allocated=CLUSTER),
           stat("/disk/SUB/NO.TXT", "NOT_FOUND"), stat("/disk/NO/A.TXT", "PATH_NOT_FOUND"),
           stat("/bootfs/sgnc", attr=RO | ARC, size=tam_cliente, allocated=tam_cliente),
           stat("/none/A.TXT", "NO_VOLUME")]
    for acceso in (MODE_R, MODE_W, MODE_R | MODE_W):
        for a in (OPEN, REPLACE, CREATE, OPEN | CREATE, REPLACE | CREATE):
            st = ("ALREADY_EXISTS" if a == CREATE
                  else "ACCESS_DENIED" if a & REPLACE or acceso & MODE_W else "OK")
            out.append(f'SGN open name="/disk/SUB/RO.TXT" disp={a} mode=0x{acceso:x} st={st}')
    for name, st in (("/disk", "ACCESS_DENIED"), ("/disk/SUB", "ACCESS_DENIED"), ("/disk/SUB/RO.TXT", "ACCESS_DENIED"),
                     ("/disk/SUB/EA.TXT", "ACCESS_DENIED"), ("/disk/SUB/LONGNA~1.TXT", "ACCESS_DENIED"),
                     ("/disk/SUB/NO.TXT", "NOT_FOUND"), ("/disk/NO/A.TXT", "PATH_NOT_FOUND"),
                     ("/bootfs/sgnc", "ACCESS_DENIED")):
        out.append(f'SGN remove name="{name}" users=none st={st}')
    for name, valid, written, allocated in (("/disk/SUB/LIFE.TXT", WRITTEN, d325, CLUSTER), ("/ram/LIFE.TXT", 0, 0, 4096)):
        s = dict(attr=ARC, valid=valid, size=10, allocated=allocated, written=written)
        out += [f'SGN create name="{name}" st=OK', stat(name, what="hstat", **s), stat(name, **s),
                f'SGN remove name="{name}" users=deny st=BUSY', f'SGN remove name="{name}" users=free st=BUSY',
                f'SGN remove name="{name}" users=none st=OK', stat(name, "NOT_FOUND")]
    out += ['SGN remove name="/disk/SUB/BIG.DAT" users=none st=OK',
            stat("console", "NOT_SUPPORTED", what="hstat"), stat("pipe", "NOT_SUPPORTED", what="hstat"),
            stat("closed", "INVALID_HANDLE", what="hstat")]
    return out + [f"SGN fin lineas={len(out) + 1}"]


def archivos(img):
    """{name: (attr, size, bytes)} of \\SUB, active entries only, long-name entries included."""
    v = h9a.Volumen(img)
    sub = next(x for x in h10bi.entradas(v, img, 0) if bytes(x[0:11]) == h10b.nombre83("SUB"))
    c = int.from_bytes(sub[26:28], "little")
    o = v.lba_cluster(c) * h9a.SECTOR
    out = {}
    for i in range(v.spc * h9a.SECTOR // 32):
        e = bytes(img[o + 32 * i:o + 32 * i + 32])
        if e[0] not in (0, 0xE5) and e[0] != ord("."):
            k = int.from_bytes(e[26:28], "little")
            datos = b"" if k == 0 else bytes(img[v.lba_cluster(k) * h9a.SECTOR:][:CLUSTER])
            out[e[0:11]] = (e, datos)
    return out


def comprobar(args):
    res = h10bi.Res()
    man = manifiesto(args.serial)
    tam = next((int(dict(CAMPO.findall(x))["size"]) for x in man if x.startswith('SGN stat name="/bootfs/sgnc"')), 0)
    if tam == 0:
        res.falla("/bootfs/sgnc sin tamaño")
    esp = esperadas(tam)
    for k in range(max(len(man), len(esp))):
        a, b = man[k] if k < len(man) else "(falta)", esp[k] if k < len(esp) else "(sobra)"
        if a != b:
            res.falla(f"línea {k + 1}:\n       obtenida: {a}\n       esperada: {b}")
    if man == esp:
        res.ok(f"{len(man)} líneas, todas las esperadas")
    antes, despues = Path(args.antes).read_bytes(), Path(args.despues).read_bytes()
    a, b = archivos(antes), archivos(despues)
    quitado = a.pop(h10b.nombre83("BIG.DAT"), None)
    if quitado and a == b:
        res.ok(f"imagen: \\SUB pierde solo BIG.DAT; las otras {len(b)} entradas y sus datos no cambian")
    else:
        res.falla(f"imagen: \\SUB antes {sorted(a)}, después {sorted(b)}")

    def libres(img):
        v = h9a.Volumen(img)
        return sum(v.entrada(c) == 0 for c in range(2, v.clusters + 2))
    res.igual("clústeres que se liberan", libres(despues) - libres(antes), BIG // CLUSTER)
    if args.comprobador:
        p = subprocess.run([args.comprobador, args.despues], capture_output=True, text=True)
        if p.returncode == 0:
            res.ok("comprobador del anfitrión: 0 hallazgos")
        else:
            res.falla(f"comprobador del anfitrión: rc={p.returncode}: {p.stdout.strip()}")
    return 1 if res.fallas else 0


def comparar(args):
    res = h10bi.Res()
    a, b = manifiesto(args.a), manifiesto(args.b)
    if a and a == b:
        res.ok(f"A = B: {len(a)} líneas iguales")
    else:
        res.falla(f"A y B difieren: {len(a)} y {len(b)} líneas")
    return 1 if res.fallas else 0


def main():
    ap = argparse.ArgumentParser()
    sp = ap.add_subparsers(dest="cmd", required=True)
    p = sp.add_parser("disco")
    p.add_argument("salida")
    p = sp.add_parser("comprobar")
    p.add_argument("--serial", required=True)
    p.add_argument("--antes", required=True)
    p.add_argument("--despues", required=True)
    p.add_argument("--comprobador")
    p = sp.add_parser("comparar")
    p.add_argument("a")
    p.add_argument("b")
    args = ap.parse_args()
    if args.cmd == "disco":
        return disco(args.salida)
    return {"comprobar": comprobar, "comparar": comparar}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
