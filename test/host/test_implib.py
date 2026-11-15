"""Tests of tools/implib/implib.py (Spec H6, R7; D-268): the reading of the
import records in an output of dmpobj and the comparison with the real map
api/text32.toml. The library itself is built and compared with the map by
scripts/guest.sh, with wlib and dmpobj of the container."""

import importlib.util
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
_spec = importlib.util.spec_from_file_location("implib", RAIZ / "tools" / "implib" / "implib.py")
implib = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(implib)

MAPA = RAIZ / "api" / "text32.toml"


def dmpobj(registros):
    """Output of dmpobj with one import record by ordinal per (module, symbol, ordinal)."""
    lineas = ["Library header"]
    for m, s, o in registros:
        lineas += ["COMENT(88) recnum:1, offset:00000010h, len:0018h, chksum:00h", "    DLL Import by Ordinal",
                   f"    '{s}'.'{m}' @{o}"]
    return "\n".join(lineas) + "\n"


class Implib(unittest.TestCase):
    def test_catorce_entradas_del_mapa(self):
        e = implib.entradas(MAPA)
        self.assertEqual(len(e), 14)
        self.assertIn(("VioGetMode", 15), e)
        self.assertIn(("KbdGetStatus", 64), e)

    def test_iguales_a_os2char2_lib(self):
        # D-268: names and ordinals of os2char2.lib of 32TEXT (IMPDEF table of R0).
        tsv = RAIZ / "docs/investigacion/h6/2026-11-13/lib/os2char2.impdef.tsv"
        ibm = set()
        for linea in tsv.read_text().splitlines():
            modulo, simbolo, entrada, clase = linea.split("\t")
            if clase == "ordinal":
                ibm.add((modulo, simbolo, int(entrada.lstrip("@"))))
        self.assertLessEqual({("OS2CHAR2", s, o) for s, o in implib.entradas(MAPA)}, ibm)

    def test_igual_al_mapa(self):
        e = implib.entradas(MAPA)
        for modulo in ("TEXT32", "OS2CHAR2"):
            texto = dmpobj((modulo, s, o) for s, o in e)
            self.assertEqual(implib.diferencias(e, modulo, texto), [])

    def test_falta_sobra_y_modulo(self):
        e = implib.entradas(MAPA)
        registros = [("TEXT32", s, o) for s, o in e if s != "KbdPeek"] + [("TEXT32", "VioWrtNCell", 51)]
        dif = implib.diferencias(e, "TEXT32", dmpobj(registros))
        self.assertEqual(dif, ["falta TEXT32.KbdPeek @65", "sobra TEXT32.VioWrtNCell @51"])
        dif = implib.diferencias(e, "OS2CHAR2", dmpobj(("TEXT32", s, o) for s, o in e))
        self.assertEqual(len(dif), 28)

    def test_ordinal_distinto(self):
        e = implib.entradas(MAPA)
        registros = [("TEXT32", s, 16 if s == "VioGetMode" else o) for s, o in e]
        self.assertEqual(implib.diferencias(e, "TEXT32", dmpobj(registros)),
                         ["falta TEXT32.VioGetMode @15", "sobra TEXT32.VioGetMode @16"])

    def test_importacion_por_nombre(self):
        e = implib.entradas(MAPA)
        texto = dmpobj(("TEXT32", s, o) for s, o in e) + "    DLL Import by Name\n    'X'.'TEXT32' 'X'\n"
        self.assertEqual(implib.diferencias(e, "TEXT32", texto), ["1 importaciones por nombre"])


if __name__ == "__main__":
    unittest.main()
