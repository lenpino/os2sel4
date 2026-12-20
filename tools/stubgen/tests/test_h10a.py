"""Tests of the stubgen changes of Spec H10, H10a (D-343, 1 to 3, and its
precision of 17 December 2026): the operation files.read, with its output by
the window, and the outputs of files.hold; and the negative test of D-343 (3):
a call from files to os2 is refused, so the call graph stays acyclic. They run
on the real idl/ and api/, changing one thing per test."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]
FILES = 'implements = ["io", "objref", "xfer", "proclife", "files"]\n'


def generar(*cambios, leer=()):
    """Runs stubgen on a copy of idl/ and api/ with replacements; returns (code, stderr, {file: text})."""
    with tempfile.TemporaryDirectory() as tmp:
        for d in ("idl", "api"):
            shutil.copytree(RAIZ / d, Path(tmp, d))
        for archivo, viejo, nuevo in cambios:
            ruta = Path(tmp, archivo)
            texto = ruta.read_text()
            assert viejo in texto, f"el cambio no se aplica: {viejo}"
            ruta.write_text(texto.replace(viejo, nuevo, 1))
        r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", "--out", "out"], cwd=tmp, capture_output=True, text=True)
        textos = {n: Path(tmp, "out", n).read_text() for n in leer} if r.returncode == 0 else {}
    return r.returncode, r.stderr.strip(), textos


class Grafo(unittest.TestCase):
    def test_files_no_llama_a_os2(self):
        # D-343 (3): os2 calls files, so files calling os2 closes a cycle.
        codigo, err, _ = generar(("idl/servers.toml", FILES, FILES + 'calls = ["os2"]\n'))
        self.assertNotEqual(codigo, 0)
        self.assertIn("ciclo en el grafo de llamadas", err)
        self.assertIn("os2", err)
        self.assertIn("files", err)

    def test_sin_cambios_genera(self):
        self.assertEqual(generar()[:2], (0, ""))


class Lectura(unittest.TestCase):
    def test_read_y_hold(self):
        codigo, err, t = generar(leer=("client/gen_files_client.h",))
        self.assertEqual((codigo, err), (0, ""))
        h = t["client/gen_files_client.h"]
        self.assertIn("gen_files_read(", h)
        self.assertIn("uint32_t *hold", h)
        self.assertIn("uint64_t *file, uint64_t *size", h)


LIBPATH = 'libpath = [".", "D:\\\\"]'   # since H10b, «.» first (D-344, 6)


class Configuracion(unittest.TestCase):
    """os2_module_space in [limits] and libpath of the personality (precision of D-343; D-343, 7)."""

    def test_reserva_y_libpath(self):
        codigo, err, t = generar(leer=("include/gen_cspace.h", "roottask/gen_boot_table.h",
                                       "roottask/gen_boot_table.c"))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_OS2_MODULE_SPACE 1048576u", t["include/gen_cspace.h"])
        self.assertIn("#define GEN_LIBPATH_N 2u", t["roottask/gen_boot_table.h"])
        self.assertIn('gen_libpath[GEN_LIBPATH_N + 1] = {\n    ".",\n    "D:\\\\",\n    0,\n};',
                      t["roottask/gen_boot_table.c"])

    def test_reserva_obligatoria_y_rango(self):
        codigo, err, _ = generar(("idl/servers.toml", "os2_module_space = 1048576", "#"))
        self.assertNotEqual(codigo, 0)
        self.assertIn("limits.os2_module_space", err)
        codigo, err, _ = generar(("idl/servers.toml", "os2_module_space = 1048576", "os2_module_space = 100"))
        self.assertNotEqual(codigo, 0)
        self.assertIn("limits.os2_module_space", err)

    def test_libpath_solo_raices(self):
        # Since H10b, «.» is the only relative entry (D-344, 6).
        for malo in ('libpath = ["E:\\\\LIB"]', 'libpath = ["/disk/"]', 'libpath = ["EE:\\\\"]',
                     'libpath = [".."]', 'libpath = [".\\\\"]', 'libpath = ["LIB"]'):
            codigo, err, _ = generar(("idl/servers.toml", LIBPATH, malo))
            self.assertNotEqual(codigo, 0, malo)
            self.assertIn("libpath[0]", err)

    def test_libpath_solo_en_la_personalidad(self):
        codigo, err, _ = generar(("idl/servers.toml", LIBPATH, "#"),
                                 ("idl/servers.toml", FILES, FILES + 'libpath = ["D:\\\\"]\n'))
        self.assertNotEqual(codigo, 0)
        self.assertIn("libpath solo se admite en el servidor con personality", err)

    def test_sin_libpath(self):
        codigo, err, t = generar(("idl/servers.toml", LIBPATH, "#"), leer=("roottask/gen_boot_table.h",))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_LIBPATH_N 0u", t["roottask/gen_boot_table.h"])


if __name__ == "__main__":
    unittest.main()
