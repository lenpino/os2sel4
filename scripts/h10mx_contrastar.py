#!/usr/bin/env python3
"""Contrast of the probes of the ArcaOS sessions before H10c in the image
h10mx (Spec H10, «Maintenance after H10c», item 3; D-203, precisions of 21
and 22 December 2026; test/h10mx/README.md).

The oracles are the outputs of H10EXE2.EXE in the first session
(docs/investigacion/h10/2026-12-20-pre-h10c/arcaos/salida/EXE2.TXT) and of
H10EXE3.EXE in the second one (2026-12-21-pre-h10c-2/arcaos/salida/EXE3.TXT).
The manifest is the COM1 of the image h10mx, where H10EXE2.EXE (the same
binary) and H10EXE3M.EXE (the same source, test/h10pc2/h10exe3.c) write the
same lines, with the lines of their children H10X*.EXE inside them.

The alignment and the classes are those of scripts/h10b_contrastar.py, whose
functions this script uses, with the rules of test/h10mx/diferencias.toml.
One class is added: «no_ejecutado», a case that the image does not run (the
mode «a» of the probes, drive A: without a diskette); such a case is not
contrasted.

The lines of H10MX.EXE itself are checked against fixed values (PROPIAS), and
so are the lines of H10KID.EXE, the PROG.EXE of PATH: it runs only in the
case d.path, with its full path as the module name.

Usage:
  h10mx_contrastar.py MANIFIESTO [--reglas F]
Prints one line per difference and per case, then the totals. Exits with 1
if a difference has no rule, a rule is stale, a fixed value differs or a
probe has no «fin».
"""

import argparse
import re
import sys
import tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h10b_contrastar as hb  # noqa: E402

RAIZ = Path(__file__).resolve().parent.parent
H10 = RAIZ / "docs/investigacion/h10"
SONDAS = (("H10EXE2", H10 / "2026-12-20-pre-h10c/arcaos/salida/EXE2.TXT"),
          ("H10EXE3", H10 / "2026-12-21-pre-h10c-2/arcaos/salida/EXE3.TXT"))
REGLAS = RAIZ / "test/h10mx/diferencias.toml"
hb.NO_CONTRASTA = ("provisional", "precondicion", "no_ejecutado")
# The probes have digits in their names (H10EXE2, H10EXE3), which the line pattern of h10b does not take.
hb.LINEA = re.compile(r"^S0 (H10[A-Z0-9]+)\.(\S+) (.*)$")


def ruta(*partes):
    """A path as s0_texto writes it: «\\» as «\\x5C», in quotes."""
    return '"' + "\\x5C".join(partes) + '"'


M, L, W = ruta("C:", "H10MX", "M", "PROG.EXE"), ruta("C:", "H10MX", "L", "PROG.EXE"), ruta("C:", "H10MX", "W",
                                                                                            "PROG.EXE")
