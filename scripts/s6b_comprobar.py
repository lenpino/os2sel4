#!/usr/bin/env python3
"""Checks the logs of the S6b image (Spec S6b, «Imagen S6b»; R8).

Usage: s6b_comprobar.py SERIAL_LOG COM1_LOG HASTA DOSCALLS_LXDUMP ENTRADA_LXDUMP
  HASTA: last case of the startup list (3, 17 or 19).
  *_LXDUMP: lxdump output of out/guest/DOSCALLS.DLL and out/s0/ENTRADA.EXE,
  to locate DOSCALLS (first DLL registered: first hole under 0x20000000) and
  the stack of ENTRADA.EXE.

Case 4 is the S0 probe ENTRADA, case 7 the S0 probe DLLENT, case 8 DLLENTP
(DLLENT in its PROPIA mode), cases 9 and 10 the S0 probes ALLOCORD and
EXEPACK (Spec S6b, E7, E10 and E11): this script checks the D-37 frame with
the raw values of the «S0 ENTRADA.*» lines and EFLAGS = 0x202 in every DLL
entry; test-s6b.sh compares the outputs with their references
(scripts/s0-compare.py). Case 11 (WNULO.EXE, DosWrite with a NULL buffer and
5 bytes) must end with motivo=excepcion tipo=1 in DOSCALLS, the only
exception allowed; case 12 (WCERO.EXE, size 0) ends with code 0 (D-172).
Cases 13 and 14 are EXEPACK with EXEPACK:1 and EXEPACK:2 (EXEPK1.EXE and
EXEPK2.EXE), and cases 15 to 17 its 64 KB variant uncompressed and with both
methods (EXEPAKG.EXE, EXEPKG1.EXE and EXEPKG2.EXE; Spec S6a-2, R4).
Case 18 is the S0 probe TIEMPO (test-s6b.sh compares it with its reference)
and case 19 its variant TIEMPOS (Spec ST, R5): every DosSleep answers 0 and
QSV_TIMER_INTERVAL is the one of the reference of TIEMPO (310). Since the
amendment E1 of ST (D-215), with T = QSV_TIMER_INTERVAL / 10 ms (the single
source, os2_timer_interval): the difference of QSV_MS_COUNT around
DosSleep(n) with n > 0 is a multiple of T and strictly greater than n (at
most n + 2T, only as a test tolerance, not a contract); DosSleep(31) gives
two ticks; DosSleep(0) at least 0; and the median of the steps of TIEMPO, in
os2sel4 and in the reference of ArcaOS, is T ± 1 ms.

Since Spec S9 (R6) the OS/2 server ends its processes through proc, which
logs «proc: fin pid=<n> motivo=<m> codigo=<c>» before «os2: fin» (they have
no parent). Every «os2: fin» must have its «proc: fin» with the same PID and
the reason and code of the spec (exit → 0 and the code; excepcion → 1 and
the kind; init → 0 and 295), every «os2: carga … falla» after proc.create
one with START_FAILED (3, code 0), and no «proc: fin» may be left over.

Since Spec S13 (R2; D-228, D-250) the exit routines run before «os2: fin»:
every process logs its lines «os2: terminacion pid=<n> modulo=<M>
hmod=<h>» and then «os2: terminacion pid=<n> rutinas=<k>», right before its
«os2: fin». INITFAIL gets its own routine after the failure (D-250, 7) and
DLLENT and DLLENTP get DLLENTA, DLLENTL and DLLENTB, the reverse of their
initialization (DLLENTB, DLLENTL, DLLENTA: the reverse of the load order);
every other process gets none, and no routine is interrumpida.

Exits with 0 if COM2 (serial.log) and COM1 meet the table of cases and the
leak checks, 1 if they are still incomplete and 2 on a failure (the reason
goes to standard output).
"""

import re
import sys
from pathlib import Path

