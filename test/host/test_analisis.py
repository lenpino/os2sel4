"""Tests of the static analysis check of N1 (Spec SQ, R2; D-230, D-235, D-238):
the comparison with the exception lists (a new finding fails, an exception
that allows more than there are fails, a malformed line fails), the
normalization of the generated code paths, and a negative control of each
tool on a seeded defect. The tools run on files written under out/ (the
checker only analyzes own code)."""

import json
import shlex
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "scripts"))
import check_analisis as ca  # noqa: E402

DOBLE_LIBERACION = """\
#include <stdlib.h>
int main(void)
{
    char *p = malloc(8);
    free(p);
    free(p);
    return 0;
}
"""

LIMITE = """\
int main(void)
{
    int a[2];
    a[2] = 0;
    return a[0];
}
"""

LIMPIO = """\
#include <stdlib.h>
int main(void)
{
    char *p = malloc(8);
    if (p != NULL)
        free(p);
    return 0;
}
"""

# Only a style finding (variableScope): it must not block (D-238).
SOLO_ESTILO = """\
int f(int n)
{
    int i;
    if (n > 0) {
        for (i = 0; i < n; i++)
            n--;
    }
    return n;
}
"""


class Comparacion(unittest.TestCase):
    def hallazgo(self, archivo, linea, comprobacion="c1"):
        return (archivo, linea, comprobacion, "mensaje")

    def test_cubierto(self):
        nuevos, obsoletas = ca.compare([self.hallazgo("a.c", 3)], {("a.c", "c1"): (1, "razón")})
        self.assertEqual((nuevos, obsoletas), ([], []))

    def test_nuevo_sin_excepcion(self):
        nuevos, _ = ca.compare([self.hallazgo("a.c", 3)], {})
        self.assertEqual(len(nuevos), 1)

    def test_nuevo_en_archivo_con_excepcion_de_otra_comprobacion(self):
        nuevos, _ = ca.compare([self.hallazgo("a.c", 3, "c2")], {("a.c", "c1"): (1, "razón")})
        self.assertEqual(len(nuevos), 1)

    def test_uno_mas_que_lo_permitido(self):
        nuevos, _ = ca.compare([self.hallazgo("a.c", 3), self.hallazgo("a.c", 9)], {("a.c", "c1"): (1, "razón")})
        self.assertEqual(len(nuevos), 2)

    def test_la_linea_no_importa(self):
        nuevos, _ = ca.compare([self.hallazgo("a.c", 300)], {("a.c", "c1"): (1, "razón")})
        self.assertEqual(nuevos, [])

    def test_excepcion_obsoleta(self):
        _, obsoletas = ca.compare([self.hallazgo("a.c", 3)], {("a.c", "c1"): (2, "razón")})
        self.assertEqual(len(obsoletas), 1)

    def test_excepcion_sin_hallazgos(self):
        _, obsoletas = ca.compare([], {("a.c", "c1"): (1, "razón")})
        self.assertEqual(len(obsoletas), 1)


class Excepciones(unittest.TestCase):
    def leer(self, texto):
        with tempfile.TemporaryDirectory() as tmp:
            ruta = Path(tmp, "exceptions.txt")
            ruta.write_text(texto)
            return ca.read_exceptions(ruta)

    def test_bien_formada(self):
        excepciones, errores = self.leer("# comentario\n\na.c  c1  2  # una razón\n")
        self.assertEqual((excepciones, errores), ({("a.c", "c1"): (2, "una razón")}, []))

    def test_sin_justificacion(self):
        for linea in ("a.c  c1  2\n", "a.c  c1  2  #\n", "a.c  c1  # razón\n", "a.c  c1  x  # razón\n"):
            with self.subTest(linea):
                self.assertEqual(len(self.leer(linea)[1]), 1)

    def test_repetida(self):
        self.assertEqual(len(self.leer("a.c  c1  1  # a\na.c  c1  1  # b\n")[1]), 1)


class Normalizacion(unittest.TestCase):
    def test_rutas_generadas(self):
        for variante in ("out/gen-s10", "out/gen", "out/gen-s9p"):
            with self.subTest(variante):
                self.assertEqual(ca.relative(f"{RAIZ}/{variante}/client/gen_x.c"), "out/gen/client/gen_x.c")

    def test_ruta_propia(self):
        self.assertEqual(ca.relative(f"{RAIZ}/lib/lx/lx.c"), "lib/lx/lx.c")

    def test_codigo_propio(self):
        for ruta, esperado in (("lib/lx/lx.c", True), ("test/lx/test_lx.c", True), ("out/gen-s3/client/a.c", True),
                               ("kernel/seL4/src/a.c", False), ("out/build-B/x.c", False), ("out/test-lx/a.c", False)):
            with self.subTest(ruta):
                self.assertEqual(ca.project_file(f"{RAIZ}/{ruta}"), esperado)
        self.assertFalse(ca.project_file("/usr/include/stdio.h"))


class Herramientas(unittest.TestCase):
    """Negative control: each tool reports a seeded defect and stays quiet on clean code."""

    def setUp(self):
        self.dir = Path(tempfile.mkdtemp(dir=RAIZ / "out", prefix="gen-prueba-analisis-"))

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def fuente(self, texto):
        ruta = self.dir / "prueba.c"
        ruta.write_text(texto)
        return ruta

    def fanalyzer(self, texto):
        ruta = self.fuente(texto)
        return ca.run_fanalyzer((str(self.dir), str(ruta), "gcc", []))

    def cppcheck(self, texto):
        ruta = self.fuente(texto)
        db = self.dir / "compile_commands.json"
        db.write_text(json.dumps([{"directory": str(self.dir), "file": str(ruta),
                                   "command": shlex.join(["gcc", "-c", str(ruta)])}]))
        return ca.cppcheck_run(db)

    def test_fanalyzer_detecta_doble_liberacion(self):
        hallazgos, fallo = self.fanalyzer(DOBLE_LIBERACION)
        self.assertIsNone(fallo)
        self.assertEqual([h[2] for h in hallazgos], ["-Wanalyzer-double-free"])

    def test_fanalyzer_codigo_limpio(self):
        self.assertEqual(self.fanalyzer(LIMPIO), ([], None))

    def test_fanalyzer_informa_si_no_compila(self):
        hallazgos, fallo = self.fanalyzer("int f(void) { return x; }\n")
        self.assertIsNotNone(fallo)

    def test_cppcheck_detecta_indice_fuera_de_limites(self):
        self.assertEqual({h[2] for h in self.cppcheck(LIMITE)}, {"arrayIndexOutOfBounds"})

    def test_cppcheck_codigo_limpio(self):
        self.assertEqual(self.cppcheck(LIMPIO), [])

    def test_cppcheck_estilo_no_bloquea(self):
        self.assertEqual(self.cppcheck(SOLO_ESTILO), [])


if __name__ == "__main__":
    unittest.main()
