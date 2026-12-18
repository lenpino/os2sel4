#!/usr/bin/env python3
"""Summary of the reserve of modules and of files.read in the loads of the
OS/2 server (Spec H10, H10a; D-343, precision of 17 December 2026), from the
COM2 logs of an image with OS2_MEDIDAS and OS2_MEDIDAS_DIFERIDAS (h10am,
h7m).

Usage: scripts/reserva_h10a.py <serial.log>...

Every log is one boot. The lines «os2: medida reserva» come one per load, in
the order of the loads, with the counters after it: the reserve in use and
its peak (bytes), its size, the entries of the registry, and the calls of
files.read and their bytes since boot. For every log it prints the loads,
the size of the reserve, the use after the first and after the last load,
the minimum and maximum use after every load, the peak, the entries of the
registry after the first and the last load, and the files.read calls and
bytes of each load (the difference with the previous one), as a list of the
distinct values with their count. No threshold. Exits with 0, or 1 if a log
has no line.
"""

import re
import sys
from collections import Counter

RESERVA = re.compile(r"^os2: medida reserva pid=(\d+) seq=(\d+) uso=(\d+) pico=(\d+) tam=(\d+) modulos=(\d+) "
                     r"lecturas=(\d+) bytes=(\d+)$")


def distintos(valores):
    return ",".join(f"{v}×{n}" for v, n in sorted(Counter(valores).items()))


def main(argv):
    if len(argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    rc = 0
    for ruta in argv[1:]:
        filas = [tuple(int(x) for x in m.groups()) for linea in open(ruta, encoding="latin-1")
                 if (m := RESERVA.match(linea.rstrip("\r\n")))]
        if not filas:
            print(f"{ruta}: sin líneas «os2: medida reserva»")
            rc = 1
            continue
        usos = [f[2] for f in filas]
        lect = [b[6] - a[6] for a, b in zip([(0,) * 8] + filas, filas)]
        byts = [b[7] - a[7] for a, b in zip([(0,) * 8] + filas, filas)]
        print(f"{ruta}: cargas={len(filas)} tam={filas[0][4]} uso_primera={usos[0]} uso_ultima={usos[-1]} "
              f"uso_min={min(usos)} uso_max={max(usos)} pico={filas[-1][3]} "
              f"modulos_primera={filas[0][5]} modulos_ultima={filas[-1][5]}")
        print(f"{ruta}: files.read por carga={distintos(lect)} bytes por carga={distintos(byts)}")
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv))
