#!/usr/bin/env python3
"""Checks criteria 2 and 4 of the runs of the h5 image (Spec H5, «H5b:
aceptación»; test/h5/README.md).

Usage: h5_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the runs are complete and correct, 1 if they are not complete
yet (the caller keeps waiting) and 2 on a definitive failure, printing why.
The output of the program itself (COM1 against the ArcaOS reference, and the
termination of HITO5.DLL in COM2) is checked by scripts/h5-compare.py
--corridas N; here COM1 is only read to know that it is complete.

The number of runs N is the length of the startup list of
test/h5/servers.toml, not a number written here.

Complete: the seven «S3 servidor <name> listo», N lines «os2: fin», each
followed by its «os2: sem» and «os2: estadisticas» lines, «os2: arranque
terminado», and N lines «hito5.dll: terminacion» in COM1.

Criterion 2 (no leaks): after the end of every run, «os2: sem esperas=0
alarma=0 banco=0», and these fields of «os2: estadisticas» equal to the ones
after the first run (D-223: the windows are counted in the frames in use):
  vmctl=<free>,<used>,<spaces>      used and spaces
  tablas=<a>/<r>/<c>,...            the active tables a of every type
  objetos=<used>,<procs>            both
  consola=<refs>                    refs
  tareas=<free>,<tasks>             both
They are compared with the first run and not with the boot, because memory
retains tables on purpose on their first use (Spec H5). Not compared, and
printed for information only: the free frames plus the retained tables
(free alone moves with the retained ones, Spec S10, R1) and piso, the floor
of the shared arena, which only goes down by design (lib/os2mem/README.md).

Criterion 4 (no failures of servers): no line of FALLOS of
scripts/s12_comprobar.py (except the budgets line of memory), no warning of
the debug kernel of AVISOS, no «monitor: » line, no «os2: » line other than
the ones of a normal run (OS2_NORMALES), and every «os2: fin» is «motivo=exit
codigo=0» (criterion 3).
"""

import re
import sys
import tomllib
from pathlib import Path

from s12_comprobar import AVISOS, FALLOS, SERVIDORES, lineas

RAIZ = Path(__file__).resolve().parents[1]
IMAGEN = RAIZ / "test" / "h5" / "servers.toml"
TERMINACION = "hito5.dll: terminacion"
OS2_NORMALES = ("os2: exec ", "os2: terminacion pid=", "os2: fin pid=", "os2: sem esperas=",
                "os2: estadisticas ", "os2: esperas liberadas pid=", "os2: arranque terminado")
FIN = re.compile(r"os2: fin pid=(\d+) (.*)")
SEM = re.compile(r"os2: sem esperas=(\d+) alarma=(\d+) banco=(\d+)")
ESTADISTICAS = re.compile(r"os2: estadisticas vmctl=(\d+),(\d+),(\d+) tablas=(\S+) objetos=(\d+),(\d+) "
                          r"consola=(\d+) tareas=(\d+),(\d+) piso=(0x[0-9a-f]+)")
TABLA = re.compile(r"(\d+)/(\d+)/(\d+)")
SEM_EN_REPOSO = ("0", "0", "0")


class Falla(Exception):
    pass


def corridas():
    """N: the length of the startup list of the h5 image."""
    servidores = tomllib.loads(IMAGEN.read_text())["server"]
    return len(next(s["startup"] for s in servidores if "startup" in s))


def fallos(serial):
    """Criterion 4: the first failure line of COM2, if any."""
    for l in serial:
        if any(a in l for a in AVISOS):
            raise Falla(f"aviso del kernel: {l}")
        if l.startswith(FALLOS) and not l.startswith("memoria: presupuestos pool="):
            raise Falla(l)
        if l.startswith("monitor: "):
            raise Falla(l)
        if l.startswith("os2: ") and not l.startswith(OS2_NORMALES):
            raise Falla(l)
        m = FIN.fullmatch(l)
        if m and m.group(2) != "motivo=exit codigo=0":
            raise Falla(f"un programa no terminó con código 0: {l}")


