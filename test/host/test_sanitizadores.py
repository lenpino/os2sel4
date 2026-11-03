"""Tests of the sanitizer check of N1 (Spec SQ, R3; D-231): a seeded defect
fails under the flags of the test Makefiles and passes silently without them,
every test Makefile uses them, and the seL4 binaries do not."""

import subprocess
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
SAN = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]

DESBORDE_DE_MONTON = """\
#include <stdlib.h>
int main(int argc, char **argv)
{
    volatile char *p = malloc(8);
    p[8 + argc] = 1;
    free((void *)p);
    return 0;
}
"""

DESBORDE_ENTERO = """\
#include <limits.h>
int main(int argc, char **argv)
{
    volatile int x = INT_MAX;
    return (x + argc) == 0;
}
"""


class Semilla(unittest.TestCase):
    def ejecutar(self, fuente, banderas):
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp, "p.c"), Path(tmp, "p")
            c.write_text(fuente)
            subprocess.run(["gcc", "-O0", "-g", *banderas, "-o", str(exe), str(c)], check=True)
            return subprocess.run([str(exe)], capture_output=True, text=True)

    def test_asan_detecta_desborde_de_monton(self):
        r = self.ejecutar(DESBORDE_DE_MONTON, SAN)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("AddressSanitizer", r.stderr)

    def test_ubsan_detecta_desborde_entero(self):
        r = self.ejecutar(DESBORDE_ENTERO, SAN)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("runtime error", r.stderr)

    def test_sin_sanitizadores_no_detecta(self):
        for fuente in (DESBORDE_ENTERO,):
            r = self.ejecutar(fuente, [])
            self.assertNotIn("Sanitizer", r.stderr)
            self.assertNotIn("runtime error", r.stderr)


class Configuracion(unittest.TestCase):
    def test_todos_los_makefiles_de_prueba(self):
        makefiles = sorted((RAIZ / "test").glob("*/Makefile"))
        self.assertGreater(len(makefiles), 10)
        for mk in makefiles:
            with self.subTest(mk=str(mk.relative_to(RAIZ))):
                self.assertIn("-fsanitize=address,undefined", mk.read_text())

    def test_binarios_de_sel4_sin_sanitizadores(self):
        archivos = [RAIZ / "CMakeLists.txt", *RAIZ.glob("configs/*.cmake")]
        for d in ("lib", "servers", "roottask", "monitor", "test"):
            archivos += list((RAIZ / d).rglob("CMakeLists.txt"))
        self.assertGreater(len(archivos), 5)
        for f in archivos:
            with self.subTest(f=str(f.relative_to(RAIZ))):
                self.assertNotIn("fsanitize", f.read_text())


if __name__ == "__main__":
    unittest.main()
