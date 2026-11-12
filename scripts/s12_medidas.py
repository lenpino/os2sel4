#!/usr/bin/env python3
"""Summary of the measurements of S12ARCH (Spec S12, R5; D-253, 2; D-256, 4):
reads COM1 and COM2 of the s12 image and prints, per series, the median and
the p95 in µs, using «time: tsc hz» of COM2, and for the reads the bytes per
µs without the seek that precedes every read (series «mover»). Reports only:
there is no threshold.

Series: l64k and llim are DosSetFilePtr to 0 plus DosRead of 64 KB and of the
whole space limit; mover is DosSetFilePtr alone; abrir is DosOpen of an
existing file plus DosClose.

Usage: s12_medidas.py <serial.log (COM2)> <com1.log>
"""

import re
import sys


def lineas(ruta):
    with open(ruta, "rb") as f:
        return [l.rstrip("\r") for l in f.read().decode("latin-1").split("\n") if l.strip()]


def main(argv):
    if len(argv) != 3:
        print("uso: s12_medidas.py <serial.log> <com1.log>")
        return 2
    hz = None
    for l in lineas(argv[1]):
        m = re.match(r"time: tsc hz=(\d+)", l)
        if m:
            hz = int(m.group(1))
    if hz is None:
        print("s12_medidas: falta «time: tsc hz» en COM2")
        return 1
    casos = {}
    for l in lineas(argv[2]):
        m = re.match(r"S0 S12ARCH\.(\w+) (\w+)=(\d+)", l)
        if m:
            casos.setdefault(m.group(1), {})[m.group(2)] = int(m.group(3))
    us = lambda c: c * 1e6 / hz
    mover = us(casos["mover"]["mediana_c"]) if "mediana_c" in casos.get("mover", {}) else 0.0
    print(f"tsc_hz={hz}")
    print(f"{'serie':>6} {'tam':>8} {'lote':>6} {'mediana_us':>12} {'p95_us':>12} {'bytes_us':>10}")
    for caso in ("l64k", "llim", "mover", "abrir"):
        d = casos.get(caso)
        if d is None or "mediana_c" not in d:
            continue
        med = us(d["mediana_c"])
        leido = med - mover if caso in ("l64k", "llim") else 0.0
        bytes_us = d["tam"] / leido if leido > 0 else 0.0
        print(f"{caso:>6} {d['tam']:>8} {d['lote']:>6} {med:>12.2f} {us(d['p95_c']):>12.2f} {bytes_us:>10.1f}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
