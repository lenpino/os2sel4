"""Spec SG, R2 (D-352): the 64-bit fields of a structure, and their errors."""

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


if __name__ == "__main__":
    unittest.main()
