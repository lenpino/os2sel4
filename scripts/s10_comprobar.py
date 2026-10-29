#!/usr/bin/env python3
"""Checks the serial logs of the S10 image (Spec S10; test/s10/README.md).

Usage: s10_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

COM2 must hold, in order, the six «S3 servidor <name> listo», for every case
of the startup list its «os2: exec <PROGRAM> pid=<n> hmod=<n>» and its
«os2: fin pid=<n> …» line with the expected end, and «os2: arranque
terminado»; no line may start with «memoria: », «objetos: », «consola: »,
«srvloop: », «S3 FALLO SERVIDOR» nor «S3 arranque detenido». Cases:
  1 LIBERA.EXE   (R1, D-212) the read after DosFreeMem ends the process with
                 an exception in LIBERA; COM1 holds «LIBERA antes» and not
                 «LIBERA despues» (a functional regression: in B it does not
                 tell whether the translation was invalidated)
  2 TLML.EXE     (R6, D-193, D-206) ends with motivo=exit codigo=0;
                 test-s10.sh compares its COM1 lines with the reference
                 TLM-LOCAL (scripts/s0-compare.py)
  3 QUERYMEM.EXE (R6b, D-237) ends with motivo=exit codigo=0; test-s10.sh
                 compares its COM1 lines with the reference QUERYMEM
"""

import re
import sys

SERVIDORES = ["time", "memory", "objects", "proc", "console", "os2"]
PRESUPUESTOS = "memoria: presupuestos pool="
FALLOS = ("memoria: ", "objetos: ", "consola: ", "srvloop: ", "S3 FALLO SERVIDOR", "S3 arranque detenido")
EXEC = re.compile(r"^os2: exec (\S+) pid=(\d+) hmod=\d+$")
FIN = re.compile(r"^os2: fin pid=(\d+) motivo=(\S+)(.*)$")


def lineas(ruta):
    try:
        with open(ruta, "rb") as f:
            texto = f.read().decode("latin-1")
    except FileNotFoundError:
        return []
    return [l.rstrip("\r") for l in texto.split("\n")]


def caso_libera(fin, com1):
    """Case 1: an exception in the EXE, after «LIBERA antes» on COM1."""
    motivo, resto = fin
    if motivo != "excepcion" or "modulo=LIBERA" not in resto:
        return f"LIBERA: se esperaba motivo=excepcion en LIBERA y llegó motivo={motivo}{resto}"
    if "LIBERA antes" not in com1:
        return "LIBERA: falta «LIBERA antes» en COM1"
    if "LIBERA despues" in com1:
        return "LIBERA: la lectura después de DosFreeMem se completó (D-212)"
    return None


def caso_tlml(fin, com1):
    """Case 2: TLML.EXE ends normally (its lines are compared by test-s10.sh)."""
    motivo, resto = fin
    if motivo != "exit" or resto.strip() != "codigo=0":
        return f"TLML: se esperaba motivo=exit codigo=0 y llegó motivo={motivo}{resto}"
    return None


def caso_querymem(fin, com1):
    """Case 3: QUERYMEM.EXE ends normally (its lines are compared by test-s10.sh)."""
    motivo, resto = fin
    if motivo != "exit" or resto.strip() != "codigo=0":
        return f"QUERYMEM: se esperaba motivo=exit codigo=0 y llegó motivo={motivo}{resto}"
    return None


CASOS = [("LIBERA.EXE", caso_libera), ("TLML.EXE", caso_tlml), ("QUERYMEM.EXE", caso_querymem)]


def comprobar(com2, com1):
    """(code, message): 0 complete, 1 incomplete, 2 failure."""
    for l in com2:
        # Spec S10, R4 (D-211): the budgets line of memory is not a failure (memoria_comprobar.py).
        if l.startswith(FALLOS) and not l.startswith(PRESUPUESTOS):
            return 2, f"línea de error en COM2: {l}"
    pos = 0

    def buscar(pred):
        nonlocal pos
        while pos < len(com2):
            m = pred(com2[pos])
            pos += 1
            if m:
                return m
        return None

    for s in SERVIDORES:
        if not buscar(lambda l, s=s: l == f"S3 servidor {s} listo"):
            return 1, f"falta «S3 servidor {s} listo»"
    for n, (programa, revisar) in enumerate(CASOS, 1):
        m = buscar(EXEC.match)
        if not m:
            return 1, f"caso {n}: falta «os2: exec {programa}»"
        if m.group(1) != programa:
            return 2, f"caso {n}: se esperaba {programa} y se lanzó {m.group(1)}"
        pid = m.group(2)
        f = buscar(lambda l, pid=pid: (lambda r: r if r and r.group(1) == pid else None)(FIN.match(l)))
        if not f:
            return 1, f"caso {n}: falta «os2: fin pid={pid}»"
        error = revisar((f.group(2), f.group(3)), com1)
        if error:
            return 2, f"caso {n}: {error}"
    if not buscar(lambda l: l == "os2: arranque terminado"):
        return 1, "falta «os2: arranque terminado»"
    return 0, f"casos 1 a {len(CASOS)} correctos"


def main():
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    codigo, mensaje = comprobar(lineas(sys.argv[1]), lineas(sys.argv[2]))
    print(mensaje)
    return codigo


if __name__ == "__main__":
    sys.exit(main())
