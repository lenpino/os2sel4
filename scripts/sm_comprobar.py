#!/usr/bin/env python3
"""Checks the serial logs of the SM image (Spec SM, R4; D-218, D-247;
test/sm/README.md).

Usage: sm_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

COM2 must hold the six «S3 servidor <name> listo», one «os2: exec
SEMTEST.EXE pid=<n> hmod=<n>», its «os2: fin pid=<n> motivo=exit codigo=0»,
«os2: sem esperas=0 alarma=0 banco=0» (no wait queued, no alarm armed and no
deferred reply in use once the program ended, with threads still blocked in
the server when its thread 1 returned: Spec SM, R5), «os2: arranque terminado», and a last «os2: estadisticas»
line with 0 frames used and 0 spaces. No line may start with «memoria: »,
«objetos: », «consola: », «srvloop: », «os2: hilo falla», «os2: banco de
esperas lleno», «S3 FALLO SERVIDOR» nor «S3 arranque detenido».

COM1 must hold the lines of SEMTEST.EXE: the counter exact (4 threads of
10 000), the deadlines of 0, 1, 31 and 100 ms answered 640 (the last two after
at least one tick of 31 ms, with QSV_MS_COUNT), and the 200 races of case 10:
every wait ended exactly once, with 0 or with 640, with no violation, no hang
and both outcomes seen. Then the cases of R5: nesting to 65 535 (103 one past it,
288 one release too many), 288 for a thread that is not the owner and for a
free mutex, 301 for the close of an owned one, 290 when the table of 64 is
full, owner died (the two waits get 105 once; Query gives 105 with the TID of
the dead owner and count 1; request and release give 105; close gives 0) and
the reuse of the TID (case 11: 640; the new thread is not the owner; its
release on the mutex of an owner that died gives 105, D-246).
"""

import re
import sys

SERVIDORES = ["time", "memory", "objects", "proc", "console", "os2"]
PRESUPUESTOS = "memoria: presupuestos pool="
FALLOS = ("memoria: ", "objetos: ", "consola: ", "srvloop: ", "os2: hilo falla", "os2: banco de esperas lleno",
          "S3 FALLO SERVIDOR", "S3 arranque detenido")
EXEC = re.compile(r"^os2: exec (SEMMTX|SEMMTXU|SEMTEST)\.EXE pid=(\d+) hmod=\d+$")
SEM = re.compile(r"^os2: sem esperas=(\d+) alarma=(\d+) banco=(\d+)$")
# Programs of the startup list, in order, with the end each one must have.
PROGRAMAS = [("SEMMTX", "exit codigo=0"), ("SEMMTXU", "exit codigo=33"), ("SEMTEST", "exit codigo=0")]
FIN = re.compile(r"^os2: fin pid=(\d+) motivo=(.*)$")
ESTADISTICAS = re.compile(r"^os2: estadisticas vmctl=\d+,(\d+),(\d+) ")
CAMPO = re.compile(r"^S0 SEMTEST\.(\w+) (\w+)=(\d+)$")


def lineas(ruta):
    try:
        with open(ruta, "rb") as f:
            texto = f.read().decode("latin-1")
    except FileNotFoundError:
        return []
    return [l.rstrip("\r") for l in texto.split("\n")]


def campos(com1):
    """{(case, field): value} of the SEMTEST lines; a repeated one is kept as the last."""
    d = {}
    for l in com1:
        m = CAMPO.match(l)
        if m:
            d[(m.group(1), m.group(2))] = int(m.group(3))
    return d


