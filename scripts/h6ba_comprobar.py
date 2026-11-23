#!/usr/bin/env python3
"""Checks the run of the h6ba image: the test of the segmented ABI (Spec H6b,
R6; D-274; test/h6ba/README.md).

Usage: h6ba_comprobar.py <serial.log (COM2)>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

Complete: «os2: arranque terminado». Every program of the startup list of
test/h6ba/servers.toml runs between its «os2: exec» and its «os2: fin»; the
lines in between belong to it, because startup is serial (D-147).

Correct:
  - COM2 has no failure line of a server nor a warning of the kernel (the
    lists of scripts/s12_comprobar.py; «consola: text» is the log of the
    requests), and every «monitor: » line is the expected one of a fault
    variant;
  - ABI16.EXE ends with «motivo=exit codigo=0», and the console received,
    in this order and with these inputs (condition B of D-274, _Pascal
    order), the requests of LLAMADAS; then its report, as text.tty requests
    whose text starts with «ABI16 », with no «falla» and with «ABI16 fin
    fallas=0» last. The report is printed;
  - every fault variant ends with «motivo=excepcion», the console received
    no request with its pid, and the monitor wrote exactly one line, the one
    of FALLAS, with cs= other than the flat code 0x5b (Spec H6b, section 7).
"""

import re
import sys
import tomllib
from pathlib import Path

from s12_comprobar import AVISOS, FALLOS

RAIZ = Path(__file__).resolve().parents[1]
IMAGEN = RAIZ / "test" / "h6ba" / "servers.toml"
EXEC = re.compile(r"os2: exec (\S+) pid=(\d+) hmod=\d+")
FIN = re.compile(r"os2: fin pid=(\d+) (.*)")
TEXT = re.compile(r"consola: text (\w+) pid=(\d+) tid=\d+(.*)")
TEXTO = re.compile(r' texto="(.*)"$')
HEX = r"0x[0-9a-f]+"
SUFIJO = rf" cs=(?P<cs>{HEX}) lineal={HEX}"

# The valid calls of test/h6ba/abi16.c, in order: (operation, inputs as logged).
LLAMADAS = [
    ("scroll_up", ' top=1 left=2 bottom=20 right=70 lines=3 n=2 suma=150 texto="x\\x1e"'),
    ("cursor_set", " row=7 col=33"),
    ("cursor_get", ""),
    ("cursor_get", ""),
    ("write_cells", ' row=3 col=5 n=8 suma=486 texto="A\\x1fB/C?DO"'),
    ("read_cells", " row=3 col=5 cap=8"),
    ("tty", ' n=16 suma=1672 texto="abcdefghijklmnop"'),
    ("mode", ""),
    ("key_flush", ""),
]

PUNTERO = rf"monitor: excepción de puntero dll=0x3 ordinal={{}} addr={HEX}{SUFIJO}"
# The line of the monitor of every fault variant: VIOCALLS.19 is VioWrtTTY and
# VIOCALLS.9 VioGetCurPos (D-172); #SS is vector 12 with error 0 (Spec H6b, R5).
FALLAS = {
    "ABIFTTY.EXE": PUNTERO.format("0x13"),
    "ABIFSEL.EXE": PUNTERO.format("0x9"),
    "ABIFLEC.EXE": PUNTERO.format("0x9"),
    "ABIFSS.EXE": rf"monitor: excepción tipo=\d+ vector=0xc error=0x0 eip={HEX}{SUFIJO}",
    "ABIFGP.EXE": rf"monitor: (selector {HEX} eip={HEX}|excepción tipo=\d+ vector=0xd error={HEX} eip={HEX}){SUFIJO}",
    # The access through 0x0007 reaches the monitor as an EPT violation (kind 2,
    # vector 0, the qualification as error): tile 0 has no memory (D-275, 4).
    "ABIFPF.EXE": rf"monitor: excepción tipo=(2 vector=0x0|\d+ vector=0xe) error={HEX} eip={HEX}{SUFIJO}",
}
CS_PLANO = "0x5b"


class Falla(Exception):
    pass


def lineas(ruta):
    """The lines of a log, in UTF-8: the monitor writes «excepción»."""
    try:
        texto = Path(ruta).read_bytes().decode("utf-8", errors="replace")
    except FileNotFoundError:
        return []
    # Only whole lines: the last one may still be being written.
    return [l.rstrip("\r") for l in texto.split("\n")[:-1] if l.strip()]


def programas():
    servidores = tomllib.loads(IMAGEN.read_text())["server"]
    return next(s["startup"] for s in servidores if "startup" in s)


