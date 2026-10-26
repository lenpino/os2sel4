"""Host tests of the S0 rules that scripts/compare-baseline.py applies to COM1
(Spec ST): minimo and desvio as in s0-compare.py, and only the «excluir
variable» exclusions; everything else is compared exactly."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
COMPARE = RAIZ / "scripts" / "compare-baseline.py"

TIEMPO = """\
S0 TIEMPO.cabecera ver_major=20 ver_minor=45 ver_rev=0 apiret=0 cpu="GenuineIntel"
S0 TIEMPO.sleep10 pedido=10
S0 TIEMPO.sleep10 apiret=0
S0 TIEMPO.sleep10 antes=1127
S0 TIEMPO.sleep10 despues=1137
S0 TIEMPO.sleep10 dif=10
S0 TIEMPO.paso p01=1
S0 TIEMPO.paso mediana=1
S0 TIEMPO.intervalo valor=310
"""

SYSINFQ = """\
S0 SYSINFO.cabecera ver_major=20 ver_minor=45 ver_rev=0 apiret=0 cpu="GenuineIntel"
S0 SYSINFO.todo q14=789
S0 SYSINFO.todo q17=393342976
S0 SYSINFO.q14 valor=825
S0 SYSINFO.q17 valor=393342976
"""


class Com1(unittest.TestCase):
    def comparar(self, base, nueva, nombre="B-s6b.com1.log"):
        with tempfile.TemporaryDirectory() as tmp:
            for d, texto in (("base", base), ("nueva", nueva)):
                Path(tmp, d).mkdir()
                Path(tmp, d, nombre).write_text(texto)
            r = subprocess.run([sys.executable, str(COMPARE), str(Path(tmp, "base")), str(Path(tmp, "nueva"))],
                               capture_output=True, text=True)
        return r.returncode, r.stdout

    def test_variables_y_reglas(self):
        nueva = (TIEMPO.replace("antes=1127", "antes=1160").replace("despues=1137", "despues=1171")
                 .replace("p01=1", "p01=2").replace("dif=10", "dif=11").replace("mediana=1", "mediana=2"))
        self.assertEqual(self.comparar(TIEMPO, nueva)[0], 0)

    def test_minimo_roto(self):
        rc, out = self.comparar(TIEMPO, TIEMPO.replace("dif=10", "dif=9"))
        self.assertEqual(rc, 1)
        self.assertIn("+S0 TIEMPO.sleep10 dif=9", out)

    def test_desvio_roto(self):
        rc, out = self.comparar(TIEMPO, TIEMPO.replace("mediana=1", "mediana=31"))
        self.assertEqual(rc, 1)
        self.assertIn("+S0 TIEMPO.paso mediana=31", out)

    def test_campo_no_variable(self):
        rc, out = self.comparar(TIEMPO, TIEMPO.replace("valor=310", "valor=311"))
        self.assertEqual(rc, 1)

    def test_sysinfq_solo_q14(self):
        # Variant Q31 of SYSINFO in s9p: 14 is variable; 17 is excluded only against ArcaOS.
        nueva = SYSINFQ.replace("q14=789", "q14=784").replace("q14 valor=825", "q14 valor=820")
        self.assertEqual(self.comparar(SYSINFQ, nueva, "B-s9p.com1.log")[0], 0)
        rc, out = self.comparar(SYSINFQ, SYSINFQ.replace("q17=393342976", "q17=1"), "B-s9p.com1.log")
        self.assertEqual(rc, 1)
        self.assertIn("+S0 SYSINFO.todo q17=1", out)

    def test_otras_lineas_exactas(self):
        rc, _ = self.comparar("Hola desde OS/2 sobre seL4\n", "Hola desde OS/2 sobre seL5\n")
        self.assertEqual(rc, 1)


if __name__ == "__main__":
    unittest.main()
