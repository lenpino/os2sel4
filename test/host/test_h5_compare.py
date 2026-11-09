"""Tests of R3 of Spec H5: scripts/h5-compare.py with the ArcaOS reference
against itself and with mutations of the run."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
COMPARE = RAIZ / "scripts" / "h5-compare.py"
REFERENCIA = RAIZ / "docs" / "investigacion" / "h5" / "2026-11-08"

RESUMEN = "hito5: hilos=4 registros=4000 bytes=210361 dll=ok"
TERMINACION = "hito5.dll: terminacion"

COM1 = f"S7 consola\n{RESUMEN}\n{TERMINACION}\nS7 fin\n"
COM2 = """\
os2: arranque terminado
os2: terminacion pid=3 modulo=HITO5 hmod=7
os2: terminacion pid=3 rutinas=1
os2: fin pid=3 motivo=exit codigo=0
"""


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
        texto = f"{TERMINACION}\r\n{RESUMEN}\r\n"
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
        self.difiere(com1=f"{TERMINACION}\n{RESUMEN}\n")

    def test_linea_de_la_dll_desconocida(self):
        self.difiere(com1=f"{RESUMEN}\nhito5.dll: otra\n")

    def test_linea_de_la_dll_doble(self):
        self.difiere(com1=f"{RESUMEN}\n{TERMINACION}\n{TERMINACION}\n")

    def test_falta_el_resumen(self):
        self.difiere(com1=f"S7 consola\n{TERMINACION}\n")

    def test_resumen_doble(self):
        self.difiere(com1=f"{RESUMEN}\n{RESUMEN}\n{TERMINACION}\n")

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
        self.difiere(com2=COM2.replace("motivo=exit codigo=0", "motivo=excepcion tipo=1 eip=0 modulo=HITO5 offset=0"))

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


if __name__ == "__main__":
    unittest.main()
