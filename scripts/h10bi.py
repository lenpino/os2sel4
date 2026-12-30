#!/usr/bin/env python3
"""Disks and checks of the integrated test of H10b (Spec H10, H10b; D-344,
7: «an integrated test, on subdirectories prepared in ArcaOS»;
test/h10bi/README.md).

Usage:
  h10bi.py plantilla SALIDA
  h10bi.py simular SALIDA
  h10bi.py comprobar --arranque1 COM1 --arranque2 COM1 --imagen IMG [--comprobador BIN]

plantilla writes a fresh copy of the H9 template (test/fixtures/h9/
plantilla, checked against its SHA-256) and its VMDK descriptor, for the
ArcaOS session that prepares the subdirectories.

simular writes the disk that the preparation of that session gives, without
ArcaOS, to try the image h10bi before the session: the template with
\\H10I\\DATOS\\VIEJO.TXT («original» and CR LF, as «ECHO original>» of
CMD.EXE) and \\H10I\\PROG\\H10KID.EXE (out/s0/h10/). The disk of the session
is the one that counts.

comprobar checks the two boots of H10BI.EXE (the lines «S0 H10BI …» and
«S0 H10KID …» on COM1) against the values that the cases give, and the image
after boot 2: the host checker of test/comprobador/ without findings, and
the files that H10BI.EXE wrote holding, in the image, what boot 2 read back.
One line per check («ok» or «FALLA»); exits with 1 if a check fails.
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
import h10b  # noqa: E402
from sparse_image import write_image  # noqa: E402

RAIZ = Path(__file__).resolve().parent.parent
PLANTILLA = RAIZ / "test/fixtures/h9/plantilla"
NUEVO_LEN = 3000
LINEA_VIEJO = b"modificado por os2sel4\r\n"
LINEA_LOG = b"os2sel4 H10BI arranque 1\r\n"
LINEA = re.compile(r"^S0 (H10BI|H10KID)\.(\S+) (.*)$")
CAMPO = re.compile(r'(\w+)=("(?:[^"\\]|\\.)*"|\S+)')


def patron(n):
    return bytes(ord("A") + (i * 7) % 26 for i in range(n))


def plantilla_ok():
    img, esperado = h9a.leer_plantilla(PLANTILLA)
    if hashlib.sha256(img).hexdigest() != esperado:
        sys.exit("h10bi: la plantilla no tiene el SHA-256 registrado")
    return img


def cmd_plantilla(args):
    img = plantilla_ok()
    write_image(args.salida, img)
    if h9a.vmdk(Path(args.salida), Path(args.salida).with_suffix(".vmdk")) != 0:
        return 1
    print(f"h10bi: {args.salida} sha256={hashlib.sha256(img).hexdigest()}")
    return 0


def cmd_simular(args):
    d = h10b.Disco(bytearray(plantilla_ok()))
    d.directorio("", "H10I")
    d.directorio("H10I", "DATOS")
    d.directorio("H10I", "PROG")
    d.archivo("H10I\\DATOS", "VIEJO.TXT", b"original\r\n")
    d.archivo("H10I\\PROG", "H10KID.EXE", (RAIZ / "out/s0/h10/H10KID.EXE").read_bytes())
    write_image(args.salida, d.img)
    print(f"h10bi: {args.salida} sha256={hashlib.sha256(d.img).hexdigest()} (simulado, sin ArcaOS)")
    return 0


# ---- the manifest


def texto_de(v):
    """The bytes of a quoted value of s0_texto («\\xNN» escapes)."""
    if not (v.startswith('"') and v.endswith('"')):
        return None
    s, out, i = v[1:-1], bytearray(), 0
    while i < len(s):
        if s[i] == "\\" and s[i + 1:i + 2] == "x":
            out.append(int(s[i + 2:i + 4], 16))
            i += 4
        else:
            out.append(ord(s[i]))
            i += 1
    return bytes(out)


def leer_com1(ruta):
    """{(probe, case, field): [values]} of the lines of H10BI and H10KID."""
    d = {}
    for bruta in Path(ruta).read_bytes().decode("latin-1").splitlines():
        m = LINEA.match(bruta.strip("\r"))
        if not m:
            continue
        for c in CAMPO.finditer(m.group(3)):
            d.setdefault((m.group(1), m.group(2), c.group(1)), []).append(c.group(2))
    return d


class Res:
    def __init__(self):
        self.fallas = 0

    def ok(self, m):
        print(f"ok     {m}")

    def falla(self, m):
        print(f"FALLA  {m}")
        self.fallas += 1

    def igual(self, nombre, obtenido, esperado):
        if obtenido == esperado:
            self.ok(f"{nombre} = {esperado}")
        else:
            self.falla(f"{nombre}: {obtenido}, se espera {esperado}")


def uno(d, sonda, caso, campo):
    v = d.get((sonda, caso, campo), [])
    return v[0] if len(v) == 1 else (v or None)


def comunes(res, d, n):
    res.igual(f"arranque {n}: prep disk_rc", uno(d, "H10BI", "prep", "disk_rc"), "0")
    res.igual(f"arranque {n}: prep dir_rc", uno(d, "H10BI", "prep", "dir_rc"), "0")
    res.igual(f"arranque {n}: dir_e", uno(d, "H10BI", "prep", "dir_e"), '"H10I\\x5CDATOS"')
    res.igual(f"arranque {n}: lista first_rc", uno(d, "H10BI", "lista", "first_rc"), "0")
    nombres = [texto_de(v) for v in d.get(("H10BI", "lista", "name"), [])]
    esperados = [b".", b"..", b"VIEJO.TXT"] + ([b"NUEVO.TXT"] if n == 2 else [])
    res.igual(f"arranque {n}: entradas de \\H10I\\DATOS", nombres, esperados)
    res.igual(f"arranque {n}: fin", uno(d, "H10BI", "fin", "arranque"), str(n))


def cmd_comprobar(args):
    res = Res()
    a1, a2 = leer_com1(args.arranque1), leer_com1(args.arranque2)
    comunes(res, a1, 1)
    # A missing file opened with OPEN_ACTION_FAIL_IF_NEW: 110, ERROR_OPEN_FAILED (the map of DosOpen,
    # NOT_FOUND, observed in ArcaOS in S12 R4).
    res.igual("arranque 1: prep nuevo_rc (NUEVO.TXT no existe)", uno(a1, "H10BI", "prep", "nuevo_rc"), "110")
    for caso, n in (("nuevo", NUEVO_LEN), ("log", len(LINEA_LOG))):
        res.igual(f"arranque 1: {caso} create_rc", uno(a1, "H10BI", caso, "create_rc"), "0")
        res.igual(f"arranque 1: {caso} written", uno(a1, "H10BI", caso, "written"), str(n))
        res.igual(f"arranque 1: {caso} close_rc", uno(a1, "H10BI", caso, "close_rc"), "0")
    res.igual("arranque 1: viejo open_rc", uno(a1, "H10BI", "viejo", "open_rc"), "0")
    res.igual("arranque 1: viejo written", uno(a1, "H10BI", "viejo", "written"), str(len(LINEA_VIEJO)))
    antes = texto_de(uno(a1, "H10BI", "viejo", "texto_antes") or "")
    res.igual("arranque 1: exe exec_rc (..\\PROG\\H10KID.EXE)", uno(a1, "H10BI", "exe", "exec_rc"), "0")
    res.igual("arranque 1: exe code_result", uno(a1, "H10BI", "exe", "code_result"), "0x00000007")
    res.igual("arranque 1: módulo del hijo", uno(a1, "H10KID", "bi.exe", "kid_module"),
              '"E:\\x5CH10I\\x5CPROG\\x5CH10KID.EXE"')
    res.igual("arranque 1: unidad del hijo", uno(a1, "H10KID", "bi.exe", "disk"), "5")
    res.igual("arranque 1: directorio de E: del hijo", uno(a1, "H10KID", "bi.exe", "dir_e"), '"H10I\\x5CDATOS"')

    comunes(res, a2, 2)
    res.igual("arranque 2: prep nuevo_rc", uno(a2, "H10BI", "prep", "nuevo_rc"), "0")
    res.igual("arranque 2: nuevo len", uno(a2, "H10BI", "nuevo", "len"), str(NUEVO_LEN))
    res.igual("arranque 2: nuevo patron_distintos", uno(a2, "H10BI", "nuevo", "patron_distintos"), "0")
    viejo = texto_de(uno(a2, "H10BI", "viejo", "texto") or "")
    if antes is None:
        res.falla("arranque 1: falta viejo texto_antes")
    else:
        res.igual("arranque 2: VIEJO.TXT = el texto del arranque 1 y la línea añadida", viejo, antes + LINEA_VIEJO)
    res.igual("arranque 2: ..\\PROG\\LOG.TXT", texto_de(uno(a2, "H10BI", "log", "texto") or ""), LINEA_LOG)

    img = Path(args.imagen).read_bytes()
    if args.comprobador:
        p = subprocess.run([args.comprobador, args.imagen], capture_output=True, text=True)
        if p.returncode == 0:
            res.ok("comprobador del anfitrión: 0 hallazgos")
        else:
            res.falla(f"comprobador del anfitrión: rc={p.returncode}: {p.stdout.strip()}")
    v = h9a.Volumen(img)
    for ruta, esperado in ((("H10I", "DATOS", "NUEVO.TXT"), patron(NUEVO_LEN)),
                           (("H10I", "DATOS", "VIEJO.TXT"), viejo),
                           (("H10I", "PROG", "LOG.TXT"), LINEA_LOG)):
        datos = leer_archivo(v, img, ruta)
        nombre = "\\".join(ruta)
        if datos is None:
            res.falla(f"imagen: \\{nombre} no está")
        else:
            res.igual(f"imagen: \\{nombre} (bytes)", (len(datos), hashlib.sha256(datos).hexdigest()),
                      (len(esperado or b""), hashlib.sha256(esperado or b"").hexdigest()))
    return 1 if res.fallas else 0


# ---- a minimal reader of the image (independent of lib/files)


def cadena(v, c):
    out = []
    while 2 <= c < 0xFFF8 and len(out) <= v.clusters:
        out.append(c)
        c = v.entrada(c)
    return out


def entradas(v, img, cluster):
    if cluster == 0:
        crudo = img[v.root * h9a.SECTOR:(v.root * h9a.SECTOR) + 32 * v.nroot]
    else:
        tam = v.spc * h9a.SECTOR
        crudo = b"".join(img[v.lba_cluster(c) * h9a.SECTOR:v.lba_cluster(c) * h9a.SECTOR + tam] for c in cadena(v, cluster))
    for i in range(0, len(crudo), 32):
        e = crudo[i:i + 32]
        if e[0] == 0:
            break
        if e[0] == 0xE5 or e[11] == 0x0F:
            continue
        yield e


def leer_archivo(v, img, ruta):
    cluster = 0
    for k, nombre in enumerate(ruta):
        n83 = h10b.nombre83(nombre)
        e = next((x for x in entradas(v, img, cluster) if bytes(x[0:11]) == n83), None)
        if e is None:
            return None
        cluster = struct.unpack_from("<H", e, 26)[0]
        if k == len(ruta) - 1:
            size = struct.unpack_from("<I", e, 28)[0]
            tam = v.spc * h9a.SECTOR
            datos = b"".join(img[v.lba_cluster(c) * h9a.SECTOR:v.lba_cluster(c) * h9a.SECTOR + tam]
                             for c in cadena(v, cluster))
            return datos[:size]
    return None


def main():
    ap = argparse.ArgumentParser()
    sp = ap.add_subparsers(dest="cmd", required=True)
    p = sp.add_parser("plantilla")
    p.add_argument("salida")
    p = sp.add_parser("simular")
    p.add_argument("salida")
    p = sp.add_parser("comprobar")
    p.add_argument("--arranque1", required=True)
    p.add_argument("--arranque2", required=True)
    p.add_argument("--imagen", required=True)
    p.add_argument("--comprobador")
    args = ap.parse_args()
    return {"plantilla": cmd_plantilla, "simular": cmd_simular, "comprobar": cmd_comprobar}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
