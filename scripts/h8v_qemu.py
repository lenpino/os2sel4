#!/usr/bin/env python3
"""Check of the VGA text backend in configuration A (Spec H8, R3; D-312, 2).

Usage: h8v_qemu.py QMP_SOCKET COM1_SOCKET SERIAL_LOG OUT_DIR

Drives the image h8v (test/h8v/) in QEMU. For each case of h8vnat it waits
for «H8V caso <n> <name> listo» on COM2 (SERIAL_LOG), stops the guest and
reads from QEMU the real device memory at 0xB8000 (4000 bytes, «pmemsave»)
and the cursor location registers of the CRT controller (indexes 0x0E and
0x0F, with the human monitor, restoring the index). It compares them with
the screen that this script computes on its own for the operations of the
case (CASOS, the same data as test/h8v/h8vnat.c): every character, every
attribute and the cursor. It does not use read_cells of the text service.
Then it resumes the guest, saves a screen dump (PNG) and sends the key «g» on
COM1 so that h8vnat goes on.

The model only covers the operations of the cases: write_cells,
write_chars, scroll_up of the whole screen, cursor_set, and tty and io.write
of printable characters, CR and LF without wrapping, with the attribute of
ANSI (0x07, the attribute of a new session; docs/specs/H6.md, «Lo observado
en R1»).

Leaves in OUT_DIR, per case, vga-caso<n>.bin, esperado-caso<n>.bin and
pantalla-caso<n>.png, resultados.txt with one line per case, and com1.log
with what the image wrote on COM1 (nothing is expected, D-311). Exits with 0
if every case matched, 1 otherwise.
"""

import os
import socket
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from h8r1_qemu import Qmp, esperar, puerto  # noqa: E402

FILAS, COLUMNAS = 25, 80
CELDAS = FILAS * COLUMNAS
ATR_ANSI = 0x07
SIGUE = b"g"


