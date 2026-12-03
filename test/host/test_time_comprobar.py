"""Host tests of the check of the time lines in COM2 (Spec ST, R2)."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))

import time_comprobar as t  # noqa: E402

TSC1 = "time: tsc hz=3312060651 bootinfo_mhz=3309 invariante=1"
TSC0 = "time: tsc hz=3312334472 bootinfo_mhz=3312 invariante=0"
IRQ2 = "time: irq pin=2 observada"


def log(*lineas):
    return "\r\n".join(("S1 OK B seL4=16.0.0 untypeds=93",) + lineas + ("S3 servidor memory listo",)) + "\r\n"


DESCARTE = "time: irq temprana descartada us=412"


class Time(unittest.TestCase):
    def test_b_invariante(self):
        self.assertIsNone(t.verificar(log(TSC1, IRQ2, t.LISTO), "B"))

    def test_a_con_aviso(self):
        self.assertIsNone(t.verificar(log(TSC0, t.AVISO, IRQ2, t.LISTO), "A"))

    def test_a_invariante_sin_aviso(self):
        self.assertIsNone(t.verificar(log(TSC1, IRQ2, t.LISTO), "A"))

    def test_aviso_sin_invariante_0(self):
        self.assertIn("aviso", t.verificar(log(TSC1, t.AVISO, IRQ2, t.LISTO), "A"))

    def test_invariante_0_sin_aviso(self):
        self.assertIn("aviso", t.verificar(log(TSC0, IRQ2, t.LISTO), "A"))

    def test_b_no_invariante(self):
        self.assertIn("invariante", t.verificar(log(TSC0, t.AVISO, IRQ2, t.LISTO), "B"))

    def test_otro_pin(self):
        self.assertIn("pin 0", t.verificar(log(TSC1, "time: irq pin=0 observada", t.LISTO), "B"))

    def test_sin_interrupcion(self):
        self.assertIn("irq", t.verificar(log(TSC1, "time: irq pin=2 sin interrupción en 100 ms", t.LISTO), "B"))

    def test_sin_calibracion(self):
        self.assertIn("tsc", t.verificar(log(IRQ2, t.LISTO), "B"))

    def test_hz_nulo(self):
        self.assertIn("nula", t.verificar(log("time: tsc hz=0 bootinfo_mhz=0 invariante=1", IRQ2, t.LISTO), "B"))

    def test_linea_extra(self):
        self.assertIn("inesperadas",
                      t.verificar(log(TSC1, IRQ2, "time: error de seL4 3 en el temporizador", t.LISTO), "B"))

    # Spec H6 (decision of the stop of R2): early interrupts dropped by the probe;
    # since the correction of 2 December 2026 the line carries the µs measured.
    def test_descartes_y_observada(self):
        self.assertIsNone(t.verificar(log(TSC1, DESCARTE, DESCARTE, IRQ2, t.LISTO), "B"))

    def test_descarte_y_sin_interrupcion(self):
        self.assertIn("irq", t.verificar(
            log(TSC1, DESCARTE, "time: irq pin=2 sin interrupción en 100 ms", t.LISTO), "B"))

    def test_descarte_despues_de_la_irq(self):
        self.assertIn("inesperadas", t.verificar(log(TSC1, IRQ2, DESCARTE, t.LISTO), "B"))

    def test_descarte_sin_us(self):
        self.assertIn("irq", t.verificar(log(TSC1, "time: irq temprana descartada", IRQ2, t.LISTO), "B"))

    def test_sin_listo(self):
        self.assertIn("inesperadas", t.verificar(log(TSC1, IRQ2), "B"))


if __name__ == "__main__":
    unittest.main()
