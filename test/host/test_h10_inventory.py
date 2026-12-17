"""Host tests of the inventory of the H10 interpreter (scripts/h10_inventory.py; D-328)."""

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))

import h10_inventory as inv  # noqa: E402

WDUMP = """
Import Module Name Table
========================
DOSCALLS
NLS

  mod ord # = 0001  import ord # = 00EA  additive = 0000
  mod ord # = 0002  import ord # = 0006  additive = 0000
"""


class Dumps(unittest.TestCase):
    def test_lxdump(self):
        text = "modulo X.EXE\nimport DOSCALLS.234\nimport NLS.6\npagina 1:1 fnv=0\n"
        self.assertEqual(inv.lx_imports(text), {("DOSCALLS", 234), ("NLS", 6)})

    def test_wdump(self):
        self.assertEqual(inv.wdump_imports(WDUMP), {("DOSCALLS", 234), ("NLS", 6)})

    def test_lnk(self):
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "x.lnk"
            f.write_text("# comment\nimport DosExit DOSCALLS.234\nimport DosRead DOSCALLS.281\n")
            self.assertEqual(inv.lnk_imports(f), {("DOSCALLS", 234), ("DOSCALLS", 281)})


class Table(unittest.TestCase):
    def rows(self):
        imports = {("DOSCALLS", 234), ("DOSCALLS", 220), ("DOSCALLS", 264), ("DOSCALLS", 299)}
        kind = {("DOSCALLS", 234): ("DosExit", "remote"), ("DOSCALLS", 264): ("DosFindFirst", "provisional"),
                ("DOSCALLS", 299): ("DosAllocMem", "remote")}
        names = {("DOSCALLS", 220): "DosSetDefaultDisk"}
        return inv.table(imports, {("DOSCALLS", 234)}, {("DOSCALLS", 234), ("DOSCALLS", 220),
                                                         ("DOSCALLS", 264)}, kind, names)

    def test_origin_kind_and_stage(self):
        r = {line.split(" | ")[0][2:]: line for line in self.rows()[2:]}
        self.assertIn("| interpreter and runtime start-up | remote | exists |", r["DOSCALLS.234"])
        self.assertIn("`DosSetDefaultDisk` | interpreter | absent | H10b |", r["DOSCALLS.220"])
        self.assertIn("| provisional | H10b |", r["DOSCALLS.264"])
        self.assertIn("| runtime library | remote | exists |", r["DOSCALLS.299"])

    def test_sorted(self):
        keys = [line.split(" | ")[0][2:] for line in self.rows()[2:]]
        self.assertEqual(keys, ["DOSCALLS.220", "DOSCALLS.234", "DOSCALLS.264", "DOSCALLS.299"])

    def test_alias_names(self):
        names = inv.impdef_names()
        self.assertEqual(names[("DOSCALLS", 220)], "DosSetDefaultDisk")
        self.assertEqual(names[("DOSCALLS", 228)], "DosSearchPath")


if __name__ == "__main__":
    unittest.main()
