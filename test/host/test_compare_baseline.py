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

    def test_suma_y_media_variables_en_s6b(self):
        # Spec H6b, R1 (D-215, D-259): in B-s6b the sum and the mean of the
        # steps depend on the scheduling and are not compared.
        nueva = TIEMPO.replace("suma=9920", "suma=10354").replace("media_c=3100", "media_c=3235")
        rc, out = self.comparar(TIEMPO, nueva)
        self.assertEqual(rc, 0, out)

    def test_suma_mal_formada_en_s6b(self):
        rc, out = self.comparar(TIEMPO, TIEMPO.replace("suma=9920", "suma=x"))
        self.assertEqual(rc, 1)
        self.assertIn("+S0 TIEMPO.paso suma=x", out)

    def test_suma_y_media_exactas_fuera_de_s6b(self):
        # Only B-s6b runs TIEMPO; elsewhere the sum and the mean stay exact.
        for viejo, nuevo in (("suma=9920", "suma=9951"), ("media_c=3100", "media_c=3109")):
            rc, out = self.comparar(TIEMPO, TIEMPO.replace(viejo, nuevo), "B-s10.com1.log")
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

    SINKMED = """\
S0 SINKMED.m440 tam=440
S0 SINKMED.m440 lote=4096
S0 SINKMED.m440 muestras=51
S0 SINKMED.m440 mediana_c=123249
S0 SINKMED.m440 p95_c=128370
S0 SINKMED.m440 escrituras=208896
S0 SINKMED.m440 esperada=123
S0 SINKMED.m440 obtenida=123
"""

    def test_sinkmed_fuera_de_s0(self):
        # Spec S12, R1: the rules of test/s11/sinkmed/reglas.txt (a program
        # outside test/s0/): the clock fields are variables, the rest exact.
        nueva = (self.SINKMED.replace("lote=4096", "lote=2048").replace("mediana_c=123249", "mediana_c=193682")
                 .replace("p95_c=128370", "p95_c=218471").replace("escrituras=208896", "escrituras=104448"))
        rc, out = self.comparar(self.SINKMED, nueva, "B-s11.com1.log")
        self.assertEqual(rc, 0, out)
        self.assertIn("B-s11.com1.log: excluidas como variables: base 4, nueva 4", out)
        for viejo, nuevo in (("tam=440", "tam=441"), ("muestras=51", "muestras=50"), ("obtenida=123", "obtenida=124")):
            rc, out = self.comparar(self.SINKMED, self.SINKMED.replace(viejo, nuevo), "B-s11.com1.log")
            self.assertEqual(rc, 1)
            self.assertIn("+S0 SINKMED.m440 " + nuevo, out)



