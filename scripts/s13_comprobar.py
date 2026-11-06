#!/usr/bin/env python3
"""Checks the serial logs of the S13 image (Spec S13, R3; D-228, D-250, D-251;
test/s13/README.md).

Usage: s13_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

COM2: the six «S3 servidor <name> listo»; then, for every program of the
startup list in order, its «os2: exec», the lines of D-228 of its exit
routines in the order of the spec (the reverse of the initialization,
D-250, 1; in os2sel4 the initialization is the reverse of the load order:
S13B, S13C, S13A, so the routines run S13A, S13C, S13B; in S13CAD the load
order is S13F, S13A, S13C and the routines are S13F, S13A, S13C, D-250, 7),
«proc: fin pid=<n> motivo=0 codigo=<c>» (proc, during proc.terminate),
«os2: terminacion pid=<n> rutinas=3» and its «os2: fin» with the reason and
code of the case, and after the end «os2: sem esperas=0
alarma=0 banco=0» and an «os2: estadisticas» line with no objects and the
counters of vmctl, the console and the tasks equal to those after the
first program. Then «os2: arranque terminado». No line may be a failure of
the termination, of a thread or of a server, and no program may end with an
exception: in S13XCP the exception is inside a routine, which passes to the
next one with the exit code unchanged (D-250, 6). The warning of the debug
kernel «Attempted to invoke a null cap» may not appear anywhere in COM2
(D-252: the waits of the stopped threads go with time.drop, unanswered; the
sleeping threads of the image use deadlines of one hour, D-252, 4).

COM1 is deterministic (no PID nor hmod in it) and, after the banner «S7
consola» of the console server, must be exactly ESPERADO:
the initializations, what the EXEs write and, for every routine, its tid (1:
always thread 1, D-250, 3), [ESP+8] = 1, its distance from the top of the
stack of thread 1 (20 for the first, 8 more for each next one; after the
restart of S13XCP, 20 again), EFLAGS 0x206, EAX (0 for the first, then what
the previous returned) and the OR of the other registers (0) (D-250, 2).
In S13MTX the routine of S13A takes the mutex of the stopped thread 2 (0),
DosQueryMutexSem reports TID 1 and count 2 (D-250, 5), and DosWaitThread and
DosResumeThread on the stopped threads give 309 without blocking (Spec S13,
R2 and R3; provisional).
"""

import re
import sys

SERVIDORES = ["time", "memory", "objects", "proc", "console", "os2"]
FALLOS = ("memoria: ", "objetos: ", "consola: ", "srvloop: ", "os2: hilo falla", "os2: banco de esperas lleno",
          "os2: terminacion falla", "os2: terminación incompleta", "S3 FALLO SERVIDOR", "S3 arranque detenido",
          "S3 FALLA")
NORMAL = ["S13A", "S13C", "S13B"]
# (program, its routines as in COM2, its end).
PROGRAMAS = [
    ("S13UNO", NORMAL, "exit codigo=41"),
    ("S13OTRO", NORMAL, "exit codigo=42"),
    ("S13HIL1", NORMAL, "exit codigo=43"),
    ("S13MTX", NORMAL, "exit codigo=44"),
    ("S13XCP", ["S13A interrumpida", "S13C", "S13B"], "exit codigo=45"),
    ("S13CAD", ["S13F", "S13A", "S13C"], "init codigo=295 modulo=S13F"),
]


def init(*dlls):
    return [f"S0 {d}.init tid=1" for d in dlls]


def term(dll, esp, eax):
    return [f"S0 {dll}.term tid=1", f"S0 {dll}.term a8=1", f"S0 {dll}.term esp_tope={esp}",
            f"S0 {dll}.term efl=0x00000206", f"S0 {dll}.term eax={eax}", f"S0 {dll}.term otros=0"]


INIT = init("S13B", "S13C", "S13A")
TERMS = term("S13A", 20, 0) + term("S13C", 28, 1) + term("S13B", 36, 1)
HILO = ["S0 S13X.hilo apiret=0"]
MUTEX = [
    "S0 S13A.mutex pedir=0", "S0 S13A.mutex query=0", "S0 S13A.mutex pid_no_cero=1", "S0 S13A.mutex tid=1",
    "S0 S13A.mutex cuenta=2", "S0 S13A.mutex liberar1=0", "S0 S13A.mutex liberar2=0", "S0 S13A.mutex liberar3=288",
    "S0 S13A.espera tid=309", "S0 S13A.espera tid_sin_cambio=1", "S0 S13A.espera cualquiera=309",
    "S0 S13A.espera nowait=309", "S0 S13A.reanudar dueno=309", "S0 S13A.reanudar suspendido=309",
]
ESPERADO = (
    INIT + TERMS                                                      # S13UNO
    + INIT + HILO + TERMS                                             # S13OTRO
    + INIT + HILO + TERMS                                             # S13HIL1
    + INIT + ["S0 S13X.mutex crear=0"] + HILO + HILO + ["S0 S13X.mutex dueno=1"]
    + term("S13A", 20, 0) + MUTEX + term("S13C", 28, 1) + term("S13B", 36, 1)   # S13MTX
    + INIT + term("S13A", 20, 0) + ["S0 S13A.term excepcion=1"]
    + term("S13C", 20, 0) + term("S13B", 28, 1)                       # S13XCP: thread 1 restarted
    + init("S13C", "S13A", "S13F") + term("S13F", 20, 0) + term("S13A", 28, 1) + term("S13C", 36, 1)   # S13CAD
)
SEM_CERO = "os2: sem esperas=0 alarma=0 banco=0"
ESTADISTICAS = re.compile(r"^os2: estadisticas vmctl=(\d+,\d+,\d+) tablas=\S+ objetos=(\S+) consola=(\S+) "
                          r"tareas=(\S+) piso=\S+$")


