#!/usr/bin/env python3
"""Contrast of the H10 R1 probes in the image h10b with ArcaOS (Spec H10,
H10b; D-344, 7, and its precisions of 18 December 2026).

The oracle is the output of H10DIR.EXE, H10FIND.EXE and H10EXEC.EXE in
ArcaOS (docs/investigacion/h10/2026-12-17-r1/arcaos/salida/DIR.TXT, FIND.TXT
and EXEC.TXT). The manifest is the COM1 of the image h10b, where the same
binaries write the same lines: «S0 <PROBE>.<case> <field>=<value> ...».

The lines of a probe are those from its line «cabecera» to its line «fin»,
with the lines of its child H10KID.EXE inside them, whose case is written
«H10KID.<case>».

Every line is split into items (case, field, value). For each probe the
items are aligned by (case, field) in order (difflib), and every item that
differs, is missing in os2sel4 or is only in os2sel4 is a difference. Each
difference must match one rule of test/h10b/diferencias.toml (probe, case and
field as fnmatch patterns, case also as a list of them, and optionally the ArcaOS and os2sel4 values); the
rule gives its class and its reason. A difference without a rule fails.

A case is «contrasted» if all its items are present on both sides and every
difference has a class that does not prevent the contrast; a case with a
missing item, or with a difference of class «provisional» (a provisional
entry, precision 2) or «precondicion» (the state before the case is not the
one of ArcaOS), is «not contrasted»: a skipped case never counts as
contrasted. A rule that matches nothing is reported as
stale, and fails too.

The lines of H10B.EXE itself are checked against fixed values (PROPIAS):
the drive and directory of the start, each probe run with 0, and the case
«letras» (precision 1: two letters on one volume share the sharing
restrictions of a file and the hold of a running EXE).

Usage:
  h10b_contrastar.py MANIFIESTO [--reglas F]
Prints one line per difference and per case, then the totals. Exits with 1
if a difference has no rule, a rule is stale, or a probe has no «fin».
"""

import argparse
import difflib
import fnmatch
import re
import sys
import tomllib
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
ORACULO = RAIZ / "docs/investigacion/h10/2026-12-17-r1/arcaos/salida"
REGLAS = RAIZ / "test/h10b/diferencias.toml"
SONDAS = (("H10DIR", "DIR.TXT"), ("H10FIND", "FIND.TXT"), ("H10EXEC", "EXEC.TXT"))
NO_CONTRASTA = ("provisional", "precondicion")
# (case, field, value) of H10B.EXE (test/h10b/h10b.c).
PROPIAS = (
    ("prep", "disk_rc", "0"), ("prep", "dir_rc", "0"),
    ("h10dir", "exec_rc", "0"), ("h10find", "exec_rc", "0"), ("h10exec", "exec_rc", "0"),
    ("letras", "open_c_rc", "0"), ("letras", "open_e_write_rc", "32"), ("letras", "open_e_read_rc", "0"),
    ("letras", "close_c_rc", "0"), ("letras", "open_exe_rc", "0"), ("letras_exe", "exec_rc", "32"),
    ("letras", "close_exe_rc", "0"), ("letras_exe_despues", "exec_rc", "0"), ("fin", "ok", "1"),
)
LINEA = re.compile(r"^S0 (H10[A-Z]+)\.(\S+) (.*)$")
CAMPO = re.compile(r'(\w+)=("(?:[^"\\]|\\.)*"|\S+)')


def items(texto, sonda, hijo="H10KID"):
    """[(case, field, value)] of the lines of sonda, in order: from its line
    «cabecera» to its line «fin», with the lines of hijo inside them (case
    «H10KID.<case>»). Without a «cabecera», the lines of sonda alone."""
    out, dentro = [], False
    for bruta in texto.splitlines():
        m = LINEA.match(bruta.strip("\r"))
        if not m:
            continue
        if m.group(1) == sonda and m.group(2) == "cabecera":
            dentro = True
        if m.group(1) == sonda:
            caso = m.group(2)
        elif dentro and hijo and m.group(1) == hijo:
            caso = f"{hijo}.{m.group(2)}"
        else:
            continue
        for c in CAMPO.finditer(m.group(3)):
            out.append((caso, c.group(1), c.group(2)))
        if m.group(1) == sonda and m.group(2) == "fin":
            dentro = False
    return out


