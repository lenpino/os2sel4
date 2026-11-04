"""Test of D-245: stubgen.escribir writes a file only if its content changed
(the modification time of the others stays), removes the files that are no
longer generated and the directories left empty, and produces the same bytes
as a write into an empty directory."""

import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import stubgen  # noqa: E402


def contenido(raiz):
    return {str(p.relative_to(raiz)): p.read_bytes() for p in Path(raiz).rglob("*") if p.is_file()}


class Incremental(unittest.TestCase):
    def test_igual_que_en_un_directorio_vacio(self):
        archivos = {"a.h": "uno\n", "sub/b.c": "dos á\n"}
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp, "out")
            stubgen.escribir(out, archivos)
            self.assertEqual(contenido(out), {k: v.encode("utf-8") for k, v in archivos.items()})

    def test_solo_escribe_lo_que_cambio(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp, "out")
            stubgen.escribir(out, {"a.h": "uno\n", "b.h": "dos\n"})
            # An old modification time shows whether a file is rewritten.
            for nombre in ("a.h", "b.h"):
                os.utime(out / nombre, (1_000_000, 1_000_000))
            stubgen.escribir(out, {"a.h": "uno\n", "b.h": "tres\n"})
            self.assertEqual((out / "a.h").stat().st_mtime, 1_000_000)
            self.assertNotEqual((out / "b.h").stat().st_mtime, 1_000_000)
            self.assertEqual((out / "b.h").read_text(), "tres\n")

    def test_borra_lo_que_ya_no_se_genera(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp, "out")
            stubgen.escribir(out, {"a.h": "uno\n", "sub/hondo/b.h": "dos\n", "sub/c.h": "tres\n"})
            stubgen.escribir(out, {"a.h": "uno\n"})
            self.assertEqual(sorted(contenido(out)), ["a.h"])
            self.assertFalse((out / "sub").exists())


if __name__ == "__main__":
    unittest.main()