# bsexcpt.h: the translated number that «os2: fin … motivo=excepcion» carries
# since Spec H7b, R2 (decision 6), for the null pointer of WNULO.
XCPT_ACCESS_VIOLATION = 0xC0000005

ARENA_TOPE = 0x20000000
# Cases after 6 that end with DosExit: program and exit code.
SALIDAS = {7: ("DLLENT.EXE", 0), 8: ("DLLENTP.EXE", 0), 9: ("ALLOCORD.EXE", 0), 10: ("EXEPACK.EXE", 0),
           12: ("WCERO.EXE", 0), 13: ("EXEPK1.EXE", 0), 14: ("EXEPK2.EXE", 0),
           15: ("EXEPAKG.EXE", 0), 16: ("EXEPKG1.EXE", 0), 17: ("EXEPKG2.EXE", 0),
           18: ("TIEMPO.EXE", 0), 19: ("TIEMPOS.EXE", 0)}
CASO_EXCEPCION = 11   # WNULO.EXE (D-172)
SERVIDORES = ("memory", "objects", "proc", "console", "os2")
START_FAILED = (3, 0)   # reason and code of proc for a load that fails after proc.create (Spec S9)
FALLOS = re.compile(r"^(memoria: |objetos: |consola: |os2: estado no declarado|os2: terminación incompleta|"
                    r"monitor: error|monitor: VM entry|S3 FALLO SERVIDOR|S3 arranque detenido|srvloop: )")
HOLA = "Hola desde OS/2 sobre seL4"
REFERENCIA_TIEMPO = Path(__file__).resolve().parents[1] / "test" / "fixtures" / "s0" / "TIEMPO.txt"


class Falla(Exception):
    pass


def lineas(ruta):
    with open(ruta, "rb") as f:
        return [l.decode("utf-8", "replace").rstrip("\r") for l in f.read().split(b"\n")]


def lxdump(ruta):
    texto = open(ruta).read()
    objetos = [tuple(int(v, 16) for v in m) for m in re.findall(r"^objeto \d+ base=(\w+) tamano=(\w+)", texto, re.M)]
    esp = re.search(r"^esp (\d+):(\w+)", texto, re.M)
    return objetos, (int(esp.group(1)), int(esp.group(2), 16)) if esp else None


def doscalls(objetos):
    """Real base and size of the code object of DOSCALLS, the first DLL registered."""
    menor = min(b for b, _ in objetos)
    fin = max(b + ((t + 0xFFF) & ~0xFFF) for b, t in objetos)
    region = (fin - menor + 0xFFFF) & ~0xFFFF
    base = ARENA_TOPE - region
    return base + (objetos[0][0] - menor), objetos[0][1]


class Lector:
    """Walks the COM2 lines in order."""

    def __init__(self, ls):
        self.ls = ls
        self.i = 0

    def buscar(self, patron):
        r = re.compile(patron)
        for k in range(self.i, len(self.ls)):
            m = r.fullmatch(self.ls[k])
            if m:
                self.i = k + 1
                return m
        return None


# «os2: estadisticas»; tablas= since Spec S10, R1 (active/retained/created of
# the guest tables of levels 3, 2 and 1 and the host ones of levels 2 and 1).
ESTADISTICAS = (r"os2: estadisticas vmctl=(\S+)(?: tablas=(\S+))? objetos=(\S+) consola=(\S+) tareas=(\S+) "
                r"piso=(\S+)")


def estadisticas(m):
    return {"vmctl": m.group(1), "tablas": m.group(2) or "", "objetos": m.group(3), "consola": m.group(4),
            "tareas": m.group(5), "piso": m.group(6)}


def tablas_invitado_activas(tablas):
    """Active guest tables (levels 3, 2 and 1) of a tablas= field, or 0 without it."""
    return sum(int(t.split("/")[0]) for t in tablas.split(",")[:3]) if tablas else 0


