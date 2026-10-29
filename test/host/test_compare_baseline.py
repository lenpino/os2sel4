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


class R5bS10(unittest.TestCase):
    """S10, R5b: «S5 pool» if the Untyped advances, and the epoch lines of case 10."""

    POOL = "S5 pool untyped=0/12 bytes=268435456 usados=69632 -> untyped=1 bytes=134217728 usados=79241216\n"
    EPOCAS = ("S10P épocas pid=3 iteraciones=200 escrituras=91 rechazadas=7 retenidos=1 recuperados=200 ventanas=100\n"
              "memoria: prueba de épocas pid=3 recuperados=200 entregados=199 retenciones=150\n")

    def comparar(self, base, nueva, nombre):
        return Com1.comparar(self, "S1 OK B\n" + base, "S1 OK B\n" + nueva, nombre)

    def test_pool_avanza(self):
        nueva = self.POOL.replace("0/12", "0/11").replace("usados=69632", "usados=73728")
        self.assertEqual(self.comparar(self.POOL, nueva, "A-s5.com2.log")[0], 0)

    def test_pool_sin_avance(self):
        for viejo, nuevo in (("-> untyped=1", "-> untyped=0"), ("0/12", "0/1"), ("bytes=268435456", "bytes=x")):
            with self.subTest(nuevo):
                self.assertEqual(self.comparar(self.POOL, self.POOL.replace(viejo, nuevo), "A-s5.com2.log")[0], 1)

    def test_epocas_formato(self):
        nueva = (self.EPOCAS.replace("escrituras=91", "escrituras=12").replace("recuperados=200\n", "recuperados=198\n", 1)
                 .replace("entregados=199", "entregados=3")
                 + "monitor: falla tardía dll=0x1 ordinal=0xe0\n")
        self.assertEqual(self.comparar(self.EPOCAS, nueva, "B-s10p.com2.log")[0], 0)

    def test_epocas_exactas(self):
        for viejo, nuevo in (("pid=3 iteraciones", "pid=4 iteraciones"), ("iteraciones=200", "iteraciones=100"),
                             ("escrituras=91", "escrituras=0"), ("retenidos=1", "retenidos=0"),
                             ("ventanas=100", "ventanas=49"),
                             ("de épocas pid=3", "de épocas pid=5")):
            with self.subTest(nuevo):
                self.assertEqual(self.comparar(self.EPOCAS, self.EPOCAS.replace(viejo, nuevo), "B-s10p.com2.log")[0], 1)


class TrampolinS10(unittest.TestCase):
    """S10, R6b: p0 of ENTRADA and DLLENT compared as «p0 − offset of DOS_TRAMPOLINE»."""

    LINEAS = "S0 ENTRADA.pila p0=0x{:08X}\nS0 DLLENT.DLLENTB p0=0x{:08X}\n"

    @staticmethod
    def lxdump(off):
        return f"objeto 1 base=1C000000 tamano=00000300 flags=00002005 paginas=1+1\nentrada 65522 obj=1 off={off:08X} flags=01\n"

    def comparar(self, base, nueva, lx_base, lx_nueva):
        with tempfile.TemporaryDirectory() as tmp:
            for d, texto, lx in (("base", base, lx_base), ("nueva", nueva, lx_nueva)):
                Path(tmp, d).mkdir()
                Path(tmp, d, "B-s6b.com1.log").write_text(texto)
                if lx is not None:
                    Path(tmp, d, "DOSCALLS.lxdump.txt").write_text(lx)
            r = subprocess.run([sys.executable, str(COMPARE), str(Path(tmp, "base")), str(Path(tmp, "nueva"))],
                               capture_output=True, text=True)
        return r.returncode, r.stdout

    def test_desplazamiento_del_trampolin(self):
        base = self.LINEAS.format(0x1FFE019D, 0x1FFE0116)
        nueva = self.LINEAS.format(0x1FFE01A9, 0x1FFE0122)
        self.assertEqual(self.comparar(base, nueva, self.lxdump(0xAC), self.lxdump(0xB8))[0], 0)

    def test_distancia_distinta(self):
        # Negative control: the trampoline moves +0xC but p0 moves +0x10.
        base = self.LINEAS.format(0x1FFE019D, 0x1FFE0116)
        nueva = self.LINEAS.format(0x1FFE01AD, 0x1FFE0122)
        self.assertEqual(self.comparar(base, nueva, self.lxdump(0xAC), self.lxdump(0xB8))[0], 1)
        # And the raw addresses without the trampoline moving also differ.
        self.assertEqual(self.comparar(base, nueva, self.lxdump(0xAC), self.lxdump(0xAC))[0], 1)

    def test_sin_lxdump_falla(self):
        base = self.LINEAS.format(0x1FFE019D, 0x1FFE0116)
        for lx_base, lx_nueva in ((None, self.lxdump(0xAC)), (self.lxdump(0xAC), None),
                                  (self.lxdump(0xAC), "entrada 1 obj=1 off=00000000 flags=01\n")):
            with self.subTest(lx_base=lx_base is None, lx_nueva=lx_nueva):
                codigo, salida = self.comparar(base, base, lx_base, lx_nueva)
                self.assertEqual(codigo, 1)
                self.assertIn("sin DOS_TRAMPOLINE", salida)
