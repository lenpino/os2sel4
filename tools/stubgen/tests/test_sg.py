"""Spec SG, R2 and R3 (D-352): the 64-bit fields of a structure, the structures that a call reads, and their errors."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from test_h7 import generar  # noqa: E402

DOSCALLS = "api/doscalls.toml"
SIZE = '{ name = "size",      offset = 8,  type = "u64", from = "size" }'


class Struct64(unittest.TestCase):
    def test_two_halves(self):
        codigo, err, t = generar(leer=("monitor/gen_dispatch.c",))
        self.assertEqual((codigo, err), (0, ""))
        c = t["monitor/gen_dispatch.c"]
        # Each 64-bit field of FILE_STAT is written whole: two halves of 4 bytes, the low one first.
        for off, w in ((8, 3), (16, 4), (24, 5), (32, 6), (40, 7)):
            self.assertTrue(f"gen_le_put(s_pstat + {off}u, (uint32_t)rep.w[{w}], 4u);\n"
                            f"    gen_le_put(s_pstat + {off + 4}u, (uint32_t)(rep.w[{w}] >> 32), 4u);" in c, off)

    def test_only_from_a_64_bit_output(self):
        for nuevo in (SIZE.replace('from = "size"', 'from = "attr"'), SIZE.replace('from = "size"', "value = 0")):
            codigo, err, _ = generar((DOSCALLS, SIZE, nuevo))
            self.assertEqual(codigo, 1)
            self.assertRegex(err, r"api/doscalls.toml:(struct\[FILE_STAT\]|export\[65517\].params\[pstat\].struct)")

    def test_a_32_bit_field_does_not_take_a_64_bit_output(self):
        codigo, err, _ = generar((DOSCALLS, '{ name = "valid",     offset = 4,  type = "u32", from = "valid" }',
                                  '{ name = "valid",     offset = 4,  type = "u32", from = "size" }'))
        self.assertEqual(codigo, 1)
        self.assertRegex(err, r"api/doscalls.toml:(struct\[FILE_STAT\]|export\[65517\].params\[pstat\].struct)")


WRITTEN = '{ name = "written",  offset = 24, type = "u64", to = "written" }'


class InputStruct(unittest.TestCase):
    """FILE_CHANGE of DOS_SET_FILE (Spec SG, R3): every field has «to»."""

    def test_read_whole_before_the_call(self):
        codigo, err, t = generar(leer=("monitor/gen_dispatch.c",))
        self.assertEqual((codigo, err), (0, ""))
        c = t["monitor/gen_dispatch.c"]
        c = c[c.index("DOS_SET_FILE -> io.set_stat"):]
        c = c[:c.index("\n}\n")]
        read = c.index("if (!gen_ptr_ok(a[1], 32u) || gen_guest_read(a[1], s_pchange, 32u) != 0)")
        self.assertLess(read, c.index("gen_call_route("))
        for off in (0, 4):
            self.assertIn(f"req.w[req.nwords++] = gen_le_get(s_pchange + {off}u, 4u);", c)
        for off in (8, 16, 24):
            self.assertIn(f"req.w[req.nwords++] = (gen_le_get(s_pchange + {off}u, 4u) | "
                          f"(gen_word_t)gen_le_get(s_pchange + {off + 4}u, 4u) << 32);", c)
        self.assertNotIn("gen_guest_write", c)

    def test_errors(self):
        for nuevo in (WRITTEN.replace('to = "written"', 'to = "attr"'),        # another width
                      WRITTEN.replace('to = "written"', 'to = "nada"'),        # no such input
                      WRITTEN.replace('to = "written"', 'to = "created"'),     # an input twice
                      WRITTEN.replace('to = "written"', 'from = "written"'),   # an input and an output
                      WRITTEN.replace('to = "written"', 'to = "written", value = 0'),
                      WRITTEN.replace('"u64"', '"u16"')):
            codigo, err, _ = generar((DOSCALLS, WRITTEN, nuevo))
            self.assertEqual(codigo, 1, nuevo)
            self.assertRegex(err, r"api/doscalls.toml:(struct\[FILE_CHANGE\]|export\[65514\].params\[pchange\].struct)")

    def test_only_in_an_input(self):
        viejo = '{ name = "pchange", type = "ptr", dir = "in", struct = "FILE_CHANGE" }'
        codigo, err, _ = generar((DOSCALLS, viejo, viejo.replace('"in"', '"out"')))
        self.assertEqual(codigo, 1)
        self.assertIn("api/doscalls.toml:export[65514].params[pchange].dir", err)


if __name__ == "__main__":
    unittest.main()
