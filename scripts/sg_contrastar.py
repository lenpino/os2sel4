#!/usr/bin/env python3
"""Contrast of the image sg with ArcaOS (Spec SG; test/sg/image/README.md).

The oracle is the output of SGR1.EXE (groups a to j and z) and of SGR3.EXE
in ArcaOS (docs/investigacion/sg/2026-12-28-sg-r1/arcaos/). SGR1.EXE ended in
the middle of group f; SGR2.EXE, the second session, ran some of the remaining
cases, and the oracle of f has them after its own. The manifest is the COM1 of
the image, where SG.EXE writes the lines of the same cases. A run goes from a
line «cabecera» to the next one; the runs of the manifest are compared with
those of the oracle, in order. The items (case, field, value) of a run are
aligned as in scripts/h10b_contrastar.py, and each difference must match one
rule of test/sg/image/diferencias.toml, whose key sonda is «SGR1.<group>» or
«SGR3.<case>». A rule whose os2sel4 is a list stands for one rule per value.

Usage: sg_contrastar.py MANIFIESTO [--reglas F]
Prints each difference, then the number of items by run and by class. Exits
with 1 if a difference has no rule, a rule is stale, a run is missing or the
manifest has no «S0 SG.fin ok=1».
"""

import argparse
import difflib
import re
import sys
import tomllib
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from h10b_contrastar import CAMPO, regla_de  # noqa: E402

RAIZ = Path(__file__).resolve().parent.parent
ORACULO = RAIZ / "docs/investigacion/sg/2026-12-28-sg-r1/arcaos"
REGLAS = RAIZ / "test/sg/image/diferencias.toml"
SGR1 = "abcdefghijz"
SGR3 = ("level99", "sizes", "grown", "closed", "wronly", "devcon", "devnul", "stdout", "stdin", "piper", "pipew",
        "names", "level5")
# The probe writes «x» or «xy» on the handle 0 that a failed DosOpen leaves: here, the console.
LINEA = re.compile(r"^x?y?S0 (SGR?[123]?)\.(\S+) (.*)$")


def corridas(texto):
    """[[(case, field, value)]]: one list per line «cabecera»; the lines of SG.EXE itself apart."""
    out, propias = [], []
    for bruta in texto.splitlines():
        m = LINEA.match(bruta.strip("\r"))
        if not m:
            continue
        nuevos = [(m.group(2), c.group(1), c.group(2)) for c in CAMPO.finditer(m.group(3))]
        if m.group(1) == "SG":
            propias += nuevos
            continue
        if m.group(2) == "cabecera":
            out.append([])
        if out:
            out[-1] += nuevos
    return out, propias


def oraculo():
    def leer(ruta):
        (r,), _ = corridas(ruta.read_bytes().decode("latin-1"))
        return r
    out = [(f"SGR1.{g}", leer(ORACULO / f"{g.upper()}.TXT")) for g in SGR1]
    for sonda, items in out:
        if sonda == "SGR1.f":
            items += [x for x in leer(ORACULO / "sgr2" / "K.TXT") if x[0].startswith("f.")]
    return out + [(f"SGR3.{c}", leer(ORACULO / "sgr3" / f"{c}.TXT")) for c in SGR3]


def diferencias(a, b):
    ka, kb = [x[:2] for x in a], [x[:2] for x in b]
    for op, i1, i2, j1, j2 in difflib.SequenceMatcher(a=ka, b=kb, autojunk=False).get_opcodes():
        if op == "equal":
            for x, y in zip(a[i1:i2], b[j1:j2]):
                if x[2] != y[2]:
                    yield x[0], x[1], x[2], y[2]
            continue
        for x in a[i1:i2]:
            yield x[0], x[1], x[2], "(falta)"
        for y in b[j1:j2]:
            yield y[0], y[1], "(falta)", y[2]


def leer_reglas(ruta):
    out = []
    for r in tomllib.loads(Path(ruta).read_text(encoding="utf-8")).get("diferencia", []):
        v = r.get("os2sel4")
        out += [{**r, "os2sel4": x} for x in v] if isinstance(v, list) else [r]
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("manifiesto")
    ap.add_argument("--reglas", default=str(REGLAS))
    args = ap.parse_args()
    reglas = leer_reglas(args.reglas)
    b, propias = corridas(Path(args.manifiesto).read_bytes().decode("latin-1"))
    a = oraculo()
    fallas, usadas, clases = 0, set(), Counter()
    if propias != [("fin", "ok", "1")]:
        fallas += 1
        print(f"FALLA  líneas de SG.EXE: {propias or 'ninguna'}; se espera solo «S0 SG.fin ok=1»")
    if len(a) != len(b):
        fallas += 1
        print(f"FALLA  {len(b)} corridas en el manifiesto, se esperan {len(a)}")
    for (sonda, x), y in zip(a, b):
        propia = Counter()
        for caso, campo, va, vb in diferencias(x, y):
            i, r = regla_de(reglas, sonda, caso, campo, va, vb)
            if r is None:
                fallas += 1
                print(f"FALLA  {sonda} {caso} {campo}: ArcaOS {va}, os2sel4 {vb}: sin clasificar")
                continue
            usadas.add(i)
            propia[r["clase"]] += 1
            print(f"dif    {sonda} {caso} {campo}: ArcaOS {va}, os2sel4 {vb}: {r['clase']}")
        faltan = sum(1 for d in diferencias(x, y) if d[3] == "(falta)")
        iguales = len(x) - faltan - sum(1 for d in diferencias(x, y) if "(falta)" not in d[2:])
        clases += propia
        clases["iguales"] += iguales
        print(f"ok     {sonda}: {iguales} de {len(x)} datos de ArcaOS iguales; {dict(propia)}")
    for i, r in enumerate(reglas):
        if i not in usadas:
            fallas += 1
            print(f"FALLA  regla {i + 1} ({r.get('sonda', '*')} {r['caso']} {r['campo']} {r.get('os2sel4', '')}) no se aplica")
    print(f"total  {dict(clases)}; sin clasificar, reglas sin uso o faltas: {fallas}")
    return 1 if fallas else 0


if __name__ == "__main__":
    sys.exit(main())
