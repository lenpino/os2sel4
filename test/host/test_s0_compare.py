"""Tests of R4 of Spec S0: normalization and exclusions of
scripts/s0-compare.py, and the comparison of an output with a reference."""

import subprocess
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
COMPARE = RAIZ / "scripts" / "s0-compare.py"

REGLAS = """\
# test rules
direccion *.esp
direccion pila.*
excluir tib.ordinal
excluir t.q1[4-6]
[OUT]
excluir h1.*
[ERR]
excluir h2.*
"""

SALIDA = """\
S7 consola\r
S0 PRUEBA.cabecera ver_major=20 ver_minor=45 ver_rev=0 apiret=0 cpu="GenuineIntel"\r
S0 PRUEBA.ctx pila="0x00030000 0x00038000"\r
S0 PRUEBA.ctx hmod="DLLX 0x00001234"\r
S0 PRUEBA.ctx modulo="DLLX 0x1C000000 0x1C010000"\r
S0 PRUEBA.reg esp=0x00037FEC\r
S0 PRUEBA.reg efl=0x00000202\r
S0 PRUEBA.pila p0=0x1C000100\r
S0 PRUEBA.pila p4=0x00001234\r
S0 PRUEBA.pila p8=0x00000000\r
S0 PRUEBA.pila p12=0x00050000\r
S0 PRUEBA.pila p16=0x00038000\r
S0 PRUEBA.tib ordinal=0x00000007\r
S0 PRUEBA.t q14=123\r
S0 PRUEBA.t q17=8\r
S0 PRUEBA.h1 tipo=0x00000000\r
S0 PRUEBA.h2 tipo=0x00000001\r
os2: fin pid=1 motivo=exit codigo=0\r
S0 PRUEBA.fin errorlevel=0\r
"""

NORMAL = [
    "S0 PRUEBA.reg esp=en_pila",
    "S0 PRUEBA.reg efl=0x00000202",
    "S0 PRUEBA.pila p0=en_modulo(DLLX)",
    "S0 PRUEBA.pila p4==hmod(DLLX)",
    "S0 PRUEBA.pila p8=cero",
    "S0 PRUEBA.pila p12=otra",
    "S0 PRUEBA.pila p16=en_pila",
    "S0 PRUEBA.t q17=8",
]