class OffsetDoscallsS10(unittest.TestCase):
    """S10, R7: «os2: fin … modulo=DOSCALLS offset=…» relative to the entry that contains the offset."""

    COM2 = "S1 OK untypeds=1\nos2: fin pid=11 motivo=excepcion tipo=1 numero=0xc0000005 eip=0x{:x} modulo=DOSCALLS offset=0x{:x}\n"
    BASE = 0x1FFE0000

    @staticmethod
    def lxdump(entradas, ultima=0x1B3):
        """An lxdump of DOSCALLS: object 1 and the entries [(ordinal, off)] plus a last one at ultima."""
        lineas = ["objeto 1 base=1C000000 tamano=00000300 flags=00002005 paginas=1+1",
                  "objeto 2 base=1C010000 tamano=00000100 flags=00002003 paginas=2+1"]
        lineas += [f"entrada {o} obj=1 off={off:08X} flags=01" for o, off in entradas + [(454, ultima)]]
        return "\n".join(lineas) + "\n"

    # The entries of baseline-S10-H (R6b) and of R7, with 237 inserted before 254.
    H = [(224, 0x00), (229, 0x0D), (234, 0x1A), (254, 0x27), (256, 0x34), (257, 0x41), (282, 0x4E),
         (291, 0x5B), (299, 0x68)]
    R7 = [(224, 0x00), (229, 0x0D), (234, 0x1A), (237, 0x27), (254, 0x34), (256, 0x41), (257, 0x4E),
          (282, 0x5B), (291, 0x68), (299, 0x75)]

    def linea(self, off):
        return self.COM2.format(self.BASE + off, off)

    def comparar(self, base, nueva, lx_base, lx_nueva):
        with tempfile.TemporaryDirectory() as tmp:
            for d, texto, lx in (("base", base, lx_base), ("nueva", nueva, lx_nueva)):
                Path(tmp, d).mkdir()
                Path(tmp, d, "B-s6b.com2.log").write_text(texto)
                if lx is not None:
                    Path(tmp, d, "DOSCALLS.lxdump.txt").write_text(lx)
            r = subprocess.run([sys.executable, str(COMPARE), str(Path(tmp, "base")), str(Path(tmp, "nueva"))],
                               capture_output=True, text=True)
        return r.returncode, r.stdout

    def test_eslabon_r7(self):
        # DOSCALLS / 282 / +0x9 in both runs: 0x57 - 0x4E and 0x64 - 0x5B.
        self.assertEqual(self.comparar(self.linea(0x57), self.linea(0x64), self.lxdump(self.H),
                                       self.lxdump(self.R7))[0], 0)

    def test_misma_entrada_otra_distancia(self):
        # Negative control 1: 282 in both, +0x9 against +0xA.
        self.assertEqual(self.comparar(self.linea(0x57), self.linea(0x65), self.lxdump(self.H),
                                       self.lxdump(self.R7))[0], 1)

    def test_otra_entrada_misma_distancia(self):
        # Negative control 2: +0x9 in both, 282 against 291.
        self.assertEqual(self.comparar(self.linea(0x57), self.linea(0x71), self.lxdump(self.H),
                                       self.lxdump(self.R7))[0], 1)

    def test_sin_lxdump(self):
        # Negative control 3: without the lxdump of a run the line is compared raw, with the reason.
        codigo, salida = self.comparar(self.linea(0x57), self.linea(0x64), self.lxdump(self.H), None)
        self.assertEqual(codigo, 1)
        self.assertIn("falta DOSCALLS.lxdump.txt", salida)
        self.assertIn("offset=0x64", salida)

    def test_despues_de_la_ultima_entrada(self):
        # Negative control 4: an offset after the start of the last entry of its object is not normalized.
        codigo, salida = self.comparar(self.linea(0x1C0), self.linea(0x1CD), self.lxdump(self.H),
                                       self.lxdump(self.R7, ultima=0x1C0))
        self.assertEqual(codigo, 1)
        self.assertIn("después del inicio de la última entrada", salida)

    def test_lxdump_desordenado(self):
        # The entries in another order: the entry is the greatest start <= offset, not the position.
        desordenado = [self.R7[i] for i in (7, 2, 9, 0, 5, 3, 8, 1, 6, 4)]
        self.assertEqual(self.comparar(self.linea(0x57), self.linea(0x64), self.lxdump(self.H),
                                       self.lxdump(desordenado))[0], 0)
        self.assertEqual(self.comparar(self.linea(0x57), self.linea(0x71), self.lxdump(self.H),
                                       self.lxdump(desordenado))[0], 1)

    def test_ordinales_compartidos(self):
        # Two ordinals at the same start are compared as a set.
        compartido = self.R7 + [(283, 0x5B)]
        self.assertEqual(self.comparar(self.linea(0x57), self.linea(0x64), self.lxdump(self.H + [(283, 0x4E)]),
                                       self.lxdump(compartido))[0], 0)
        self.assertEqual(self.comparar(self.linea(0x57), self.linea(0x64), self.lxdump(self.H),
                                       self.lxdump(compartido))[0], 1)

    def test_otro_objeto(self):
        # The offset in object 2 in one run and in object 1 in the other: compared raw, with the reason.
        lx2 = self.lxdump(self.H) + "entrada 900 obj=2 off=00000000 flags=01\nentrada 901 obj=2 off=00000080 flags=01\n"
        codigo, salida = self.comparar(self.COM2.format(self.BASE + 0x10009, 0x10009), self.linea(0x64), lx2,
                                       self.lxdump(self.R7))
        self.assertEqual(codigo, 1)
        self.assertIn("objeto 2 en la base y 1 en la nueva", salida)
        self.assertIn("offset=0x10009", salida)

    def test_otra_base_de_doscalls(self):
        # The base of the region (eip - offset) is compared exactly.
        otra = self.COM2.format(0x1FFD0000 + 0x64, 0x64)
        self.assertEqual(self.comparar(self.linea(0x57), otra, self.lxdump(self.H), self.lxdump(self.R7))[0], 1)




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


