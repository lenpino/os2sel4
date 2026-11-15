#!/usr/bin/env python3
"""Checks the run of the h6 image (Spec H6, R8; test/h6/README.md).

Usage: h6_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

Complete: the line «os2: fin pid=<n> …» of H6.EXE in COM2. Correct:
  - H6.EXE ended with «motivo=exit codigo=0»; another code names the first
    check that failed (guest/h6/README.md);
  - COM2 has no failure line of a server nor a warning of the kernel (the
    rules of scripts/h5_comprobar.py);
  - COM1, decoded from the last redraw prefix ESC[0m ESC[2J with the closed
    list of decision 8 of the spec, gives the final screen of H6.EXE and the
    cursor at (0, 0). The expected screen is derived from the dimensions of
    lib/textses/textses.h (TEXTSES_FILAS, TEXTSES_COLUMNAS) and the formula
    of H6_CAR and H6_ATR of guest/h6/h6.h.
"""

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h5_comprobar  # noqa: E402  (failure rules of COM2)

RAIZ = Path(__file__).resolve().parents[1]
PREFIJO = b"\x1b[0m\x1b[2J"
FIN = re.compile(r"os2: fin pid=(\d+) (.*)")
SECUENCIA = re.compile(rb"\x1b\[([0-9;]*)([A-Za-z])")


def dimensiones():
    """(rows, columns) of lib/textses/textses.h, the only place they are defined."""
    texto = (RAIZ / "lib/textses/textses.h").read_text()
    filas = int(re.search(r"#define TEXTSES_FILAS (\d+)u", texto).group(1))
    cols = int(re.search(r"#define TEXTSES_COLUMNAS (\d+)u", texto).group(1))
    return filas, cols


def esperada(filas, cols):
    """The final screen of H6.EXE: H6_CAR and H6_ATR of guest/h6/h6.h."""
    return [[(ord("A") + (f * cols + c) % 26,
              (1 + (f + c) % 15) | ((f % 8) << 4) | (0x80 if c % 10 == 0 else 0))
             for c in range(cols)] for f in range(filas)]


def _vga(ansi):
    """ANSI colour index (bit 0 red, 2 blue) to VGA (bit 0 blue, 2 red)."""
    return ((ansi & 1) << 2) | (ansi & 2) | ((ansi >> 2) & 1)


def atributo(parametros):
    """Attribute of a full sequence ESC[0;…;3<f>;4<b>m (decision 8)."""
    at = 0x07
    for p in parametros:
        if p == 0:
            at = 0x07
        elif p == 1:
            at |= 0x08
        elif p == 5:
            at |= 0x80
        elif 30 <= p <= 37:
            at = (at & ~0x07) | _vga(p - 30)
        elif 40 <= p <= 47:
            at = (at & ~0x70) | (_vga(p - 40) << 4)
        else:
            raise ValueError(f"parámetro de atributo fuera de la lista cerrada: {p}")
    return at


def decodificar(datos, filas, cols):
    """Screen [(char, attr)] and cursor (row, col) from the last redraw prefix.
    Raises ValueError on anything outside the closed list."""
    i = datos.rfind(PREFIJO)
    if i < 0:
        raise ValueError("COM1 no tiene el prefijo de redibujo")
    pantalla = [[(0x20, 0x07)] * cols for _ in range(filas)]
    f = c = 0
    at = 0x07
    i += len(PREFIJO)
    while i < len(datos):
        b = datos[i]
        if b == 0x1B:
            m = SECUENCIA.match(datos, i)
            if m is None:
                raise ValueError(f"secuencia desconocida en el byte {i}")
            params = [int(x) if x else 0 for x in m.group(1).decode().split(";")] if m.group(1) else []
            final = m.group(2)
            if final == b"H":
                f = (params[0] if params else 1) - 1
                c = (params[1] if len(params) > 1 else 1) - 1
            elif final == b"m":
                at = atributo(params or [0])
            elif final == b"J":
                pantalla = [[(0x20, 0x07)] * cols for _ in range(filas)]
                f = c = 0
            else:
                raise ValueError(f"secuencia fuera de la lista cerrada: {m.group(0)!r}")
            i = m.end()
            continue
        if not 0x20 <= b <= 0x7E:
            raise ValueError(f"byte 0x{b:02X} fuera de ASCII imprimible en el byte {i}")
        if not (0 <= f < filas and 0 <= c < cols):
            raise ValueError(f"celda fuera de la pantalla: ({f}, {c})")
        pantalla[f][c] = (b, at)
        c += 1
        i += 1
    return pantalla, (f, c)


def comprobar(serial_texto, com1):
    """(code, message) of the run (see the module docstring)."""
    serial = [l.strip("\r") for l in serial_texto.splitlines() if l.strip()]
    fin = next((FIN.fullmatch(l) for l in serial if FIN.fullmatch(l)), None)
    if fin is not None and fin.group(2) != "motivo=exit codigo=0":
        return 2, f"H6.EXE: {fin.group(2)} (guest/h6/README.md)"
    try:
        h5_comprobar.fallos(serial)
    except h5_comprobar.Falla as e:
        return 2, str(e)
    if fin is None:
        return 1, "H6.EXE no terminó todavía"
    filas, cols = dimensiones()
    try:
        pantalla, cursor = decodificar(com1, filas, cols)
    except ValueError as e:
        return 2, f"COM1: {e}"
    if cursor != (0, 0):
        return 2, f"COM1: cursor final en {cursor}, se esperaba (0, 0)"
    for f, (fila, otra) in enumerate(zip(pantalla, esperada(filas, cols))):
        for c, (celda, buena) in enumerate(zip(fila, otra)):
            if celda != buena:
                return 2, f"COM1: celda ({f}, {c}) = {celda}, se esperaba {buena}"
    return 0, f"h6: codigo=0, pantalla final de {filas} x {cols} igual a la esperada"


def main():
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    serial = Path(sys.argv[1]).read_bytes().decode("latin-1")
    codigo, mensaje = comprobar(serial, Path(sys.argv[2]).read_bytes())
    print(mensaje)
    return codigo


if __name__ == "__main__":
    sys.exit(main())
