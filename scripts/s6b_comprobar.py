#!/usr/bin/env python3
"""Checks the logs of the S6b image (Spec S6b, «Imagen S6b»; R8).

Usage: s6b_comprobar.py SERIAL_LOG COM1_LOG HASTA DOSCALLS_LXDUMP ENTRADA_LXDUMP
  HASTA: last case of the startup list (3 or 6).
  *_LXDUMP: lxdump output of out/guest/DOSCALLS.DLL and ENTRADA.EXE, to
  locate DOSCALLS (first DLL registered: first hole under 0x20000000) and the
  stack of ENTRADA.EXE.

Exits with 0 if COM2 (serial.log) and COM1 meet the table of cases and the
leak checks, 1 if they are still incomplete and 2 on a failure (the reason
goes to standard output).
"""

import re
import sys

ARENA_TOPE = 0x20000000
SERVIDORES = ("memory", "objects", "console", "os2")
FALLOS = re.compile(r"^(memoria: |objetos: |consola: |os2: estado no declarado|os2: terminación incompleta|"
                    r"monitor: error|monitor: VM entry|S3 FALLO SERVIDOR|S3 arranque detenido|srvloop: )")
HOLA = "Hola desde OS/2 sobre seL4"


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


def estadisticas(m):
    return {"vmctl": m.group(1), "objetos": m.group(2), "consola": m.group(3), "tareas": m.group(4),
            "piso": m.group(5)}


def comprobar(serial, com1, hasta, dos_objetos, entrada):
    for l in serial:
        if FALLOS.match(l):
            raise Falla(l)
        if "motivo=excepcion" in l:
            raise Falla(l)
    lec = Lector(serial)
    for s in SERVIDORES:
        if not lec.buscar(rf"S3 servidor {s} listo"):
            return False
    stats = []
    for caso in range(1, hasta + 1):
        if caso <= 4:
            nombre = "HELLO.EXE" if caso <= 3 else "ENTRADA.EXE"
            m = lec.buscar(rf"os2: exec {re.escape(nombre)} pid=(\d+) hmod=(\d+)")
            if not m or not lec.buscar(rf"os2: fin pid={m.group(1)} motivo=exit codigo=0"):
                return False
            if caso == 4:
                hmod_entrada = int(m.group(2))
        elif caso == 5:
            m = lec.buscar(r"os2: exec INITFAIL\.EXE pid=(\d+) hmod=\d+")
            if not m or not lec.buscar(rf"os2: fin pid={m.group(1)} motivo=init codigo=295 modulo=INITFAIL"):
                return False
        else:
            if not lec.buscar(r"os2: carga NOEXIST\.EXE falla NOT_FOUND .*"):
                return False
        m = lec.buscar(r"os2: estadisticas vmctl=(\S+) objetos=(\S+) consola=(\S+) tareas=(\S+) piso=(\S+)")
        if not m:
            return False
        stats.append(estadisticas(m))
    if not lec.buscar(r"os2: arranque terminado"):
        return False

    # Leaks: after every case the counters are those of the first one; the
    # handle table of the process is empty; the floor does not change after
    # the first round of HELLO.EXE.
    for k, s in enumerate(stats, 1):
        if s["objetos"] != "0,0":
            raise Falla(f"caso {k}: tablas de objects no vacías ({s['objetos']})")
        for campo in ("vmctl", "consola", "tareas"):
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
        r1 = [l for l in com1 if l.startswith("ENTRADA eax=")]
        r2 = [l for l in com1 if l.startswith("ENTRADA p0=")]
        if not r1 or not r2:
            return False
        revisar_entrada(r1[0], r2[0], dos_objetos, entrada, hmod_entrada)
    if hasta >= 5 and any(l.startswith("INITFAIL") for l in com1):
        raise Falla("COM1: salida de INITFAIL.EXE")
    return True


def revisar_entrada(l1, l2, dos_objetos, entrada, hmod):
    """Case 4: registers and EFLAGS of D-37 and D-150, and the D-37 frame.

    [ESP+4] must be the hmod that the server logs in «os2: exec»: the value is
    opaque (Spec S6b, implementation decision 6).
    """
    v = dict(re.findall(r" (\w+)=(\S+)", l1 + " " + l2))
    for r in ("eax", "ebx", "ecx", "edx", "esi", "edi", "ebp"):
        if int(v[r], 16) != 0:
            raise Falla(f"ENTRADA: {r} = {v[r]}")
    if int(v["efl"], 16) != 0x202:
        raise Falla(f"ENTRADA: EFLAGS = {v['efl']} (se esperaba 00000202)")
    if v["fs"] != "150B" or v["gs"] != "0000":
        raise Falla(f"ENTRADA: fs = {v['fs']}, gs = {v['gs']}")
    objetos, (esp_obj, esp_off) = entrada
    esp = objetos[esp_obj - 1][0] + esp_off - 20
    if int(v["esp"], 16) != esp:
        raise Falla(f"ENTRADA: esp = {v['esp']} (se esperaba {esp:08X})")
    base, tam = doscalls(dos_objetos)
    p0 = int(v["p0"], 16)
    if not base <= p0 < base + tam:
        raise Falla(f"ENTRADA: [ESP+0] = {v['p0']} fuera del código de DOSCALLS ({base:08X}+{tam:X})")
    if int(v["p4"], 16) != hmod or int(v["p8"], 16) != 0:
        raise Falla(f"ENTRADA: [ESP+4] = {v['p4']}, [ESP+8] = {v['p8']}")
    # Empty environment, full path and argv0 = the startup name (D-38, D-169).
    p12, p16 = int(v["p12"], 16), int(v["p16"], 16)
    linea = l2.split(" linea=", 1)[1]
    if not 0x10000 <= p12 < ARENA_TOPE or v["env"] != "0000" or p16 != p12 + 2 + len("C:\\ENTRADA.EXE") + 1:
        raise Falla(f"ENTRADA: entorno = {v['p12']} ({v['env']}), línea = {v['p16']}")
    if linea != "ENTRADA.EXE":
        raise Falla(f"ENTRADA: línea de comandos «{linea}»")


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
