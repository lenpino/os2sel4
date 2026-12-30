"""Spec SR, R1 (D-358): request_stacks of a server, its region and what the root task reads."""

import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import modelo  # noqa: E402
from test_h7 import generar  # noqa: E402

SERVERS = "idl/servers.toml"
FILES = "request_stacks = { count = 4, kb = 64 }"


class RequestStacks(unittest.TestCase):
    def test_generated(self):
        codigo, err, t = generar(leer=("include/gen_cspace.h", "roottask/gen_boot_table.c"))
        self.assertEqual((codigo, err), (0, ""))
        c = t["include/gen_cspace.h"]
        for linea in ("#define GEN_REQUEST_STACKS 0x7000000000ull", "#define GEN_REQUEST_STACK_STRIDE 0x20000ull",
                      "#define GEN_REQUEST_STACKS_FILES 4\n", "#define GEN_REQUEST_STACK_BYTES_FILES 0x10000ull",
                      "#define GEN_REQUEST_STACKS_OBJECTS 64\n", "#define GEN_REQUEST_STACK_BYTES_OBJECTS 0x4000ull"):
            self.assertIn(linea, c)
        self.assertNotIn("GEN_REQUEST_STACKS_MEMORY", c)
        tabla = t["roottask/gen_boot_table.c"]
        self.assertEqual(tabla.count(".request_stacks = 0,"), tabla.count(".untyped_bits = ") - 2)
        self.assertIn(".request_stacks = 4,\n        .request_stack_bytes = 0x10000,", tabla)
        self.assertIn(".request_stacks = 64,\n        .request_stack_bytes = 0x4000,", tabla)

    def rechaza(self, nuevo, texto):
        codigo, err, _ = generar((SERVERS, FILES, nuevo))
        self.assertEqual(codigo, 1, nuevo)
        self.assertIn(f"idl/servers.toml:server[files].request_stacks{texto}", err)

    def test_rejected(self):
        self.rechaza("request_stacks = { count = 0, kb = 64 }", ".count")
        self.rechaza("request_stacks = { count = 65, kb = 16 }", ".count")
        self.rechaza("request_stacks = { count = 4, kb = 0 }", ".kb")
        # At least half of the step stays unmapped below the stack.
        self.rechaza("request_stacks = { count = 4, kb = 68 }", ".kb")
        self.rechaza("request_stacks = { count = 4, kb = 6 }", ".kb: se esperan páginas completas")
        self.rechaza("request_stacks = { count = 4 }", ".kb: falta la clave obligatoria")
        self.rechaza("request_stacks = { count = 4, kb = 4, guard = 1 }", "")

    def test_the_region_is_reserved(self):
        """A window of transfer over the stacks is an error, as over any other region."""
        srv = mock.Mock(max_threads=16, max_tasks=64, archivo="servers.toml")
        with mock.patch.object(modelo, "VENTANA_SERVIDOR", modelo.PILAS_PETICION):
            with self.assertRaises(modelo.ErrorEsquema) as e:
                modelo._verificar_ventanas(srv)
        self.assertIn("pilas de peticiones", str(e.exception))


if __name__ == "__main__":
    unittest.main()
