#!/usr/bin/env python3
"""Checks the serial logs of the S11 image (Spec S11; test/s11/README.md).

Usage: s11_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

COM2: the servers «listo», the end of every program with code 0, no failure
line, none of the warnings of the debug kernel about a reply to a stopped
thread, and the same frames in use after every program: no window retained.
COM1: «S0 SINKMED.fin fallas=0», for every size the expected and the received
sum of the bytes, «S0 SKVIDA.vida» with sin_cero and fallas in 0 and «S0
SKVER.fin» with no mixed request and the requests of the two exit routines:
64 KB each, in chunks of one window (D-253, 3: derived from the constant that
stubgen generates for the s11 image).
"""

import re
import sys
from pathlib import Path

SERVIDORES = ["time", "memory", "objects", "proc", "console", "sink", "os2"]
FALLOS = ("memoria: ", "objetos: ", "consola: ", "sink: ", "srvloop: ", "os2: hilo falla",
          "os2: terminacion falla", "S3 FALLO SERVIDOR", "S3 arranque detenido", "S3 FALLA")
AVISOS = ("Attempted to invoke a null cap", "Attempted reply operation when no reply cap")
PROGRAMAS = ["SINKMED", "SKVIDA", "SKFINO", "SKFINU", "SKVER"]
TAMANOS = ["s1", "s64", "s440", "s441", "s4k", "s16k", "s64k", "s1m"]


class Falla(Exception):
    pass


def rutinas_esperadas():
    """Requests of the two exit routines of SKTERM.DLL (64 KB each), from GEN_WINDOW_BITS of the s11 image."""
    cabecera = Path(__file__).resolve().parents[1] / "out" / "gen-s11" / "include" / "gen_cspace.h"
    m = re.search(r"#define GEN_WINDOW_BITS (\d+)", cabecera.read_text())
    ventana = 1 << int(m.group(1))
    return 2 * -(-0x10000 // ventana)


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
    if "os2: arranque terminado" not in serial:
        return 1
    finales = [l for l in serial if re.fullmatch(r"os2: fin pid=\d+ motivo=exit codigo=\d+", l)]
    if len(finales) < len(PROGRAMAS):
        return 1
    if any(not l.endswith("codigo=0") for l in finales):
        raise Falla(f"un programa no terminó con código 0: {finales}")
    usados = [m.group(1) for m in (re.match(r"os2: estadisticas vmctl=\d+,(\d+),", l) for l in serial) if m]
    if len(set(usados[1:])) > 1:
        raise Falla(f"frames en uso distintos tras los programas: {usados}")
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
    rutinas = rutinas_esperadas()
    for linea in ("S0 SKVIDA.vida sin_cero=0", "S0 SKVIDA.vida fallas=0", "S0 SKVER.fin mezclas=0",
                  f"S0 SKVER.fin rutinas={rutinas}", f"S0 SKVER.fin esperadas={rutinas}"):
        if linea not in com1:
            if any(l.startswith(linea.split("=")[0]) for l in com1):
                raise Falla(f"falta «{linea}»: {[l for l in com1 if l.startswith(linea.split('=')[0])]}")
            return 1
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
    print("programas S11 terminados: sumas, vida útil y terminación con escritura en curso")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
