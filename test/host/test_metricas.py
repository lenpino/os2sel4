"""Tests of the metrics script of N2 (Spec SQ, R5; D-233): line counting, the
comparison with the previous file and the cost taken from a baseline. The
script only measures, so there is no negative control; these tests protect
the arithmetic."""

import shutil
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "scripts"))
import metricas as m  # noqa: E402


class Lineas(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp(dir=RAIZ / "out", prefix="gen-prueba-metricas-"))

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def cuenta(self, nombre, texto):
        (self.dir / nombre).write_text(texto)
        return m.count_lines(str((self.dir / nombre).relative_to(RAIZ)))

    def test_c_sin_comentarios_ni_blancos(self):
        self.assertEqual(self.cuenta("a.c", "/* c\n c */\n\nint x; // c\n\n// solo\nint f(void)\n{\n}\n"), 4)

    def test_python_sin_comentarios_ni_blancos(self):
        self.assertEqual(self.cuenta("a.py", "# c\n\nx = 1\n  # d\ny = 2\n"), 2)

    def test_componente(self):
        self.assertEqual([m.component(p) for p in ("lib/lx/lx.c", "servers/os2/os2.c", "monitor/monitor.c",
                                                   "roottask/arch/x86_64/arch.c", "scripts/ci.sh")],
                         ["lib/lx", "servers/os2", "monitor", "roottask", "scripts"])


class Exclusiones(unittest.TestCase):
    def test_review_no_cuenta_como_codigo(self):
        self.assertFalse([f for f in m.tracked_files() if f.startswith("test/review/")])

    def test_review_no_corre_con_cobertura(self):
        dirs = {mk.parent.name for mk in m.makefiles_de_pruebas()}
        self.assertNotIn("review", dirs)
        self.assertIn("os2sem", dirs)


class Comparacion(unittest.TestCase):
    def test_diferencias_y_nuevos(self):
        ahora = {"lineas": {"a": 10, "b": 5}, "x": {"y": 2}, "texto": "z"}
        antes = {"lineas": {"a": 8, "b": 5}}
        self.assertEqual(m.compare(ahora, antes), ["lineas.a: 8 -> 10", "x.y: nuevo (2)"])

    def test_sin_cambios(self):
        self.assertEqual(m.compare({"a": {"b": 1}}, {"a": {"b": 1}}), [])


if __name__ == "__main__":
    unittest.main()
