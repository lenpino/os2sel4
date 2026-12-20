#!/usr/bin/env python3
"""Checks of the native client of H10b (Spec H10, H10b; D-344, 7; D-101;
test/h10bn/README.md).

Usage:
  h10bn.py comprobar --serial COM2 --antes IMG --despues IMG [--comprobador BIN]
  h10bn.py comparar MANIFIESTO_A MANIFIESTO_B

comprobar checks the lines «H10BN …» of one boot against the disk of
scripts/h10b.py before the boot (the listings of the directories) and
after it (the listings after the writes, and the bytes of the files that
the client wrote), and runs the host checker of test/comprobador/ on the
image after the boot. comparar checks that the manifests of A and B are
equal. One line per check («ok» or «FALLA»); exits with 1 if one fails.
"""

import argparse
import hashlib
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h10b  # noqa: E402
import h10bi  # noqa: E402

NUEVO_LEN = 3000
LINEA = re.compile(r"^H10BN (\S+)(.*)$")
CAMPO = re.compile(r'(\w+)=("(?:[^"\\]|\\.)*"|\S+)')
DIRS = ("/disk", "/disk/H10R1", "/disk/H10R1/A", "/disk/H10R1/A/SUB", "/disk/H10C", "/disk/H10C/SUB")
NO_DIRS = ("/disk/H10R1/H10KID.EXE", "/disk/NOHAY", "/disk/H10R1/NOHAY/SUB")


def manifiesto(ruta):
    """The lines «H10BN …» of COM2, without CR."""
    return [x.rstrip("\r") for x in Path(ruta).read_bytes().decode("latin-1").splitlines()
            if x.startswith("H10BN ")]


def campos(resto):
    return {c.group(1): c.group(2) for c in CAMPO.finditer(resto)}


def cadena(v):
    return h10bi.texto_de(v).decode("latin-1") if v else None


def lineas(man):
    """[(class, {field: value})] in order."""
    out = []
    for x in man:
        m = LINEA.match(x)
        if m:
            out.append((m.group(1), campos(m.group(2))))
    return out


def directorio(img, ruta):
    """[(name, attr, size)] of the neutral path ruta («/disk/...») in the image, in the order of its entries."""
    v = h9a.Volumen(img)
    cluster = 0
    for comp in ruta.split("/")[2:]:
        e = next((x for x in h10bi.entradas(v, img, cluster) if bytes(x[0:11]) == h10b.nombre83(comp)), None)
        if e is None or not e[11] & 0x10:
            return None
        cluster = int.from_bytes(e[26:28], "little")
    out = []
    for e in h10bi.entradas(v, img, cluster):
        if e[11] & 0x08:
            continue  # the volume label is not an entry of a directory
        base, ext = bytes(e[0:8]).decode("latin-1").rstrip(), bytes(e[8:11]).decode("latin-1").rstrip()
        nombre = base + ("." + ext if ext else "")
        out.append((nombre, e[11], int.from_bytes(e[28:32], "little")))
    return out


