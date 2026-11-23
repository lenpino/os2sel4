#!/usr/bin/env python3
"""Summary of the measurements of the h6bm image (Spec H6b, R6; D-279, 4;
test/h6bm/README.md). Reports only: there is no threshold.

Usage: h6bm_medidas.py <run>...

A run is the path of its logs without «.serial.log» and «.com1.log», as
scripts/test-h6bm.sh keeps them (out/h6bm-corridas/<label>). The group of
a run is its label up to the last «-»: «R6-2» belongs to «R6».

For every run and case it prints, in µs per call, the minimum, the quartiles,
the p95 and the maximum of the batches, converted with «time: tsc hz» of
COM2. For every group with more than one run: the median of the medians of
its runs and their range (minimum and maximum). Then the differences of the
medians, absolute (µs) and relative (%):
  - sleep0 (DosSleep(0)) of every other group against the group «R6»;
  - in every group: cur16 against cur32 (VioGetCurPos of VIOCALLS against
    the one of TEXT32), and cur16 minus vacia16 (the 16-bit loop without the
    VMCALL) against cur32.
Last, the p95 of every run of cur16 and cur32, and of par16 and par32 (the
same calls in alternation, Spec H6b, R8): the tail of the 16-bit path.
"""

import re
import statistics
import sys
from pathlib import Path

CASOS = [("SLEEPMED", "sleep0"), ("VIOMED", "vacia16"), ("VIOMED", "cur16"), ("VIOMED", "cur32"),
         ("VIOMED", "par16"), ("VIOMED", "par32")]
CAMPOS = ["min_c", "p25_c", "mediana_c", "p75_c", "p95_c", "max_c"]
REFERENCIA = "R6"


def lineas(ruta):
    try:
        texto = Path(ruta).read_bytes().decode("latin-1")
    except FileNotFoundError:
        return []
    return [l.rstrip("\r") for l in texto.split("\n") if l.strip()]


def leer(prefijo):
    """(tsc hz, {case: {field: cycles}}) of one run."""
    hz = None
    for l in lineas(f"{prefijo}.serial.log"):
        m = re.match(r"time: tsc hz=(\d+)", l)
        if m:
            hz = int(m.group(1))
    datos = {}
    for l in lineas(f"{prefijo}.com1.log"):
        m = re.match(r"S0 (\w+)\.(\w+) (\w+)=(\d+)$", l)
        if m:
            datos.setdefault((m.group(1), m.group(2)), {})[m.group(3)] = int(m.group(4))
    return hz, datos


def grupo(prefijo):
    nombre = Path(prefijo).name
    return nombre.rsplit("-", 1)[0] if "-" in nombre else nombre


def us(c, hz):
    return c * 1e6 / hz


def pct(a, b):
    return f"{(a - b) * 100 / b:+.1f} %" if b else "-"


def main(argv):
    if len(argv) < 2:
        print("uso: h6bm_medidas.py <corrida>...")
        return 2
    medianas = {}   # group -> case -> [median of each run, µs]
    p95s = {}       # group -> case -> [p95 of each run, µs]
    for prefijo in argv[1:]:
        hz, datos = leer(prefijo)
        if hz is None:
            print(f"h6bm_medidas: falta «time: tsc hz» en {prefijo}.serial.log")
            return 1
        print(f"== {Path(prefijo).name} (tsc_hz={hz})")
        print(f"{'caso':>8} {'lote':>7} " + " ".join(f"{c[:-2] + '_us':>11}" for c in CAMPOS))
        for sonda, caso in CASOS:
            d = datos.get((sonda, caso))
            if d is None or any(c not in d for c in CAMPOS):
                continue
            print(f"{caso:>8} {d['lote']:>7} " + " ".join(f"{us(d[c], hz):>11.2f}" for c in CAMPOS))
            medianas.setdefault(grupo(prefijo), {}).setdefault(caso, []).append(us(d["mediana_c"], hz))
            p95s.setdefault(grupo(prefijo), {}).setdefault(caso, []).append(us(d["p95_c"], hz))
    print("== grupos: mediana de las medianas (µs) y su rango entre corridas")
    resumen = {}
    for g, casos in medianas.items():
        for caso, v in casos.items():
            resumen.setdefault(g, {})[caso] = statistics.median(v)
            print(f"{g:>10} {caso:>8} corridas={len(v)} mediana={statistics.median(v):.2f} "
                  f"min={min(v):.2f} max={max(v):.2f}")
    if REFERENCIA in resumen and "sleep0" in resumen[REFERENCIA]:
        ref = resumen[REFERENCIA]["sleep0"]
        print(f"== sleep0 frente a {REFERENCIA} (diferencia de las medianas)")
        for g, casos in resumen.items():
            if g != REFERENCIA and "sleep0" in casos:
                a = casos["sleep0"]
                print(f"{g:>10} {a:.2f} µs, {REFERENCIA} {ref:.2f} µs: {REFERENCIA} - {g} = {ref - a:+.2f} µs "
                      f"({pct(ref, a)} sobre {g})")
    for g, casos in resumen.items():
        if all(c in casos for c in ("vacia16", "cur16", "cur32")):
            c16, c32, v16 = casos["cur16"], casos["cur32"], casos["vacia16"]
            print(f"== 16 frente a 32 bits en {g}")
            print(f"cur16 {c16:.2f} µs, cur32 {c32:.2f} µs: cur16 - cur32 = {c16 - c32:+.2f} µs ({pct(c16, c32)})")
            print(f"cur16 - vacia16 = {c16 - v16:.2f} µs, cur32 {c32:.2f} µs: diferencia {c16 - v16 - c32:+.2f} µs "
                  f"({pct(c16 - v16, c32)})")
    for g, casos in p95s.items():
        for a, b in (("cur16", "cur32"), ("par16", "par32")):
            if a in casos and b in casos:
                print(f"== cola en {g}: p95 por corrida (µs), {a} " + ", ".join(f"{v:.2f}" for v in casos[a]) +
                      f"; {b} " + ", ".join(f"{v:.2f}" for v in casos[b]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