def contadores(linea):
    """(compared fields, informative fields) of an «os2: estadisticas» line."""
    m = ESTADISTICAS.fullmatch(linea)
    if m is None:
        raise Falla(f"línea de estadísticas mal formada: {linea}")
    tablas = [TABLA.fullmatch(t) for t in m.group(4).split(",")]
    if any(t is None for t in tablas):
        raise Falla(f"campo tablas= mal formado: {linea}")
    activas = "/".join(t.group(1) for t in tablas)
    retenidas = sum(int(t.group(2)) for t in tablas)
    comparados = {"usados": m.group(2), "espacios": m.group(3), "activas": activas, "objetos": m.group(5),
                  "procesos_objetos": m.group(6), "consola": m.group(7), "tareas_libres": m.group(8),
                  "tareas": m.group(9)}
    informativos = {"libres+retenidas": int(m.group(1)) + retenidas, "piso": m.group(10)}
    return comparados, informativos


def tras_fin(serial, i):
    """The «os2: sem» and «os2: estadisticas» lines after the end at index i,
    before the next exec or end; None for a missing one."""
    sem = est = None
    for l in serial[i + 1:]:
        if l.startswith(("os2: exec ", "os2: fin pid=")):
            break
        if sem is None and l.startswith("os2: sem esperas="):
            sem = l
        elif est is None and l.startswith("os2: estadisticas "):
            est = l
    return sem, est


def comprobar(serial, com1, n):
    """0 with the summary, or 1 if incomplete; raises Falla on a failure."""
    fallos(serial)
    fines = [i for i, l in enumerate(serial) if FIN.fullmatch(l)]
    if len(fines) > n:
        raise Falla(f"{len(fines)} programas terminados, más de los {n} de startup")
    terminado = "os2: arranque terminado" in serial
    if terminado and len(fines) < n:
        raise Falla(f"arranque terminado con {len(fines)} programas de {n}")
    if any(f"S3 servidor {s} listo" not in serial for s in SERVIDORES) or not terminado:
        return 1, None
    pids, sems, ests, infos = [], [], [], []
    for i in fines:
        sem, est = tras_fin(serial, i)
        if sem is None or est is None:
            raise Falla(f"faltan las líneas os2: sem u os2: estadisticas tras «{serial[i]}»")
        m = SEM.fullmatch(sem)
        if m is None or m.groups() != SEM_EN_REPOSO:
            raise Falla(f"esperas, alarma o banco distintos de 0 tras «{serial[i]}»: {sem}")
        comparados, informativos = contadores(est)
        pids.append(FIN.fullmatch(serial[i]).group(1))
        sems.append(m.groups())
        ests.append(comparados)
        infos.append(informativos)
    for k in range(1, n):
        distintos = [c for c in ests[0] if ests[k][c] != ests[0][c]]
        if distintos:
            detalle = ", ".join(f"{c} {ests[0][c]} -> {ests[k][c]}" for c in distintos)
            raise Falla(f"la corrida {k + 1} (pid {pids[k]}) difiere de la primera: {detalle}")
    if len(set(pids)) != n:
        raise Falla(f"PID repetidos: {pids}")
    if sum(l == TERMINACION for l in com1) < n:
        return 1, None
    return 0, (pids, ests[0], infos)


def main(argv):
    if len(argv) != 3:
        print("uso: h5_comprobar.py <serial.log> <com1.log>")
        return 2
    serial, com1 = lineas(argv[1]), lineas(argv[2])
    try:
        r, datos = comprobar(serial, com1, corridas())
    except Falla as f:
        print(f"falla: {f}")
        return 2
    if r:
        print("incompleto")
        return r
    pids, est, infos = datos
    campos = " ".join(f"{c}={v}" for c, v in est.items())
    info = "; ".join(" ".join(f"{c}={v}" for c, v in i.items()) for i in infos)
    print(f"{len(pids)} corridas (pid {', '.join(pids)}) sin fugas ni fallas: sem 0/0/0 y {campos} "
          f"en todas; informativo por corrida: {info}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
