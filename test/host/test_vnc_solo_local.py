"""Host test of vnc_solo_local of scripts/common.sh (H9 maintenance between R2 and R3 of H9a).

The old «! echo | awk | grep -qv» turned a SIGPIPE of awk (status 141 with
pipefail) into success, so a VNC port that also listened outside 127.0.0.1
passed as local. The function now has no pipes: only a grep -v that ran and
found no other address means local. netstat is replaced by a script that
prints a fixed output in the format of macOS.
"""

import os
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MEGA = 1024 * 1024

# The function before the maintenance, kept only as a control: it shows that
# the regression test reproduces the fault it guards against.
VNC_ANTERIOR = r'''
vnc_anterior() {
    local port=$1 escucha
    escucha=$(netstat -an -p tcp 2>/dev/null | grep -E "[.:]$port[[:space:]].*LISTEN" || true)
    echo "$escucha"
    [ -n "$escucha" ] || return 1
    ! echo "$escucha" | awk '{print $4}' | grep -qvE "^127\.0\.0\.1\.$port$"
}
'''

CABECERA = ("Active Internet connections (including servers)\n"
            "Proto Recv-Q Send-Q  Local Address          Foreign Address        (state)\n")


def escucha(proto, direccion):
    """One listening line in the format of «netstat -an -p tcp» on macOS."""
    return f"{proto}       0      0  {direccion:<22} *.*                    LISTEN\n"


def bash(guion, *args, env=None):
    """Runs a bash snippet with common.sh sourced and pipefail on, as in the test scripts."""
    return subprocess.run(["bash", "-c", 'set -o pipefail; source "$0/scripts/common.sh"; ' + guion,
                           str(ROOT), *map(str, args)], capture_output=True, text=True, env=env)


class VncSoloLocal(unittest.TestCase):
    PORT = 5971

    def correr(self, salida, funcion="vnc_solo_local", estado=0):
        """Runs FUNCION with a netstat that prints SALIDA and exits with ESTADO."""
        with tempfile.TemporaryDirectory() as d:
            Path(d, "salida.txt").write_text(salida)
            falso = Path(d, "netstat")
            falso.write_text(f'#!/bin/sh\ncat "{d}/salida.txt"\nexit {estado}\n')
            falso.chmod(falso.stat().st_mode | stat.S_IXUSR)
            env = dict(os.environ, PATH=f"{d}:{os.environ['PATH']}")
            return bash(VNC_ANTERIOR + f'{funcion} "$1"', self.PORT, env=env)

    def test_solo_127_0_0_1(self):
        r = self.correr(CABECERA + escucha("tcp4", f"127.0.0.1.{self.PORT}"))
        self.assertEqual(r.returncode, 0)
        self.assertIn(f"127.0.0.1.{self.PORT}", r.stdout)

    def test_0_0_0_0(self):
        # macOS prints INADDR_ANY as «*.<port>»; the literal form is checked too.
        for direccion in (f"*.{self.PORT}", f"0.0.0.0.{self.PORT}"):
            r = self.correr(CABECERA + escucha("tcp4", f"127.0.0.1.{self.PORT}") + escucha("tcp4", direccion))
            self.assertEqual(r.returncode, 1, direccion)

    def test_dos_puntos_dobles(self):
        # «::» as macOS prints it (tcp6 and tcp46 with «*.<port>») and literally.
        for proto, direccion in (("tcp6", f"*.{self.PORT}"), ("tcp46", f"*.{self.PORT}"),
                                 ("tcp6", f"::.{self.PORT}")):
            r = self.correr(CABECERA + escucha("tcp4", f"127.0.0.1.{self.PORT}") + escucha(proto, direccion))
            self.assertEqual(r.returncode, 1, (proto, direccion))

    def test_ninguna_linea(self):
        for salida in ("", CABECERA, CABECERA + escucha("tcp4", f"127.0.0.1.{self.PORT}0")):
            self.assertEqual(self.correr(salida).returncode, 1, repr(salida))

    def test_netstat_falla(self):
        r = self.correr(CABECERA + escucha("tcp4", f"127.0.0.1.{self.PORT}"), estado=1)
        self.assertEqual(r.returncode, 1)

    def test_salida_grande_con_una_direccion_externa_primero(self):
        # More than 1 MB of listening lines, the first one on every interface:
        # the old function returns 0 (awk gets SIGPIPE); the new one returns 1.
        salida = CABECERA + escucha("tcp4", f"*.{self.PORT}")
        salida += escucha("tcp4", f"127.0.0.1.{self.PORT}") * (MEGA // 80 + 16)
        self.assertEqual(self.correr(salida, "vnc_anterior").returncode, 0)
        self.assertEqual(self.correr(salida).returncode, 1)


if __name__ == "__main__":
    unittest.main()