class S12(unittest.TestCase):
    """S12, R6: the segment lines of S12ARCH and the «S12N med» lines are dropped;
    the other lines of the phases are compared with their rules."""

    FASE = ("S0 S12ARCH.propios_cero_64k segmentos=1\n"
            "S0 S12ARCH.propios_cero_64k tag1_bytes=0x00010000\n"
            "S0 S12ARCH.propios_cero_64k_s0 tag=2\n"
            "S0 S12ARCH.propios_cero_64k_s0 off=0x00000000\n"
            "S0 S12ARCH.propios_cero_64k tam_final=0x00010000\n")

    def test_segmentos_se_descartan(self):
        nueva = (self.FASE.replace("segmentos=1", "segmentos=2").replace("tag1_bytes=0x00010000", "tag1_bytes=0x00008000")
                 .replace("tag=2", "tag=1") + "S0 S12ARCH.propios_cero_64k_s1 tag=2\n")
        self.assertEqual(Com1.comparar(self, self.FASE, nueva, "B-s12.com1.log")[0], 0)

    def test_tamano_final_exacto(self):
        rc, out = Com1.comparar(self, self.FASE, self.FASE.replace("tam_final=0x00010000", "tam_final=0x00014000"),
                                "B-s12.com1.log")
        self.assertEqual(rc, 1)
        self.assertIn("+S0 S12ARCH.propios_cero_64k tam_final=0x00014000", out)

    def test_medidas_de_s12n(self):
        base = "S1 OK B\nS12N med solo lote=8192 abrir_mediana_ns=10350\nS12N OK B\n"
        nueva = "S1 OK B\nS12N med solo lote=4096 abrir_mediana_ns=9925\nS12N OK B\n"
        self.assertEqual(Com1.comparar(self, base, nueva, "B-s12n.com2.log")[0], 0)
        rc, _ = Com1.comparar(self, base, nueva.replace("S12N OK B", "S12N FALLA x"), "B-s12n.com2.log")
        self.assertEqual(rc, 1)

    def test_esperas_tardias_de_time(self):
        # I-8: the lines of late waits of time are dropped; anything else still counts.
        base = "S1 OK B\nS3 servidor time listo\nST OK B\n"
        nueva = ("S1 OK B\nS3 servidor time listo\ntime: medida tarde clase=irq_tardia retraso_us=403000 "
                 "armado=irq cuenta=59659 cuenta_us=49999 desde_carga_us=453000 vencida_sin_irq_us=0 "
                 "edad_ms=34120 menores=0 menores_max_us=0\n"
                 "time: medida tarde limite lineas=4\nST OK B\n")
        self.assertEqual(Com1.comparar(self, base, nueva, "B-st.com2.log")[0], 0)
        rc, _ = Com1.comparar(self, base, nueva.replace("ST OK B", "ST FALLA x"), "B-st.com2.log")
        self.assertEqual(rc, 1)


