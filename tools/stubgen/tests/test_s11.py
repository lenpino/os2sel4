"""Tests of the stubgen changes of Spec S11: [limits] window_bits, the server
key window, the constants and the checks of the transfer windows (D-221,
D-222). They run on the real idl/, api/ and servers.toml, changing one thing
per test."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

RAIZ = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(RAIZ / "tools" / "stubgen"))

import modelo  # noqa: E402

LIMITS = "max_handles = 256            # handle indices per process: 0 .. 255 (D-124)\n"


def generar(*cambios):
    """Runs stubgen on a copy of idl/ and api/; returns (code, stderr, gen_cspace.h, boot table).
    A change (file, None, None) removes the file."""
    with tempfile.TemporaryDirectory() as tmp:
        for d in ("idl", "api"):
            shutil.copytree(RAIZ / d, Path(tmp, d))
        for archivo, viejo, nuevo in cambios:
            ruta = Path(tmp, archivo)
            if viejo is None:   # the file goes away
                ruta.unlink()
                continue
            texto = ruta.read_text()
            assert viejo in texto, "el cambio no se aplica"
            ruta.write_text(texto.replace(viejo, nuevo, 1))
        r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", "--out", "out"], cwd=tmp, capture_output=True, text=True)
        h = c = ""
        if r.returncode == 0:
            h = Path(tmp, "out/include/gen_cspace.h").read_text()
            c = Path(tmp, "out/roottask/gen_boot_table.c").read_text()
    return r.returncode, r.stderr.strip(), h, c


class VentanaLimites(unittest.TestCase):
    def test_produccion(self):
        codigo, err, h, c = generar()
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_WINDOW_BITS 14", h)
        # console and files (Spec S12, R2), since Spec H7 (R2; D-290), os2, and since R4, pipes.
        self.assertIn("#define GEN_WINDOW_N 4", h)
        self.assertIn("#define GEN_WINDOW_SERVERS { 1, 3, 9, 10 }", h)
        self.assertIn("#define GEN_WINDOW_TASK_BASE 0x1200000000ull", h)
        self.assertIn("#define GEN_WINDOW_SERVER_BASE 0x6000000000ull", h)
        self.assertIn("#define GEN_WINDOW_STEP 0x20000ull", h)
        self.assertIn("#define GEN_SLOT_WINDOW_VSPACE(id) (576 + (id))", h)
        self.assertIn(".window = 1,", c)

    def test_window_bits_16(self):
        codigo, err, h, _ = generar(("idl/servers.toml", "window_bits = 14", "window_bits = 16"))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_WINDOW_BITS 16", h)

    def test_window_bits_fuera_de_rango(self):
        for n in (11, 17):
            codigo, err, _, _ = generar(("idl/servers.toml", "window_bits = 14", f"window_bits = {n}"))
            self.assertEqual(codigo, 1, n)
            self.assertIn("limits.window_bits", err)

    def test_sin_window(self):
        # io.read (Spec S12, R1) goes back to a single message of at most 440 bytes.
        # The console and files (Spec S12, R2) lose the window, and the console
        # the text service, whose cells go by the window (Spec H6, R5), with its
        # map TEXT32 (R7) and, since Spec H6b (R6), the 16-bit maps; files.read
        # (Spec H10, H10a) goes back to the message as io.read. Only os2
        # keeps it, for os2proc.exec_pgm (Spec H7, R2; D-290).
        codigo, err, h, _ = generar(("idl/core/text.toml", None, None), ("api/text32.toml", None, None),
                                    ("api/viocalls.toml", None, None), ("api/kbdcalls.toml", None, None),
                                    ("idl/servers.toml", "window = true ", "window = false "),
                                    ("idl/servers.toml", "window = true ", "window = false "),
                                    ("idl/servers.toml", "window = true ", "window = false "),   # pipes (Spec H7, R4)
                                    ("idl/core/io.toml", ", window = true", ""),
                                    ("idl/core/io.toml", 'fragment = { sum = "n", total = "total", offset = "chunk_off" }\n', ""),
                                    ("idl/core/io.toml", 'max = 65536, window = true, count = "n"', "max = 440"),
                                    # files.read (Spec H10, H10a): the same as io.read.
                                    ("idl/core/files.toml", 'max = 65536, window = true, count = "n"', "max = 440"))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_WINDOW_N 1", h)
        self.assertIn("#define GEN_WINDOW_SERVERS { 1 }", h)

    def test_window_no_booleano(self):
        codigo, err, _, _ = generar(("idl/servers.toml", "window = true ", "window = 1 "))
        self.assertEqual(codigo, 1)
        self.assertIn("window", err)


class Xfer(unittest.TestCase):
    """Spec S11, R2 (D-223): xfer, proclife and the place of memory in proclife."""

    def test_window_sin_xfer(self):
        codigo, err, _, _ = generar(("idl/servers.toml", 'implements = ["io", "objref", "xfer", "proclife", "interrupt"]',
                                     'implements = ["io", "objref", "proclife", "interrupt"]'))
        self.assertEqual(codigo, 1)
        self.assertIn("implementa xfer", err)

    def test_window_sin_proclife(self):
        codigo, err, _, _ = generar(("idl/servers.toml", 'implements = ["io", "objref", "xfer", "proclife", "interrupt"]\nexit_order = 3               # before memory (Spec S11, D-223)\n',
                                     'implements = ["io", "objref", "xfer", "interrupt"]\n'))
        self.assertEqual(codigo, 1)
        self.assertIn("implementa proclife", err)

    def test_memoria_no_al_final(self):
        # Memory is 5 since Spec H7, R4 (D-295, 3): the console after it.
        codigo, err, _, _ = generar(("idl/servers.toml", "exit_order = 3               # before memory", "exit_order = 6               # before memory"))
        self.assertEqual(codigo, 1)
        self.assertIn("última en proclife", err)

    def test_orden_de_salida_con_memoria_al_final(self):
        with tempfile.TemporaryDirectory() as tmp:
            for d in ("idl", "api"):
                shutil.copytree(RAIZ / d, Path(tmp, d))
            subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", "--out", "out"], cwd=tmp, capture_output=True, text=True, check=True)
            tabla = Path(tmp, "out/servers/proc/gen_proc_table.c").read_text()
        orden = tabla[tabla.index("gen_proclife_order"):]
        self.assertLess(orden.index("GEN_SERVER_CONSOLE"), orden.index("GEN_SERVER_MEMORY"))


class VentanaIdl(unittest.TestCase):
    """Spec S11, R3 (D-224): the window key of a bytes field."""

    def test_salida_sin_count(self):
        toml = """
