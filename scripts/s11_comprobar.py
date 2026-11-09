#!/usr/bin/env python3
"""Checks the serial logs of the S11 image (Spec S11; test/s11/README.md).

Usage: s11_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

COM2: the servers «listo», the end of SINKMED with code 0 and no failure line
nor the warning of the debug kernel. COM1: «S0 SINKMED.fin fallas=0» and, for
every size, the expected and the received sum of the bytes.
"""

import re
import sys

SERVIDORES = ["time", "memory", "objects", "proc", "console", "sink", "os2"]
FALLOS = ("memoria: ", "objetos: ", "consola: ", "sink: ", "srvloop: ", "os2: hilo falla",
          "os2: terminacion falla", "S3 FALLO SERVIDOR", "S3 arranque detenido", "S3 FALLA")
CAP_NULA = "Attempted to invoke a null cap"
TAMANOS = ["s1", "s64", "s440", "s441", "s4k", "s16k", "s64k", "s1m"]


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
        if CAP_NULA in l:
            raise Falla(f"aviso del kernel: {l}")
        if l.startswith(FALLOS) and not l.startswith("memoria: presupuestos pool="):
            raise Falla(l)
        if re.match(r"os2: fin pid=\d+ motivo=excepcion", l):
            raise Falla(l)
    for s in SERVIDORES:
        if f"S3 servidor {s} listo" not in serial:
            return 1
    if "os2: arranque terminado" not in serial:
        return 1
    if not any(re.fullmatch(r"os2: fin pid=\d+ motivo=exit codigo=0", l) for l in serial):
        raise Falla("SINKMED no terminó con código 0")
    return 0


def com1_ok(com1):
    if "S0 SINKMED.fin fallas=0" not in com1:
        if any(l.startswith("S0 SINKMED.fin fallas=") for l in com1):
            raise Falla("SINKMED informa fallas")
        return 1
    for caso in TAMANOS:
        esperada = next((l.split("=")[1] for l in com1 if l.startswith(f"S0 SINKMED.{caso} esperada=")), None)
        obtenida = next((l.split("=")[1] for l in com1 if l.startswith(f"S0 SINKMED.{caso} obtenida=")), None)
        if esperada is None or esperada != obtenida:
            raise Falla(f"suma de {caso}: esperada {esperada}, obtenida {obtenida}")
    return 0


def main(argv):
    if len(argv) != 3:
        print("uso: s11_comprobar.py <serial.log> <com1.log>")
        return 2
    serial, com1 = lineas(argv[1]), lineas(argv[2])
    try:
        r = com2(serial)
        if r:
            print("COM2 incompleto")
            return r
        r = com1_ok(com1)
        if r:
            print("COM1 incompleto")
            return r
    except Falla as f:
        print(f"falla: {f}")
        return 2
    print("SINKMED terminó con sus sumas correctas")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
