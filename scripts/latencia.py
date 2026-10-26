#!/usr/bin/env python3
"""Summary of the latency of the load in the loop of the OS/2 server (D-201;
Spec ST, R6), from the COM2 log of the s9p image built with OS2_MEDIDAS.

Usage: scripts/latencia.py <serial.log>
Prints, for every measure, how many there are and their minimum, median and
maximum, in µs, with no threshold (Spec ST, «Precisiones tras S9»):
  exec          duration of every os2_exec («os2: medida exec … us=<n>»);
  espera_max    reception of a query_sysinfo − end of the os2_exec of its
                process (an upper bound of the blocking);
  espera_cola   reception − send («monitor: medida … envio_ns=<t>» of the
                same pid, the next one in order): the exact wait in the queue;
  atencion      end of the handler − reception.
Exits with 0, or 1 if the log has no measures.
"""

import re
import sys
from statistics import median

EXEC = re.compile(r"^os2: medida exec \S+ us=(\d+)$")
QUERY = re.compile(r"^os2: medida query_sysinfo pid=(\d+) recepcion_ns=(\d+) espera_max_us=(\d+) atencion_us=(\d+)$")
ENVIO = re.compile(r"^monitor: medida query_sysinfo pid=(\d+) envio_ns=(\d+)$")


def medidas(texto):
    """Lists of µs of every measure, by name."""
    m = {"exec": [], "espera_max": [], "espera_cola": [], "atencion": []}
    recepciones = {}   # pid -> receptions not yet matched with their send, in order
    for linea in texto.replace("\r", "").split("\n"):
        if (r := EXEC.match(linea)):
            m["exec"].append(int(r.group(1)))
        elif (r := QUERY.match(linea)):
            recepciones.setdefault(r.group(1), []).append(int(r.group(2)))
            m["espera_max"].append(int(r.group(3)))
            m["atencion"].append(int(r.group(4)))
        elif (r := ENVIO.match(linea)):
            # The monitor logs the send after the reply, so the reception comes first.
            pendientes = recepciones.get(r.group(1))
            if pendientes:
                m["espera_cola"].append((pendientes.pop(0) - int(r.group(2))) // 1000)
    return m


def main(argv):
    if len(argv) != 2:
        print("uso: latencia.py <serial.log>", file=sys.stderr)
        return 2
    with open(argv[1], encoding="latin-1") as f:
        m = medidas(f.read())
    if not any(m.values()):
        print("latencia: no hay medidas (¿imagen sin OS2_MEDIDAS?)")
        return 1
    for nombre, v in m.items():
        if v:
            print(f"latencia: {nombre} n={len(v)} min={min(v)} mediana={median(v):g} max={max(v)} us")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
