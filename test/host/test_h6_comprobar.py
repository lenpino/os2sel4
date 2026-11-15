"""Tests of scripts/h6_comprobar.py (Spec H6, R8): the decoder of the closed
list of decision 8 on a screen encoded like lib/textses, and the result for a
complete run, a run not finished, an exit code other than 0 and a cell that
differs."""

import sys
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "scripts"))
import h6_comprobar  # noqa: E402

FILAS, COLS = h6_comprobar.dimensiones()
FIN_OK = "S1 OK\nos2: exec H6.EXE pid=1 hmod=1\nos2: fin pid=1 motivo=exit codigo=0\n"


def _ansi(vga):
    return ((vga & 1) << 2) | (vga & 2) | ((vga >> 2) & 1)


def codificar(pantalla, cursor=(0, 0)):
    """COM1 of a full redraw with the format of decision 8: the prefix, one
    position per row, the attribute only when it changes, the cursor last."""
    out = bytearray(b"texto del modo flujo\r\n" + h6_comprobar.PREFIJO)
    actual = None
    for f, fila in enumerate(pantalla):
        out += f"\x1b[{f + 1};1H".encode()
        for ch, at in fila:
            if at != actual:
                p = ["0"] + (["1"] if at & 0x08 else []) + (["5"] if at & 0x80 else [])
                p += [f"3{_ansi(at & 7)}", f"4{_ansi((at >> 4) & 7)}"]
                out += ("\x1b[" + ";".join(p) + "m").encode()
                actual = at
            out += bytes([ch])
    out += f"\x1b[{cursor[0] + 1};{cursor[1] + 1}H".encode()
    return bytes(out)


def lineas_os2sel4(cambio=None):
    """The report of H6.EXE on os2sel4: primero=0 and eight cases per line."""
    casos = []
    for n in range(1, h6_comprobar.CASOS + 1):
        clase, valor = h6_comprobar.ESPERADO_OS2SEL4.get(n, ("O", "ok"))
        if cambio and n == cambio[0]:
            valor = cambio[1]
        casos.append(f" {n}{clase}={valor}")
    lineas = ["h6: informe primero=0"]
    for i in range(0, len(casos), 8):
        lineas.append("h6:" + "".join(casos[i:i + 8]))
    return lineas


def com1_os2sel4(cambio=None, pantalla=None, cursor=None):
    lineas = lineas_os2sel4(cambio)
    final = pantalla or h6_comprobar.esperada(FILAS, COLS)
    return codificar(h6_comprobar.con_informe(final, lineas, COLS), cursor or (len(lineas), 0))


class Comprobar(unittest.TestCase):
    def test_dimensiones_de_textses(self):
        self.assertEqual((FILAS, COLS), (25, 80))

    def test_pantalla_esperada(self):
        codigo, msj = h6_comprobar.comprobar(FIN_OK, com1_os2sel4())
        self.assertEqual(codigo, 0, msj)

    def test_caso_con_otro_valor(self):
        # The value of os2char2.dll is accepted by H6.EXE, but on os2sel4 the
        # report must have the one of os2sel4.
        codigo, msj = h6_comprobar.comprobar(FIN_OK, com1_os2sel4((2, "34")))
        self.assertEqual(codigo, 2)
        self.assertIn("caso 2", msj)
        codigo, msj = h6_comprobar.comprobar(FIN_OK, com1_os2sel4((17, "no")))
        self.assertEqual(codigo, 2)
        self.assertIn("caso 17", msj)

    def test_sin_fin(self):
        codigo, _ = h6_comprobar.comprobar("S1 OK\nos2: exec H6.EXE pid=1 hmod=1\n", b"")
        self.assertEqual(codigo, 1)

    def test_codigo_distinto_de_cero(self):
        codigo, msj = h6_comprobar.comprobar(FIN_OK.replace("codigo=0", "codigo=44"), b"")
        self.assertEqual(codigo, 2)
        self.assertIn("codigo=44", msj)

    def test_celda_distinta(self):
        p = h6_comprobar.esperada(FILAS, COLS)
        p[13][7] = (p[13][7][0], p[13][7][1] ^ 0x80)
        codigo, msj = h6_comprobar.comprobar(FIN_OK, com1_os2sel4(pantalla=p))
        self.assertEqual(codigo, 2)
        self.assertIn("(13, 7)", msj)

    def test_cursor(self):
        codigo, msj = h6_comprobar.comprobar(FIN_OK, com1_os2sel4(cursor=(0, 0)))
        self.assertEqual(codigo, 2)
        self.assertIn("cursor", msj)

    def test_fuera_de_la_lista(self):
        datos = com1_os2sel4() + b"\x1b[5A"
        codigo, msj = h6_comprobar.comprobar(FIN_OK, datos)
        self.assertEqual(codigo, 2)
        self.assertIn("lista cerrada", msj)

    def test_atributos(self):
        self.assertEqual(h6_comprobar.atributo([0]), 0x07)
        self.assertEqual(h6_comprobar.atributo([0, 1, 31]), 0x0C)
        self.assertEqual(h6_comprobar.atributo([0, 5, 34, 41]), 0x81 | 0x40)


if __name__ == "__main__":
    unittest.main()
