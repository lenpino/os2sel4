"""Host tests of scripts/h10b_contrastar.py (Spec H10, H10b; D-344, 7, and
its precisions of 18 December 2026). The manifest is built from the ArcaOS
outputs of H10 R1 (docs/investigacion/h10/2026-12-17-r1/arcaos/salida/),
with the lines of H10B.EXE added, so the contrast is checked without a run:

  - the oracle against itself, without rules: every case contrasted, the
    lines of the child H10KID.EXE included;
  - a changed value without a rule fails; with a rule it is classified;
  - a rule of class provisional or precondicion, or a missing line, makes
    the case not contrasted (precision 2);
  - a rule that matches nothing fails;
  - a wrong value of H10B.EXE (the case «letras») fails.
"""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
SALIDA = RAIZ / "docs" / "investigacion" / "h10" / "2026-12-17-r1" / "arcaos" / "salida"
PROPIAS = """S0 H10B.prep disk_rc=0
S0 H10B.prep dir_rc=0
S0 H10B.h10dir exec_rc=0
S0 H10B.h10find exec_rc=0
S0 H10B.h10exec exec_rc=0
S0 H10B.letras open_c_rc=0
S0 H10B.letras open_e_write_rc=32
S0 H10B.letras open_e_read_rc=0
S0 H10B.letras close_c_rc=0
S0 H10B.letras open_exe_rc=0
S0 H10B.letras_exe exec_rc=32
S0 H10B.letras close_exe_rc=0
S0 H10B.letras_exe_despues exec_rc=0
S0 H10B.fin ok=1
"""


class Contraste(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.oraculo = "".join((SALIDA / f).read_bytes().decode("latin-1") for f in ("DIR.TXT", "FIND.TXT", "EXEC.TXT"))

    def correr(self, manifiesto, reglas=""):
        m = self.tmp / "manifiesto.txt"
        r = self.tmp / "reglas.toml"
        m.write_bytes(manifiesto.encode("latin-1"))
        r.write_text(reglas, encoding="utf-8")
        return subprocess.run([sys.executable, "-I", str(RAIZ / "scripts" / "h10b_contrastar.py"), str(m),
                               "--reglas", str(r)], capture_output=True, text=True, check=False)

    def test_oraculo_contra_si_mismo(self):
        p = self.correr(self.oraculo + PROPIAS)
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertIn("casos: contrastado 129, contrastado con diferencias 0, no contrastado 0", p.stdout)

    def test_lineas_del_hijo(self):
        cambiado = self.oraculo.replace('S0 H10KID.f.ex_relativo dir_c="H10R1\\x5CF"', 'S0 H10KID.f.ex_relativo dir_c="H10R1"')
        self.assertNotEqual(cambiado, self.oraculo)
        p = self.correr(cambiado + PROPIAS)
        self.assertEqual(p.returncode, 1)
        self.assertIn('FALLA  H10EXEC.H10KID.f.ex_relativo dir_c: ArcaOS "H10R1\\x5CF", os2sel4 "H10R1"', p.stdout)

    def test_diferencia_sin_regla_y_con_regla(self):
        cambiado = self.oraculo.replace("S0 H10FIND.c.cero first_rc=87", "S0 H10FIND.c.cero first_rc=88")
        self.assertNotEqual(cambiado, self.oraculo)
        p = self.correr(cambiado + PROPIAS)
        self.assertEqual(p.returncode, 1)
        self.assertIn("FALLA  H10FIND.c.cero first_rc: ArcaOS 87, os2sel4 88: sin clasificar", p.stdout)
        regla = '[[diferencia]]\nsonda = "H10FIND"\ncaso = "c.cero"\ncampo = "first_rc"\nclase = "pendiente"\nmotivo = "x"\n'
        p = self.correr(cambiado + PROPIAS, regla)
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertIn("caso   H10FIND.c.cero: contrastado con diferencias", p.stdout)

    def test_provisional_precondicion_y_falta(self):
        cambiado = self.oraculo.replace("S0 H10FIND.c.cero first_rc=87", "S0 H10FIND.c.cero first_rc=88")
        for clase in ("provisional", "precondicion"):
            regla = f'[[diferencia]]\ncaso = ["c.nada", "c.cero"]\ncampo = "first_rc"\nclase = "{clase}"\nmotivo = "x"\n'
            p = self.correr(cambiado + PROPIAS, regla)
            self.assertEqual(p.returncode, 0, p.stdout)
            self.assertIn("caso   H10FIND.c.cero: no contrastado", p.stdout)
        sin_linea = "".join(l + "\n" for l in self.oraculo.splitlines() if not l.startswith("S0 H10FIND.c.cero first_rc="))
        regla = '[[diferencia]]\ncaso = "c.cero"\ncampo = "first_rc"\nclase = "basura"\nmotivo = "x"\n'
        p = self.correr(sin_linea + PROPIAS, regla)
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertIn("caso   H10FIND.c.cero: no contrastado", p.stdout)

    def test_regla_sin_uso(self):
        regla = '[[diferencia]]\ncaso = "c.nada"\ncampo = "first_rc"\nclase = "basura"\nmotivo = "x"\n'
        p = self.correr(self.oraculo + PROPIAS, regla)
        self.assertEqual(p.returncode, 1)
        self.assertIn("FALLA  regla 1 (*.c.nada first_rc) no se aplica", p.stdout)

    def test_letras(self):
        p = self.correr(self.oraculo + PROPIAS.replace("open_e_write_rc=32", "open_e_write_rc=0"))
        self.assertEqual(p.returncode, 1)
        self.assertIn("FALLA  H10B.letras open_e_write_rc: ['0'], se espera 32", p.stdout)
        p = self.correr(self.oraculo + PROPIAS.replace("S0 H10B.fin ok=1\n", ""))
        self.assertEqual(p.returncode, 1)
        self.assertIn("FALLA  H10B.fin ok: sin línea, se espera 1", p.stdout)


if __name__ == "__main__":
    unittest.main()
