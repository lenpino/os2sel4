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
        self.assertIn("uint64_t *file", h)


if __name__ == "__main__":
    unittest.main()
