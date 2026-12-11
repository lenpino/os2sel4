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
# A grep after a «|» and its arguments up to the next «|».
TUBO_GREP = re.compile(r"(?<!\|)\|(?!\|)\s*grep\b([^|]*)")
# Options with which grep may stop before the end of its input.
CORTA = re.compile(r"(?:^|\s)(?:-[a-zA-Z]*[qm]|--quiet\b|--silent\b|--max-count\b)")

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


def lineas_logicas(texto):
    """The code lines of a shell script, joining those that end in «|» or «\\»,
    with the number of their first line. Comment lines are skipped."""
    acum, inicio = "", None
    for n, linea in enumerate(texto.splitlines(), 1):
        if linea.lstrip().startswith("#"):
            continue
        if inicio is None:
            inicio = n
        acum += " " + linea.strip()
        if re.search(r"[|\\]$", linea.rstrip()):
            continue
        yield inicio, acum.strip()
        acum, inicio = "", None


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

    def test_ninguna_tuberia_con_grep_que_corta_usa_su_estado(self):
        # A grep that may stop before the end of its input (-q, -m, --quiet,
        # --silent, --max-count) after a «|» gives the stage before it a
        # SIGPIPE, and with pipefail the status is 141 even when it matched.
        # Such a pipe is accepted only if its status is discarded with
        # «|| true» (the code uses the output) or if it is one of the
        # reviewed forms with a bounded output, listed in the maintenance
        # report: «vmrun list | grep -qF "$VMX"» and the version line of
        # vmrun inside an echo.
        aceptadas = (re.compile(r'"\$VMRUN" -T fusion list \| grep -qF "\$VMX"'),
                     re.compile(r"\$\(\"\$VMRUN\" \| grep -m1 'vmrun version'\)"))
        malas = []
        for f in sorted(SCRIPTS.glob("*.sh")):
            for n, linea in lineas_logicas(f.read_text()):
                for m in TUBO_GREP.finditer(linea):
                    if not CORTA.search(m.group(1)):
                        continue
                    if re.search(r"\|\|\s*true\b", linea[m.end(1):]) or \
                            any(a.search(linea[max(0, m.start() - 40):m.end()]) for a in aceptadas):
                        continue
                    malas.append(f"{f.name}:{n}: {linea[:120]}")
        self.assertEqual(malas, [])

    def test_la_comprobacion_rechaza_las_formas_anteriores(self):
        # The check above, on the forms this maintenance removed.
        anteriores = ("if tr -d '\\r' < \"$LOG\" | grep -aqE '^x'; then",
                      "n=$(tr -d '\\r' < \"$log\" | grep -anxF -m1 \"$l\" | cut -d: -f1) || return 1",
                      "n=$(printf '%s\\n' \"$l\" | tail -n +2 | grep -anxF -m 1 \"$l\" | cut -d: -f1)",
                      "if tr -d '\\r' < \"$LOG\" | grep -aE 'a' |\n        grep -avq 'b'; then",
                      "until tr -d '\\r' < \"$LOG\" | grep --max-count=1 x; do sleep 1; done")
        for texto in anteriores:
            [(_, linea)] = list(lineas_logicas(texto))
            self.assertTrue(any(CORTA.search(m.group(1)) and not re.search(r"\|\|\s*true\b", linea[m.end(1):])
                                for m in TUBO_GREP.finditer(linea)), texto)


class EnOrden(unittest.TestCase):
    """The ordered search of test-s3, s4, s5, s7 and s8 on a log of more than 1 MB.

    The expected lines are at the start; before the maintenance, grep -m1
    stopped there, tr (or tail) got SIGPIPE and «|| return 1» took the line
    found for a missing one.
    """

    # script: (function, bash setup, extra arguments)
    CASOS = {
        "s3": ("en_orden", 'ESPERADO=("S3 uno" "S3 dos")', ("com1",)),
        "s4": ("completo", 'ESPERADO=("S4 uno" "S4 dos"); VUELTAS=0; COM1_LOG=$3', ()),
        "s5": ("completo", 'ESPERADO=("S3 uno" "S5 OK B"); SONDAS=0', ()),
        "s7": ("en_orden", 'ESPERADO=("S3 uno" "S7 OK B")', ()),
        "s8": ("completo", 'ESPERADO=("S3 uno" "S8 OK B"); SONDAS=0; COM1_LOG=$3', ()),
    }

    def correr(self, guion, log, d, rev=None):
        funcion, preparar, extra = self.CASOS[guion]
        if rev is None:
            texto = (SCRIPTS / f"test-{guion}.sh").read_text()
        else:
            texto = subprocess.run(["git", "-C", str(ROOT), "show", f"{rev}:scripts/test-{guion}.sh"],
                                   capture_output=True, text=True, check=True).stdout
        cuerpo = re.search(rf"^{funcion}\(\) \{{\n.*?^\}}\n", texto, re.M | re.S).group(0)
        com1 = Path(d, "com1.log")
        com1.write_text("S3 COM1 OK\r\n")
        args = [log] + [com1 for _ in extra]
        return bash(cuerpo + preparar + f'; {funcion} "$1" "$2"', log, args[-1], com1).returncode

    def escribir(self, d, primeras):
        log = Path(d, "serial.log")
        log_grande(log, "\r\n".join(primeras), relleno="S3 relleno sin importancia\r\n", crlf=True)
        return log

    def test_lineas_al_principio_y_mas_de_1_mb(self):
        with tempfile.TemporaryDirectory() as d:
            for guion, (_, preparar, _) in self.CASOS.items():
                esperadas = re.findall(r'"([^"]+)"', preparar.split(")")[0])
                log = self.escribir(d, esperadas)
                self.assertEqual(self.correr(guion, log, d), 0, guion)

    def test_fuera_de_orden_o_ausente(self):
        with tempfile.TemporaryDirectory() as d:
            for guion, (_, preparar, _) in self.CASOS.items():
                esperadas = re.findall(r'"([^"]+)"', preparar.split(")")[0])
                for primeras in (esperadas[::-1] if guion != "s4" else [esperadas[1]], esperadas[:1]):
                    log = self.escribir(d, primeras)
                    self.assertEqual(self.correr(guion, log, d), 1, (guion, primeras))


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
