"""Check the framing of the archived H9c R3 disk W manifest."""

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
LOG = ROOT / "docs/investigacion/h9/2026-12-14-h9c-r3/h9c-B-w/com1-1.log"


class Manifiesto(unittest.TestCase):
    def test_marcas_de_inicio_y_fin(self):
        lines = [line for line in LOG.read_text(encoding="latin-1").splitlines()
                 if line.startswith("H9CR3 ")]
        self.assertTrue(lines[0].startswith("H9CR3 inicio "))
        self.assertTrue(lines[-1].startswith("H9CR3 fin "))
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "com1.log"
            cases = (
                ("control", lines, 0),
                ("sin inicio", [*lines[1:-1], f"H9CR3 fin lineas={len(lines) - 1}"], 1),
                ("caso después de fin", [*lines[:-2], lines[-1], lines[-2]], 1),
            )
            for name, content, expected in cases:
                with self.subTest(name=name):
                    path.write_text("\n".join(content) + "\n", encoding="latin-1")
                    result = subprocess.run([sys.executable, "-I", str(ROOT / "scripts/h9c.py"), "w", str(path)],
                                            capture_output=True, text=True, check=False)
                    self.assertEqual(result.returncode, expected, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
