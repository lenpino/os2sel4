"""Tests of the names of the ranges of ioports (maintenance after H8, pending
5 of its close): stubgen defines GEN_SLOT_IOPORT_<SERVER>_<FIRST PORT> for
every range of every server, as GEN_SLOT_IOPORT_RANGE(<position>), so that
a backend finds its ports by what they are, whatever the order of the
ranges in servers.toml. They run on the real idl/ and api/ with the
servers.toml of production and of the images of H8."""

import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]
NOMBRE = re.compile(r"^#define (GEN_SLOT_IOPORT_[A-Z0-9_]+_[0-9A-F]+) GEN_SLOT_IOPORT_RANGE\((\d+)\)$", re.M)


def generar(servers=None, cambio=None):
    """Runs stubgen on a copy of idl/ and api/ with SERVERS (a servers.toml
    of the repository, or the one of idl/) and an optional change (old, new)
    to it; returns (code, stderr, {name: position}, gen_cspace.h)."""
    with tempfile.TemporaryDirectory() as tmp:
        for d in ("idl", "api"):
            shutil.copytree(RAIZ / d, Path(tmp, d))
        args = []
        if servers is not None:
            ruta = Path(tmp, "servers.toml")
            texto = (RAIZ / servers).read_text()
            if cambio:
                assert cambio[0] in texto, "el cambio no se aplica"
                texto = texto.replace(cambio[0], cambio[1], 1)
            ruta.write_text(texto)
            args = ["--servers", "servers.toml"]
        r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", *args, "--out", "out"], cwd=tmp, capture_output=True, text=True)
        h = Path(tmp, "out/include/gen_cspace.h").read_text() if r.returncode == 0 else ""
    return r.returncode, r.stderr.strip(), {n: int(k) for n, k in NOMBRE.findall(h)}, h


class NombresDeRangos(unittest.TestCase):
    def test_produccion(self):
        codigo, err, nombres, h = generar()
        self.assertEqual((codigo, err), (0, ""))
        self.assertEqual(nombres, {"GEN_SLOT_IOPORT_TIME_40": 0, "GEN_SLOT_IOPORT_TIME_61": 1,
                                   "GEN_SLOT_IOPORT_CONSOLE_3F8": 0})
        # The names come after the macro they use.
        self.assertLess(h.index("#define GEN_SLOT_IOPORT_RANGE(i)"), h.index("#define GEN_SLOT_IOPORT_TIME_40"))

    def test_h8v_y_h8t_con_com1_primero(self):
        _, _, nombres, _ = generar("test/h8v/servers.toml")
        self.assertEqual({n: k for n, k in nombres.items() if "CONSOLE" in n},
                         {"GEN_SLOT_IOPORT_CONSOLE_3F8": 0, "GEN_SLOT_IOPORT_CONSOLE_3D4": 1})
        _, _, nombres, _ = generar("test/h8t/servers.toml")
        self.assertEqual({n: k for n, k in nombres.items() if "CONSOLE" in n},
                         {"GEN_SLOT_IOPORT_CONSOLE_3F8": 0, "GEN_SLOT_IOPORT_CONSOLE_3D4": 1,
                          "GEN_SLOT_IOPORT_CONSOLE_60": 2, "GEN_SLOT_IOPORT_CONSOLE_64": 3})

    def test_h8i_sin_com1(self):
        # Without COM1 the same names point to other positions: the backends do not change.
        _, _, nombres, _ = generar("test/h8i/servers.toml")
        self.assertEqual({n: k for n, k in nombres.items() if "CONSOLE" in n},
                         {"GEN_SLOT_IOPORT_CONSOLE_3D4": 0, "GEN_SLOT_IOPORT_CONSOLE_60": 1,
                          "GEN_SLOT_IOPORT_CONSOLE_64": 2})

    def test_orden_indiferente(self):
        # The same ranges in another order: each name follows its range.
        _, _, nombres, _ = generar("test/h8t/servers.toml", (
            "ioports = [[0x3F8, 0x3FF], [0x3D4, 0x3D5], [0x60, 0x60], [0x64, 0x64]]",
            "ioports = [[0x64, 0x64], [0x60, 0x60], [0x3F8, 0x3FF], [0x3D4, 0x3D5]]"))
        self.assertEqual({n: k for n, k in nombres.items() if "CONSOLE" in n},
                         {"GEN_SLOT_IOPORT_CONSOLE_64": 0, "GEN_SLOT_IOPORT_CONSOLE_60": 1,
                          "GEN_SLOT_IOPORT_CONSOLE_3F8": 2, "GEN_SLOT_IOPORT_CONSOLE_3D4": 3})

    def test_sin_rango_no_hay_nombre(self):
        # A server without the range has no name for it: a backend that needs it does not compile.
        _, _, nombres, _ = generar("test/h8t/servers.toml", (
            "ioports = [[0x3F8, 0x3FF], [0x3D4, 0x3D5], [0x60, 0x60], [0x64, 0x64]]",
            "ioports = [[0x3F8, 0x3FF], [0x3D4, 0x3D5]]"))
        self.assertNotIn("GEN_SLOT_IOPORT_CONSOLE_60", nombres)
        self.assertNotIn("GEN_SLOT_IOPORT_CONSOLE_64", nombres)


if __name__ == "__main__":
    unittest.main()
