"""Tests of the metrics script of N2 (Spec SQ, R5; D-233): line counting, the
comparison with the previous file and the cost measured in the serial logs of
the analyzed run (D-249, 10). The script only measures, so there is no negative
control; these tests protect the arithmetic."""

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


class Costo(unittest.TestCase):
    """D-249, 10: the cost is measured in the logs of the analyzed run, and a
    previous file without «registros» has it as not measured."""

    def setUp(self):
        self.dir = Path(tempfile.mkdtemp(dir=RAIZ / "out", prefix="gen-prueba-metricas-"))
        (self.dir / "B-s10a.com2.log").write_text(
            "S10A hilo costo tid=1 usuario=5 interno=5 tablas=2\n"
            "S10A hilo costo tid=2 usuario=5 interno=5 tablas=0\n")
        (self.dir / "B-s10w.com2.log").write_text(
            "os2: estadisticas vmctl=900,300,3\nos2: estadisticas vmctl=1187,13,2\n"
            "os2: estadisticas vmctl=900,300,3\nos2: estadisticas vmctl=1187,15,2\n"
            "os2: estadisticas vmctl=900,300,3\nos2: estadisticas vmctl=1187,13,2\n")

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def test_mide_en_los_registros_de_la_corrida(self):
        avisos = []
        c = m.costo(self.dir, avisos)
        self.assertEqual(avisos, [])
        self.assertEqual(c["registros"], str(self.dir.relative_to(RAIZ)))
        self.assertEqual((c["por_hilo"]["frames_usuario"], c["por_hilo"]["frames_internos"], c["por_hilo"]["tablas"]),
                         (5, 5, 0))
        self.assertEqual(c["por_espacio"]["frames_vmctl_usados"], {"B-s10w": 287})

    def test_sin_registros_avisa(self):
        avisos = []
        falta = self.dir / "no-existe"
        self.assertEqual(m.costo(falta, avisos), {"registros": str(falta.relative_to(RAIZ))})
        self.assertEqual(len(avisos), 2)

    def test_anterior_sin_medir_no_se_compara(self):
        ahora = {"costo": {"registros": "out/ci/serial", "por_hilo": {"frames_usuario": 5}}, "estilo": {"total": 2}}
        antes = {"costo": {"por_hilo": {"frames_usuario": 1}}, "estilo": {"total": 1}}
        self.assertEqual(m.compare(ahora, antes), ["estilo.total: 1 -> 2"])

    def test_anterior_medido_se_compara(self):
        ahora = {"costo": {"registros": "out/ci/serial", "por_hilo": {"frames_usuario": 5}}}
        antes = {"costo": {"registros": "out/ci/serial", "por_hilo": {"frames_usuario": 1}}}
        self.assertEqual(m.compare(ahora, antes), ["costo.por_hilo.frames_usuario: 1 -> 5"])


if __name__ == "__main__":
    unittest.main()