class OtrosArchivos(unittest.TestCase):
    """I-2 and I-8: scripts/ci.sh also leaves <config>-<suite>.puente-tiempos.txt and
    B-<suite>.vmware.log in out/ci/serial; they are not compared, present or not."""

    def comparar(self, extra_base, extra_nueva):
        with tempfile.TemporaryDirectory() as tmp:
            for d, extra in (("base", extra_base), ("nueva", extra_nueva)):
                Path(tmp, d).mkdir()
                Path(tmp, d, "B-st.com2.log").write_text("S1 OK B\nST OK B\n")
                for nombre, texto in extra.items():
                    Path(tmp, d, nombre).write_text(texto)
            r = subprocess.run([sys.executable, str(COMPARE), str(Path(tmp, "base")), str(Path(tmp, "nueva"))],
                               capture_output=True, text=True)
        return r.returncode, r.stdout

    def test_distintos(self):
        rc, out = self.comparar({"B-st.vmware.log": "a\n", "A-h6s.puente-tiempos.txt": "a\n"},
                                {"B-st.vmware.log": "b\n", "A-h6s.puente-tiempos.txt": "b\n"})
        self.assertEqual(rc, 0)
        self.assertNotIn("vmware", out)
        self.assertNotIn("puente", out)

    def test_solo_en_una(self):
        self.assertEqual(self.comparar({"B-st.vmware.log": "a\n", "B-h6s.puente-tiempos.txt": "a\n"}, {})[0], 0)
        self.assertEqual(self.comparar({}, {"B-st.vmware.log": "a\n", "B-h6s.puente-tiempos.txt": "a\n"})[0], 0)


class EsperasH5(unittest.TestCase):
    """H5, R2 (D-259, 3): in COM1 of B-h5, only the values of «hito5: esperas» are variable."""

    COM1 = ("S7 consola\nhito5: esperas cero=1 invalido=3\n"
            "hito5: hilos=4 registros=4000 bytes=210361 dll=ok\nhito5.dll: terminacion\n")

    def comparar(self, nueva, nombre="B-h5.com1.log"):
        return Com1.comparar(self, self.COM1, nueva, nombre)

    def test_solo_cambian_los_valores(self):
        rc, out = self.comparar(self.COM1.replace("cero=1 invalido=3", "cero=2 invalido=2"))
        self.assertEqual(rc, 0, out)
        self.assertIn("excluidas como variables: base 1, nueva 1", out)

    def test_falta_la_linea(self):
        self.assertEqual(self.comparar(self.COM1.replace("hito5: esperas cero=1 invalido=3\n", ""))[0], 1)

    def test_campo_renombrado(self):
        for nueva in ("hito5: esperas ceros=1 invalido=3", "hito5: esperas cero=1 invalidos=3",
                      "hito5: espera cero=1 invalido=3", "hito5: esperas cero=x invalido=3"):
            with self.subTest(nueva):
                self.assertEqual(self.comparar(self.COM1.replace("hito5: esperas cero=1 invalido=3", nueva))[0], 1)

    def test_otra_linea_cambia(self):
        for vieja, nueva in (("registros=4000", "registros=3999"), ("S7 consola", "S7 otra"),
                             ("hito5.dll: terminacion", "hito5.dll: otra")):
            with self.subTest(nueva):
                self.assertEqual(self.comparar(self.COM1.replace(vieja, nueva).replace("cero=1 invalido=3",
                                                                                      "cero=2 invalido=2"))[0], 1)

    def test_solo_en_b_h5(self):
        nueva = self.COM1.replace("cero=1 invalido=3", "cero=2 invalido=2")
        self.assertEqual(self.comparar(nueva, "B-s12.com1.log")[0], 1)