def fines_de_proc(serial):
    """Every «os2: fin» and «os2: carga … falla» with its «proc: fin» (Spec S9, R6)."""
    pendientes = []   # (pid, reason, code) of proc, in order
    for l in serial:
        m = re.fullmatch(r"proc: fin pid=(\d+) motivo=(\d+) codigo=(\d+)", l)
        if m:
            pendientes.append(tuple(int(v) for v in m.groups()))
            continue
        m = re.match(r"os2: fin pid=(\d+) motivo=(exit codigo=(\d+)|excepcion tipo=(\d+)|init codigo=295)", l)
        if m:
            pid = int(m.group(1))
            esperado = ((0, int(m.group(3))) if m.group(3) is not None else
                        (1, int(m.group(4))) if m.group(4) is not None else (0, 295))
            hallado = next((p for p in pendientes if p[0] == pid), None)
            if hallado is None or hallado[1:] != esperado:
                raise Falla(f"«{l}» sin «proc: fin pid={pid} motivo={esperado[0]} codigo={esperado[1]}» "
                            f"(proc: {hallado})")
            pendientes.remove(hallado)
            continue
        m = re.match(r"os2: carga \S+ falla \S+ (\S+)", l)
        if m and m.group(1) != "proc.create":
            hallado = next((p for p in pendientes if p[1:] == START_FAILED), None)
            if hallado is None:
                raise Falla(f"«{l}» sin «proc: fin … motivo=3 codigo=0»")
            pendientes.remove(hallado)
    if pendientes:
        raise Falla(f"«proc: fin» sin su línea del servidor OS/2: {pendientes}")


# Spec S13, R2 (D-228): the exit routines of each program of the image, in order.
TERMINACIONES = {"INITFAIL.EXE": ["INITFAIL"], "DLLENT.EXE": ["DLLENTA", "DLLENTL", "DLLENTB"],
                 "DLLENTP.EXE": ["DLLENTA", "DLLENTL", "DLLENTB"]}


def terminaciones(serial):
    """The lines of D-228 of every process: its routines and their count, right before its «os2: fin»."""
    programa = {}
    rutinas = {}
    for i, l in enumerate(serial):
        m = re.match(r"os2: exec (\S+) pid=(\d+) ", l)
        if m:
            programa[m.group(2)] = m.group(1)
            rutinas[m.group(2)] = []
            continue
        m = re.fullmatch(r"os2: terminacion pid=(\d+) modulo=(\S+) hmod=\d+", l)
        if m:
            rutinas.setdefault(m.group(1), []).append(m.group(2))
            continue
        m = re.fullmatch(r"os2: terminacion pid=(\d+) rutinas=(\d+)", l)
        if m:
            pid, k = m.group(1), int(m.group(2))
            if k != len(rutinas.get(pid, [])):
                raise Falla(f"«{l}» tras {rutinas.get(pid)}")
            if i + 1 >= len(serial) or not serial[i + 1].startswith(f"os2: fin pid={pid} "):
                raise Falla(f"«{l}» no va seguida de «os2: fin pid={pid}»")
            continue
        if l.startswith("os2: terminacion"):
            raise Falla(l)
        m = re.match(r"os2: fin pid=(\d+) ", l)
        if m and m.group(1) in programa:
            pid = m.group(1)
            esperado = TERMINACIONES.get(programa[pid], [])
            if rutinas[pid] != esperado:
                raise Falla(f"{programa[pid]}: rutinas de terminación {rutinas[pid]}, se esperaban {esperado}")
            if esperado and not (i > 0 and serial[i - 1] == f"os2: terminacion pid={pid} rutinas={len(esperado)}"):
                raise Falla(f"{programa[pid]}: sin «os2: terminacion pid={pid} rutinas={len(esperado)}»")


