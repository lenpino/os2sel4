"""Host tests of the S0 rules that scripts/compare-baseline.py applies to COM1
(Spec ST): minimo and desvio as in s0-compare.py, and only the «excluir
variable» exclusions; everything else is compared exactly. Since Spec S10
(R1), also its S10 mask: q17 and q19 of SYSINFO in their format, and the
table counters of «os2: estadisticas» in COM2."""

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
S0 TIEMPO.sleep10 antes=1116
S0 TIEMPO.sleep10 despues=1147
S0 TIEMPO.sleep10 dif=31
S0 TIEMPO.paso p01=31
S0 TIEMPO.paso suma=9920
S0 TIEMPO.paso media_c=3100
S0 TIEMPO.paso mediana=31
S0 TIEMPO.intervalo valor=310
"""

SYSINFQ = """\
S0 SYSINFO.cabecera ver_major=20 ver_minor=45 ver_rev=0 apiret=0 cpu="GenuineIntel"
S0 SYSINFO.todo q14=789
S0 SYSINFO.todo q17=393342976
S0 SYSINFO.todo q18=4096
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
        nueva = (TIEMPO.replace("antes=1116", "antes=1178").replace("despues=1147", "despues=1240")
                 .replace("p01=31", "p01=62").replace("dif=31", "dif=62"))
        self.assertEqual(self.comparar(TIEMPO, nueva)[0], 0)

    def test_suma_y_media_exactas(self):
        # Spec S10, R0: the sum and the mean of the steps are plain «excluir».
        for viejo, nuevo in (("suma=9920", "suma=9951"), ("media_c=3100", "media_c=3109")):
            rc, out = self.comparar(TIEMPO, TIEMPO.replace(viejo, nuevo))
            self.assertEqual(rc, 1)
            self.assertIn("+S0 TIEMPO.paso " + nuevo, out)

    def test_minimo_roto(self):
        rc, out = self.comparar(TIEMPO, TIEMPO.replace("dif=31", "dif=9"))
        self.assertEqual(rc, 1)
        self.assertIn("+S0 TIEMPO.sleep10 dif=9", out)

    def test_mediana_exacta(self):
        # ST amendment E1 (D-215): the median is compared, without desvio.
        rc, out = self.comparar(TIEMPO, TIEMPO.replace("mediana=31", "mediana=32"))
        self.assertEqual(rc, 1)
        self.assertIn("+S0 TIEMPO.paso mediana=32", out)

    def test_campo_no_variable(self):
        rc, out = self.comparar(TIEMPO, TIEMPO.replace("valor=310", "valor=311"))
        self.assertEqual(rc, 1)

    def test_sysinfq_solo_q14(self):
        # Variant Q31 of SYSINFO in s9p: 14 is variable; 17 and 19 only in their
        # format (S10 mask); 18 exactly.
        nueva = SYSINFQ.replace("q14=789", "q14=784").replace("q14 valor=825", "q14 valor=820")
        self.assertEqual(self.comparar(SYSINFQ, nueva, "B-s9p.com1.log")[0], 0)
        self.assertEqual(self.comparar(SYSINFQ, SYSINFQ.replace("q17=393342976", "q17=1"), "B-s9p.com1.log")[0], 0)
        rc, out = self.comparar(SYSINFQ, SYSINFQ.replace("q17=393342976", "q17=x"), "B-s9p.com1.log")
        self.assertEqual(rc, 1)
        rc, out = self.comparar(SYSINFQ, SYSINFQ.replace("q18=4096", "q18=4095"), "B-s9p.com1.log")
        self.assertEqual(rc, 1)
        self.assertIn("+S0 SYSINFO.todo q18=4095", out)

    def test_otras_lineas_exactas(self):
        rc, _ = self.comparar("Hola desde OS/2 sobre seL4\n", "Hola desde OS/2 sobre seL5\n")
        self.assertEqual(rc, 1)


if __name__ == "__main__":
    unittest.main()


def estadisticas(libres, usados, espacios, tablas=None):
    campo = f" tablas={tablas}" if tablas else ""
    return (f"S1 OK B\nos2: estadisticas vmctl={libres},{usados},{espacios}{campo} objetos=0,0 consola=0 "
            f"tareas=100,0 piso=0x1\n")


