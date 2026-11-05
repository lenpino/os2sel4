"""Host test of the record of the first failed attempt of a checker (Spec SM, R6).

scripts/common.sh keeps the logs of the first failed attempt before a test
script runs its checker again, and scripts/ci.sh copies them next to the logs
of the run.
"""

import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REPETIDORES = ("s6b", "s9p", "s10", "s10w", "sm")   # the test scripts that run their checker again


def conservar(mensaje, *archivos):
    r = subprocess.run(["bash", "-c", 'source "$1/scripts/common.sh"; shift; conservar_intento "$@"', "bash", str(ROOT), mensaje,
                        *map(str, archivos)], capture_output=True, text=True, check=True)
    return r.stdout


class Intento(unittest.TestCase):
    def test_conserva_los_registros_y_el_mensaje(self):
        with tempfile.TemporaryDirectory() as d:
            serial, com1 = Path(d, "serial.log"), Path(d, "com1.log")
            serial.write_text("COM2 del primer intento\n")
            com1.write_text("COM1 del primer intento\n")
            salida = conservar("pid 3: se esperaba exit", serial, com1)
            self.assertIn("pid 3: se esperaba exit", salida)
            self.assertEqual(Path(d, "serial.log.intento1").read_text(), "COM2 del primer intento\n")
            self.assertEqual(Path(d, "com1.log.intento1").read_text(), "COM1 del primer intento\n")
            # The logs may change afterwards; the copy keeps what was there.
            serial.write_text("otro contenido\n")
            self.assertEqual(Path(d, "serial.log.intento1").read_text(), "COM2 del primer intento\n")

    def test_un_registro_ausente_no_falla(self):
        with tempfile.TemporaryDirectory() as d:
            salida = conservar("falta COM1", Path(d, "serial.log"), Path(d, "com1.log"))
            self.assertIn("falta COM1", salida)
            self.assertEqual(sorted(p.name for p in Path(d).iterdir()), [])

    def test_los_scripts_lo_llaman_antes_de_repetir_el_comprobador(self):
        for n in REPETIDORES:
            texto = (ROOT / "scripts" / f"test-{n}.sh").read_text()
            i = texto.index("conservar_intento")
            j = texto.index("$(comprobar || true)")
            self.assertLess(i, j, n)

    def test_ci_copia_los_registros_del_primer_intento(self):
        texto = (ROOT / "scripts" / "ci.sh").read_text()
        self.assertIn("*.intento1", texto)
        self.assertIn('rm -f "$img"/*.intento1', texto)


if __name__ == "__main__":
    unittest.main()
