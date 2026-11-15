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
    list of decision 8 of the spec, gives the final screen of H6.EXE with
    its report on top: the report is written with DosWrite to handle 2,
    which on os2sel4 goes to the screen, one row per line from (0, 0) and
    with the attribute 0x07 of ANSI, and the cursor ends below it. The
    expected screen is derived from the dimensions of lib/textses/textses.h
    (TEXTSES_FILAS, TEXTSES_COLUMNAS) and the formula of H6_CAR and H6_ATR of
    guest/h6/h6.h;
  - the report has every case with the result of os2sel4 (D-272, 5): «ok»
    in the cases of class O, and the value of os2sel4 in the documented
    differences (class D) and in the unresolved cases (class S).
"""

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h5_comprobar  # noqa: E402  (failure rules of COM2)

RAIZ = Path(__file__).resolve().parents[1]
# The cases of guest/h6/h6.h: H6_CASOS, and the classes D and S with the
# value of os2sel4 (h6.h, H6_CB_OS2SEL4 and H6_WAIT5_OS2SEL4; the S cases are
# KbdGetStatus, unresolved on os2char2.dll, D-272, 4). Every other case is O.
CASOS = 51
ESPERADO_OS2SEL4 = {2: ("D", "36"), 42: ("D", "375"), 38: ("S", "0"), 39: ("S", "0009000D")}
TOKEN = re.compile(r"(\d+)([ODS?])=(\S+)")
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


def informe(pantalla, cols):
    """Lines of the report on the decoded screen: the rows from the top that
    start with «h6:», without the last column, which keeps the final
    screen."""
    lineas = []
    for fila in pantalla:
        texto = bytes(ch for ch, _ in fila[:cols - 1]).decode("latin-1")
        if not texto.startswith("h6:"):
            break
        lineas.append(texto)
    return lineas


def con_informe(esperada_final, lineas, cols):
    """The final screen with the report lines on top (attribute 0x07)."""
    p = [list(f) for f in esperada_final]
    for f, texto in enumerate(lineas):
        for c in range(cols - 1):
            p[f][c] = (ord(texto[c]) if c < len(texto) else 0x20, 0x07)
    return p


def casos_del_informe(lineas):
    """{case: (class, value)} of the report, and the value of «primero»."""
    if not lineas or not lineas[0].startswith("h6: informe primero="):
        raise ValueError("el informe no empieza con «h6: informe primero=»")
    primero = lineas[0].split("=", 1)[1].strip()
    casos = {}
    for l in lineas[1:]:
        for m in TOKEN.finditer(l):
            casos[int(m.group(1))] = (m.group(2), m.group(3))
    return primero, casos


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
    lineas = informe(pantalla, cols)
    if cursor != (len(lineas), 0):
        return 2, f"COM1: cursor final en {cursor}, se esperaba ({len(lineas)}, 0), debajo del informe"
    for f, (fila, otra) in enumerate(zip(pantalla, con_informe(esperada(filas, cols), lineas, cols))):
        for c, (celda, buena) in enumerate(zip(fila, otra)):
            if celda != buena:
                return 2, f"COM1: celda ({f}, {c}) = {celda}, se esperaba {buena}"
    try:
        primero, casos = casos_del_informe(lineas)
    except ValueError as e:
        return 2, f"COM1: {e}"
    if primero != "0":
        return 2, f"informe: primero={primero}"
    for n in range(1, CASOS + 1):
        esperado = ESPERADO_OS2SEL4.get(n, ("O", "ok"))
        if casos.get(n) != esperado:
            return 2, f"informe: caso {n} = {casos.get(n)}, se esperaba {esperado}"
    if set(casos) != set(range(1, CASOS + 1)):
        return 2, f"informe: casos de más: {sorted(set(casos) - set(range(1, CASOS + 1)))}"
    return 0, (f"h6: codigo=0, {CASOS} casos con el resultado de os2sel4, pantalla final de {filas} x {cols} "
               f"con el informe igual a la esperada")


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