class AlarmaSM(unittest.TestCase):
    """SM, R1 (D-218): the line «ST caso 7 alarma OK» of the image st is dropped; no other new ST line is."""

    BASE = "S1 OK B\nST caso 6 fin OK\nST OK B\n"

    def comparar(self, nueva):
        return Com1.comparar(self, self.BASE, nueva, "B-st.com2.log")

    def test_caso_alarma_se_descarta(self):
        nueva = "S1 OK B\nST caso 6 fin OK\nST caso 7 alarma OK\nST medida alarma tras el plazo=300 us\nST OK B\n"
        self.assertEqual(self.comparar(nueva)[0], 0)

    def test_otra_linea_nueva_difiere(self):
        nueva = "S1 OK B\nST caso 6 fin OK\nST caso 8 otro OK\nST OK B\n"
        self.assertEqual(self.comparar(nueva)[0], 1)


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

    def test_pila0_de_hilos(self):
        # SM, R2: pila0 of HILOS.entrada moves with the trampoline (+0x24 here).
        hilos = "S0 HILOS.entrada pila0=0x{:08X}\n"
        base, nueva = hilos.format(0x1FFE0201), hilos.format(0x1FFE0225)
        self.assertEqual(self.comparar(base, nueva, self.lxdump(0xE0), self.lxdump(0x104))[0], 0)
        # Negative controls: another distance, or the trampoline not moving.
        self.assertEqual(self.comparar(base, hilos.format(0x1FFE0229), self.lxdump(0xE0), self.lxdump(0x104))[0], 1)
        self.assertEqual(self.comparar(base, nueva, self.lxdump(0xE0), self.lxdump(0xE0))[0], 1)
        # Without the lxdump the field is not dropped.
        codigo, salida = self.comparar(base, base, None, self.lxdump(0x104))
        self.assertEqual(codigo, 1)
        self.assertIn("sin DOS_TRAMPOLINE", salida)
        # Another HILOS field is still compared exactly.
        otro = "S0 HILOS.entrada pila1=0x{:08X}\n"
        self.assertEqual(self.comparar(otro.format(1), otro.format(2), self.lxdump(0xE0), self.lxdump(0x104))[0], 1)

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


class ParalelosS10(unittest.TestCase):
    """S10, R9: the pid of the parallel ends of s10w, only in its format and only in B-s10w."""

    def fines(self, *pids):
        texto = "S1 OK B\n"
        for k, pid in enumerate(pids):
            texto += (f"os2: fin pid={pid} motivo=exit codigo=0\n"
                      f"os2: esperas liberadas pid={pid} fichas=14 banco={28 - 14 * (k + 1)}\n")
        return texto

    def comparar(self, base, nueva, nombre="B-s10w.com2.log"):
        return Com1.comparar(self, base, nueva, nombre)

    def test_otro_orden(self):
        self.assertEqual(self.comparar(self.fines(16, 15), self.fines(15, 16))[0], 0)

    def test_solo_en_s10w(self):
        self.assertEqual(self.comparar(self.fines(16, 15), self.fines(15, 16), "B-s10.com2.log")[0], 1)

    def test_resto_exacto(self):
        base = self.fines(16, 15)
        for viejo, nuevo in (("banco=0", "banco=14"), ("codigo=0\nos2: esperas liberadas pid=15", "codigo=1\nos2: "
                             "esperas liberadas pid=15"), ("pid=15 motivo", "pid=x motivo")):
            with self.subTest(nuevo):
                self.assertEqual(self.comparar(base, base.replace(viejo, nuevo))[0], 1)


class SondasParalelasS10(unittest.TestCase):
    """SQ, R0: the S0 ESPERAS.esperas lines of B-s10w in any order, only there and only those."""

    def sondas(self, *campos):
        return "S0 SYSINFO.todo q14=789\n" + "".join(f"S0 ESPERAS.esperas {c}\n" for c in campos) + "S0 FIN.fin ok=1\n"

    def comparar(self, base, nueva, nombre="B-s10w.com1.log"):
        return Com1.comparar(self, base, nueva, nombre)

    A = ("creados=14", "listos=14", "volvieron=0")

    def test_otro_orden(self):
        base = self.sondas(*self.A, *self.A)
        nueva = "S0 SYSINFO.todo q14=789\n" + "".join(f"S0 ESPERAS.esperas {c}\n" for c in self.A[::-1] + self.A[::-1]) \
            + "S0 FIN.fin ok=1\n"
        self.assertEqual(self.comparar(base, nueva)[0], 0)

    def test_solo_en_s10w(self):
        base = self.sondas(*self.A)
        nueva = "S0 SYSINFO.todo q14=789\nS0 FIN.fin ok=1\n" + "".join(f"S0 ESPERAS.esperas {c}\n" for c in self.A)
        self.assertEqual(self.comparar(base, nueva, "B-s10.com1.log")[0], 1)

    def test_valor_distinto(self):
        base = self.sondas(*self.A)
        self.assertEqual(self.comparar(base, base.replace("volvieron=0", "volvieron=1"))[0], 1)

    def test_falta_una_linea(self):
        base = self.sondas(*self.A, *self.A)
        self.assertEqual(self.comparar(base, self.sondas(*self.A))[0], 1)

    def test_otras_lineas_en_orden(self):
        base = self.sondas(*self.A)
        nueva = "S0 FIN.fin ok=1\nS0 SYSINFO.todo q14=789\n" + "".join(f"S0 ESPERAS.esperas {c}\n" for c in self.A)
        self.assertEqual(self.comparar(base, nueva)[0], 1)