class Pantalla:
    def __init__(self):
        self.c = [None] * CELDAS     # (character, attribute); None: not written yet
        self.fila = self.col = 0

    def celdas(self, f, k, datos):
        i = f * COLUMNAS + k
        for j in range(0, len(datos), 2):
            self.c[i + j // 2] = (datos[j], datos[j + 1])

    def caracteres(self, f, k, texto):
        i = f * COLUMNAS + k
        for j, ch in enumerate(texto):
            self.c[i + j] = (ch, self.c[i + j][1])

    def subir(self, relleno):
        self.c = self.c[COLUMNAS:] + [relleno] * COLUMNAS

    def cursor(self, f, k):
        self.fila, self.col = f, k

    def tty(self, texto):
        for ch in texto:
            if ch == 0x0D:
                self.col = 0
            elif ch == 0x0A:
                self.fila += 1
            else:
                self.c[self.fila * COLUMNAS + self.col] = (ch, ATR_ANSI)
                self.col += 1
            assert self.fila < FILAS and self.col < COLUMNAS, "fuera del modelo"

    def bytes(self):
        return bytes(b for celda in self.c for b in celda)


def caso1(p):
    p.celdas(0, 0, bytes(v for i in range(CELDAS) for v in (0x20 + (7 * i) % 95, (13 * i + 5) & 0xFF)))
    p.cursor(12, 34)


def caso2(p):
    p.celdas(24, 79, b"Z\x4e")
    p.cursor(0, 0)


def caso3(p):
    caso2(p)


def caso4(p):
    p.caracteres(5, 10, b"HOLA")


def caso5(p):
    p.subir((0x20, 0x1F))


def caso6(p):
    p.cursor(20, 0)
    p.tty(b"abc\r\nxyz")


def caso7(p):
    p.tty(b"io")


def caso8(p):
    p.celdas(0, 0, bytes(v for i in range(CELDAS) for v in (ord("A") + i % 26, 0xFE if i % 2 else 0xFF)))
    p.cursor(24, 79)


CASOS = [
    (1, "celdas", caso1),
    (2, "una_celda", caso2),
    (3, "sin_cambio", caso3),
    (4, "caracteres", caso4),
    (5, "desplazamiento", caso5),
    (6, "tty", caso6),
    (7, "io_write", caso7),
    (8, "peor_caso", caso8),
]


def cursor(q):
    """The cursor location of the CRT controller (0x0E high, 0x0F low), restoring its index."""
    misc = puerto(q, "i /b 0x3cc")
    base = 0x3D4 if misc & 1 else 0x3B4
    indice = puerto(q, f"i /b 0x{base:x}")
    valores = {}
    for reg in (0x0E, 0x0F):
        q.hmp(f"o /b 0x{base:x} 0x{reg:x}")
        valores[reg] = puerto(q, f"i /b 0x{base + 1:x}")
    q.hmp(f"o /b 0x{base:x} 0x{indice:x}")
    return valores[0x0E] << 8 | valores[0x0F], base


def conectar(ruta, limite=60.0):
    fin = time.time() + limite
    while True:
        try:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.connect(ruta)
            return s
        except OSError:
            if time.time() > fin:
                raise
            time.sleep(0.1)


def leer_com1(s):
    """What the image wrote on COM1 so far, without waiting."""
    datos = b""
    s.setblocking(False)
    try:
        while True:
            d = s.recv(65536)
            if not d:
                break
            datos += d
    except BlockingIOError:
        pass
    finally:
        s.setblocking(True)
    return datos


def main():
    if len(sys.argv) != 5:
        print(__doc__, file=sys.stderr)
        return 2
    qmp, com1, log, out = sys.argv[1:]
    out = os.path.abspath(out)
    os.makedirs(out, exist_ok=True)
    q = Qmp(qmp)
    s = conectar(com1)
    p = Pantalla()
    fallos = 0
    recibido = b""
    with open(f"{out}/resultados.txt", "w") as r:
        for n, nombre, op in CASOS:
            m = esperar(log, rf"^H8V caso {n} {nombre} (listo|fallo)$", timeout=60)
            op(p)
            q.cmd("stop")
            q.cmd("pmemsave", val=0xB8000, size=CELDAS * 2, filename=f"{out}/vga-caso{n}.bin")
            pos, base = cursor(q)
            q.cmd("cont")
            q.cmd("screendump", filename=f"{out}/pantalla-caso{n}.png", format="png")
            esperado = p.bytes()
            with open(f"{out}/esperado-caso{n}.bin", "wb") as f:
                f.write(esperado)
            # pmemsave writes the file when the command returns.
            leido = Path(f"{out}/vga-caso{n}.bin").read_bytes()
            dif = [i for i in range(CELDAS * 2) if leido[i] != esperado[i]]
            pos_esperada = p.fila * COLUMNAS + p.col
            ok = m.group(1) == "listo" and not dif and pos == pos_esperada and base == 0x3D4
            if not ok:
                fallos += 1
            linea = (f"caso={n} nombre={nombre} {'ok' if ok else 'FALLA'} marca={m.group(1)} "
                     f"bytes_distintos={len(dif)} caracteres_distintos={sum(1 for i in dif if i % 2 == 0)} "
                     f"atributos_distintos={sum(1 for i in dif if i % 2)} crtc=0x{base:x} "
                     f"cursor={pos} cursor_esperado={pos_esperada} "
                     f"(fila {pos // COLUMNAS} columna {pos % COLUMNAS})")
            if dif:
                i = dif[0]
                linea += f" primera_diferencia={i // 2} leido=0x{leido[i]:02x} esperado=0x{esperado[i]:02x}"
            r.write(linea + "\n")
            r.flush()
            print("h8v_qemu:", linea, flush=True)
            s.sendall(SIGUE)
            recibido += leer_com1(s)
    time.sleep(1)
    recibido += leer_com1(s)
    s.close()
    with open(f"{out}/com1.log", "wb") as f:
        f.write(recibido)
    return 1 if fallos else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (RuntimeError, OSError, AssertionError) as e:
        print(f"h8v_qemu: error: {e}", file=sys.stderr)
        sys.exit(1)