def regla_de(reglas, sonda, caso, campo, arcaos, os2sel4):
    for i, r in enumerate(reglas):
        if r.get("sonda", "*") != "*" and not fnmatch.fnmatchcase(sonda, r["sonda"]):
            continue
        casos = r["caso"] if isinstance(r["caso"], list) else [r["caso"]]   # a pattern or a list of them
        if not any(fnmatch.fnmatchcase(caso, c) for c in casos) or not fnmatch.fnmatchcase(campo, r["campo"]):
            continue
        if "arcaos" in r and r["arcaos"] != arcaos:
            continue
        if "os2sel4" in r and r["os2sel4"] != os2sel4:
            continue
        return i, r
    return None, None


def contrastar(sonda, a, b, reglas, usadas, out):
    """Differences and case states of one probe. Returns (failures, {case: state})."""
    fallas = 0
    estado = {}
    for caso, _, _ in a + b:
        estado.setdefault(caso, "contrastado")
    ka = [(c, f) for c, f, _ in a]
    kb = [(c, f) for c, f, _ in b]
    dif = []
    for op, i1, i2, j1, j2 in difflib.SequenceMatcher(a=ka, b=kb, autojunk=False).get_opcodes():
        if op == "equal":
            for i, j in zip(range(i1, i2), range(j1, j2)):
                if a[i][2] != b[j][2]:
                    dif.append((a[i][0], a[i][1], a[i][2], b[j][2]))
            continue
        for i in range(i1, i2):
            dif.append((a[i][0], a[i][1], a[i][2], None))
        for j in range(j1, j2):
            dif.append((b[j][0], b[j][1], None, b[j][2]))
    for caso, campo, va, vb in dif:
        av = "(falta)" if va is None else va
        bv = "(falta)" if vb is None else vb
        i, r = regla_de(reglas, sonda, caso, campo, av, bv)
        if r is None:
            fallas += 1
            out.append(f"FALLA  {sonda}.{caso} {campo}: ArcaOS {av}, os2sel4 {bv}: sin clasificar")
            continue
        usadas.add(i)
        out.append(f"dif    {sonda}.{caso} {campo}: ArcaOS {av}, os2sel4 {bv}: {r['clase']}")
        if va is None or vb is None or r["clase"] in NO_CONTRASTA:
            estado[caso] = "no contrastado"
        elif estado[caso] == "contrastado":
            estado[caso] = "contrastado con diferencias"
    return fallas, estado


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("manifiesto")
    ap.add_argument("--reglas", default=str(REGLAS))
    args = ap.parse_args()
    reglas = tomllib.loads(Path(args.reglas).read_text(encoding="utf-8")).get("diferencia", [])
    texto = Path(args.manifiesto).read_bytes().decode("latin-1")
    out, usadas, fallas = [], set(), 0
    totales = {}
    for sonda, archivo in SONDAS:
        a = items((ORACULO / archivo).read_bytes().decode("latin-1"), sonda)
        b = items(texto, sonda)
        if (("fin", "ok", "1") not in b):
            fallas += 1
            out.append(f"FALLA  {sonda}: no hay «S0 {sonda}.fin ok=1» en el manifiesto")
        f, estado = contrastar(sonda, a, b, reglas, usadas, out)
        fallas += f
        for caso, e in estado.items():
            out.append(f"caso   {sonda}.{caso}: {e}")
            totales[e] = totales.get(e, 0) + 1
    propias = items(texto, "H10B", hijo=None)
    for caso, campo, valor in PROPIAS:
        obtenidos = [v for c, f, v in propias if (c, f) == (caso, campo)]
        if obtenidos == [valor]:
            out.append(f"ok     H10B.{caso} {campo}={valor}")
        else:
            fallas += 1
            out.append(f"FALLA  H10B.{caso} {campo}: {obtenidos or 'sin línea'}, se espera {valor}")
    for i, r in enumerate(reglas):
        if i not in usadas:
            fallas += 1
            out.append(f"FALLA  regla {i + 1} ({r.get('sonda', '*')}.{r['caso']} {r['campo']}) no se aplica")
    print("\n".join(out))
    resumen = ", ".join(f"{k} {totales.get(k, 0)}" for k in ("contrastado", "contrastado con diferencias",
                                                            "no contrastado"))
    print(f"total  casos: {resumen}; diferencias sin clasificar o reglas sin uso: {fallas}")
    print("ok     todas las diferencias están clasificadas" if fallas == 0 else "FALLA  hay diferencias sin clasificar")
    return 1 if fallas else 0


if __name__ == "__main__":
    sys.exit(main())
