"""Acceptance against the pinned real sources of T0-R2."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

KNOWLEDGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(KNOWLEDGE / "extraction"))
from extract import BASE

REPO = KNOWLEDGE.parent
EXTRACT = KNOWLEDGE / "extraction" / "extract.py"
PUBLISHED = REPO / "docs" / "conocimiento" / "T0-R2" / "extraction.json"
ORIGINAL = "59e1374:knowledge/records/T0-R2/extraction.json"


class ExtractionR2(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.result = json.loads(PUBLISHED.read_text(encoding="utf-8"))

    def test_real_tree_coverage(self):
        output = subprocess.check_output(["git", "ls-tree", "-r", "--name-only", "-z", BASE], cwd=REPO)
        self.assertEqual(output.decode().split("\0")[:-1], [row["path"] for row in self.result["inventory"]])
        counts = self.result["coverage"]["inventory"]
        self.assertEqual(sum(counts.values()), len(self.result["inventory"]))
        self.assertEqual(BASE, self.result["batch"]["revision"])

    def test_d278_disposition_and_revision_identity(self):
        provisions = self.result["batch"]["provisions"]
        limits = [p for p in provisions if p["key"] == "limites-descriptores"]
        self.assertEqual(2, len(limits))
        self.assertEqual({"92caa81", "475fa2b"}, {p["revision"][:7] for p in limits})
        self.assertEqual(2, len({p["id"] for p in limits}))
        citations = {c["id"]: c for c in self.result["batch"]["citations"]}
        updated = next(p for p in limits if p["revision"].startswith("475fa2b"))
        self.assertIn("El bloque de entorno tiene límite exacto", citations[updated["citation"]]["quote"])
        stated = {r["target"] for r in self.result["declarations"]
                  if r["origin"] == "D-278" and r.get("verb") == "precisa"}
        self.assertEqual({"D-205", "D-211", "D-275", "D-277"}, stated)
        self.assertTrue(all(r["state"] == "unknown" for r in self.result["indexes"]["provision_scopes"]))

    def test_rounds_have_distinct_variant_and_source(self):
        entities = {row["id"]: row for row in self.result["batch"]["entities"]}
        a, b = (entities["H5/" + variant + "/R0"] for variant in ("H5a", "H5b"))
        self.assertNotEqual(a["citation"], b["citation"])
        self.assertEqual(a["round"]["spec"], b["round"]["spec"])
        self.assertTrue(any(r["origin"] == "H6" and r["target"] == "H5"
                            and r.get("target_variant") == "H5b" and r["resolved"]
                            for r in self.result["declarations"]))

    def test_mentions_and_explicit_direct_calls_are_distinct(self):
        self.assertTrue(any(r["kind"] == "identifier" and r["literal"] == "D-278"
                            and r["source"]["path"] == "docs/specs/H6b.md" for r in self.result["references"]))
        self.assertTrue(any(r["kind"] == "toml_calls" and r["origin"] == "server.objects"
                            and r["target"] == "server.files" for r in self.result["declarations"]))
        self.assertEqual({"belongs_to"}, {r["type"] for r in self.result["batch"]["relations"]})

    def test_disputes_remain_pending(self):
        kinds = {r["kind"] for r in self.result["exceptions"]}
        self.assertTrue({"possible_normative_conflict", "bug_evidence_attribution_pending"} <= kinds)
        self.assertEqual({"BUG-008"}, {r["subject"] for r in self.result["bug_claims"]})
        self.assertTrue(any(r["target"] is None for r in self.result["references"]))

    def test_reproduction_and_failed_publish(self):
        with tempfile.TemporaryDirectory() as tmp:
            output = Path(tmp) / "extraction.json"
            cli = [sys.executable, "-B", str(EXTRACT), "--repo", str(REPO), "--output", str(output)]
            subprocess.run(cli, check=True, capture_output=True)
            accepted = output.read_bytes()
            self.assertEqual(accepted, PUBLISHED.read_bytes())
            self.assertEqual(accepted, subprocess.check_output(
                ["git", "--no-replace-objects", "show", ORIGINAL], cwd=REPO
            ))
            failed = subprocess.run(cli + ["--revision", "0" * 40], capture_output=True)
            self.assertNotEqual(0, failed.returncode)
            self.assertEqual(accepted, output.read_bytes())


if __name__ == "__main__":
    unittest.main()