def comprobar(serial, com1, hasta, dos_objetos, entrada):
    m = re.search(r"os2: exec WNULO\.EXE pid=(\d+) ", "\n".join(serial)) if hasta >= CASO_EXCEPCION else None
    excepcion = f"os2: fin pid={m.group(1)} motivo=excepcion" if m else None
    for l in serial:
        # Spec S10, R4 (D-211): the budgets line of memory is not a failure (memoria_comprobar.py).
        if FALLOS.match(l) and not l.startswith("memoria: presupuestos pool="):
            raise Falla(l)
        if "motivo=excepcion" in l and not (excepcion and l.startswith(excepcion)):
            raise Falla(l)
    lec = Lector(serial)
    for s in SERVIDORES:
        if not lec.buscar(rf"S3 servidor {s} listo"):
            return False
    stats = []
    for caso in range(1, hasta + 1):
        if caso <= 4 or caso in SALIDAS:
            # ENTRADA returns from its entry with EAX = 42: DosExit(EXIT_PROCESS, EAX) (D-37).
            nombre, codigo = {4: ("ENTRADA.EXE", 42), **SALIDAS}.get(caso, ("HELLO.EXE", 0))
            m = lec.buscar(rf"os2: exec {re.escape(nombre)} pid=(\d+) hmod=(\d+)")
            if not m or not lec.buscar(rf"os2: fin pid={m.group(1)} motivo=exit codigo={codigo}"):
                return False
            if caso == 4:
                hmod_entrada = int(m.group(2))
        elif caso == CASO_EXCEPCION:
            m = lec.buscar(r"os2: exec WNULO\.EXE pid=(\d+) hmod=\d+")
            if not m or not lec.buscar(rf"os2: fin pid={m.group(1)} motivo=excepcion tipo=1 numero=0x{XCPT_ACCESS_VIOLATION:x} eip=\S+ "
                                       r"modulo=DOSCALLS offset=\S+"):
                return False
        elif caso == 5:
            m = lec.buscar(r"os2: exec INITFAIL\.EXE pid=(\d+) hmod=\d+")
            if not m or not lec.buscar(rf"os2: fin pid={m.group(1)} motivo=init codigo=295 modulo=INITFAIL"):
                return False
        else:
            if not lec.buscar(r"os2: carga NOEXIST\.EXE falla NOT_FOUND .*"):
                return False
        m = lec.buscar(ESTADISTICAS)
        if not m:
            return False
        stats.append(estadisticas(m))
    if not lec.buscar(r"os2: arranque terminado"):
        return False
    fines_de_proc(serial)
    terminaciones(serial)

    # Leaks: after every case the counters are those of the first one; the
    # handle table of the process is empty; the floor does not change after
    # the first round of HELLO.EXE.
    for k, s in enumerate(stats, 1):
        if s["objetos"] != "0,0":
            raise Falla(f"caso {k}: tablas de objects no vacías ({s['objetos']})")
        if tablas_invitado_activas(s["tablas"]) != 0:
            raise Falla(f"caso {k}: tablas del invitado activas sin procesos ({s['tablas']})")
        for campo in ("vmctl", "tablas", "consola", "tareas"):
            if s[campo] != stats[0][campo]:
                raise Falla(f"caso {k}: {campo} = {s[campo]}, tras el caso 1 = {stats[0][campo]}")
        if k <= 3 and s["piso"] != stats[0]["piso"]:
            raise Falla(f"caso {k}: el piso de la arena compartida cambió ({s['piso']})")

    # COM1.
    hola = sum(1 for l in com1 if l == HOLA)
    if hola < min(hasta, 3):
        return False
    if hola > min(hasta, 3):
        raise Falla(f"COM1: {hola} líneas «{HOLA}»")
    if hasta >= 4:
        v = {}
        for l in com1:
            m = re.match(r"S0 ENTRADA\.(\w+) (\w+)=(.*)$", l)
            if m:
                v[f"{m.group(1)}.{m.group(2)}"] = m.group(3)
        if "linea.args" not in v:
            return False
        revisar_entrada(v, dos_objetos, entrada, hmod_entrada)
    if hasta >= 7:
        # Every DLL entry routine of DLLENT and DLLENTP enters with EFLAGS =
        # 0x202 (D-171), also those that the comparison with ArcaOS excludes:
        # three noted in DLLENTL per run and, in DLLENTP, three propia_*.
        efl = [l for l in com1 if re.match(r"S0 DLLENT\.(DLLENT[A-Z]|propia_[abl]) efl=", l)]
        esperadas = 9 if hasta >= 8 else 3
        if sum(1 for l in com1 if l.startswith("S0 DLLENT.derivado ")) < (2 if hasta >= 8 else 1):
            return False
        if hasta >= 8 and not any(l.startswith("S0 DLLENT.propia_l p8=") for l in com1):
            return False
        if len(efl) != esperadas:
            raise Falla(f"DLLENT: {len(efl)} líneas efl de DLL (se esperaban {esperadas})")
        for l in efl:
            if not l.endswith("efl=0x00000202"):
                raise Falla(f"DLLENT: {l}")
    if hasta >= 5 and any(l.startswith("INITFAIL") for l in com1):
        raise Falla("COM1: salida de INITFAIL.EXE")
    if hasta >= 19:
        return revisar_tiempos(com1)
    return True