# (case, field, value) of H10MX.EXE (test/h10mx/h10mx.c).
PROPIAS = (
    ("prep", "disk_rc", "0"), ("prep", "dir_rc", "0"), ("h10exe2", "exec_rc", "0"), ("h10exe3", "exec_rc", "0"),
    ("d", "dir_rc", "0"), ("d.path", "exec_rc", "0"),
    ("d.sinpath", "exec_rc", "0"), ("d.sinpath.hijo", "exec_rc", "5"), ("d.sinpath.hijo", "objeto", '"PROG.EXE"'),
    ("d.comodin", "exec_rc", "206"), ("d.comodin", "objeto", '"PRO?.EXE"'),
    ("m", "dir_rc", "0"), ("m", "exec_rc", "193"), ("m", "objeto", M), ("m", "retenido_rc", "0"),
    ("l", "dir_rc", "0"), ("l", "exec_rc", "21"), ("l", "objeto", L), ("l", "retenido_rc", "0"),
    ("w", "dir_rc", "0"), ("w", "open_rc", "0"), ("w", "exec_rc", "32"), ("w", "objeto", W),
    ("w", "close_rc", "0"), ("w", "retenido_rc", "0"),
    # I-12: the values of DosQueryHType do not change (baseline: VIOKBD.htype1 and PIPES.crear).
    ("htype.consola", "rc", "0"), ("htype.consola", "tipo", "0x00000001"), ("htype.consola", "attr", "0x00008083"),
    ("htype.archivo", "open_rc", "0"), ("htype.archivo", "rc", "0"), ("htype.archivo", "tipo", "0x00000000"),
    ("htype.archivo", "attr", "0x00000000"), ("htype.pipe", "create_rc", "0"),
    ("htype.lectura", "rc", "0"), ("htype.lectura", "tipo", "0x00000002"), ("htype.lectura", "attr", "0x00000003"),
    ("htype.escritura", "rc", "0"), ("htype.escritura", "tipo", "0x00000002"),
    ("htype.escritura", "attr", "0x00000005"),
    ("fin", "ok", "1"),
)
KID = ruta("C:", "H10MX", "BIN", "PROG.EXE")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("manifiesto")
    ap.add_argument("--reglas", default=str(REGLAS))
    args = ap.parse_args()
    reglas = tomllib.loads(Path(args.reglas).read_text(encoding="utf-8")).get("diferencia", [])
    texto = Path(args.manifiesto).read_bytes().decode("latin-1")
    out, usadas, fallas = [], set(), 0
    totales = {}
    for sonda, oraculo in SONDAS:
        a = hb.items(oraculo.read_bytes().decode("latin-1"), sonda, hijo="H10X")
        b = hb.items(texto, sonda, hijo="H10X")
        if ("fin", "ok", "1") not in b:
            fallas += 1
            out.append(f"FALLA  {sonda}: no hay «S0 {sonda}.fin ok=1» en el manifiesto")
        f, estado = hb.contrastar(sonda, a, b, reglas, usadas, out)
        fallas += f
        for caso, e in estado.items():
            out.append(f"caso   {sonda}.{caso}: {e}")
            totales[e] = totales.get(e, 0) + 1
    propias = hb.items(texto, "H10MX", hijo=None)
    for caso, campo, valor in PROPIAS:
        obtenidos = [v for c, f, v in propias if (c, f) == (caso, campo)]
        if obtenidos == [valor]:
            out.append(f"ok     H10MX.{caso} {campo}={valor}")
        else:
            fallas += 1
            out.append(f"FALLA  H10MX.{caso} {campo}: {obtenidos or 'sin línea'}, se espera {valor}")
    # PROG.EXE of PATH (H10KID.EXE «exe <case>») runs only in d.path.
    kid = hb.items(texto, "H10KID", hijo=None)
    casos = sorted({c for c, _, _ in kid})
    modulo = [v for c, f, v in kid if (c, f) == ("d.path", "kid_module")]
    if casos == ["d.path"] and modulo == [KID]:
        out.append(f"ok     H10KID solo en d.path, kid_module={KID}")
    else:
        fallas += 1
        out.append(f"FALLA  H10KID: casos {casos}, kid_module {modulo}; se espera solo d.path con {KID}")
    for i, r in enumerate(reglas):
        if i not in usadas:
            fallas += 1
            out.append(f"FALLA  regla {i + 1} ({r.get('sonda', '*')}.{r['caso']} {r['campo']}) no se aplica")
    print("\n".join(out))
    resumen = ", ".join(f"{k} {totales.get(k, 0)}" for k in ("contrastado", "contrastado con diferencias",
                                                            "no contrastado"))
    print(f"total  casos: {resumen}; diferencias sin clasificar, valores fijos distintos o reglas sin uso: {fallas}")
    print("ok     todas las diferencias están clasificadas" if fallas == 0 else "FALLA  hay diferencias sin clasificar")
    return 1 if fallas else 0


if __name__ == "__main__":
    sys.exit(main())
