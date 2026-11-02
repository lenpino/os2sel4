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



class Desvio(unittest.TestCase):
    """«desvio <pattern> <value> # D-nnn» (Spec S9, R7): documented deviations of os2sel4."""

    REGLAS = """\
excluir todo.q2[78]
[Q31]
desvio q29.valor 16   # D-179
desvio rango_1_32.apiret 87   # D-179
"""
    REFERENCIA = """\
# reference from ArcaOS
S0 DESV.q28 valor=123
S0 DESV.q29 valor=1025
S0 DESV.q30 valor=1536
S0 DESV.rango_1_32 apiret=0
"""
    SALIDA = """\
S0 DESV.cabecera ver_major=20 ver_minor=45 ver_rev=0 apiret=0 cpu="GenuineIntel"
S0 DESV.q28 valor=123
S0 DESV.q29 valor=16
S0 DESV.q30 valor=1536
S0 DESV.rango_1_32 apiret=87
"""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        (self.dir / "reglas" / "desv").mkdir(parents=True)
        self.reglas(self.REGLAS)

    def tearDown(self):
        self.tmp.cleanup()

    def reglas(self, texto):
        (self.dir / "reglas" / "desv" / "reglas.txt").write_text(texto, encoding="utf-8")

    def comparar(self, salida, referencia=None, nombre="DESV-Q31.txt"):
        ref = self.dir / nombre
        ref.write_text(referencia or self.REFERENCIA, encoding="utf-8")
        out = self.dir / "com1.log"
        out.write_text(salida, encoding="utf-8")
        r = subprocess.run([sys.executable, str(COMPARE), "--reglas", str(self.dir / "reglas"), str(ref), str(out)],
                           capture_output=True, text=True)
        return r.returncode, r.stdout, r.stderr

    def test_valor_documentado(self):
        rc, out, err = self.comparar(self.SALIDA)
        self.assertEqual(rc, 0, out + err)

    def test_valor_distinto_del_documentado(self):
        rc, out, _ = self.comparar(self.SALIDA.replace("q29 valor=16", "q29 valor=4"))
        self.assertEqual(rc, 1)
        self.assertIn("q29 valor=4 (desvio D-179: se esperaba 16)", out)

    def test_el_resto_se_sigue_comparando(self):
        rc, out, _ = self.comparar(self.SALIDA.replace("q30 valor=1536", "q30 valor=512"))
        self.assertEqual(rc, 1)
        self.assertIn("+S0 DESV.q30 valor=512", out)

    def test_campo_ausente(self):
        rc, _, err = self.comparar(self.SALIDA.replace("S0 DESV.rango_1_32 apiret=87\n", ""))
        self.assertEqual(rc, 2)
        self.assertIn("el campo del desvío «rango_1_32.apiret» (D-179) no aparece en la salida", err)

    def test_sin_decision(self):
        self.reglas(self.REGLAS.replace("16   # D-179", "16"))
        rc, _, err = self.comparar(self.SALIDA)
        self.assertEqual(rc, 2)
        self.assertIn("desvío sin decisión", err)

    def test_solo_en_su_variante(self):
        # Without the variant Q31 the deviations do not apply: 16 differs from ArcaOS.
        rc, out, _ = self.comparar(self.SALIDA, nombre="DESV.txt")
        self.assertEqual(rc, 1)
        self.assertIn("+S0 DESV.q29 valor=16", out)

    def test_seccion_base(self):
        # Spec S10, R10: «[BASE]» applies only to the output without a variant,
        # so a variant without the field does not fail for a missing deviation.
        self.reglas("[BASE]\ndesvio q29.valor 16   # D-179\n[*]\n")
        rc, out, err = self.comparar(self.SALIDA.replace("rango_1_32 apiret=87", "rango_1_32 apiret=0"),
                                     nombre="DESV.txt")
        self.assertEqual(rc, 0, out + err)
        sin_campo = self.SALIDA.replace("S0 DESV.q29 valor=16\n", "").replace("rango_1_32 apiret=87",
                                                                           "rango_1_32 apiret=0")
        sin_ref = self.REFERENCIA.replace("S0 DESV.q29 valor=1025\n", "")
        rc, out, err = self.comparar(sin_campo, sin_ref)
        self.assertEqual(rc, 0, out + err)
        # Without [BASE] the same rule makes the variant fail.
        self.reglas("desvio q29.valor 16   # D-179\n")
        rc, _, err = self.comparar(sin_campo, sin_ref)
        self.assertEqual(rc, 2)
        self.assertIn("no aparece en la salida", err)

    def test_normalizar_ignora_los_desvios(self):
        # References are made by normalizing ArcaOS outputs: the deviation does not apply.
        out = self.dir / "arcaos.txt"
        out.write_text(self.SALIDA.replace("q29 valor=16", "q29 valor=1025"), encoding="utf-8")
        r = subprocess.run([sys.executable, str(COMPARE), "--reglas", str(self.dir / "reglas"), "--normalizar",
                            "--variante", "Q31", str(out)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("S0 DESV.q29 valor=1025", r.stdout)


class Minimo(Desvio):
    """«minimo <pattern> # D-nnn» (Spec ST, R5): a lower bound, the «pedido» of the same case."""

    test_seccion_base = None   # the section [BASE] is tested once, in Desvio

    REGLAS = """\
excluir sleep*.antes
minimo sleep*.dif   # D-190
desvio paso.menor 1   # D-191
"""
    REFERENCIA = """\
S0 MIN.sleep10 pedido=10
S0 MIN.sleep10 dif=31
S0 MIN.sleep100 pedido=100
S0 MIN.sleep100 dif=125
S0 MIN.paso menor=31
S0 MIN.intervalo valor=310
"""
    SALIDA = """\
S0 MIN.cabecera ver_major=20 ver_minor=45 ver_rev=0 apiret=0 cpu="GenuineIntel"
S0 MIN.sleep10 pedido=10
S0 MIN.sleep10 antes=5
S0 MIN.sleep10 dif=10
S0 MIN.sleep100 pedido=100
S0 MIN.sleep100 antes=15
S0 MIN.sleep100 dif=107
S0 MIN.paso menor=1
S0 MIN.intervalo valor=310
"""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        (self.dir / "reglas" / "min").mkdir(parents=True)
        self.reglas(self.REGLAS)

    def reglas(self, texto):
        (self.dir / "reglas" / "min" / "reglas.txt").write_text(texto, encoding="utf-8")

    def comparar(self, salida, referencia=None, nombre="MIN.txt"):
        return super().comparar(salida, referencia, nombre)

    def test_valor_documentado(self):
        # Equal to the request and above it (no upper bound), whatever ArcaOS gave.
        rc, out, err = self.comparar(self.SALIDA)
        self.assertEqual(rc, 0, out + err)

    def test_valor_distinto_del_documentado(self):
        rc, out, _ = self.comparar(self.SALIDA.replace("sleep100 dif=107", "sleep100 dif=99"))
        self.assertEqual(rc, 1)
        self.assertIn("sleep100 dif=99 (minimo D-190: se esperaba >= 100)", out)

    def test_el_resto_se_sigue_comparando(self):
        rc, out, _ = self.comparar(self.SALIDA.replace("intervalo valor=310", "intervalo valor=1"))
        self.assertEqual(rc, 1)
        self.assertIn("+S0 MIN.intervalo valor=1", out)

    def test_campo_ausente(self):
        rc, _, err = self.comparar(self.SALIDA.replace("S0 MIN.sleep10 dif=10\nS0 MIN.sleep100 pedido=100\n"
                                                       "S0 MIN.sleep100 antes=15\nS0 MIN.sleep100 dif=107\n", ""))
        self.assertEqual(rc, 2)
        self.assertIn("el campo del mínimo «sleep*.dif» (D-190) no aparece en la salida", err)

    def test_sin_pedido(self):
        rc, _, err = self.comparar(self.SALIDA.replace("S0 MIN.sleep10 pedido=10\n", ""))
        self.assertEqual(rc, 2)
        self.assertIn("el mínimo «sleep*.dif» (D-190) no tiene «pedido» en el caso sleep10", err)

    def test_sin_decision(self):
        self.reglas(self.REGLAS.replace("sleep*.dif   # D-190", "sleep*.dif"))
        rc, _, err = self.comparar(self.SALIDA)
        self.assertEqual(rc, 2)
        self.assertIn("mínimo sin decisión", err)

    def test_solo_en_su_variante(self):
        self.reglas("[Q31]\n" + self.REGLAS)
        rc, out, _ = self.comparar(self.SALIDA)
        self.assertEqual(rc, 1)
        self.assertIn("+S0 MIN.sleep10 dif=10", out)

    def test_desvio_con_alternativas(self):
        # Spec ST: «desvio <pattern> <a>|<b> # D-nnn» admits any of the values.
        self.reglas(self.REGLAS.replace("desvio paso.menor 1 ", "desvio paso.menor 1|2 "))
        rc, out, err = self.comparar(self.SALIDA.replace("paso menor=1", "paso menor=2"))
        self.assertEqual(rc, 0, out + err)
        rc, out, _ = self.comparar(self.SALIDA.replace("paso menor=1", "paso menor=3"))
        self.assertEqual(rc, 1)
        self.assertIn("paso menor=3 (desvio D-191: se esperaba 1|2)", out)

    def test_normalizar_ignora_los_desvios(self):
        out = self.dir / "arcaos.txt"
        out.write_text(self.SALIDA.replace("sleep10 dif=10", "sleep10 dif=3"), encoding="utf-8")
        r = subprocess.run([sys.executable, str(COMPARE), "--reglas", str(self.dir / "reglas"), "--normalizar",
                            str(out)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("S0 MIN.sleep10 dif=3", r.stdout)


if __name__ == "__main__":
    unittest.main()
