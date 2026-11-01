#!/usr/bin/env python3
"""Checks the serial logs of the S10W image (Spec S10, R8; D-209;
test/s10w/README.md).

Usage: s10w_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

COM2 must hold the six «S3 servidor <name> listo», 16 «os2: exec ESPERAS.EXE
pid=<n> hmod=<n>» and, for every one of them, «os2: fin pid=<n>
motivo=exit codigo=0» followed by «os2: esperas liberadas pid=<n> fichas=14
banco=<b>», and «os2: arranque terminado». The bank in use must go down by 14
at every end: 224 tokens in use when the first process ends (fichas + banco
of the first line, the 16 × 14 threads blocked at once) and banco=0 in the
last line. The last «os2: estadisticas» line, written when no process is
left, must have 0 frames used and 0 spaces. No line may start with
«memoria: », «objetos: », «consola: », «srvloop: », «os2: hilo falla»,
«os2: banco de esperas lleno», «S3 FALLO SERVIDOR» nor «S3 arranque
detenido». COM1 must hold, 16 times, «esperas creados=14», «esperas
listos=14» and «esperas volvieron=0».
"""

import re
import sys

SERVIDORES = ["time", "memory", "objects", "proc", "console", "os2"]
PROCESOS = 16
HILOS = 14
PRESUPUESTOS = "memoria: presupuestos pool="
FALLOS = ("memoria: ", "objetos: ", "consola: ", "srvloop: ", "os2: hilo falla", "os2: banco de esperas lleno",
          "S3 FALLO SERVIDOR", "S3 arranque detenido")
EXEC = re.compile(r"^os2: exec ESPERAS\.EXE pid=(\d+) hmod=\d+$")
FIN = re.compile(r"^os2: fin pid=(\d+) motivo=(.*)$")
LIBERADAS = re.compile(r"^os2: esperas liberadas pid=(\d+) fichas=(\d+) banco=(\d+)$")
ESTADISTICAS = re.compile(r"^os2: estadisticas vmctl=\d+,(\d+),(\d+) ")


def lineas(ruta):
    try:
        with open(ruta, "rb") as f:
            texto = f.read().decode("latin-1")
    except FileNotFoundError:
        return []
    return [l.rstrip("\r") for l in texto.split("\n")]


def comprobar(com2, com1):
    """(code, message): 0 complete, 1 incomplete, 2 failure."""
    for l in com2:
        if l.startswith(FALLOS) and not l.startswith(PRESUPUESTOS):
            return 2, f"línea de error en COM2: {l}"
    for s in SERVIDORES:
        if f"S3 servidor {s} listo" not in com2:
            return 1, f"falta «S3 servidor {s} listo»"
    pids = [m.group(1) for m in map(EXEC.match, com2) if m]
    if len(pids) < PROCESOS:
        return 1, f"{len(pids)} de {PROCESOS} «os2: exec ESPERAS.EXE»"
    if len(pids) > PROCESOS:
        return 2, f"{len(pids)} «os2: exec ESPERAS.EXE», se esperaban {PROCESOS}"
    bancos = []
    for i, l in enumerate(com2):
        m = FIN.match(l)
        if not m:
            continue
        if m.group(2) != "exit codigo=0":
            return 2, f"pid {m.group(1)}: se esperaba motivo=exit codigo=0 y llegó motivo={m.group(2)}"
        if i + 1 >= len(com2):
            return 1, f"pid {m.group(1)}: falta «os2: esperas liberadas»"
        n = LIBERADAS.match(com2[i + 1])
        if not n:
            if com2[i + 1] == "":
                return 1, f"pid {m.group(1)}: falta «os2: esperas liberadas»"
            return 2, f"pid {m.group(1)}: después de «os2: fin» llegó «{com2[i + 1]}»"
        if n.group(1) != m.group(1) or int(n.group(2)) != HILOS:
            return 2, f"línea de esperas incorrecta: {com2[i + 1]}"
        bancos.append(int(n.group(3)))
    if len(bancos) < PROCESOS:
        return 1, f"{len(bancos)} de {PROCESOS} fines"
    if bancos[0] + HILOS != PROCESOS * HILOS:
        return 2, f"en uso al primer fin: {bancos[0] + HILOS}, se esperaban {PROCESOS * HILOS}"
    esperado = [PROCESOS * HILOS - HILOS * (k + 1) for k in range(PROCESOS)]
    if bancos != esperado:
        return 2, f"banco tras cada fin: {bancos}, se esperaba {esperado}"
    if "os2: arranque terminado" not in com2:
        return 1, "falta «os2: arranque terminado»"
    estad = [m for m in map(ESTADISTICAS.match, com2) if m]
    if not estad or estad[-1].groups() != ("0", "0"):
        return 2, f"última línea de estadísticas sin reposo: {estad[-1].group(0) if estad else 'ninguna'}"
    for campo, valor in (("creados", HILOS), ("listos", HILOS), ("volvieron", 0)):
        n = sum(1 for l in com1 if l == f"S0 ESPERAS.esperas {campo}={valor}")
        if n != PROCESOS:
            return 2, f"COM1: «esperas {campo}={valor}» aparece {n} veces, se esperaban {PROCESOS}"
    return 0, f"{PROCESOS} procesos con {HILOS} esperas cada uno; máximo en uso {PROCESOS * HILOS}, banco vacío al final"


def main():
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    codigo, mensaje = comprobar(lineas(sys.argv[1]), lineas(sys.argv[2]))
    print(mensaje)
    return codigo


if __name__ == "__main__":
    sys.exit(main())