class CarreraSemtest(unittest.TestCase):
    """S13, R1 (D-217, D-247): con_0 and con_640 of SEMTEST.carrera in their format; mal and the rest exact."""

    def carrera(self, con0, con640, mal="0"):
        return (f"S0 SEMTEST.carrera con_0={con0}\nS0 SEMTEST.carrera con_640={con640}\n"
                f"S0 SEMTEST.carrera mal={mal}\nS0 SEMTEST.fin ok=1\n")

    def comparar(self, base, nueva):
        return Com1.comparar(self, base, nueva, "B-sm.com1.log")

    def test_conteos_variables(self):
        self.assertEqual(self.comparar(self.carrera(82, 118), self.carrera(77, 123))[0], 0)

    def test_mal_exacto(self):
        self.assertEqual(self.comparar(self.carrera(82, 118), self.carrera(82, 118, mal="1"))[0], 1)

    def test_valor_no_numerico(self):
        self.assertEqual(self.comparar(self.carrera(82, 118), self.carrera("x", 118))[0], 1)

    def test_otra_prueba(self):
        base = "S0 SEMMTXB.carrera con_0=82\n"
        self.assertEqual(self.comparar(base, base.replace("82", "77"))[0], 1)


class TerminacionS13(unittest.TestCase):
    """S13, R2 (D-228): the lines of the exit routines are removed from both runs and counted; the rest stays exact."""

    BASE = ("S1 OK B seL4=16.0.0 untypeds=94\nos2: exec DLLENT.EXE pid=7 hmod=8\n"
            "os2: fin pid=7 motivo=exit codigo=0\n")
    NUEVA = ("S1 OK B seL4=16.0.0 untypeds=94\nos2: exec DLLENT.EXE pid=7 hmod=8\n"
             "os2: terminacion pid=7 modulo=DLLENTA hmod=9\nos2: terminacion pid=7 modulo=DLLENTL hmod=11 interrumpida\n"
             "os2: terminacion pid=7 rutinas=2\nos2: fin pid=7 motivo=exit codigo=0\n")

    def comparar(self, base, nueva):
        return Com1.comparar(self, base, nueva, "B-s6b.com2.log")

    def test_quitadas_y_contadas(self):
        r, salida = self.comparar(self.BASE, self.NUEVA)
        self.assertEqual(r, 0)
        self.assertIn("quitadas «os2: terminacion modulo=DLLENTA»: base 0, nueva 1 (líneas de D-228, S13)", salida)
        self.assertIn("quitadas «os2: terminacion modulo=DLLENTL interrumpida»: base 0, nueva 1", salida)
        self.assertIn("quitadas «os2: terminacion rutinas=2»: base 0, nueva 1", salida)

    def test_otra_linea_difiere(self):
        nueva = self.NUEVA.replace("os2: terminacion pid=7 rutinas=2", "os2: terminacion falla pid=7 x 0")
        self.assertEqual(self.comparar(self.BASE, nueva)[0], 1)

    def test_el_fin_sigue_exacto(self):
        self.assertEqual(self.comparar(self.BASE, self.NUEVA.replace("codigo=0", "codigo=1"))[0], 1)


