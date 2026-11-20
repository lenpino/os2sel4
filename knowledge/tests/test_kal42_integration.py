"""Exercise the unchanged SK checker with the real R2 artifact and negative controls."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DOCUMENT = Path("docs/conocimiento/T0-R2/extraction.json")
EXCEPTIONS = Path("scripts/kal42-exceptions.txt")
CHECKER = REPO / "scripts/check_kal42.py"
ORIGINAL_PATH = Path("knowledge/records/T0-R2/extraction.json")


class Kal42Integration(unittest.TestCase):
    def test_literal_transcription_and_obsolete_identifier(self):
        # Use the historical spelling in a synthetic declaration, outside the docs exemption.
        obsolete = "os2" + "sel4" + "_boot"
        cases = [
            (DOCUMENT, 0),
            (ORIGINAL_PATH, 1),
            (Path("lib/negative-control.c"), 1),
        ]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / EXCEPTIONS.parent).mkdir()
            shutil.copyfile(REPO / EXCEPTIONS, root / EXCEPTIONS)
            for path, expected in cases:
                with self.subTest(path=path):
                    fixture = root / path
                    fixture.parent.mkdir(parents=True, exist_ok=True)
                    if path.suffix == ".json":
                        shutil.copyfile(REPO / DOCUMENT, fixture)
                    else:
                        fixture.write_text(f"void {obsolete}(void);\n", encoding="utf-8")
                    # Including the real exceptions file satisfies the check for unused exceptions.
                    inputs = f"{EXCEPTIONS}\0{path}\0"
                    result = subprocess.run(
                        [sys.executable, "-I", str(CHECKER), "names", str(EXCEPTIONS)],
                        input=inputs, capture_output=True, text=True, cwd=root,
                    )
                    self.assertEqual(result.returncode, expected, result.stdout + result.stderr)
                    if expected:
                        self.assertIn(f"kal42: {path} usa ", result.stdout)
                        self.assertIn(obsolete, result.stdout)
