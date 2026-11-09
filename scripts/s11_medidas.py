#!/usr/bin/env python3
"""Summary of the measurements of SINKMED (Spec S11; D-224): reads COM1 and
COM2 of the s11 image and prints, per size, the median and the p95 in µs, the
IPC per call and the bytes per µs, using «time: tsc hz» of COM2. Reports only:
there is no threshold.

Usage: s11_medidas.py <serial.log (COM2)> <com1.log>
"""

import re
import sys


def lineas(ruta):
    with open(ruta, "rb") as f:
        return [l.rstrip("\r") for l in f.read().decode("latin-1").split("\n") if l.strip()]


def main(argv):
    if len(argv) != 3:
        print("uso: s11_medidas.py <serial.log> <com1.log>")
        return 2
    hz = None
    for l in lineas(argv[1]):
        m = re.match(r"time: tsc hz=(\d+)", l)
        if m:
            hz = int(m.group(1))
    if hz is None:
        print("s11_medidas: falta «time: tsc hz» en COM2")
        return 1
    casos = {}
    for l in lineas(argv[2]):
        m = re.match(r"S0 SINKMED\.(\w+) (\w+)=(\d+)", l)
        if m:
            casos.setdefault(m.group(1), {})[m.group(2)] = int(m.group(3))
    us = lambda c: c * 1e6 / hz
    print(f"tsc_hz={hz}")
    print(f"{'caso':>6} {'tam':>8} {'lote':>6} {'mediana_us':>12} {'p95_us':>12} {'ipc':>8} {'bytes_us':>10}")
    for caso, d in casos.items():
        if "mediana_c" not in d or "tam" not in d:
            continue
        ipc = d["escrituras"] / (d["lote"] * d["muestras"])
        med = us(d["mediana_c"])
        bytes_us = d["tam"] / med if med else 0.0
        print(f"{caso:>6} {d['tam']:>8} {d['lote']:>6} {med:>12.2f} {us(d['p95_c']):>12.2f} {ipc:>8.1f} {bytes_us:>10.1f}")
    if "hilo" in casos:
        h = casos["hilo"]
        print(f"DosCreateThread+DosWaitThread lote={h['lote']} mediana_us={us(h['mediana_c']):.2f} p95_us={us(h['p95_c']):.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
