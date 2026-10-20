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

    def test_exportaciones(self):
        """Resident and non-resident names with their entry type; --solo
        matches DosXxx with DOS32XXX and reports what is missing."""
        def tabla(filas):
            return b"".join(bytes([len(n)]) + n + struct.pack("<H", o) for n, o in filas) + b"\0"
        # Two 32-bit entries (ordinals 1 and 2) and a skipped ordinal 3, then ordinal 4.
        ent = (bytes([2, 3, 1, 0]) + (bytes([1]) + struct.pack("<I", 0)) * 2 + bytes([1, 0])
               + bytes([1, 3, 1, 0, 1]) + struct.pack("<I", 4))
        datos = bytearray(lx(0, 1, [0x2005], ent))
        h = 0x40
        residentes = tabla([(b"PRUEBA", 0), (b"DOS32OPENL", 4)])
        no_residentes = tabla([(b"prueba.dll", 0), (b"DosWrite", 1), (b"DosOtra", 2)])
        struct.pack_into("<I", datos, h + 0x58, len(datos) - h)
        datos += residentes
        struct.pack_into("<II", datos, h + 0x88, len(datos), len(no_residentes))
        datos += no_residentes
        with tempfile.TemporaryDirectory() as d:
            dll = Path(d) / "PRUEBA.DLL"
            dll.write_bytes(bytes(datos))
            lista = Path(d) / "lista.txt"
            lista.write_text("# prueba\nDosWrite\nDosOpenL\nDosFalta\n")
            r = subprocess.run([sys.executable, str(DLLSCAN), "--exportaciones", str(dll)],
                               capture_output=True, text=True)
            s = subprocess.run([sys.executable, str(DLLSCAN), "--exportaciones", str(dll), "--solo", str(lista)],
                               capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.splitlines()[1:], [
            "ordinal=1 nombre=DosWrite tabla=no_residente tipo=03h obj=1",
            "ordinal=2 nombre=DosOtra tabla=no_residente tipo=03h obj=1",
            "ordinal=4 nombre=DOS32OPENL tabla=residente tipo=03h obj=1",
        ])
        self.assertEqual(s.returncode, 0, s.stderr)
        self.assertEqual(s.stdout.splitlines()[1:], [
            "ordinal=1 nombre=DosWrite tabla=no_residente tipo=03h obj=1 pedido=DosWrite",
            "ordinal=4 nombre=DOS32OPENL tabla=residente tipo=03h obj=1 pedido=DosOpenL",
            "falta=DosFalta",
        ])

    def test_ordinales(self):
        """Ordinals by entry type, as ranges, and the names that exist."""
        ent = (bytes([2, 3, 1, 0]) + (bytes([1]) + struct.pack("<I", 0)) * 2 + bytes([3, 0])
               + bytes([2, 3, 1, 0]) + (bytes([1]) + struct.pack("<I", 4)) * 2
               + bytes([1, 1, 1, 0, 1]) + struct.pack("<H", 8))
        datos = bytearray(lx(0, 1, [0x2005], ent))
        h = 0x40
        struct.pack_into("<I", datos, h + 0x58, len(datos) - h)
        datos += bytes([6]) + b"PRUEBA" + struct.pack("<H", 0) + bytes([5]) + b"DOSXX" + struct.pack("<H", 8) + b"\0"
        with tempfile.TemporaryDirectory() as d:
            dll = Path(d) / "PRUEBA.DLL"
            dll.write_bytes(bytes(datos))
            r = subprocess.run([sys.executable, str(DLLSCAN), "--ordinales", str(dll)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.splitlines()[1:], [
            "ultimo_ordinal=8",
            "tipo=01h cantidad=1 ordinales=8",
            "tipo=03h cantidad=4 ordinales=1-2,6-7",
            "nombre ordinal=8 tipo=01h tabla=residente nombre=DOSXX",
        ])

    def test_uso(self):
        r = subprocess.run([sys.executable, str(DLLSCAN)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)


if __name__ == "__main__":
    unittest.main()
