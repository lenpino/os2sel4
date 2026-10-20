"""Tests of R7 of Spec S0: aggregated summary of scripts/s0-dllscan.py over
synthetic LX modules (header, object table and entry table only)."""

import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

DLLSCAN = Path(__file__).resolve().parents[2] / "scripts" / "s0-dllscan.py"


def lx(flags, eip_obj, objetos, entradas):
    """MZ stub + LX header with the object table at +0xC4 and the entry
    table after it; objetos is a list of object flags."""
    cab = bytearray(0xC4)
    cab[0:2] = b"LX"
    struct.pack_into("<I", cab, 0x10, flags | 0x8000)
    struct.pack_into("<I", cab, 0x18, eip_obj)
    struct.pack_into("<II", cab, 0x40, 0xC4, len(objetos))
    tabla = b"".join(struct.pack("<IIIIII", 0x1000, 0x10000 * (i + 1), f, 1, 1, 0) for i, f in enumerate(objetos))
    struct.pack_into("<I", cab, 0x5C, 0xC4 + len(tabla))
    mz = bytearray(0x40)
    mz[0:2] = b"MZ"
    struct.pack_into("<I", mz, 0x3C, 0x40)
    return bytes(mz) + bytes(cab) + tabla + entradas + b"\0"


class S0Dllscan(unittest.TestCase):
    def test_resumen(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            # Per-process init and term, one 32-bit entry (bundle 03h).
            (d / "A.DLL").write_bytes(lx(0x40000004, 1, [0x2005], bytes([1, 3, 1, 0, 1]) + struct.pack("<I", 0)))
            # Global init, shared object, 01h entry in a Big object, forwarder, 80h typing.
            ent = (bytes([1, 0x81, 2, 0, 1]) + struct.pack("<H", 0x10)
                   + bytes([2, 4, 0, 0]) + (bytes([0]) + struct.pack("<HI", 1, 7)) * 2)
            (d / "B.DLL").write_bytes(lx(0, 1, [0x2005, 0x2023], ent))
            # Without entry routine; 3 skipped ordinals.
            (d / "C.DLL").write_bytes(lx(0, 0, [0x2005], bytes([3, 0])))
            (d / "NE.DLL").write_bytes(b"MZ" + bytes(0x3A) + struct.pack("<I", 0x40) + b"NE" + bytes(64))
            (d / "LEEME.TXT").write_text("no")
            r = subprocess.run([sys.executable, str(DLLSCAN), str(d)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        v = dict(l.split("=", 1) for l in r.stdout.splitlines() if not l.startswith("#"))
        self.assertEqual(v, {
            "archivos": "4", "lx": "3", "no_lx NE": "1",
            "init_por_proceso": "1", "term_por_proceso": "1", "init_global": "1", "term_global": "1",
            "sin_rutina_de_entrada": "1", "objetos": "4",
            "modulos_con_objeto_compartido": "1", "objetos_compartidos": "1",
            "entradas_tipo_03h": "1", "entradas_tipo_01h": "1", "entradas_tipo_04h": "2",
            "entradas_01h_en_objeto_de_32_bits": "1", "bundles_con_tipado_80h": "1",
            "ordinales_saltados_00h": "3",
            "modulos_con_ordinales_saltados_00h": "1", "modulos_con_entradas_tipo_01h": "1",
            "modulos_con_entradas_tipo_03h": "1", "modulos_con_entradas_tipo_04h": "1",
            "modulos_con_forwarders": "1",
        })

    def test_uso(self):
        r = subprocess.run([sys.executable, str(DLLSCAN)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)


if __name__ == "__main__":
    unittest.main()
