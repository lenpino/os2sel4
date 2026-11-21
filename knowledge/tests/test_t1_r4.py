"""Retrospective admission and the unchanged documentary naming rule."""

import hashlib
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "docs/conocimiento/T1-R4"))
from ensayar_s12 import experiment


class RetrospectiveS12(unittest.TestCase):
    def test_historical_cycle_rejects_unaccredited_future_and_official_inputs(self):
        with tempfile.TemporaryDirectory() as directory:
            artifacts, _ = experiment(ROOT, Path(directory) / "trial.git")
        manifest = artifacts["base/manifest.json"]
        comparison = artifacts["comparacion.json"]
        self.assertEqual(manifest["kind"], "retrospective")
        self.assertTrue(comparison["coherent_reader"])
        self.assertEqual(comparison["concurrent_results"], ["already_accepted", "published"])
        controls = comparison["negative_controls"]
        self.assertIn("fuente retrospectiva posterior", controls["late"])
        self.assertIn("base retrospectiva fuera", controls["unaccredited"])
        self.assertIn("base retrospectiva fuera", controls["official_publish"])
        self.assertIn("fuera del canal oficial", controls["official_target"])
        self.assertIn("base obsoleta", controls["stale"])

    def test_moved_artifact_and_deliberate_code_infringement(self):
        target = Path("docs/conocimiento/T1-R2/ejemplo-expediente.json")
        original = "b91b3d0:knowledge/reports/T1-R2/ejemplo-expediente.json"
        git = lambda *args: subprocess.check_output(["git", "-C", str(ROOT), *args])
        self.assertEqual((ROOT / target).read_bytes(), git("show", original))
        self.assertEqual(git("hash-object", str(target)), git("rev-parse", original))
        self.assertEqual(hashlib.sha256((ROOT / target).read_bytes()).hexdigest(),
                         "80e00795370eb9a7fa3b296f58aab8212cde2ef70ebe8f69b68f7b7f19d8bf41")
        exceptions = Path("scripts/kal42-exceptions.txt")
        checker = ROOT / "scripts/check_kal42.py"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for item in (target, exceptions):
                (root / item).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(ROOT / item, root / item)
            illegal = Path("lib/negative-t1-r4.c")
            (root / illegal).parent.mkdir()
            old = "os2" + "sel4" + "_boot"
            (root / illegal).write_text(f"void {old}(void);\n")
            command = [sys.executable, "-I", str(checker), "names", str(exceptions)]
            good = subprocess.run(command, cwd=root, input=f"{exceptions}\0{target}\0",
                                  capture_output=True, text=True)
            bad = subprocess.run(command, cwd=root, input=f"{exceptions}\0{target}\0{illegal}\0",
                                 capture_output=True, text=True)
            self.assertEqual(good.returncode, 0, good.stdout + good.stderr)
            self.assertEqual(bad.returncode, 1, bad.stdout + bad.stderr)
            self.assertIn(f"kal42: {illegal} usa {old}", bad.stdout)
