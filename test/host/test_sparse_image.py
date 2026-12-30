"""Host tests of scripts/sparse_image.py: the file holds the same bytes as with
Path.write_bytes, whatever it held before, and its zeros take no space."""

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
from sparse_image import BLOCK, write_image  # noqa: E402


class SparseImage(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.path = Path(self.dir.name) / "disk.img"

    def check(self, data):
        write_image(self.path, data)
        self.assertTrue(self.path.read_bytes() == bytes(data))

    def test_same_bytes(self):
        zero, full = bytes(BLOCK), b"\xf6" * BLOCK
        last = bytes(BLOCK - 1) + b"\x01"
        for data in (b"", b"\0", b"abc", zero, full, zero + full, full + zero, last + zero + last,
                     full + zero * 3 + b"end", full + zero + bytes(100), bytearray(zero + last)):
            with self.subTest(size=len(data)):
                self.check(data)

    def test_replaces_a_longer_file(self):
        self.path.write_bytes(b"\xff" * (4 * BLOCK))
        self.check(b"x" + bytes(2 * BLOCK))

    def test_zeros_take_no_space(self):
        data = bytearray(64 << 20)
        for o in range(0, len(data), 8 << 20):
            data[o] = 1
        self.check(data)
        self.assertLess(self.path.stat().st_blocks * 512, len(data) // 4)


if __name__ == "__main__":
    unittest.main()
