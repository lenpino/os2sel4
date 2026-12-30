#!/usr/bin/env python3
"""Disk and checks of the native client of Spec SG, R2 to R4 (D-352; test/sgn/README.md).

Usage:
  sgn.py disco SALIDA
  sgn.py comprobar --serial COM2 --antes IMG --despues IMG [--comprobador BIN]
  sgn.py comparar MANIFIESTO_A MANIFIESTO_B

disco adds to the H9 template the directory \\SUB with one file per case, and
\\DIRS with the two directories that the personality holds.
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
from sparse_image import write_image  # noqa: E402

CAMPO = re.compile(r'(\w+)=("(?:[^"\\]|\\.)*"|\S+)')
CLUSTER = 2048
BIG = 300 * CLUSTER   # its chain is in two sectors of the FAT
# Neutral attributes and validity (idl/core/files.toml).
RO, HID, SYS, ARC, DIR = 1, 2, 4, 8, 0x10
CREATED, ACCESSED, WRITTEN = 1, 2, 4
TIMES, ATTRS = CREATED | ACCESSED | WRITTEN, 8   # the mask of set_stat
ODD = 951868799987654321                       # 29 February 2000, 23:59:59.987654321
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
    d.directorio("", "DIRS")
    d.directorio("DIRS", "HELD")
    d.directorio("DIRS", "GONE")
    write_image(salida, d.img)
    print(f"sgn: {salida} sha256={hashlib.sha256(d.img).hexdigest()}")
    return 0


def manifiesto(ruta):
    return [x.rstrip("\r") for x in Path(ruta).read_bytes().decode("latin-1").splitlines() if x.startswith("SGN ")
            and not x.startswith(("SGN OK", "SGN FALLA"))]


def stat(name, st="OK", attr=0, valid=0, size=0, allocated=0, created=0, accessed=0, written=0, what="stat"):
    return (f'SGN {what} name="{name}" st={st} attr=0x{attr:x} valid={valid} size={size} allocated={allocated} '
            f"created={created} accessed={accessed} written={written}")


def cambia(name, st, mask=ATTRS, attr=0, written=0, what="set"):
    return f'SGN {what} name="{name}" mask=0x{mask:x} attr=0x{attr:x} written={written} st={st}'


def renombra(name, to, st, users="none"):
    return f'SGN rename name="{name}" to="{to}" users={users} st={st}'


def cambios():
    """The lines of R3: rename and set."""
    sub, ro = "/disk/SUB", "/disk/SUB/RO.TXT"
    out = [renombra(*x) for x in (
        ("/disk", "/disk/X", "ACCESS_DENIED"), (sub, "/disk/SUB2", "OK"), ("/disk/SUB2", sub, "OK"),
        (sub + "/EA.TXT", sub + "/EA2.TXT", "ACCESS_DENIED"), (sub + "/LONGNA~1.TXT", sub + "/X", "ACCESS_DENIED"),
        (sub + "/NO.TXT", sub + "/X", "NOT_FOUND"), ("/disk/NO/A.TXT", "/disk/NO/B.TXT", "PATH_NOT_FOUND"),
        (ro, "/disk/NO/B.TXT", "PATH_NOT_FOUND"), (ro, sub + "/EA.TXT", "ALREADY_EXISTS"),
        (ro, "/disk/RO.TXT", "NOT_SUPPORTED"), (ro, "/ram/RO.TXT", "NOT_SUPPORTED"), (ro, sub + "/A|B", "INVALID_NAME"),
        ("/bootfs/sgnc", "/bootfs/x", "ACCESS_DENIED"), (ro, sub + "/ro.txt", "OK"), (ro, sub + "/RO2.TXT", "OK"),
        (sub + "/RO2.TXT", ro, "OK"))]
    out += [cambia("/disk", "ACCESS_DENIED"), cambia("/bootfs/sgnc", "ACCESS_DENIED"), cambia("/none/A.TXT", "NO_VOLUME"),
            cambia(sub + "/NO.TXT", "NOT_FOUND"), cambia("/disk/NO/A.TXT", "PATH_NOT_FOUND"),
            cambia(ro, "INVALID_ARGUMENT", attr=DIR), cambia(ro, "INVALID_ARGUMENT", attr=0x40),
            cambia(ro, "INVALID_ARGUMENT", mask=0x10), cambia(ro, "INVALID_ARGUMENT"),
            cambia(ro, "INVALID_ARGUMENT", mask=WRITTEN), cambia(ro, "OK", mask=0), cambia(sub, "OK", attr=HID),
            stat(sub, attr=DIR | HID, valid=WRITTEN, written=ns(1980, 1, 1)), cambia(sub, "OK", attr=DIR)]
    # FAT16 rounds down: the creation to 10 ms, the write to 2 s, the access to one day.
    t = dict(valid=TIMES, created=ODD // 10**7 * 10**7, accessed=ns(2000, 2, 29), written=ns(2000, 2, 29, 23, 59, 58))
    for dir_, si, s in ((sub, "OK", dict(size=10, allocated=CLUSTER, **t)),
                        ("/ram", "NOT_SUPPORTED", dict(size=10, allocated=4096))):
        a, b = dir_ + "/LIFE.TXT", dir_ + "/OTHER.TXT"

        def attr(x):
            return x if si == "OK" else ARC   # ram keeps no attributes: always ARCHIVE
        out += [renombra(a, b, "BUSY", "deny"), cambia(a, "BUSY"),
                cambia(a, si, ATTRS | TIMES, HID | RO, ODD, "hset"), stat(a, attr=attr(HID | RO), what="hstat", **s),
                cambia(a, si, what="hset"), renombra(a, b, "OK", "free"), stat(b, attr=ARC, what="hstat", **s),
                cambia(b, si, attr=SYS), cambia(b, "ACCESS_DENIED", what="hset"), renombra(b, a, "OK"),
                stat(b, "NOT_FOUND"), stat(a, attr=attr(SYS), **s), f'SGN remove name="{a}" users=none st=OK']
    return out + [cambia("console", "NOT_SUPPORTED", what="hset"), cambia("pipe", "NOT_SUPPORTED", what="hset"),
                  cambia("closed", "INVALID_HANDLE", what="hset")]


def directorios():
    """The lines of R4."""
    d, new, gone = "/disk/DIRS", "/disk/DIRS/NEW", "/disk/DIRS/GONE"
    datos = dict(attr=DIR, valid=WRITTEN, written=ns(1980, 1, 1))

    def linea(what, name, st):
        return f'SGN {what} name="{name}" st={st}'
    out = [linea("mkdir", *x) for x in (
        ("/disk", "ALREADY_EXISTS"), (d, "ALREADY_EXISTS"), ("/disk/SUB/RO.TXT", "ALREADY_EXISTS"),
        ("/disk/NO/D", "PATH_NOT_FOUND"), ("/disk/SUB/RO.TXT/D", "PATH_NOT_FOUND"), ("/disk/A|B", "INVALID_NAME"),
        ("/ram/D", "NOT_SUPPORTED"), ("/bootfs/D", "ACCESS_DENIED"), ("/none/D", "NO_VOLUME"), (new, "OK"),
        (d + "/new", "ALREADY_EXISTS"), (new + "/IN", "OK"))]
    out += [linea("rmdir", *x) for x in (
        ("/disk", "ACCESS_DENIED"), ("/disk/SUB/RO.TXT", "ACCESS_DENIED"), (d + "/NO", "NOT_FOUND"),
        ("/disk/NO/D", "PATH_NOT_FOUND"), ("/bootfs/sgnc", "ACCESS_DENIED"), ("/none/D", "NO_VOLUME"),
        (d, "NOT_EMPTY"), (d + "/HELD", "BUSY"), (new, "NOT_EMPTY"))]
    out += [renombra(d + "/HELD", d + "/X", "BUSY", "deny"), renombra(d, "/disk/X", "BUSY", "deny"),
            renombra(new, new + "/IN/X", "INVALID_REQUEST"), renombra(new, "/disk/X", "NOT_SUPPORTED"),
            renombra(new, new + "2", "OK"), stat(new + "2/IN", **datos), linea("rmdir", new + "2/IN", "OK"),
            linea("rmdir", new + "2", "OK"), stat(new + "2", "NOT_FOUND")]
    out += [linea(x, gone, "ACCESS_DENIED") for x in ("hold", "release", "list")]
    return out + [linea("rmdir", gone, "OK"), linea("mkdir", gone, "OK"), linea("mkdir", gone + "/WRONG", "OK")]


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
    for a, st in ((OPEN, "OK"), (REPLACE, "ACCESS_DENIED"), (CREATE, "ALREADY_EXISTS"), (REPLACE | CREATE, "ACCESS_DENIED")):
        out.append(f'SGN open name="/disk/SUB/DATES.TXT" disp={a} mode=0x{MODE_R:x} st={st}')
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
    out += cambios() + directorios()
    return out + [f"SGN fin lineas={len(out) + 1}"]


def archivos(img, nombre="SUB"):
    """{name: (entry, bytes)} of the directory nombre of the root, active entries only, long-name entries included."""
    v = h9a.Volumen(img)
    sub = next(x for x in h10bi.entradas(v, img, 0) if bytes(x[0:11]) == h10b.nombre83(nombre))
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

    dirs = [sorted(archivos(x, "DIRS")) for x in (antes, despues)]
    if dirs == [[h10b.nombre83("GONE"), h10b.nombre83("HELD")], [h10b.nombre83("GONE")]]:
        res.ok("imagen: \\DIRS pierde HELD, que la personalidad suelta y elimina al final")
    else:
        res.falla(f"imagen: \\DIRS antes {dirs[0]}, después {dirs[1]}")

    def libres(img):
        v = h9a.Volumen(img)
        return sum(v.entrada(c) == 0 for c in range(2, v.clusters + 2))
    # BIG.DAT; and HELD, whose cluster \GONE\WRONG compensates.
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