def cmd_comprobar(args):
    res = h10bi.Res()
    ls = lineas(manifiesto(args.serial))
    antes, despues = Path(args.antes).read_bytes(), Path(args.despues).read_bytes()
    if not ls or ls[0][0] != "inicio" or ls[-1][0] != "fin":
        res.falla("el manifiesto no va de «H10BN inicio» a «H10BN fin»")
        return 1
    res.igual("fin lineas", ls[-1][1].get("lineas"), str(len(ls)))
    listas = [(c, f) for c, f in ls if c == "lista"]
    entradas = [f for c, f in ls if c == "e"]

    def entradas_de(k):
        """The entries of the k-th listing, as (name, attr, size)."""
        n0 = sum(int(f["n"]) for _, f in listas[:k])
        return [(cadena(f["name"]), int(f["attr"], 16), int(f["size"])) for f in entradas[n0:n0 + int(listas[k][1]["n"])]]

    orden = list(DIRS) + list(NO_DIRS) + ["/disk/H10C/SUB", "/disk/H10R1"]
    res.igual("directorios listados", [cadena(f["dir"]) for _, f in listas], orden)
    if [cadena(f["dir"]) for _, f in listas] != orden:
        return 1
    for k, d in enumerate(DIRS):
        res.igual(f"lista {d} st", listas[k][1]["st"], "OK")
        res.igual(f"lista {d}: las entradas de la imagen antes del arranque", entradas_de(k), directorio(antes, d))
    for k, d in enumerate(NO_DIRS, len(DIRS)):
        res.igual(f"lista {d}", (listas[k][1]["st"], listas[k][1]["n"]), ("PATH_NOT_FOUND", "0"))
    for k, d in ((len(orden) - 2, "/disk/H10C/SUB"), (len(orden) - 1, "/disk/H10R1")):
        res.igual(f"lista {d} st (después de escribir)", listas[k][1]["st"], "OK")
        res.igual(f"lista {d}: las entradas de la imagen después del arranque", entradas_de(k), directorio(despues, d))

    sim = next((f for c, f in ls if c == "simultaneas"), None)
    n_h10r1 = str(len(directorio(antes, "/disk/H10R1")))
    res.igual("simultaneas en /disk/H10R1", sim and (sim["n1"], sim["n2"], sim["iguales"]), (n_h10r1, n_h10r1, "1"))

    esc = {cadena(f["name"]): f for c, f in ls if c == "escribe"}
    f = esc.get("/disk/H10C/SUB/NATIVO.TXT", {})
    res.igual("escribe /disk/H10C/SUB/NATIVO.TXT", (f.get("open"), f.get("write"), f.get("written"), f.get("close")),
              ("OK", "OK", str(NUEVO_LEN), "OK"))
    f = esc.get("/disk/H10C/NOHAY/X.TXT", {})
    res.igual("escribe /disk/H10C/NOHAY/X.TXT (directorio que no existe)", (f.get("open"), f.get("written")),
              ("PATH_NOT_FOUND", "0"))
    f = esc.get("/disk/H10R1/DURANTE.TXT", {})
    res.igual("escribe /disk/H10R1/DURANTE.TXT", (f.get("open"), f.get("written"), f.get("close")), ("OK", "10", "OK"))
    lee = [f for c, f in ls if c == "lee"]
    res.igual("lee /disk/H10C/SUB/NATIVO.TXT", lee and (lee[0]["open"], lee[0]["size"], lee[0]["distintos"]),
              ("OK", str(NUEVO_LEN), "0"))
    abre = {cadena(f["name"]): f["open"] for c, f in ls if c == "abre"}
    res.igual("abre /disk/H10C/SUB (un directorio, D-334, 5)", abre.get("/disk/H10C/SUB"), "ACCESS_DENIED")
    res.igual("abre /disk/H10R1/H10KID.EXE/X (un archivo como directorio)", abre.get("/disk/H10R1/H10KID.EXE/X"),
              "PATH_NOT_FOUND")
    dur = next((f for c, f in ls if c == "durante"), None)
    res.igual("durante: create y antes", dur and (dur["create"], dur["antes"]), ("OK", "2"))
    if dur:
        # D-344 (4): the result is documented, not decided in advance.
        res.ok(f"durante: despues={dur['despues']} visto={dur['visto']} (documentado)")

    if args.comprobador:
        p = subprocess.run([args.comprobador, args.despues], capture_output=True, text=True)
        if p.returncode == 0:
            res.ok("comprobador del anfitrión: 0 hallazgos")
        else:
            res.falla(f"comprobador del anfitrión: rc={p.returncode}: {p.stdout.strip()}")
    v = h9a.Volumen(despues)
    for ruta, esperado in ((("H10C", "SUB", "NATIVO.TXT"), h10bi.patron(NUEVO_LEN)),
                           (("H10R1", "DURANTE.TXT"), h10bi.patron(10))):
        datos = h10bi.leer_archivo(v, despues, ruta)
        res.igual(f"imagen: \\{'\\'.join(ruta)} (bytes y SHA-256)",
                  datos and (len(datos), hashlib.sha256(datos).hexdigest()[:16]),
                  (len(esperado), hashlib.sha256(esperado).hexdigest()[:16]))
    return 1 if res.fallas else 0


def cmd_comparar(args):
    res = h10bi.Res()
    a, b = manifiesto(args.a), manifiesto(args.b)
    if a and a == b:
        res.ok(f"A = B: {len(a)} líneas iguales")
    else:
        res.falla(f"A y B difieren: {len(a)} y {len(b)} líneas")
        for x, y in zip(a, b):
            if x != y:
                print(f"       A: {x}\n       B: {y}")
                break
    return 1 if res.fallas else 0


def main():
    ap = argparse.ArgumentParser()
    sp = ap.add_subparsers(dest="cmd", required=True)
    p = sp.add_parser("comprobar")
    p.add_argument("--serial", required=True)
    p.add_argument("--antes", required=True)
    p.add_argument("--despues", required=True)
    p.add_argument("--comprobador")
    p = sp.add_parser("comparar")
    p.add_argument("a")
    p.add_argument("b")
    args = ap.parse_args()
    return {"comprobar": cmd_comprobar, "comparar": cmd_comparar}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
