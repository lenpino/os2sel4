#!/usr/bin/env python3
"""Checks the run of the h6bk image and extracts the outputs of the dual
VIOKBD (Spec H6b, R7; test/h6bk/README.md).

Usage: h6bk_comprobar.py <serial.log (COM2)> <directory>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

Complete: «os2: arranque terminado». Correct:
  - COM2 has no failure line of a server nor a warning of the kernel (the
    lists of scripts/s12_comprobar.py; «consola: text» and «files: volcado»
    are the logs of the instrumentation of the image), and no «monitor: »
    line;
  - every program of the startup list ends with «motivo=exit codigo=0»;
  - files dumped every output, <NAME>.TXT (OS2_FILES_VOLCADO): the bytes
    between «files: volcado inicio nombre=\\<NAME>.TXT bytes=<n>» and its
    «files: volcado fin … bytes=<m>» are exactly n, and m is n: nothing is
    truncated (COM2 is read with every CR LF back to LF, since the kernel
    adds a CR before every LF). The last S0 line is «S0 VIOKBD.fin resultado=0», the exit
    code that the probe writes itself, the same as in «os2: fin … codigo=».
Each output is written to <directory>/<NAME>.TXT for the comparison.
"""

import re
import sys
import tomllib
from pathlib import Path

from s12_comprobar import AVISOS, FALLOS

RAIZ = Path(__file__).resolve().parents[1]
IMAGEN = RAIZ / "test" / "h6bk" / "servers.toml"
EXEC = re.compile(rb"os2: exec (\S+) pid=(\d+) hmod=\d+")
FIN = re.compile(rb"os2: fin pid=(\d+) (.*)")
INICIO = re.compile(rb"files: volcado inicio nombre=\\(\S+) bytes=(\d+)\n")
CIERRE = re.compile(rb"\nfiles: volcado fin nombre=\\(\S+) bytes=(\d+)\n")
INSTRUMENTACION = ("consola: text ", "files: volcado ")


class Falla(Exception):
    pass


def programas():
    servidores = tomllib.loads(IMAGEN.read_text())["server"]
    return next(s["startup"] for s in servidores if "startup" in s)


def volcados(datos):
    """{name: bytes} of the dumps of files, and the log without them."""
    res, resto, pos = {}, bytearray(), 0
    while True:
        m = INICIO.search(datos, pos)
        if m is None:
            resto += datos[pos:]
            return res, bytes(resto)
        resto += datos[pos:m.start()]
        nombre, n = m.group(1).decode(), int(m.group(2))
        cuerpo = datos[m.end():m.end() + n]
        c = CIERRE.match(datos, m.end() + n)
        if c is None:
            if len(datos) < m.end() + n + 64:
                raise EOFError
            raise Falla(f"el volcado de {nombre} no termina después de {n} bytes")
        if c.group(1).decode() != nombre or int(c.group(2)) != n:
            raise Falla(f"el volcado de {nombre} anuncia {n} bytes y cierra con {c.group(2).decode()}")
        res[nombre] = cuerpo
        pos = c.end()


def comprobar(ruta, directorio):
    try:
        # The kernel puts CR before every LF it writes (kernel/seL4/include/
        # drivers/uart.h, uart_console_putchar): this restores the bytes.
        datos = Path(ruta).read_bytes().replace(b"\r\n", b"\n")
    except FileNotFoundError:
        return None
    try:
        res, resto = volcados(datos)
    except EOFError:
        return None
    # Only whole lines: the last one may still be being written.
    serial = [l.rstrip(b"\r").decode("utf-8", errors="replace") for l in resto.split(b"\n")[:-1] if l.strip()]
    for l in serial:
        if any(a in l for a in AVISOS):
            raise Falla(f"aviso del kernel: {l}")
        if l.startswith(FALLOS) and not l.startswith(("memoria: presupuestos pool=",) + INSTRUMENTACION):
            raise Falla(l)
        if l.startswith("monitor: "):
            raise Falla(l)
    if not any(l == "os2: arranque terminado" for l in serial):
        return None
    pids, fines = {}, {}
    for l in serial:
        m = EXEC.fullmatch(l.encode())
        if m:
            pids[m.group(1).decode()] = m.group(2).decode()
        m = FIN.fullmatch(l.encode())
        if m:
            fines[m.group(1).decode()] = m.group(2).decode()
    resumen = []
    for programa in programas():
        nombre = programa.rsplit(".", 1)[0] + ".TXT"
        if programa not in pids:
            raise Falla(f"{programa} no corrió")
        fin = fines.get(pids[programa], "")
        if fin != "motivo=exit codigo=0":
            raise Falla(f"{programa} no terminó con código 0: {fin}")
        if nombre not in res:
            raise Falla(f"files no volcó {nombre}")
        lineas = [l for l in res[nombre].decode("latin-1").split("\r\n") if l.startswith("S0 ")]
        if not lineas or lineas[-1] != "S0 VIOKBD.fin resultado=0":
            raise Falla(f"{nombre} no termina con «S0 VIOKBD.fin resultado=0»: {lineas[-1:] }")
        Path(directorio, nombre).write_bytes(res[nombre])
        resumen.append(f"{nombre}: {len(res[nombre])} bytes, {len(lineas)} líneas, {fin}")
    return resumen


def main(argv):
    if len(argv) != 3:
        print("uso: h6bk_comprobar.py <serial.log> <directorio>")
        return 2
    try:
        resumen = comprobar(argv[1], argv[2])
    except Falla as e:
        print(f"h6bk: {e}")
        return 2
    if resumen is None:
        print("h6bk: esperando «os2: arranque terminado»")
        return 1
    print("\n".join(resumen))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