class ReglasExactas(unittest.TestCase):
    """Spec S11, R4: the differences are declared line by line, with their exact value."""

    BASE = "S0 HILOSB.usados por_hilo=9"
    # The declared value, from the rules themselves: it depends on window_bits (D-253).
    DECLARADA = next(l.split(" => ")[1] for l in (RAIZ / "test/s11/reglas-comparacion.txt").read_text().splitlines()
                     if "| S0 HILOSB.usados por_hilo=9 => " in l)

    def correr(self, base, nueva):
        with tempfile.TemporaryDirectory() as tmp:
            a, b = Path(tmp, "base"), Path(tmp, "nueva")
            a.mkdir()
            b.mkdir()
            (a / "B-s10.com1.log").write_text(base)
            (b / "B-s10.com1.log").write_text(nueva)
            return subprocess.run([sys.executable, str(COMPARE), str(a), str(b)], capture_output=True, text=True)

    def test_valor_declarado(self):
        r = self.correr(self.BASE + "\n", self.DECLARADA + "\n")
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertIn("líneas declaradas", r.stdout)

    def test_otro_valor_difiere(self):
        otra = self.DECLARADA.rsplit("=", 1)[0] + "=" + str(int(self.DECLARADA.rsplit("=", 1)[1]) + 1)
        self.assertNotEqual(self.correr(self.BASE + "\n", otra + "\n").returncode, 0)

    def test_linea_no_declarada_difiere(self):
        self.assertNotEqual(self.correr("S0 HILOSB.otro=1\n", "S0 HILOSB.otro=2\n").returncode, 0)


if __name__ == "__main__":
    unittest.main()


D349 = RAIZ / "docs" / "investigacion" / "h10" / "2026-12-22-h10d-compuerta" / "d349"


class CompuertaH10d(unittest.TestCase):
    """The gate of H10d (D-349): real runs that differ only in the fields that depend on where the
    interrupts fall compare equal, and a change of a fixed field still differs. ref2 is left out of
    the equal case: it has a kernel warning that the other runs do not have, which must differ."""

    def comparar(self, base, nueva, nombre="B-h10dc.com2.log"):
        with tempfile.TemporaryDirectory() as tmp:
            for d, texto in (("base", base), ("nueva", nueva)):
                Path(tmp, d).mkdir()
                Path(tmp, d, nombre).write_bytes(texto)
            r = subprocess.run([sys.executable, str(COMPARE), str(Path(tmp, "base")), str(Path(tmp, "nueva"))],
                               capture_output=True, text=True)
        return r.returncode, r.stdout

    def test_diferencias_legitimas(self):
        base = (D349 / "ref1-serial.log").read_bytes()
        for ref in ("ref3", "ref4", "ref5"):
            nueva = (D349 / f"{ref}-serial.log").read_bytes()
            self.assertNotEqual(base, nueva)
            with self.subTest(ref=ref):
                rc, out = self.comparar(base, nueva)
                self.assertEqual(rc, 0, out)
                self.assertIn("quitadas «monitor: compuerta progreso»", out)

    def test_regresiones(self):
        base = (D349 / "ref1-serial.log").read_bytes()
        nueva = (D349 / "ref3-serial.log").read_bytes()
        cambios = {
            "violación de RF en el caso 1": (b"rf_ventana=0 rf_escrito=0 rf_vmcall=0 rf_dentro",
                                             b"rf_ventana=0 rf_escrito=0 rf_vmcall=1 rf_dentro"),
            "diferencias en el caso 1": (b"comprobadas_d=2000 diferencias=0", b"comprobadas_d=2000 diferencias=1"),
            "control negativo sin detectar": (b"alteradas=4 dif_a=1", b"alteradas=4 dif_a=0"),
            "motivo de una traza": (b"traza inicio motivo=rf_escrito", b"traza inicio motivo=rf_ventana"),
            "resultado de un caso": (b"H10DC caso 2 OK\n", b"H10DC caso 2 FALLA\n"),
            "valor variable mal formado": (b"H10DC caso 1 notif=", b"H10DC caso 1 notif=x"),
            "confirmación final": (b"H10DC OK B\n", b""),
        }
        for nombre, (viejo, nuevo) in cambios.items():
            with self.subTest(cambio=nombre):
                self.assertGreaterEqual(nueva.count(viejo), 1, nombre)
                rc, out = self.comparar(base, nueva.replace(viejo, nuevo, 1))
                self.assertEqual(rc, 1, out)
                self.assertIn("DIFIEREN", out)