def revisar_tiempos(com1):
    """Cases 18 and 19, TIEMPO.EXE and TIEMPOS.EXE (Spec ST, R5 and E1; D-215): the two runs of TIEMPO in COM1."""
    corridas = []
    for l in com1:
        m = re.match(r"S0 TIEMPO\.(\w+) (\w+)=(.*)$", l)
        if not m:
            continue
        if m.group(1) == "cabecera":
            corridas.append({})
        elif corridas:
            corridas[-1][f"{m.group(1)}.{m.group(2)}"] = m.group(3)
    if len(corridas) < 2 or "intervalo.valor" not in corridas[1]:
        return False
    if not REFERENCIA_TIEMPO.is_file():
        raise Falla(f"TIEMPOS: falta la referencia {REFERENCIA_TIEMPO.name} de ArcaOS")
    ref = {}
    for l in REFERENCIA_TIEMPO.read_text(encoding="utf-8").splitlines():
        m = re.match(r"S0 TIEMPO\.(\w+) (\w+)=(.*)$", l)
        if m:
            ref[f"{m.group(1)}.{m.group(2)}"] = m.group(3)
    for nombre, v in (("TIEMPO", corridas[0]), ("TIEMPOS", corridas[1])):
        if v.get("intervalo.valor") != ref.get("intervalo.valor") or v.get("intervalo.apiret") != "0":
            raise Falla(f"{nombre}: QSV_TIMER_INTERVAL = {v.get('intervalo.valor')} "
                        f"(referencia {ref.get('intervalo.valor')})")
    intervalo = int(ref["intervalo.valor"])
    if intervalo % 10:
        raise Falla(f"TIEMPO: QSV_TIMER_INTERVAL = {intervalo} no da un T entero en ms")
    t = intervalo // 10
    dormidas("TIEMPO", corridas[0], [0] + list(range(1, 41)) + [100], t)
    dormidas("TIEMPOS", corridas[1], [0, 50], t)
    if corridas[0].get("sleep31.dif") != str(2 * t):
        raise Falla(f"TIEMPO: sleep31 dif={corridas[0].get('sleep31.dif')} (se esperaban dos tics, {2 * t})")
    for nombre, v in (("TIEMPO", corridas[0]), (f"referencia {REFERENCIA_TIEMPO.name}", ref)):
        mediana = int(v.get("paso.mediana", "-1"))
        if abs(mediana - t) > 1:
            raise Falla(f"{nombre}: mediana del paso {mediana} (se esperaba {t} ± 1)")
    return True