def comprobar(com2, com1):
    """(code, message): 0 complete, 1 incomplete, 2 failure."""
    for l in com2:
        if l.startswith(FALLOS) and not l.startswith(PRESUPUESTOS):
            return 2, f"línea de error en COM2: {l}"
    for s in SERVIDORES:
        if f"S3 servidor {s} listo" not in com2:
            return 1, f"falta «S3 servidor {s} listo»"
    execs = [(m.group(1), m.group(2)) for m in map(EXEC.match, com2) if m]
    if [e[0] for e in execs] != [p[0] for p in PROGRAMAS][:len(execs)]:
        return 2, f"programas lanzados fuera de orden: {[e[0] for e in execs]}"
    if len(execs) < len(PROGRAMAS):
        return 1, f"faltan programas por lanzar: {len(execs)} de {len(PROGRAMAS)}"
    fines = {m.group(1): m.group(2) for m in map(FIN.match, com2) if m}
    for (nombre, esperado), (_, pid) in zip(PROGRAMAS, execs):
        if pid not in fines:
            return 1, f"falta «os2: fin» de {nombre} (pid={pid})"
        if fines[pid] != esperado:
            return 2, f"fin inesperado de {nombre} (pid={pid}): motivo={fines[pid]}, se esperaba {esperado}"
    # After every end (one per program) no wait is queued, no alarm armed and no deferred reply in use.
    sems = [m.groups() for m in map(SEM.match, com2) if m]
    if len(sems) < len(PROGRAMAS):
        return 1, f"faltan líneas «os2: sem»: {len(sems)} de {len(PROGRAMAS)}"
    if any(g != ("0", "0", "0") for g in sems):
        return 2, f"esperas, alarma o fichas residuales: {[g for g in sems if g != ('0', '0', '0')][0]}"
    if "os2: arranque terminado" not in com2:
        return 1, "falta «os2: arranque terminado»"
    estad = [m for m in map(ESTADISTICAS.match, com2) if m]
    if not estad or estad[-1].groups() != ("0", "0"):
        return 2, f"última línea de estadísticas sin reposo: {estad[-1].group(0) if estad else 'ninguna'}"
    c = campos(com1)
    if ("fin", "bloqueadas") not in c:
        return 1, "COM1: falta el último caso, «fin»"
    for caso, campo, valor in (("contador", "hilos", 4), ("contador", "terminados", 4),
                               ("contador", "total", 40000), ("contador", "esperado", 40000),
                               ("contador", "malos", 0), ("plazo_0", "apiret", 640), ("plazo_1", "apiret", 640),
                               ("plazo_31", "apiret", 640), ("plazo_100", "apiret", 640),
                               ("carrera", "iteraciones", 200), ("carrera", "otro", 0), ("carrera", "mal", 0),
                               ("carrera", "ocupado", 0), ("carrera", "colgado", 0),
                               ("anidar", "malos", 0), ("anidar", "mas_uno", 103), ("anidar", "cuenta", 65535),
                               ("anidar", "malas_liberaciones", 0), ("anidar", "liberar_de_mas", 288),
                               ("anidar", "cuenta_final", 0),
                               ("no_dueno", "liberar_otro", 288), ("no_dueno", "liberar_libre", 288),
                               ("no_dueno", "cerrar_con_dueno", 301), ("no_dueno", "cerrar_libre", 0),
                               ("maximo", "creados", 64), ("maximo", "apiret", 290), ("maximo", "cerrados", 64),
                               ("maximo", "otra_vez", 0),
                               ("muerto", "bloqueadas", 1), ("muerto", "query_antes", 0), ("muerto", "tid_antes", 1),
                               ("muerto", "cuenta_antes", 1), ("muerto", "dueno_apiret", 0),
                               ("muerto", "espera_a", 105), ("muerto", "espera_b", 105),
                               ("muerto", "query_despues", 105), ("muerto", "tid_muerto", 1),
                               ("muerto", "cuenta_despues", 1), ("muerto", "pedir_inmediato", 105),
                               ("muerto", "pedir_indefinido", 105), ("muerto", "liberar", 105),
                               ("muerto", "cerrar", 0),
                               ("tid", "espera", 640), ("tid", "liberar", 0), ("tid", "libre_cuenta", 0),
                               ("tid", "libre_tid_sin_tocar", 1), ("tid", "liberar_nuevo", 105),
                               ("fin", "bloqueadas", 1)):
        if c.get((caso, campo)) != valor:
            return 2, f"COM1: {caso} {campo}={c.get((caso, campo))}, se esperaba {valor}"
    for caso, minimo in (("plazo_31", 31), ("plazo_100", 93)):
        d = c.get((caso, "dif_ms"))
        if d is None or not minimo <= d < 2000:
            return 2, f"COM1: {caso} dif_ms={d}, se esperaba entre {minimo} y 1999"
    n0, n640 = c.get(("carrera", "con_0"), -1), c.get(("carrera", "con_640"), -1)
    if n0 + n640 != 200:
        return 2, f"COM1: carrera con_0={n0} y con_640={n640} no suman 200 (una espera terminó dos veces o ninguna)"
    if n0 == 0 or n640 == 0:
        return 2, f"COM1: carrera con_0={n0}, con_640={n640}: no se vieron los dos desenlaces"
    return 0, (f"contador exacto, plazos de 0, 1, 31 y 100 ms con 640, carrera {n0} con 0 y {n640} con 640, anidamiento, "
               f"288, 301, 290, owner died y reutilización del TID (TID repetido: espera {c.get(('tid', 'mismo_tid'))}, "
               f"dueño {c.get(('tid', 'dueno_mismo_tid'))}), sin esperas, alarma ni fichas residuales")


def main():
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    codigo, mensaje = comprobar(lineas(sys.argv[1]), lineas(sys.argv[2]))
    print(mensaje)
    return codigo


if __name__ == "__main__":
    sys.exit(main())
