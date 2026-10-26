"""Host tests of the summary of the latency of the load in the loop
(scripts/latencia.py; Spec ST, R6; D-201)."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))

import latencia as l  # noqa: E402

LOG = """\
os2: medida exec SYSINFQ.EXE us=2027\r
os2: medida exec HELLO.EXE us=3960\r
os2: medida exec HELLO.EXE us=1964\r
os2: medida query_sysinfo pid=16 recepcion_ns=959374924 espera_max_us=6003 atencion_us=13\r
monitor: medida query_sysinfo pid=16 envio_ns=959359791\r
os2: medida query_sysinfo pid=15 recepcion_ns=971357334 espera_max_us=19981 atencion_us=11\r
os2: medida query_sysinfo pid=16 recepcion_ns=980000000 espera_max_us=26000 atencion_us=9\r
monitor: medida query_sysinfo pid=15 envio_ns=971335768\r
monitor: medida query_sysinfo pid=16 envio_ns=979990000\r
"""


class Latencia(unittest.TestCase):
    def test_medidas(self):
        m = l.medidas(LOG)
        self.assertEqual(m["exec"], [2027, 3960, 1964])
        self.assertEqual(m["espera_max"], [6003, 19981, 26000])
        self.assertEqual(m["atencion"], [13, 11, 9])
        # Every send pairs with the reception of its pid, in order.
        self.assertEqual(m["espera_cola"], [15, 21, 10])

    def test_envio_sin_recepcion(self):
        self.assertEqual(l.medidas("monitor: medida query_sysinfo pid=3 envio_ns=10\n")["espera_cola"], [])

    def test_sin_medidas(self):
        self.assertFalse(any(l.medidas("S1 OK B\n").values()))


if __name__ == "__main__":
    unittest.main()
