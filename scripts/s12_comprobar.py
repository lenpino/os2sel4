#!/usr/bin/env python3
"""Checks the serial logs of the S12 image (Spec S12, R2; test/s12/README.md).

Usage: s12_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

R2: the seven «S3 servidor <name> listo», among them files; every program of
the startup list ends with code 0; «os2: arranque terminado»; no failure
line of a server (files logs with «files: ») and no warning of the debug
kernel about a reply to a stopped thread. R5 adds the programs of the guest.
"""

import re
import sys

SERVIDORES = ["time", "memory", "objects", "proc", "console", "files", "os2"]
PROGRAMAS = 1
FALLOS = ("memoria: ", "objetos: ", "consola: ", "files: ", "srvloop: ", "os2: hilo falla",
          "os2: terminacion falla", "S3 FALLO SERVIDOR", "S3 arranque detenido", "S3 FALLA")
AVISOS = ("Attempted to invoke a null cap", "Attempted reply operation when no reply cap")


class Falla(Exception):
    pass


def lineas(ruta):
    try:
        with open(ruta, "rb") as f:
            texto = f.read().decode("latin-1")
    except FileNotFoundError:
        return []
    return [l.rstrip("\r") for l in texto.split("\n") if l.strip()]


def com2(serial):
    for l in serial:
        if any(a in l for a in AVISOS):
            raise Falla(f"aviso del kernel: {l}")
        if l.startswith(FALLOS) and not l.startswith("memoria: presupuestos pool="):
            raise Falla(l)
        if re.match(r"os2: fin pid=\d+ motivo=excepcion", l):
            raise Falla(l)
    for s in SERVIDORES:
        if f"S3 servidor {s} listo" not in serial:
            return 1
    finales = [l for l in serial if re.fullmatch(r"os2: fin pid=\d+ motivo=exit codigo=\d+", l)]
    if len(finales) < PROGRAMAS or "os2: arranque terminado" not in serial:
        return 1
    if any(not l.endswith("codigo=0") for l in finales):
        raise Falla(f"un programa no terminó con código 0: {finales}")
    return 0


def main(argv):
    if len(argv) != 3:
        print("uso: s12_comprobar.py <serial.log> <com1.log>")
        return 2
    serial = lineas(argv[1])
    try:
        r = com2(serial)
        if r:
            print("COM2 incompleto")
            return r
    except Falla as f:
        print(f"falla: {f}")
        return 2
    print("servidores listos, files incluido, y programas terminados con código 0")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
