"""Host tests of the summary of the latency of the load of a child
(scripts/latencia_h7.py; Spec H7, R2; D-201, D-286, D-289, 5)."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))

import latencia_h7 as l  # noqa: E402

PARTES = " proc=1/100000 vmctl=10/300000 ventana=4/50000 task=2/40000 hold=2/30000 existe=1/10000 objetos=3/20000"
LOG = (
    # Two loads of the parent 1: 1.0 to 2.0 ms (line until 2.4) and 3.0 to 4.5 ms (line until 5.0).
    "os2: medida execpgm CARGALAT.EXE pid=9 padre=1 seq=1 inicio_ns=1000000 fin_ns=2000000 "
    "tras_log_ns=2400000 arranque_ns=2600000 retenciones=2" + PARTES + "\r\n"
    "os2: medida execpgm CARGALAT.EXE pid=10 padre=1 seq=2 inicio_ns=3000000 fin_ns=4500000 "
    "tras_log_ns=5000000 arranque_ns=5300000 retenciones=2" + PARTES + "\r\n"
    "os2: medida query_sysinfo pid=9 seq=1 recepcion_ns=2500000 atencion_ns=12000\r\n"
    "os2: medida query_sysinfo pid=9 seq=2 recepcion_ns=5010000 atencion_ns=14000\r\n"
    "os2: medida query_sysinfo pid=9 seq=3 recepcion_ns=5020000 atencion_ns=13000\r\n"
    "os2: medida query_sysinfo pid=9 seq=4 recepcion_ns=6000000 atencion_ns=13000\r\n"
    "os2: medida perdidas=0 impresion_ns=2500000\r\n"
    # The monitor of the parent and of the querying process, in another order.
    "monitor: medida query_sysinfo pid=9 seq=3 envio_ns=4700000\r\n"
    "monitor: medida query_sysinfo pid=9 seq=1 envio_ns=2490000\r\n"
    "monitor: medida query_sysinfo pid=9 seq=2 envio_ns=3200000\r\n"
    "monitor: medida perdidas=0\r\n"
    "monitor: medida exec_pgm pid=1 seq=2 envio_ns=2980000\r\n"
    "monitor: medida exec_pgm pid=1 seq=1 envio_ns=990000\r\n"
)


class LatenciaH7(unittest.TestCase):
    def test_medidas(self):
        m, retenciones, n, perdidas = l.medidas(LOG)
        self.assertEqual(n, 2)
        self.assertEqual(retenciones, [2])
        self.assertEqual(m["carga_os2"], [1000, 1500])
        self.assertEqual(m["log_execpgm"], [400, 500])
        self.assertEqual(m["cola_exec"], [10, 20])
        self.assertEqual(m["carga_completa"], [1610, 2320])
        # seq 2 was sent during the second load; seq 3 during its line; seq 1 outside.
        self.assertEqual(m["retraso_carga"], [1810])
        self.assertEqual(m["retraso_log"], [320])
        self.assertEqual(m["retraso_fuera"], [10])
        self.assertEqual(m["atencion"], [12, 14, 13, 13])
        self.assertEqual(m["parte_hold"], [30, 30])
        self.assertEqual(m["parte_resto"], [450, 950])
        self.assertEqual(m["impresion"], [2500])
        # seq 4 of the queries has no send: one sample lost.
        self.assertEqual(perdidas, 1)

    def test_huecos(self):
        # Sends of seq 1, 2 and 3 at 2.49, 3.2 and 4.7 ms: both gaps overlap the second load
        # (3.0 to 5.0 ms with its line); no gap without a load, so no estimated delay.
        m, _, _, _ = l.medidas(LOG)
        self.assertEqual(m["hueco_carga"], [710, 1500])
        self.assertEqual(m["hueco_sin"], [])
        self.assertEqual(m["retraso_hueco"], [])
        # Two more sends: 4.7 to 6.0 ms still overlaps the second load; 6.0 to 6.1 ms is the base.
        log = LOG + ("monitor: medida query_sysinfo pid=9 seq=4 envio_ns=6000000\r\n"
                     "monitor: medida query_sysinfo pid=9 seq=5 envio_ns=6100000\r\n")
        m, _, _, _ = l.medidas(log)
        self.assertEqual(m["hueco_carga"], [710, 1500, 1300])
        self.assertEqual(m["hueco_sin"], [100])
        self.assertEqual(m["retraso_hueco"], [610, 1400, 1200])

    def test_linea_perdida_no_corre_el_emparejamiento(self):
        # Without the send of seq 1 of the parent, the second load keeps its own send.
        log = LOG.replace("monitor: medida exec_pgm pid=1 seq=1 envio_ns=990000\r\n", "")
        m, _, _, perdidas = l.medidas(log)
        self.assertEqual(m["cola_exec"], [20])
        self.assertEqual(m["carga_completa"], [2320])
        self.assertEqual(perdidas, 2)

    def test_perdidas_de_los_bufferes(self):
        log = LOG.replace("os2: medida perdidas=0", "os2: medida perdidas=3").replace(
            "monitor: medida perdidas=0", "monitor: medida perdidas=2")
        self.assertEqual(l.medidas(log)[3], 6)

    def test_sin_cargas(self):
        self.assertEqual(l.medidas("os2: fin\n")[2], 0)

    def test_resumen(self):
        self.assertEqual(l.resumen([1, 2, 3, 4, 5]), "n=5 min=1 q1=2 mediana=3 q3=4 max=5 us")
        self.assertEqual(l.resumen([7]), "n=1 min=7 q1=7 mediana=7 q3=7 max=7 us")


if __name__ == "__main__":
    unittest.main()
