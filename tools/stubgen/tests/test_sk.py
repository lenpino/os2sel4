"""Tests of the stubgen change of Spec SK, R1 (D-214): the function a server
implements for an operation of core/ is kal42_ipc_<service>_<op>, also for the
core/ services of a test IDL; the operations of os2/ keep <service>_<op>, and
the client, _defer/_reply and the demultiplexer keep their gen_ names (D-214,
4). On the code generated from the example IDL of test/host/ejemplo/."""

import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]
STUBGEN = RAIZ / "tools" / "stubgen" / "stubgen.py"
EJEMPLO = RAIZ / "test" / "host" / "ejemplo"
sys.path.insert(0, str(RAIZ / "tools" / "stubgen"))

import modelo  # noqa: E402

# Declaration of an implementation in a gen_<service>_demux.h.
IMPL = re.compile(r"^\S.*?\b(\w+)\(const struct gen_caller \*caller", re.M)


class Nombres(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()
        cls.gen = Path(cls.tmp, "gen")
        subprocess.run([sys.executable, str(STUBGEN), "--idl", str(EJEMPLO / "idl"), "--api", str(EJEMPLO / "api"),
                        "--out", str(cls.gen)], check=True)
        cls.m = modelo.cargar(EJEMPLO / "idl", EJEMPLO / "api")

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp)

    def test_implementaciones_por_capa(self):
        capa = {s.nombre: s.capa for s in self.m.servicios}
        vistos = set()
        for h in self.gen.glob("servers/*/gen_*_demux.h"):
            servicio = h.name[len("gen_"):-len("_demux.h")]
            nombres = [n for n in IMPL.findall(h.read_text()) if not n.startswith("gen_")]  # _defer, demux
            self.assertTrue(nombres, h)
            for n in nombres:
                if capa[servicio] == "core":
                    self.assertTrue(n.startswith(f"kal42_ipc_{servicio}_"), f"{h.name}: {n}")
                else:
                    self.assertTrue(n.startswith(f"{servicio}_"), f"{h.name}: {n}")
            vistos.add(capa[servicio])
        self.assertEqual(vistos, {"core", "os2"})

    def test_el_demultiplexor_llama_a_la_implementacion(self):
        c = (self.gen / "servers" / "proc" / "gen_turno_demux.c").read_text()
        self.assertIn("kal42_ipc_turno_tomar(caller, ", c)
        self.assertNotRegex(c, r"(?<!kal42_ipc_)\bturno_tomar\(caller")
        c = (self.gen / "servers" / "pers" / "gen_os2proc_demux.c").read_text()
        self.assertIn("os2proc_exit(caller, ", c)
        self.assertNotIn("kal42_ipc_", c)

    def test_gen_sin_cambio(self):
        h = (self.gen / "servers" / "proc" / "gen_turno_demux.h").read_text()
        self.assertIn("gen_token_t gen_turno_tomar_defer(", h)
        self.assertIn("void gen_turno_tomar_reply(", h)
        self.assertIn("int gen_turno_demux(", h)
        for cliente in self.gen.glob("client/gen_*_client.h"):
            self.assertNotIn("kal42_", cliente.read_text(), cliente.name)
        self.assertIn("gen_io_write(", (self.gen / "client" / "gen_io_client.h").read_text())


if __name__ == "__main__":
    unittest.main()
