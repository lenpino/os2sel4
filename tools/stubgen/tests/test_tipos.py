"""Tests of R1 (amendment S8; D-127, D-128): distinct types, 64-bit words,
statuses and the byte limit, on the code generated from the example IDL of
test/host/ejemplo/. Compiles with the host `cc` (GCC in the container)."""

import os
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

CC = os.environ.get("CC", "cc")


class Tipos(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()
        cls.gen = Path(cls.tmp, "gen")
        subprocess.run([sys.executable, str(STUBGEN), "--idl", str(EJEMPLO / "idl"), "--api", str(EJEMPLO / "api"),
                        "--out", str(cls.gen)], check=True)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp)

    def compilar(self, cuerpo):
        """Compiles `cuerpo` with os_tipos.h and gen_transport.h; returns (code, errors)."""
        fuente = Path(self.tmp, "prueba.c")
        fuente.write_text('#include "gen_transport.h"\n\n' + cuerpo + "\n")
        r = subprocess.run([CC, "-std=c11", "-Wall", "-Wextra", "-Werror", "-fsyntax-only",
                            f"-I{self.gen / 'include'}", str(fuente)], capture_output=True, text=True)
        return r.returncode, r.stderr

    def test_tipos_del_mismo_tipo_compilan(self):
        codigo, err = self.compilar(
            "uint64_t f(void)\n{\n    os_vaddr_t a = os_vaddr(0x10000);\n    os_vaddr_t b = a;\n\n"
            "    return os_vaddr_v(b);\n}")
        self.assertEqual(codigo, 0, err)

    def test_vaddr_y_size_no_se_mezclan(self):
        # A program mixing os_vaddr_t and os_size_t does not compile (D-127).
        codigo, err = self.compilar(
            "os_size_t f(void)\n{\n    os_vaddr_t a = os_vaddr(0x10000);\n    os_size_t s = a;\n\n    return s;\n}")
        self.assertNotEqual(codigo, 0)
        self.assertIn("os_size_t", err)

    def test_handle_y_procid_no_se_mezclan(self):
        codigo, _ = self.compilar(
            "os_procid_t f(os_handle_t h)\n{\n    return h;\n}")
        self.assertNotEqual(codigo, 0)

    def test_entero_no_es_un_tipo_semantico(self):
        codigo, _ = self.compilar("os_offset_t f(void)\n{\n    os_offset_t o = 5;\n\n    return o;\n}")
        self.assertNotEqual(codigo, 0)

    def test_palabras_de_64_bits(self):
        codigo, err = self.compilar(
            "_Static_assert(sizeof(gen_word_t) == 8, \"palabra de 64 bits\");\n"
            "_Static_assert(sizeof(((struct gen_msg *)0)->w[0]) == 8, \"w[] de 64 bits\");\n"
            "_Static_assert(GEN_MSG_WORDS == 8 && GEN_MSG_SEGS == 2, \"8 palabras y 2 segmentos\");\n"
            "_Static_assert(GEN_MAX_BYTES == 440, \"(120 - 10) x 8 / 2\");\n"
            "_Static_assert(sizeof(os_offset_t) == 8 && sizeof(os_handle_t) == 8, \"tipos de 64 bits\");\n"
            "_Static_assert(OS_OK == 0 && OS_INTERNAL == 11 && OS_INVALID_HANDLE == 12, \"estados de D-128\");")
        self.assertEqual(codigo, 0, err)

    def test_handle_y_procid_empaquetan_indice_y_generacion(self):
        codigo, err = self.compilar(
            "int f(void)\n{\n    os_handle_t h = os_handle_make(7, 3);\n    os_procid_t p = os_procid_make(0x1234567, 9);\n\n"
            "    return os_handle_v(h) == 0x300000007ull && os_handle_index(h) == 7 && os_handle_gen(h) == 3 &&\n"
            "           os_procid_index(p) == 0x234567 && os_procid_gen(p) == 9;\n}")
        self.assertEqual(codigo, 0, err)

    def test_max_de_bytes_sin_fragment(self):
        # No bytes without fragment of the example IDL exceeds gen_max_bytes().
        m = modelo.cargar(EJEMPLO / "idl", EJEMPLO / "api")
        for s in m.servicios:
            for op in s.operaciones:
                if op.suma is not None:
                    continue
                for c in op.entradas + op.salidas:
                    if c.tipo == "bytes":
                        self.assertLessEqual(c.max, modelo.MAX_BYTES, op.nombre_completo)
        self.assertEqual(modelo.MAX_BYTES, 440)

    def test_protocolos_e_implementadores(self):
        m = modelo.cargar(EJEMPLO / "idl", EJEMPLO / "api")
        self.assertEqual({p.nombre: p.implementadores for p in m.protocolos()},
                         {"io": ["console", "disco"], "objref": ["console", "disco"],
                      "proclife": ["memory", "disco"]})
        archivos = set(p.relative_to(self.gen).as_posix() for p in self.gen.rglob("*.c"))
        for srv in ("console", "disco"):
            self.assertIn(f"servers/{srv}/gen_io_demux.c", archivos)
            self.assertIn(f"servers/{srv}/gen_objref_demux.c", archivos)
        self.assertIn("servers/pers/gen_os2proc_demux.c", archivos)  # server = "personality"


if __name__ == "__main__":
    unittest.main()
