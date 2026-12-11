"""Host test of BUG-015 (H9 maintenance between R2 and R3 of H9a).

With pipefail, «tr -d '\\r' < LOG | grep -q» returns 141 when grep stops at the
first match and tr gets SIGPIPE, so a marker that is present looked absent.
scripts/common.sh now has log_contiene, where grep reads the file itself, and
comprobar() of test-h6bm.sh keeps the selected lines in a variable.
"""

import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPTS = ROOT / "scripts"
MEGA = 1024 * 1024

def bash(guion, *args, env=None):
    """Runs a bash snippet with common.sh sourced and pipefail on, as in the test scripts."""
    return subprocess.run(["bash", "-c", 'set -o pipefail; source "$0/scripts/common.sh"; ' + guion,
                           str(ROOT), *map(str, args)], capture_output=True, text=True, env=env)


def log_grande(ruta, primera, relleno="x" * 1023 + "\n", crlf=False):
    """A log whose first line is PRIMERA, followed by more than 1 MB."""
    fin = "\r\n" if crlf else "\n"
    with open(ruta, "w", newline="") as f:
        f.write(primera + fin)
        f.write(relleno * (MEGA // len(relleno) + 16))


class Bug015(unittest.TestCase):
    MARCA = "os2: exec ECO.EXE "
    PATRON = r"^os2: exec ECO\.EXE "

    def test_la_tuberia_anterior_da_por_ausente_el_marcador(self):
        # Control: the pipe of the scripts before the maintenance returns 141.
        with tempfile.TemporaryDirectory() as d:
            log = Path(d, "serial.log")
            log_grande(log, self.MARCA)
            r = bash('tr -d "\\r" < "$2" | grep -aqE "$1"', self.PATRON, log)
            self.assertEqual(r.returncode, 141)

    def test_log_contiene_encuentra_el_marcador_al_principio(self):
        with tempfile.TemporaryDirectory() as d:
            log = Path(d, "serial.log")
            for crlf in (False, True):
                log_grande(log, self.MARCA, crlf=crlf)
                self.assertGreater(log.stat().st_size, MEGA)
                r = bash('log_contiene "$1" "$2"', self.PATRON, log)
                self.assertEqual(r.returncode, 0, f"crlf={crlf}")

    def test_log_contiene_falso_sin_marcador_o_sin_archivo(self):
        with tempfile.TemporaryDirectory() as d:
            log = Path(d, "serial.log")
            log_grande(log, "os2: otra linea")
            self.assertEqual(bash('log_contiene "$1" "$2"', self.PATRON, log).returncode, 1)
            r = bash('log_contiene "$1" "$2"', self.PATRON, Path(d, "no-existe.log"))
            self.assertNotEqual(r.returncode, 0)
            self.assertEqual(r.stderr, "")

    def test_ningun_guion_usa_tr_con_grep_q(self):
        tuberia = re.compile(r"tr -d '\\r' <[^|]*\|\s*grep\s+-[a-zA-Z]*q")
        for f in sorted(SCRIPTS.glob("*.sh")):
            for n, linea in enumerate(f.read_text().splitlines(), 1):
                if not linea.lstrip().startswith("#"):
                    self.assertIsNone(tuberia.search(linea), f"{f.name}:{n}")
        for n in ("h8", "h8i", "h8t", "h8v", "h9"):
            self.assertIn("log_contiene ", (SCRIPTS / f"test-{n}.sh").read_text(), n)


class ComprobarH6bm(unittest.TestCase):
    """comprobar() of test-h6bm.sh, taken from the script and run on synthetic logs."""

    def comprobar(self, log):
        texto = (SCRIPTS / "test-h6bm.sh").read_text()
        funcion = re.search(r"^comprobar\(\) \{\n.*?^\}\n", texto, re.M | re.S).group(0)
        return bash(funcion + 'LOG=$1; comprobar', log)

    def test_error_seguido_de_mas_de_1_mb(self):
        with tempfile.TemporaryDirectory() as d:
            log = Path(d, "serial.log")
            log_grande(log, "objetos: error de prueba", relleno="consola: linea de relleno\n")
            r = self.comprobar(log)
            self.assertEqual((r.returncode, r.stdout.strip()), (2, "error en COM2"))

    def test_codigo_distinto_de_0_seguido_de_mas_de_1_mb(self):
        with tempfile.TemporaryDirectory() as d:
            log = Path(d, "serial.log")
            log_grande(log, "os2: fin pid=3 motivo=exit codigo=1",
                       relleno="os2: fin pid=4 motivo=exit codigo=0\n", crlf=True)
            r = self.comprobar(log)
            self.assertEqual((r.returncode, r.stdout.strip()), (2, "un programa no terminó con código 0"))

    def test_corrida_sana(self):
        with tempfile.TemporaryDirectory() as d:
            log = Path(d, "serial.log")
            log.write_bytes(b"memoria: presupuestos pool=1\r\nos2: fin pid=3 motivo=exit codigo=0\r\n"
                            b"os2: arranque terminado\r\n")
            r = self.comprobar(log)
            self.assertEqual((r.returncode, r.stdout.strip()), (0, "mediciones terminadas"))
            log.write_bytes(b"memoria: presupuestos pool=1\r\n")
            self.assertEqual(self.comprobar(log).returncode, 1)


if __name__ == "__main__":
    unittest.main()
