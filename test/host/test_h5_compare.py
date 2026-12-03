"""Tests of R3 of Spec H5: scripts/h5-compare.py with the ArcaOS reference
against itself and with mutations of the run."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
COMPARE = RAIZ / "scripts" / "h5-compare.py"
REFERENCIA = RAIZ / "docs" / "investigacion" / "h5" / "2026-11-13"   # D-259 (6)

RESUMEN = "hito5: hilos=4 registros=4000 bytes=210361 dll=ok"
TERMINACION = "hito5.dll: terminacion"
DIAGNOSTICO = "hito5: esperas cero=4 invalido=0"

COM1 = f"S7 consola\n{DIAGNOSTICO}\n{RESUMEN}\n{TERMINACION}\nS7 fin\n"
COM2 = """\
os2: arranque terminado
os2: terminacion pid=3 modulo=HITO5 hmod=7
os2: terminacion pid=3 rutinas=1
os2: fin pid=3 motivo=exit codigo=0
"""

# Mutations of the diagnostic line of D-259 (3): (description, replacement).
# None removes the line.
DIAGNOSTICOS_MALOS = (
    ("falta", None),
    ("suma 3", "hito5: esperas cero=3 invalido=0"),
    ("suma 5", "hito5: esperas cero=4 invalido=1"),
    ("sin invalido", "hito5: esperas cero=4"),
    ("campos invertidos", "hito5: esperas invalido=0 cero=4"),
    ("espacio de más", "hito5: esperas cero=4  invalido=0"),
    ("valor no numérico", "hito5: esperas cero=x invalido=4"),
    ("texto al final", "hito5: esperas cero=4 invalido=0 extra"),
)


def correr(*args):
    return subprocess.run([sys.executable, str(COMPARE), *map(str, args)],
                          capture_output=True, text=True, check=False)


class Base(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        self.corrida = self.dir / "corrida"
        self.corrida.mkdir()
        for nombre in ("SALIDA.TXT", "RESULTADO.TXT"):
            (self.corrida / nombre).write_bytes((REFERENCIA / nombre).read_bytes())

    def cambiar(self, nombre, viejo, nuevo):
        ruta = self.corrida / nombre
        texto = ruta.read_bytes().decode()
        self.assertIn(viejo, texto)
        ruta.write_bytes(texto.replace(viejo, nuevo).encode())


class Arcaos(Base):
    def difiere(self):
        r = correr(REFERENCIA, "--arcaos", self.corrida)
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)

    def test_la_referencia_coincide_consigo_misma(self):
        r = correr(REFERENCIA, "--arcaos", REFERENCIA)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_acepta_finales_lf(self):
        self.cambiar("SALIDA.TXT", "\r\n", "\n")
        self.assertEqual(correr(REFERENCIA, "--arcaos", self.corrida).returncode, 0)

    def test_resumen_alterado(self):
        self.cambiar("SALIDA.TXT", "registros=4000", "registros=3999")
        self.difiere()

    def test_falta_la_terminacion(self):
        self.cambiar("SALIDA.TXT", TERMINACION + "\r\n", "")
        self.difiere()

    def test_terminacion_antes_del_resumen(self):
        texto = f"{DIAGNOSTICO}\r\n{TERMINACION}\r\n{RESUMEN}\r\n"
        (self.corrida / "SALIDA.TXT").write_bytes(texto.encode())
        self.difiere()

    def test_linea_de_mas(self):
        self.cambiar("SALIDA.TXT", TERMINACION, "hito5: error\r\n" + TERMINACION)
        self.difiere()

    def test_codigo_distinto_de_cero(self):
        self.cambiar("RESULTADO.TXT", "codigo=0", "codigo=12")
        self.difiere()

    def test_tamano_del_archivo(self):
        self.cambiar("RESULTADO.TXT", "dat=210361", "dat=210360")
        self.difiere()

    def test_referencia_invalida(self):
        self.cambiar("RESULTADO.TXT", "codigo=0", "codigo=1")
        r = correr(self.corrida, "--arcaos", REFERENCIA)
        self.assertEqual(r.returncode, 1)
        self.assertIn("referencia:", r.stderr)

    def test_diagnostico_sin_comparar_valores(self):
        self.cambiar("SALIDA.TXT", "cero=4 invalido=0", "cero=1 invalido=3")
        r = correr(REFERENCIA, "--arcaos", self.corrida)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("corrida cero=1 invalido=3", r.stdout)

    def test_diagnostico_malo(self):
        for nombre, nuevo in DIAGNOSTICOS_MALOS:
            with self.subTest(nombre):
                self.setUp()
                self.cambiar("SALIDA.TXT", DIAGNOSTICO + "\r\n", "" if nuevo is None else nuevo + "\r\n")
                self.difiere()

    def test_diagnostico_despues_del_resumen(self):
        self.cambiar("SALIDA.TXT", f"{DIAGNOSTICO}\r\n{RESUMEN}", f"{RESUMEN}\r\n{DIAGNOSTICO}")
        self.difiere()

    def test_referencia_sin_diagnostico(self):
        # The reference of 8 November, before D-259, is no longer valid.
        r = correr(REFERENCIA.parent / "2026-11-08", "--arcaos", REFERENCIA)
        self.assertEqual(r.returncode, 1)
        self.assertIn("referencia:", r.stderr)

    def test_archivo_ausente(self):
        (self.corrida / "SALIDA.TXT").unlink()
        self.assertEqual(correr(REFERENCIA, "--arcaos", self.corrida).returncode, 2)

    def test_sin_modo(self):
        self.assertEqual(correr(REFERENCIA).returncode, 2)


class Os2sel4(Base):
    def correr(self, com1=COM1, com2=COM2):
        (self.dir / "com1").write_text(com1)
        (self.dir / "com2").write_text(com2)
        return correr(REFERENCIA, "--os2sel4", self.dir / "com1", self.dir / "com2")

    def difiere(self, **kw):
        r = self.correr(**kw)
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)

    def test_corrida_correcta(self):
        r = self.correr()
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_falta_la_linea_de_la_dll(self):
        self.difiere(com1=f"S7 consola\n{RESUMEN}\n")

    def test_linea_de_la_dll_antes_del_resumen(self):
        self.difiere(com1=f"{DIAGNOSTICO}\n{TERMINACION}\n{RESUMEN}\n")

    def test_linea_de_la_dll_desconocida(self):
        self.difiere(com1=f"{DIAGNOSTICO}\n{RESUMEN}\nhito5.dll: otra\n")

    def test_linea_de_la_dll_doble(self):
        self.difiere(com1=f"{DIAGNOSTICO}\n{RESUMEN}\n{TERMINACION}\n{TERMINACION}\n")

    def test_falta_el_resumen(self):
        self.difiere(com1=f"S7 consola\n{DIAGNOSTICO}\n{TERMINACION}\n")

    def test_resumen_doble(self):
        self.difiere(com1=f"{DIAGNOSTICO}\n{RESUMEN}\n{RESUMEN}\n{TERMINACION}\n")

    def test_resumen_alterado(self):
        self.difiere(com1=COM1.replace("dll=ok", "dll=mal"))

    def test_falta_la_rutina(self):
        self.difiere(com2=COM2.replace("os2: terminacion pid=3 modulo=HITO5 hmod=7\n", ""))

    def test_rutina_de_otro_modulo(self):
        self.difiere(com2=COM2.replace("modulo=HITO5", "modulo=OTRO"))

    def test_rutina_interrumpida(self):
        self.difiere(com2=COM2.replace("hmod=7", "hmod=7 interrumpida"))

    def test_falta_la_cuenta(self):
        self.difiere(com2=COM2.replace("os2: terminacion pid=3 rutinas=1\n", ""))

    def test_cuenta_distinta(self):
        self.difiere(com2=COM2.replace("rutinas=1", "rutinas=2"))

    def test_cuenta_con_otra_rutina_del_proceso(self):
        otra = "os2: terminacion pid=3 modulo=OTRA hmod=8\n"
        self.difiere(com2=otra + COM2)
        self.assertEqual(self.correr(com2=otra + COM2.replace("rutinas=1", "rutinas=2")).returncode, 0)

    def test_otro_proceso_no_cuenta(self):
        otro = "os2: terminacion pid=2 modulo=OTRA hmod=8\nos2: terminacion pid=2 rutinas=1\nos2: fin pid=2 motivo=exit codigo=5\n"
        self.assertEqual(self.correr(com2=otro + COM2).returncode, 0)

    def test_codigo_distinto_de_cero(self):
        self.difiere(com2=COM2.replace("codigo=0", "codigo=12"))

    def test_fin_por_excepcion(self):
        self.difiere(com2=COM2.replace("motivo=exit codigo=0", "motivo=excepcion tipo=1 numero=0xc0000005 eip=0 modulo=HITO5 offset=0"))

    def test_falta_el_fin(self):
        self.difiere(com2=COM2.replace("os2: fin pid=3 motivo=exit codigo=0\n", ""))

    def test_fin_antes_de_la_terminacion(self):
        lista = COM2.splitlines(keepends=True)
        self.difiere(com2=lista[0] + lista[3] + lista[1] + lista[2])

    def test_cuenta_antes_de_la_rutina(self):
        lista = COM2.splitlines(keepends=True)
        self.difiere(com2=lista[0] + lista[2] + lista[1] + lista[3])

    def test_falla_de_la_terminacion(self):
        self.difiere(com2=COM2 + "os2: terminacion falla pid=3 detalle 1\n")

    def test_diagnostico_sin_comparar_valores(self):
        r = self.correr(com1=COM1.replace("cero=4 invalido=0", "cero=2 invalido=2"))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("corrida cero=2 invalido=2", r.stdout)

    def test_diagnostico_malo(self):
        for nombre, nuevo in DIAGNOSTICOS_MALOS:
            with self.subTest(nombre):
                self.difiere(com1=COM1.replace(DIAGNOSTICO + "\n", "" if nuevo is None else nuevo + "\n"))

    def test_diagnostico_despues_del_resumen(self):
        self.difiere(com1=f"{RESUMEN}\n{DIAGNOSTICO}\n{TERMINACION}\n")

    def test_por_omision_una_corrida(self):
        com1, com2 = varias(2)
        self.difiere(com1=com1, com2=com2)


def varias(n, pids=None):
    """COM1 and COM2 of n runs in the same boot (Spec H5, «H5b: aceptación»)."""
    pids = pids or list(range(1, n + 1))
    com1 = "S7 consola\n" + f"{DIAGNOSTICO}\n{RESUMEN}\n{TERMINACION}\n" * n
    com2 = "".join(f"os2: exec HITO5.EXE pid={p} hmod={2 * p}\n"
                   f"os2: terminacion pid={p} modulo=HITO5 hmod={2 * p + 1}\n"
                   f"os2: terminacion pid={p} rutinas=1\n"
                   f"os2: fin pid={p} motivo=exit codigo=0\n" for p in pids)
    return com1, com2 + "os2: arranque terminado\n"


class Corridas(Base):
    """--corridas N (Spec H5, «Comparador» of H5b)."""

    def correr(self, com1, com2, *extra):
        (self.dir / "com1").write_text(com1)
        (self.dir / "com2").write_text(com2)
        return correr(REFERENCIA, "--os2sel4", self.dir / "com1", self.dir / "com2", *extra)

    def difiere(self, com1, com2, n=3):
        r = self.correr(com1, com2, "--corridas", n)
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        return r.stderr

    def test_tres_corridas(self):
        r = self.correr(*varias(3), "--corridas", 3)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_una_corrida_explicita(self):
        self.assertEqual(self.correr(COM1, COM2, "--corridas", 1).returncode, 0)

    def test_falta_una_secuencia(self):
        com1, _ = varias(3)
        _, com2 = varias(2)
        self.assertIn("se esperaban 3", self.difiere(com1, com2))

    def test_sobra_una_secuencia(self):
        com1, _ = varias(3)
        _, com2 = varias(4)
        self.assertIn("se esperaban 3", self.difiere(com1, com2))

    def test_falta_una_salida_en_com1(self):
        com1, com2 = varias(3)
        self.assertIn("COM1", self.difiere(com1.replace(f"{DIAGNOSTICO}\n{RESUMEN}\n{TERMINACION}\n", "", 1), com2))

    def test_sobra_una_salida_en_com1(self):
        com1, com2 = varias(3)
        self.assertIn("COM1", self.difiere(com1 + f"{DIAGNOSTICO}\n{RESUMEN}\n{TERMINACION}\n", com2))

    def test_linea_de_la_dll_de_una_corrida_falta(self):
        com1, com2 = varias(3)
        partes = com1.rsplit(TERMINACION + "\n", 2)
        self.difiere(partes[0] + partes[1] + TERMINACION + "\n" + partes[2], com2)

    def test_codigo_distinto_de_cero_en_una(self):
        com1, com2 = varias(3)
        self.assertIn("pid 2", self.difiere(com1, com2.replace("fin pid=2 motivo=exit codigo=0",
                                                               "fin pid=2 motivo=exit codigo=12")))

    def test_falta_el_fin_de_una(self):
        com1, com2 = varias(3)
        self.assertIn("pid 3", self.difiere(com1, com2.replace("os2: fin pid=3 motivo=exit codigo=0\n", "")))

    def test_falta_la_cuenta_de_una(self):
        com1, com2 = varias(3)
        self.assertIn("pid 1", self.difiere(com1, com2.replace("os2: terminacion pid=1 rutinas=1\n", "")))

    def test_pid_repetido(self):
        com1, com2 = varias(3, pids=[1, 2, 2])
        self.assertIn("PID distintos", self.difiere(com1, com2))

    def test_diagnostico_malo_en_una(self):
        com1, com2 = varias(3)
        for nombre, nuevo in DIAGNOSTICOS_MALOS:
            with self.subTest(nombre):
                partes = com1.split(DIAGNOSTICO + "\n")
                malo = partes[0] + DIAGNOSTICO + "\n" + partes[1] + ("" if nuevo is None else nuevo + "\n") + \
                    DIAGNOSTICO + "\n" + partes[3]
                self.assertIn("COM1", self.difiere(malo, com2))

    def test_diagnosticos_distintos_entre_corridas(self):
        com1, com2 = varias(3)
        com1 = com1.replace("cero=4 invalido=0", "cero=3 invalido=1", 1)
        r = self.correr(com1, com2, "--corridas", 3)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("corrida cero=3 invalido=1, cero=4 invalido=0, cero=4 invalido=0", r.stdout)

    def test_rutina_interrumpida_en_una(self):
        com1, com2 = varias(3)
        self.difiere(com1, com2.replace("pid=2 modulo=HITO5 hmod=5", "pid=2 modulo=HITO5 hmod=5 interrumpida"))

    def test_corridas_invalidas(self):
        self.assertEqual(self.correr(*varias(1), "--corridas", 0).returncode, 2)
        r = correr(REFERENCIA, "--arcaos", REFERENCIA, "--corridas", 2)
        self.assertEqual(r.returncode, 2)


if __name__ == "__main__":
    unittest.main()