def dormidas(nombre, v, pedidos, t):
    """DosSleep(n) of one run of TIEMPO (D-215): APIRET 0; with n > 0, the
    difference is a multiple of T, greater than n and at most n + 2T (test
    tolerance); with n = 0, at least 0."""
    for n in pedidos:
        caso = f"sleep{n}"
        if v.get(f"{caso}.apiret") != "0" or v.get(f"{caso}.pedido") != str(n):
            raise Falla(f"{nombre}: {caso} apiret={v.get(caso + '.apiret')} pedido={v.get(caso + '.pedido')}")
        dif = int(v.get(f"{caso}.dif", "-1"))
        if n == 0:
            if dif < 0:
                raise Falla(f"{nombre}: {caso} dif={dif}")
        elif dif % t or not n < dif <= n + 2 * t:
            raise Falla(f"{nombre}: {caso} dif={dif} (se esperaba un múltiplo de {t} en ({n}, {n + 2 * t}])")


def revisar_entrada(v, dos_objetos, entrada, hmod):
    """Case 4: registers and EFLAGS of D-37 and D-150, and the D-37 frame.

    v maps «<case>.<field>» of the «S0 ENTRADA.*» lines to the raw value.
    [ESP+4] must be the hmod that the server logs in «os2: exec»: the value is
    opaque (Spec S6b, implementation decision 6).
    """
    def n(k):
        return int(v[k], 16)

    for r in ("eax", "ebx", "ecx", "edx", "esi", "edi", "ebp"):
        if n(f"reg.{r}") != 0:
            raise Falla(f"ENTRADA: {r} = {v['reg.' + r]}")
    if n("reg.efl") != 0x202:
        raise Falla(f"ENTRADA: EFLAGS = {v['reg.efl']} (se esperaba 0x00000202)")
    if n("reg.fs") != 0x150B or n("reg.gs") != 0:
        raise Falla(f"ENTRADA: fs = {v['reg.fs']}, gs = {v['reg.gs']}")
    objetos, (esp_obj, esp_off) = entrada
    esp = objetos[esp_obj - 1][0] + esp_off - 20
    if n("reg.esp") != esp:
        raise Falla(f"ENTRADA: esp = {v['reg.esp']} (se esperaba {esp:08X})")
    base, tam = doscalls(dos_objetos)
    if not base <= n("pila.p0") < base + tam:
        raise Falla(f"ENTRADA: [ESP+0] = {v['pila.p0']} fuera del código de DOSCALLS ({base:08X}+{tam:X})")
    if n("pila.p4") != hmod or n("pila.p8") != 0:
        raise Falla(f"ENTRADA: [ESP+4] = {v['pila.p4']}, [ESP+8] = {v['pila.p8']}")
    # Empty environment (\0\0), full path (D:\, D-288) and argv0 = the startup
    # name (D-38, D-169); the line follows the path.
    p12 = n("pila.p12")
    if (not 0x10000 <= p12 < ARENA_TOPE or v.get("entorno.contiguo") != "1"
            or n("entorno.ruta_off") != 2 or n("entorno.linea_off") != 2 + len("D:\\ENTRADA.EXE") + 1
            or n("pila.p16") != p12 + n("entorno.linea_off")):
        raise Falla(f"ENTRADA: entorno = {v['pila.p12']}, línea = {v['pila.p16']}")
    if v.get("entorno.ruta") != '"D:\\x5CENTRADA.EXE"' or v.get("linea.programa") != '"ENTRADA.EXE"':
        raise Falla(f"ENTRADA: ruta {v.get('entorno.ruta')}, línea de comandos {v.get('linea.programa')}")


def main(argv):
    serial, com1, hasta = lineas(argv[1]), lineas(argv[2]), int(argv[3])
    dos_objetos, _ = lxdump(argv[4])
    entrada = lxdump(argv[5])
    try:
        return 0 if comprobar(serial, com1, hasta, dos_objetos, entrada) else 1
    except Falla as f:
        print(f)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
