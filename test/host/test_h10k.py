"""Host tests of the checks of scripts/h10k.py (Spec H10SH, section 7), without
the VM: a good transcript passes, and each way in which Ctrl+C can go wrong
fails. The keys of every step have a translation on the US keyboard."""

import contextlib
import io
import sys
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "scripts"))
import h10b  # noqa: E402
import h10  # noqa: E402
import h10k  # noqa: E402
import h10t  # noqa: E402
import h9a_plantilla as h9a  # noqa: E402

P = "[E:\\]"
VER = "VER\r\nH10SH 0.2 (os2sel4), OS/2 version 20.45\r\n"
AVISO = "H10SH: interrupted\r\n"
PREG = "H10SH: delete all files of CTRLC\\%s\\* (Y/N)?"
PUNTOS = "1980-01-01 00:00      <DIR>  .\r\n1980-01-01 00:00      <DIR>  ..\r\n"
CINCO = PUNTOS + "".join(f"1980-01-01 00:00           7 F{k}.TXT\r\n" for k in range(5)) \
    + "5 file(s) 35 bytes, 2 dir(s)\r\n"


def bueno(type1=None, del1="\r\n" + AVISO, dir1=CINCO):
    grande = h10.grande().decode()
    return ("[C:\\]E:\r\n" + P + h10k.TYPE + "\r\n" + (grande[:64 * 400 + 10] + AVISO if type1 is None else type1)
            + P + VER + P + h10k.TYPE + "\r\n" + grande[:64 * 9000] + AVISO
            + P + h10k.DEL_UNO + "\r\n" + PREG % "UNO" + del1 + P + h10k.DIR_UNO + "\r\n" + dir1
            + P + h10k.DEL_UNO + "\r\n" + PREG % "UNO" + "Y\r\n" + AVISO + P + h10k.DIR_UNO + "\r\n" + CINCO
            + P + h10k.DEL_DOS + "\r\n" + PREG % "DOS" + "Y\r\n" + P + h10k.DIR_DOS + "\r\n" + PUNTOS
            + "0 file(s) 0 bytes, 2 dir(s)\r\n" + P + VER + P + "EXIT\r\n")


class Com1(unittest.TestCase):
    def comprobar(self, texto, falla=None):
        res = h10t.Res()
        with contextlib.redirect_stdout(io.StringIO()) as salida:
            h10k.comprobar_com1(res, texto)
        self.assertEqual(res.rc, 0 if falla is None else 1, salida.getvalue())
        if falla:
            self.assertIn("FALLA  " + falla, salida.getvalue())

    def test_bueno(self):
        self.comprobar(bueno())

    def test_type_entero(self):
        self.comprobar(bueno(type1=h10.grande().decode() + AVISO), "TYPE 1: TYPE escribió el archivo entero")

    def test_type_sin_aviso(self):
        self.comprobar(bueno(type1=h10.grande(400).decode()), "TYPE 1: la salida no termina en")

    def test_type_con_otro_mensaje(self):
        self.comprobar(bueno(type1=h10.grande(400).decode() + "H10SH: TYPE: error 95\r\n" + AVISO), "TYPE 1: la salida no es")

    def test_type_pierde_bytes(self):
        g = h10.grande(400).decode()
        self.comprobar(bueno(type1=g[:640] + g[641:] + AVISO), "TYPE 1: la salida no es")

    def test_del_borra(self):
        self.comprobar(bueno(dir1=PUNTOS + "0 file(s) 0 bytes, 2 dir(s)\r\n"), "DIR tras Ctrl+C")

    def test_del_con_otro_mensaje(self):
        self.comprobar(bueno(del1="\r\nH10SH: error 95\r\n" + AVISO), "Ctrl+C en la pregunta de DEL")

    def test_interprete_bloqueado(self):
        self.comprobar(bueno().split(h10k.DIR_UNO)[0], "COM1: comandos")

    def test_teclas(self):
        for _, teclas in h10k.PASOS:
            self.assertTrue(h10k.tokens(teclas))
        self.assertEqual(h10k.tokens("*<ctrl-c>"), [[0xFFE1, ord("8")], [0xFFE3, ord("c")]])


class Imagen(unittest.TestCase):
    def test_ctrlc(self):
        img, _ = h9a.leer_plantilla(h10.PLANTILLA)
        d = h10b.Disco(bytearray(img))
        with contextlib.redirect_stdout(io.StringIO()) as salida:
            h10.poner_ctrlc(d)
            res = h10t.Res()
            h10.contrastar_ctrlc(res, h9a.Volumen(bytes(d.img)))
            self.assertEqual(res.rc, 0, salida.getvalue())
            # DOS still has its files: the control case did not delete them.
            h10.contrastar_ctrlc(res, h9a.Volumen(bytes(d.img)), borrados=(h10.CTRLC_DIRS[1],))
            self.assertEqual(res.rc, 1)


if __name__ == "__main__":
    unittest.main()