def tramos(serial):
    """{name: (pid, lines between exec and fin, the fin line)}."""
    res, actual = {}, None
    for l in serial:
        m = EXEC.fullmatch(l)
        if m:
            actual = (m.group(1), m.group(2), [])
            continue
        m = FIN.fullmatch(l)
        if m and actual is not None and m.group(1) == actual[1]:
            res[actual[0]] = (actual[1], actual[2], l)
            actual = None
            continue
        if actual is not None:
            actual[2].append(l)
    return res


def decodificar(t):
    return re.sub(r"\\x([0-9a-f]{2})", lambda m: chr(int(m.group(1), 16)), t)


def peticiones(lineas_, pid):
    res = []
    for l in lineas_:
        m = TEXT.fullmatch(l)
        if m and m.group(2) == pid:
            res.append((m.group(1), m.group(3)))
    return res


def comprobar_valido(pid, lineas_, fin):
    if not fin.endswith("motivo=exit codigo=0"):
        raise Falla(f"ABI16.EXE no terminó con código 0: {fin}")
    llamadas, informe = [], []
    for op, resto in peticiones(lineas_, pid):
        m = TEXTO.search(resto)
        if op == "tty" and m and m.group(1).startswith("ABI16 "):
            informe.append(decodificar(m.group(1)).rstrip("\r\n"))
        else:
            llamadas.append((op, resto))
    if llamadas != LLAMADAS:
        for i, (esperada, obtenida) in enumerate(zip(LLAMADAS, llamadas + [None] * len(LLAMADAS))):
            if esperada != obtenida:
                raise Falla(f"petición {i + 1} de ABI16.EXE: se esperaba {esperada}, llegó {obtenida}")
        raise Falla(f"ABI16.EXE hizo peticiones de más: {llamadas[len(LLAMADAS):]}")
    for l in lineas_:
        if l.startswith("monitor: "):
            raise Falla(f"ABI16.EXE: {l}")
    if not informe or informe[-1] != "ABI16 fin fallas=0" or any("falla" in r and not r.startswith("ABI16 fin")
                                                                   for r in informe):
        raise Falla("el informe de ABI16.EXE tiene fallas:\n" + "\n".join(informe))
    return informe


def comprobar_falla(nombre, pid, lineas_, fin):
    if "motivo=excepcion" not in fin:
        raise Falla(f"{nombre} no terminó por una excepción: {fin}")
    recibidas = peticiones(lineas_, pid)
    if recibidas:
        raise Falla(f"la consola recibió peticiones de {nombre}: {recibidas}")
    monitor = [l for l in lineas_ if l.startswith("monitor: ")]
    if len(monitor) != 1:
        raise Falla(f"{nombre}: se esperaba una línea del monitor, hay {len(monitor)}: {monitor}")
    m = re.fullmatch(FALLAS[nombre], monitor[0])
    if m is None:
        raise Falla(f"{nombre}: línea del monitor inesperada: {monitor[0]}")
    if m.group("cs") == CS_PLANO:
        raise Falla(f"{nombre}: la falla ocurrió con el código plano: {monitor[0]}")
    return monitor[0], fin


def comprobar(serial):
    for l in serial:
        if any(a in l for a in AVISOS):
            raise Falla(f"aviso del kernel: {l}")
        if l.startswith(FALLOS) and not l.startswith(("memoria: presupuestos pool=", "consola: text ")):
            raise Falla(l)
    if not any(l == "os2: arranque terminado" for l in serial):
        return None
    t = tramos(serial)
    resumen = []
    for nombre in programas():
        if nombre not in t:
            raise Falla(f"{nombre} no corrió (falta su «os2: exec» o su «os2: fin»)")
        pid, lineas_, fin = t[nombre]
        if nombre == "ABI16.EXE":
            resumen += comprobar_valido(pid, lineas_, fin)
        else:
            monitor, fin = comprobar_falla(nombre, pid, lineas_, fin)
            resumen += [f"{nombre}: {monitor}", f"{nombre}: {fin}"]
    return resumen


def main(argv):
    if len(argv) != 2:
        print("uso: h6ba_comprobar.py <serial.log>")
        return 2
    serial = lineas(argv[1])
    try:
        resumen = comprobar(serial)
    except Falla as e:
        print(f"h6ba: {e}")
        return 2
    if resumen is None:
        print("h6ba: esperando «os2: arranque terminado»")
        return 1
    print("\n".join(resumen))
    print("h6ba: la prueba del ABI segmentado cumple A, B y C de D-274")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
