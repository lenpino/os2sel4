"""Test of R5 of Spec S6b: the build rejects a guest DLL with a shared object
or with global initialization or termination (D-148), and accepts the real
ones. Uses out/tools/lxdump and out/guest/ (scripts/guest.sh, which
scripts/stubgen.sh runs) and Open Watcom for a DLL linked without
INITINSTANCE."""

import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
LXDUMP = RAIZ / "out" / "tools" / "lxdump"
GUEST = RAIZ / "out" / "guest"
D148 = RAIZ / "tools" / "lxdump" / "d148.py"


def revisar(*dlls):
    r = subprocess.run([sys.executable, str(D148), str(LXDUMP), *map(str, dlls)], capture_output=True, text=True)
    return r.returncode, r.stdout


def lx(datos):
    """Offset of the LX header (after the MZ stub)."""
    return struct.unpack_from("<I", datos, 0x3C)[0] if datos[:2] == b"MZ" else 0


class ReglaD148(unittest.TestCase):
    def setUp(self):
        self.assertTrue(LXDUMP.is_file() and (GUEST / "INITFAIL.DLL").is_file(), "ejecute scripts/stubgen.sh")
        self.tmp = Path(tempfile.mkdtemp())

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def variante(self, nombre, cambio):
        datos = bytearray((GUEST / "INITFAIL.DLL").read_bytes())
        cambio(datos, lx(datos))
        ruta = self.tmp / nombre
        ruta.write_bytes(datos)
        return ruta

    def test_dll_reales_aceptadas(self):
        codigo, salida = revisar(GUEST / "DOSCALLS.DLL", GUEST / "NLS.DLL", GUEST / "INITFAIL.DLL")
        self.assertEqual(codigo, 0, salida)

    def test_objeto_compartido(self):
        def compartir(d, h):
            obj = h + struct.unpack_from("<I", d, h + 0x40)[0]
            struct.pack_into("<I", d, obj + 8, struct.unpack_from("<I", d, obj + 8)[0] | 0x20)
        codigo, salida = revisar(self.variante("COMP.DLL", compartir))
        self.assertEqual(codigo, 1)
        self.assertIn("objeto 1 compartido (0020h)", salida)

    def test_inicializacion_y_terminacion_globales(self):
        def sin(bit):
            def cambio(d, h):
                struct.pack_into("<I", d, h + 0x10, struct.unpack_from("<I", d, h + 0x10)[0] & ~bit)
            return cambio
        codigo, salida = revisar(self.variante("INIG.DLL", sin(0x4)))
        self.assertEqual(codigo, 1)
        self.assertIn("inicialización global", salida)
        codigo, salida = revisar(self.variante("TERMG.DLL", sin(0x40000000)))
        self.assertEqual(codigo, 1)
        self.assertIn("terminación global", salida)

    def test_enlace_sin_initinstance(self):
        # wlink assumes INITGLOBAL and TERMGLOBAL by default (Toolkit, p. 68).
        lnk = self.tmp / "g.lnk"
        lnk.write_text(f"system os2v2_dll\noption quiet\noption start=IfEntrada\nname {self.tmp}/GLOBAL.DLL\n"
                       f"file {GUEST}/initfdll.o\nexport IfFun.1\n")
        subprocess.run(["wlink", f"@{lnk}"], check=True, capture_output=True)
        codigo, salida = revisar(self.tmp / "GLOBAL.DLL")
        self.assertEqual(codigo, 1)
        self.assertIn("inicialización global", salida)


if __name__ == "__main__":
    unittest.main()
