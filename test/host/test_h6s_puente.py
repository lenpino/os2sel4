"""Host tests of the timing file of the COM1 bridge (I-2, scripts/h6s_puente.py)."""

import io
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))

import h6s_puente as p  # noqa: E402


class Reloj:
    """A clock that returns the times of a list, in seconds."""

    def __init__(self, *tiempos):
        self.tiempos = list(tiempos)

    def __call__(self):
        return self.tiempos.pop(0)


def tiempos(*t):
    f = io.StringIO()
    return f, p.Tiempos(f, reloj=Reloj(*t), inicio="2026-12-17T00:00:00Z")


class Tiempos(unittest.TestCase):
    def test_header(self):
        f, _ = tiempos(10.0)
        self.assertEqual(f.getvalue(),
                         "puente-tiempos reloj=monotonic unidad=us hueco_us=20000 inicio=2026-12-17T00:00:00Z\n")

    def test_short_gaps_are_not_written(self):
        f, t = tiempos(10.0, 10.001, 10.006, 10.026)
        for n in (0, 5, 0):
            t.lectura(n)
        t.resumen()
        lineas = f.getvalue().splitlines()
        self.assertEqual(len(lineas), 2)
        self.assertEqual(lineas[1], "resumen lecturas=3 bytes=5 hueco_max_us=20000 hueco_max_hasta_us=26000")

    def test_long_gap(self):
        f, t = tiempos(10.0, 10.001, 10.5)
        t.lectura(0)
        t.lectura(3)
        t.resumen()
        lineas = f.getvalue().splitlines()
        self.assertEqual(lineas[1], "hueco desde_us=1000 hasta_us=500000 us=499000")
        self.assertEqual(lineas[2], "resumen lecturas=2 bytes=3 hueco_max_us=499000 hueco_max_hasta_us=500000")

    def test_send(self):
        f, t = tiempos(10.0, 10.25, 10.2625)
        t.envio("H6S carga linea listo", t.ahora(), t.ahora(), 2001)
        self.assertEqual(f.getvalue().splitlines()[1],
                         'envio marca="H6S carga linea listo" inicio_us=250000 fin_us=262500 '
                         "duracion_us=12500 bytes=2001")

    def test_summary_without_reads(self):
        f, t = tiempos(10.0)
        t.resumen()
        self.assertEqual(f.getvalue().splitlines()[1],
                         "resumen lecturas=0 bytes=0 hueco_max_us=0 hueco_max_hasta_us=0")

    def test_lines_are_flushed(self):
        class Contador(io.StringIO):
            flushes = 0

            def flush(self):
                Contador.flushes += 1
                super().flush()

        f = Contador()
        t = p.Tiempos(f, reloj=Reloj(1.0, 1.0, 1.1), inicio="x")
        t.lectura(0)
        t.lectura(0)
        self.assertEqual(Contador.flushes, 2)


if __name__ == "__main__":
    unittest.main()