class TablasS10(unittest.TestCase):
    """S10 mask of «os2: estadisticas» (D-83, D-212)."""

    def comparar(self, base, nueva):
        return Com1.comparar(self, base, nueva, "B-s6b.com2.log")

    T = "0/1/1,0/2/2,0/3/3,3/3/6,10/4/14"

    def test_base_sin_tablas(self):
        # Only the new run has tablas=: compared in its format, free frames exactly.
        self.assertEqual(self.comparar(estadisticas(96229, 0, 0), estadisticas(96229, 0, 0, self.T))[0], 0)
        self.assertEqual(self.comparar(estadisticas(96229, 0, 0), estadisticas(96228, 0, 0, self.T))[0], 1)
        self.assertEqual(self.comparar(estadisticas(96229, 0, 0), estadisticas(96229, 0, 0, "0/1/2,x"))[0], 1)

    def test_retenidas_explican_libres(self):
        # One more retained table: one free frame less, the same sum.
        nueva = estadisticas(96228, 0, 0, "0/1/1,0/2/2,0/4/4,3/3/6,10/4/14")
        self.assertEqual(self.comparar(estadisticas(96229, 0, 0, self.T), nueva)[0], 0)

    def test_disminucion_sin_explicar(self):
        nueva = estadisticas(96227, 0, 0, "0/1/1,0/2/2,0/4/4,3/3/6,10/4/14")
        self.assertEqual(self.comparar(estadisticas(96229, 0, 0, self.T), nueva)[0], 1)

    def test_activas_y_usados_exactos(self):
        base = estadisticas(94000, 10, 1, "1/0/1,2/0/2,3/0/3,3/3/6,10/4/14")
        self.assertEqual(self.comparar(base, estadisticas(93999, 10, 1, "1/0/1,2/0/2,4/0/4,3/3/6,10/4/14"))[0], 1)
        self.assertEqual(self.comparar(base, estadisticas(94000, 11, 1, "1/0/1,2/0/2,3/0/3,3/3/6,10/4/14"))[0], 1)

    def test_mal_formado(self):
        nueva = estadisticas(96229, 0, 0, "0/1/2,0/2/2,0/3/3,3/3/6,10/4/14")
        self.assertEqual(self.comparar(estadisticas(96229, 0, 0, self.T), nueva)[0], 1)


class PresupuestosS10(unittest.TestCase):
    """S10, R4 (D-211): the budgets line of memory, dropped only if consistent."""

    BUENA = ("memoria: presupuestos pool=130570 objetos=96255 capacidad=96255 minimo=93 critica=11550,23101 "
             "cuota=24063 resto=84705,169409")

    def comparar(self, nueva):
        return Com1.comparar(self, "S1 OK B\nS3 servidor memory listo\n", f"S1 OK B\n{nueva}\nS3 servidor memory listo\n",
                             "B-s4.com2.log")

    def test_coherente(self):
        self.assertEqual(self.comparar(self.BUENA)[0], 0)
        # The pool limits: capacity = pool.
        self.assertEqual(self.comparar(self.BUENA.replace("pool=130570", "pool=90000")
                                       .replace("capacidad=96255", "capacidad=90000")
                                       .replace("resto=84705", "resto=78450"))[0], 0)

    def test_incoherente(self):
        for viejo, nuevo in (("capacidad=96255", "capacidad=96254"), ("resto=84705,", "resto=84704,"),
                             ("critica=11550,", "critica=92,"), ("cuota=24063", "cuota=0"),
                             (",169409", ",169408"), (" minimo=93", "")):
            with self.subTest(nuevo):
                self.assertEqual(self.comparar(self.BUENA.replace(viejo, nuevo))[0], 1)


class MedidasS10(unittest.TestCase):
    """S10, R3 (rule added in R4): «S10P medida» compared in format and number."""

    def lineas(self, *ns):
        nombres = ("base", "vmcall", "cpuid", "memoria", "base")
        n = (0, 100000, 100000, 10000, 0)
        return "S1 OK B\n" + "".join(f"S10P medida {a} n={b} ns={c}\n" for a, b, c in zip(nombres, n, ns))

    def comparar(self, base, nueva):
        return Com1.comparar(self, base, nueva, "B-s10p.com2.log")

    def test_duraciones(self):
        base = self.lineas(1996803, 3747999096, 4283142280, 39936058, 1996803)
        self.assertEqual(self.comparar(base, self.lineas(31245, 3759296612, 4193215423, 39992517, 31244))[0], 0)

    def test_cantidad_y_formato(self):
        base = self.lineas(1, 2, 3, 4, 5)
        self.assertEqual(self.comparar(base, self.lineas(1, 2, 3, 4))[0], 1)            # four lines
        self.assertEqual(self.comparar(base, self.lineas(1, 2, 3, 4, "x"))[0], 1)       # malformed
        self.assertEqual(self.comparar(base, base.replace("n=10000", "n=1000"))[0], 1)  # another n
