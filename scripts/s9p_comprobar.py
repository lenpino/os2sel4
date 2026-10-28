#!/usr/bin/env python3
"""Checks the logs of the image s9p (Spec S9, R7; D-199, D-201).

Usage: s9p_comprobar.py SERIAL_LOG COM1_LOG

The startup list holds SYSINFQ.EXE and 16 HELLO.EXE, launched in parallel
before the OS/2 server serves its endpoint (os2_max_procs = 16). COM2 must
show the five servers ready; 16 «os2: exec» (SYSINFQ.EXE and 15 HELLO.EXE)
and no «os2: fin» before the only rejection, «os2: carga HELLO.EXE falla
QUOTA_EXCEEDED procesos 16», so it found 16 processes alive; the 16 ends with
«motivo=exit codigo=0», each one with its «proc: fin» and the rejection with
its START_FAILED (scripts/s6b_comprobar.py); «os2: arranque terminado»; and,
in the last «os2: estadisticas», no frame, space, active guest table (Spec
S10, R1), handle, console reference nor task left. COM1 must hold 15 «Hola desde OS/2 sobre seL4»; test-s9p.sh
compares the SYSINFQ.EXE lines with the reference SYSINFO-Q31.

Exits with 0 if everything holds, 1 if the logs are still incomplete and 2 on
a failure (the reason goes to standard output).
"""

import importlib.util
import re
import sys
from pathlib import Path

_spec = importlib.util.spec_from_file_location("s6b_comprobar", Path(__file__).with_name("s6b_comprobar.py"))
s6b = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(s6b)

LIMITE = 16
FALLOS = re.compile(s6b.FALLOS.pattern[:-1] + r"|proc: \S+ pid=\d+ falla|S9 FALLA)")
RECHAZO = f"os2: carga HELLO.EXE falla QUOTA_EXCEEDED procesos {LIMITE}"


def comprobar(serial, com1):
    for l in serial:
        # Spec S10, R4 (D-211): the budgets line of memory is not a failure (memoria_comprobar.py).
        if l.startswith("memoria: presupuestos pool="):
            continue
        if FALLOS.match(l) or "motivo=excepcion" in l or "motivo=init" in l:
            raise s6b.Falla(l)
    lec = s6b.Lector(serial)
    for s in s6b.SERVIDORES:
        if not lec.buscar(rf"S3 servidor {s} listo"):
            return False
    execs = [re.fullmatch(r"os2: exec (\S+) pid=(\d+) hmod=\d+", l) for l in serial]
    execs = [m for m in execs if m]
    if len(execs) > LIMITE:
        raise s6b.Falla(f"{len(execs)} procesos lanzados (máximo {LIMITE})")
    cargas = [l for l in serial if l.startswith("os2: carga ")]
    if not cargas:
        return False
    if cargas != [RECHAZO]:
        raise s6b.Falla(f"rechazo inesperado: {cargas}")
    k = serial.index(cargas[0])
    antes = serial[:k]
    if sum(1 for l in antes if l.startswith("os2: exec ")) != LIMITE:
        raise s6b.Falla(f"el rechazo llegó con {sum(1 for l in antes if l.startswith('os2: exec '))} procesos lanzados")
    if any(l.startswith("os2: fin ") for l in antes):
        raise s6b.Falla("un proceso terminó antes del rechazo")
    if [m.group(1) for m in execs] != ["SYSINFQ.EXE"] + ["HELLO.EXE"] * (LIMITE - 1):
        if len(execs) == LIMITE:
            raise s6b.Falla(f"orden de lanzamiento: {[m.group(1) for m in execs]}")
        return False
    fines = [re.fullmatch(r"os2: fin pid=(\d+) motivo=(.*)", l) for l in serial]
    fines = [m for m in fines if m]
    if len(fines) < LIMITE or "os2: arranque terminado" not in serial:
        return False
    for m in fines:
        if m.group(2) != "exit codigo=0":
            raise s6b.Falla(f"os2: fin pid={m.group(1)} motivo={m.group(2)}")
    if sorted(m.group(1) for m in fines) != sorted(m.group(2) for m in execs):
        raise s6b.Falla("los PID de os2: fin no son los de os2: exec")
    s6b.fines_de_proc(serial)
    stats = [re.fullmatch(s6b.ESTADISTICAS, l) for l in serial]
    stats = [m for m in stats if m]
    if not stats:
        return False
    ult = s6b.estadisticas(stats[-1])
    if (ult["vmctl"].split(",")[1:] != ["0", "0"] or ult["objetos"] != "0,0" or ult["consola"] != "0"
            or ult["tareas"].split(",")[1] != "0" or s6b.tablas_invitado_activas(ult["tablas"]) != 0):
        raise s6b.Falla(f"fuga al terminar: {stats[-1].group(0)}")
    hola = sum(1 for l in com1 if l == s6b.HOLA)
    if hola < LIMITE - 1:
        return False
    if hola > LIMITE - 1:
        raise s6b.Falla(f"COM1: {hola} líneas «{s6b.HOLA}»")
    if not any(l.startswith("S0 SYSINFO.rango_1_32 w0=") for l in com1):
        return False
    return True


def main(argv):
    try:
        return 0 if comprobar(s6b.lineas(argv[1]), s6b.lineas(argv[2])) else 1
    except s6b.Falla as e:
        print(e)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
