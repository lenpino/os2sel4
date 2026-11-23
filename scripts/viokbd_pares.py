#!/usr/bin/env python3
"""Comparison of the manual cases of the dual VIOKBD by the pairs (character,
scan code) received (Spec H6b, R7; as in R1 of H6), not by the order of the
keys.

Usage: viokbd_pares.py <output of os2sel4>...

A pair is bytes 0 and 1 (chChar and chScan) of the KBDKEYINFO of 16 bits of
every «car_<hex>» and «tecla_<name>» line of the probe with a read with wait
(the «_resto» lines, read without wait, and a chChar of 0 are not pairs).

The reference is the union of the ArcaOS runs in a window in REFERENCIA,
with the run of every pair: the line of 95 characters of 23 November gave
93 pairs, because the line was typed with two keys missing (space and «&»,
docs/investigacion/s0/2026-11-23/RECOLECCION.txt), and the runs of R1 of
H6 complete it. Every pair of os2sel4 must be in the reference: its
character with the same scan code in at least one run. A character of
os2sel4 with only other scan codes in the reference, or absent from it, is
a difference. Exits with 0 if there is none, 1 if there is, 2 on a usage
error.
"""

import re
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[1]
INV = RAIZ / "docs" / "investigacion" / "s0"
REFERENCIA = [
    "2026-11-14/VIOKBD-MANUAL-VENTANA.TXT",
    "2026-11-14b/VIOKBD-MANUAL-VENTANA.TXT",
    "2026-11-14c/VIOKBD-MANUAL-VENTANA.TXT",
    "2026-11-15/VIOKBD-MANUAL9-VENTANA.TXT",
    "2026-11-23/VIOKBDM-VENTANA.TXT",
    "2026-11-23/VIOKBD9-VENTANA.TXT",
]
PAR = re.compile(r'^S0 VIOKBD\.((?:car|tecla)_[A-Za-z0-9_]+) bytes="([0-9A-F]{2}) ([0-9A-F]{2})')


def pares(ruta):
    """[(case, character, scan code)] of an output, in order."""
    res = []
    for l in Path(ruta).read_bytes().decode("latin-1").splitlines():
        m = PAR.match(l.rstrip("\r"))
        if m and not m.group(1).endswith("_resto") and m.group(2) != "00":
            res.append((m.group(1), int(m.group(2), 16), int(m.group(3), 16)))
    return res


def referencia():
    """{character: {scan code: [runs]}}."""
    ref = {}
    for r in REFERENCIA:
        for _, c, s in pares(INV / r):
            ref.setdefault(c, {}).setdefault(s, []).append(r.split("/")[0])
    return ref


def mostrar(c):
    return repr(chr(c))


def main(argv):
    if len(argv) < 2:
        print("uso: viokbd_pares.py <salida de os2sel4>...")
        return 2
    ref = referencia()
    iguales = diferencias = 0
    for ruta in argv[1:]:
        for caso, c, s in pares(ruta):
            corridas = ref.get(c, {}).get(s)
            if corridas:
                iguales += 1
                continue
            diferencias += 1
            otros = ", ".join(f"0x{k:02X} ({', '.join(sorted(set(v)))})" for k, v in sorted(ref.get(c, {}).items()))
            print(f"diferencia {Path(ruta).name} {caso}: {mostrar(c)} scan=0x{s:02X}; ArcaOS: {otros or 'sin el carácter'}")
    print(f"pares: {iguales} iguales a una corrida de ArcaOS, {diferencias} distintos")
    return 0 if diferencias == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
