#!/usr/bin/env python3
"""Check of the budgets line of memory in COM2 (Spec S10, R4; D-211).

Usage: scripts/memoria_comprobar.py <serial.log>
Exits with 0 if the COM2 log has at most one line starting with «memoria:
presupuestos » and, if it has one, it is consistent by the rule of
scripts/compare-baseline.py (presupuestos_coherentes): the images with the
real memory server log it once at boot; those with the memory echo of S3 and
S7 do not. The test scripts drop that line from their failure patterns with
sin_presupuestos (common.sh).
"""

import importlib.util
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("compare_baseline", RAIZ / "scripts" / "compare-baseline.py")
compare = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(compare)


def main():
    texto = Path(sys.argv[1]).read_bytes().decode("utf-8", "replace").replace("\r", "")
    lineas = [l for l in texto.split("\n") if l.startswith("memoria: presupuestos ")]
    if len(lineas) > 1:
        print(f"memoria_comprobar: {len(lineas)} líneas de presupuestos, se esperaba una")
        return 1
    if lineas and not compare.presupuestos_coherentes(lineas[0]):
        print(f"memoria_comprobar: línea de presupuestos incoherente: {lineas[0]}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