class S0Compare(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        (self.dir / "reglas" / "prueba").mkdir(parents=True)
        (self.dir / "reglas" / "prueba" / "reglas.txt").write_text(REGLAS, encoding="utf-8")

    def tearDown(self):
        self.tmp.cleanup()

    def correr(self, *args):
        r = subprocess.run([sys.executable, str(COMPARE), "--reglas", str(self.dir / "reglas"), *map(str, args)],
                           capture_output=True, text=True)
        return r.returncode, r.stdout, r.stderr

    def archivo(self, nombre, texto):
        ruta = self.dir / nombre
        ruta.write_text(texto, encoding="utf-8")
        return ruta

    def test_normalizacion_y_exclusiones(self):
        rc, out, err = self.correr("--normalizar", self.archivo("s.txt", SALIDA))
        self.assertEqual(rc, 0, err)
        lineas = out.splitlines()
        # Without a variant, the [OUT] and [ERR] rules do not apply.
        self.assertEqual(lineas, NORMAL + ["S0 PRUEBA.h1 tipo=0x00000000", "S0 PRUEBA.h2 tipo=0x00000001"])

    def test_variantes(self):
        s = self.archivo("s.txt", SALIDA)
        rc, out, _ = self.correr("--normalizar", "--variante", "OUT", s)
        self.assertEqual(rc, 0)
        self.assertEqual(out.splitlines()[-1], "S0 PRUEBA.h2 tipo=0x00000001")
        self.assertNotIn("h1", out)
        rc, out, _ = self.correr("--normalizar", "--variante", "ERR", s)
        self.assertEqual(out.splitlines()[-1], "S0 PRUEBA.h1 tipo=0x00000000")
        self.assertNotIn("h2", out)

    def test_iguales(self):
        ref = self.archivo("PRUEBA-OUT.txt", "# referencia\n" + "\n".join(NORMAL + ["S0 PRUEBA.h2 tipo=0x00000001"]) + "\n")
        # Another stack and other addresses: the classes do not change.
        otra = (SALIDA.replace("0x00030000 0x00038000", "0x00100000 0x00110000")
                .replace("esp=0x00037FEC", "esp=0x0010FFEC").replace("p16=0x00038000", "p16=0x00110000")
                .replace("p12=0x00050000", "p12=0x00090000").replace("ordinal=0x00000007", "ordinal=0x00000002")
                .replace("q14=123", "q14=99999"))
        rc, out, err = self.correr(ref, self.archivo("com1.log", otra))
        self.assertEqual(rc, 0, out + err)

    def test_distintos(self):
        ref = self.archivo("PRUEBA-OUT.txt", "\n".join(NORMAL + ["S0 PRUEBA.h2 tipo=0x00000001"]) + "\n")
        rc, out, _ = self.correr(ref, self.archivo("com1.log", SALIDA.replace("efl=0x00000202", "efl=0x00000246")))
        self.assertEqual(rc, 1)
        self.assertIn("-S0 PRUEBA.reg efl=0x00000202", out)
        self.assertIn("+S0 PRUEBA.reg efl=0x00000246", out)
        # A value that leaves the stack changes the class.
        rc, out, _ = self.correr(ref, self.archivo("com1.log", SALIDA.replace("esp=0x00037FEC", "esp=0x00040000")))
        self.assertEqual(rc, 1)
        self.assertIn("+S0 PRUEBA.reg esp=otra", out)

    def test_exclusion_en_referencia(self):
        """A rule added after the collection also drops the reference line."""
        ref = self.archivo("PRUEBA-OUT.txt", "\n".join(NORMAL + ["S0 PRUEBA.tib ordinal=0x00000001",
                                                                 "S0 PRUEBA.h2 tipo=0x00000001"]) + "\n")
        rc, out, err = self.correr(ref, self.archivo("com1.log", SALIDA))
        self.assertEqual(rc, 0, out + err)

    def test_ocurrencia(self):
        """Two runs of the probe in one log: --ocurrencia picks one."""
        ref = self.archivo("PRUEBA-OUT.txt", "\n".join(NORMAL + ["S0 PRUEBA.h2 tipo=0x00000001"]) + "\n")
        otra = SALIDA.replace("efl=0x00000202", "efl=0x00000246")
        log = self.archivo("com1.log", SALIDA + otra)
        rc, _, err = self.correr(ref, log)
        self.assertEqual(rc, 2)
        self.assertIn("use --ocurrencia", err)
        rc, out, err = self.correr("--ocurrencia", "1", ref, log)
        self.assertEqual(rc, 0, out + err)
        rc, out, _ = self.correr("--ocurrencia", "2", ref, log)
        self.assertEqual(rc, 1)
        self.assertIn("+S0 PRUEBA.reg efl=0x00000246", out)
        rc, _, err = self.correr("--ocurrencia", "3", ref, log)
        self.assertEqual(rc, 2)

    def test_orden(self):
        ref = self.archivo("PRUEBA.txt", "S0 PRUEBA.o i0=\"A\"\nS0 PRUEBA.o i1=\"B\"\n")
        rc, _, _ = self.correr(ref, self.archivo("s.txt", "S0 PRUEBA.o i1=\"B\"\nS0 PRUEBA.o i0=\"A\"\n"))
        self.assertEqual(rc, 1)

    def test_errores(self):
        ref = self.archivo("PRUEBA.txt", "S0 PRUEBA.reg efl=0x00000202\n")
        rc, _, err = self.correr(ref, self.archivo("vacia.log", "S7 consola\n"))
        self.assertEqual(rc, 2)
        self.assertIn("no tiene líneas de PRUEBA", err)
        rc, _, err = self.correr(self.archivo("mal_nombre.txt", ""), self.archivo("s.txt", SALIDA))
        self.assertEqual(rc, 2)
        rc, _, err = self.correr("--normalizar", self.archivo("s.txt", "S0 OTRA.x y=1\n"))
        self.assertEqual(rc, 2)
        self.assertIn("no tiene", err)
        (self.dir / "reglas" / "prueba" / "reglas.txt").write_text("compara todo\n", encoding="utf-8")
        rc, _, err = self.correr("--normalizar", self.archivo("s.txt", SALIDA))
        self.assertEqual(rc, 2)
        self.assertIn("regla inválida", err)

    def test_reglas_reales(self):
        """The rules of test/s0 exclude what is variable by nature."""
        salida = "\n".join(["S0 SYSINFO.cabecera ver_major=20", "S0 SYSINFO.todo apiret=0"]
                           + [f"S0 SYSINFO.todo q{i:02d}={i}" for i in range(1, 27)]
                           + [f"S0 SYSINFO.q{i:02d} valor={i}" for i in range(1, 27)]) + "\n"
        r = subprocess.run([sys.executable, str(COMPARE), "--normalizar", str(self.archivo("s.txt", salida))],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        quedan = {int(l.split("=")[0][-2:]) for l in r.stdout.splitlines() if "todo q" in l}
        self.assertEqual(quedan, set(range(1, 27)) - {14, 15, 16, 17, 18, 19, 20, 21, 24, 25})
        salida = textwrap.dedent("""\
            S0 HTYPE.h0 tipo=0x00000001
            S0 HTYPE.h1 tipo=0x00000000
            S0 HTYPE.h2 tipo=0x00000001
            """)
        r = subprocess.run([sys.executable, str(COMPARE), "--normalizar", "--variante", "OUT",
                            str(self.archivo("h.txt", salida))], capture_output=True, text=True)
        self.assertEqual(r.stdout.split(), ["S0", "HTYPE.h0", "tipo=0x00000001", "S0", "HTYPE.h2", "tipo=0x00000001"])


if __name__ == "__main__":
    unittest.main()