class Falla(Exception):
    pass


def lineas(ruta):
    try:
        with open(ruta, "rb") as f:
            texto = f.read().decode("latin-1")
    except FileNotFoundError:
        return []
    return [l.rstrip("\r") for l in texto.split("\n") if l.strip()]


# D-252 (Spec S13, R3): the debug kernel warns when a server answers a deferred
# reply whose TCB is gone; phase 1 drops those waits with time.drop instead.
CAP_NULA = "Attempted to invoke a null cap"


def com2(serial):
    """1 if incomplete; raises Falla on a failure; 0 if every program is right."""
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
    i = 0
    stats = []
    for programa, rutinas, fin in PROGRAMAS:
        while i < len(serial) and not serial[i].startswith(f"os2: exec {programa}.EXE pid="):
            if serial[i].startswith("os2: terminacion"):
                raise Falla(f"«{serial[i]}» fuera de su programa")
            i += 1
        if i == len(serial):
            raise Falla(f"falta «os2: exec {programa}.EXE»")
        pid = re.match(r"os2: exec \S+ pid=(\d+) ", serial[i]).group(1)
        i += 1
        vistas = []
        while i < len(serial) and serial[i].startswith(f"os2: terminacion pid={pid} modulo="):
            m = re.fullmatch(rf"os2: terminacion pid={pid} modulo=(\S+) hmod=\d+( interrumpida)?", serial[i])
            if not m:
                raise Falla(serial[i])
            vistas.append(m.group(1) + (m.group(2) or ""))
            i += 1
        if vistas != rutinas:
            raise Falla(f"{programa}: rutinas {vistas}, se esperaban {rutinas}")
        # proc logs its end during proc.terminate (Spec S9), before the count of phase 3.
        codigo = fin.split("codigo=")[1].split()[0]
        esperadas = [f"proc: fin pid={pid} motivo=0 codigo={codigo}",
                     f"os2: terminacion pid={pid} rutinas={len(rutinas)}", f"os2: fin pid={pid} motivo={fin}"]
        if serial[i:i + 3] != esperadas:
            raise Falla(f"{programa}: {serial[i:i + 3]}, se esperaba {esperadas}")
        i += 3
        siguiente = next((k for k in range(i, len(serial)) if serial[k].startswith("os2: exec ")
                          or serial[k] == "os2: arranque terminado"), len(serial))
        tramo = serial[i:siguiente]
        if SEM_CERO not in tramo:
            raise Falla(f"{programa}: sin «{SEM_CERO}» tras su fin")
        st = [ESTADISTICAS.match(l) for l in tramo if l.startswith("os2: estadisticas")]
        if len(st) != 1 or st[0] is None:
            raise Falla(f"{programa}: líneas de estadísticas {tramo}")
        stats.append((programa, st[0].groups()))
        i = siguiente
    for programa, (vmctl, objetos, consola, tareas) in stats:
        if objetos != "0,0":
            raise Falla(f"{programa}: tablas de objects no vacías ({objetos})")
        if (vmctl, consola, tareas) != stats[0][1][:1] + stats[0][1][2:]:
            raise Falla(f"{programa}: vmctl={vmctl} consola={consola} tareas={tareas}, tras el primero "
                        f"{stats[0][1]}")
    return 0


def main(argv):
    if len(argv) != 3:
        print("uso: s13_comprobar.py <serial.log> <com1.log>")
        return 2
    serial, com1 = lineas(argv[1]), lineas(argv[2])
    com1 = [l for l in com1 if l != "S7 consola"]   # the banner of the console server (Spec S7)
    try:
        r = com2(serial)
        if r:
            print("COM2 incompleto")
            return r
        if com1 != ESPERADO:
            if len(com1) < len(ESPERADO) and com1 == ESPERADO[:len(com1)]:
                print(f"COM1 incompleto ({len(com1)} de {len(ESPERADO)} líneas)")
                return 1
            k = next((j for j, (a, b) in enumerate(zip(com1, ESPERADO)) if a != b), min(len(com1), len(ESPERADO)))
            raise Falla(f"COM1, línea {k + 1}: «{com1[k] if k < len(com1) else '(fin)'}», se esperaba "
                        f"«{ESPERADO[k] if k < len(ESPERADO) else '(fin)'}»")
    except Falla as f:
        print(f"falla: {f}")
        return 2
    print(f"seis programas con sus rutinas de terminación ({len(ESPERADO)} líneas en COM1)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