[service]
name = "pruebasal"
id = 40
server = "console"

[[op]]
name = "leer"
id = 1
reply = true
errors = []
out = [
  { name = "buf", type = "bytes", max = 100000, window = true },
  { name = "n", type = "u32" },
]
"""
        codigo, err = self.con_toml(toml)
        self.assertEqual(codigo, 1)
        self.assertIn("campo de cantidad", err)

    def test_window_en_capa_os2(self):
        toml = """
[service]
name = "pruebaos2"
id = 41
server = "personality"

[[op]]
name = "leer"
id = 1
reply = true
errors = []
in = [
  { name = "buf", type = "bytes", max = 100000, window = true },
]
"""
        codigo, err = self.con_toml(toml, capa="os2")
        self.assertEqual(codigo, 1)
        self.assertIn("window solo se admite en core", err)

    def test_window_en_api_local(self):
        import textwrap
        with tempfile.TemporaryDirectory() as tmp:
            for d in ("idl", "api"):
                shutil.copytree(RAIZ / d, Path(tmp, d))
            api = Path(tmp, "api/doscalls.toml").read_text()
            api = api.replace('[dll]\nname = "DOSCALLS"', textwrap.dedent("""\
                [[export]]
                ordinal = 777
                name = "Ptest"
                kind = "local"
                impl = "x"
                source = "x"
                params = [{ name = "p", type = "ptr", dir = "in", size = 4, window = true }]

                [dll]
                name = "DOSCALLS\""""))
            Path(tmp, "api/doscalls.toml").write_text(api)
            r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                                "api"], cwd=tmp, capture_output=True, text=True)
        self.assertEqual(r.returncode, 1)
        self.assertIn("clave desconocida", r.stderr)

    def test_servidor_de_op_sin_window(self):
        toml = """
[service]
name = "pruebasw"
id = 42
server = "objects"

[[op]]
name = "w"
id = 1
reply = true
errors = []
in = [
  { name = "buf", type = "bytes", max = 100000, window = true },
]
"""
        codigo, err = self.con_toml(toml)
        self.assertEqual(codigo, 1)
        self.assertIn("no tiene window", err)

    def test_window_fragment_y_umbral(self):
        toml = """
[service]
name = "pruebaok"
id = 43
server = "console"

[[op]]
name = "lee"
id = 1
reply = true
fragment = { sum = "n" }
errors = []
out = [
  { name = "buf", type = "bytes", max = 100000, window = true, count = "n" },
  { name = "n", type = "size" },
]
"""
        codigo, err = self.con_toml(toml)
        self.assertEqual((codigo, err), (0, ""))
        codigo, err, h, _ = generar(("idl/servers.toml", "window_threshold = 440", "window_threshold = 100"))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_WINDOW_THRESHOLD 100u", h)

    def test_fragment_salida_sum_distinto_de_count(self):
        toml = """
[service]
name = "pruebafr"
id = 44
server = "console"

[[op]]
name = "lee"
id = 1
reply = true
fragment = { sum = "m" }
errors = []
out = [
  { name = "buf", type = "bytes", max = 100000, window = true, count = "n" },
  { name = "n", type = "size" },
  { name = "m", type = "size" },
]
"""
        codigo, err = self.con_toml(toml)
        self.assertEqual(codigo, 1)
        self.assertIn("sum", err)

    @staticmethod
    def con_toml(toml, capa="core"):
        with tempfile.TemporaryDirectory() as tmp:
            for d in ("idl", "api"):
                shutil.copytree(RAIZ / d, Path(tmp, d))
            Path(tmp, f"idl/{capa}/prueba.toml").write_text(toml)
            r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                                "api"], cwd=tmp, capture_output=True, text=True)
        return r.returncode, r.stderr.strip()


class Solapes(unittest.TestCase):
    def test_rangos(self):
        srv = mock.Mock(max_threads=16, max_tasks=64)
        rangos = modelo.rangos_ventanas(srv)
        self.assertEqual(rangos[0][1:], (0x12_0000_0000, 0x12_0020_0000))
        self.assertEqual(rangos[1][1:], (0x60_0000_0000, 0x60_0800_0000))

    def test_solape_rechazado(self):
        srv = mock.Mock(max_threads=16, max_tasks=64, archivo="servers.toml")
        with mock.patch.object(modelo, "REGIONES_OCUPADAS", [("x", 0x12_0000_0000, 0x12_0000_1000)]):
            with self.assertRaises(modelo.ErrorEsquema) as e:
                modelo._verificar_ventanas(srv)
        self.assertIn("se solapan", str(e.exception))

    def test_produccion_sin_solape(self):
        srv = mock.Mock(max_threads=16, max_tasks=256, archivo="servers.toml")
        modelo._verificar_ventanas(srv)


if __name__ == "__main__":
    unittest.main()
