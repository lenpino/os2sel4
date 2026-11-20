"""Real Git sources and failure controls for the bounded LDT reconstruction."""
import copy
import json
import os
import subprocess
import sys
import tempfile
import unittest
from collections import Counter
from pathlib import Path
from unittest.mock import patch

KNOWLEDGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(KNOWLEDGE / "pilot"))
from acceptance import assess
from ldt import BASE, CANDIDATES, LAYOUT, OUTPUT, ROOT, TOPICS, history, publish, query
from storage import Invalid, Sources, read_json


class LdtPilot(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.doc = read_json(OUTPUT)
        cls.sources = Sources(ROOT)

    def test_original_revisions_have_exact_witnesses(self):
        rows = self.doc["history"]
        self.assertEqual(Counter(r["decision"] for r in rows),
                         {"D-205":3, "D-211":4, "D-275":3, "D-277":2, "D-278":2})
        cites = {c["id"]:c for c in self.doc["batch"]["citations"]}
        provisions = {p["id"]:p for p in self.doc["batch"]["provisions"]}
        for decision in LAYOUT:
            for row in history(self.doc, decision):
                raw = self.sources.blob(row["revision"], "docs/decisiones.md").splitlines()[row["line"]-1]
                self.assertEqual(row["source"]["quote"], raw)
                parts = []
                for w in row["witnesses"]:
                    start = w["column"] - 1
                    quote = raw[start:start+w["length"]]
                    self.assertEqual(quote, cites[provisions[w["canonical"]]["citation"]]["quote"])
                    parts.append(quote)
                self.assertEqual(" ".join(parts), raw.split("|")[2].strip())
        first, second = history(self.doc, "D-278")
        old = [w["canonical"] for w in first["witnesses"]][1:]
        new = [w["canonical"] for w in second["witnesses"]][1:]
        self.assertEqual([i for i,(a,b) in enumerate(zip(old,new),1) if a != b], [1,6])

    def test_independent_queries_and_open_issues(self):
        results = assess(self.doc, self.sources)
        self.assertEqual(set(results), set(TOPICS))
        self.assertEqual(set(i["id"] for i in self.doc["batch"]["issues"] if i["status"] == "open"),
                         {"A8.2-D278","BUG001-BUG008"})
        self.assertTrue(all(m["required_paths_retrieved"] == m["required_paths"] for m in results.values()))

    def test_context_excluding_the_comparison_rule_fails(self):
        doc = copy.deepcopy(self.doc)
        doc["sources_by_topic"]["medicion"].remove("control-ldtd")
        with self.assertRaisesRegex(Invalid, "omisión documental"):
            assess(doc, self.sources)

    def test_gdt_exclusivity_cannot_reappear_as_current(self):
        doc = copy.deepcopy(self.doc)
        row = next(r for r in doc["indexes"]["provision_scopes"]
                   if r["provision"].startswith("D-205/acceso-supervisor@"))
        self.assertEqual(row["state"], "superseded")
        row["state"] = "current"
        with self.assertRaisesRegex(Invalid, "estado incorrecto.*acceso-supervisor"):
            assess(doc, self.sources)

    def test_original_ldt2_excerpt_does_not_accredit_tile_limits(self):
        doc = copy.deepcopy(self.doc)
        citation = next(c for c in doc["batch"]["citations"] if c["id"] == "ldt2")
        lines = self.sources.blob(citation["commit"], citation["path"]).splitlines(keepends=True)
        citation["quote"] = "".join(lines[35:58]).rstrip("\r\n")
        with self.assertRaisesRegex(Invalid, "captura insuficiente.*LDT2"):
            assess(doc, self.sources)

    def test_both_environment_values_are_required_and_exact(self):
        for value in ("0x00000A36", "0x00000A37"):
            for replacement in (None, "0x00000000"):
                with self.subTest(value=value, replacement=replacement):
                    doc = copy.deepcopy(self.doc)
                    citation = next(c for c in doc["batch"]["citations"] if c["id"] == "entorno-arcaos")
                    if replacement is None:
                        citation["quote"] = "".join(line for line in citation["quote"].splitlines(keepends=True)
                                                    if value not in line)
                    else:
                        citation["quote"] = citation["quote"].replace(value, replacement)
                    with self.assertRaisesRegex(Invalid, "misma ejecución"):
                        assess(doc, self.sources)

    def test_values_from_other_execution_cannot_complete_environment_citation(self):
        doc = copy.deepcopy(self.doc)
        citation = next(c for c in doc["batch"]["citations"] if c["id"] == "entorno-arcaos")
        # The second capture has identical fields but represents a distinct execution.
        alternate = citation | {"id": "otro-entorno", "path": citation["path"].replace("LDTD.TXT", "LDTD-SEGUNDA.TXT")}
        doc["batch"]["citations"].append(alternate)
        doc["sources_by_topic"]["limites"].append(alternate["id"])
        citation["quote"] = citation["quote"].split("S0 LDTD.entorno lsl_zf=1", 1)[0].rstrip()
        with self.assertRaisesRegex(Invalid, "misma ejecución"):
            assess(doc, self.sources)

    def test_retirement_needs_final_writer_and_readable_arguments(self):
        for cid in ("operacion-retiro", "argumentos-retiro"):
            with self.subTest(citation=cid):
                doc = copy.deepcopy(self.doc)
                if cid == "operacion-retiro":
                    citation = next(c for c in doc["batch"]["citations"] if c["id"] == cid)
                    citation["quote"] = "\n".join(citation["quote"].splitlines()[:4])
                else:
                    doc["sources_by_topic"]["retirada"].remove(cid)
                with self.assertRaisesRegex(Invalid, "omisión documental"):
                    assess(doc, self.sources)

    def test_measurement_requires_equal_priority_precondition(self):
        doc = copy.deepcopy(self.doc)
        doc["sources_by_topic"]["medicion"].remove("precondicion-cerrojo")
        with self.assertRaisesRegex(Invalid, "omisión documental.*misma prioridad"):
            assess(doc, self.sources)

    def test_current_historical_environment_is_rejected(self):
        doc = copy.deepcopy(self.doc)
        row = next(r for r in doc["indexes"]["provision_scopes"]
                   if r["provision"].startswith("D-278/limites-descriptores@92caa81") and r["scope"] == "entorno")
        row["state"] = "current"
        with self.assertRaisesRegex(Invalid, "estado incorrecto"):
            assess(doc, self.sources)

    def test_overbroad_change_is_rejected(self):
        doc = copy.deepcopy(self.doc)
        edge = next(r for r in doc["batch"]["relations"] if r["origin"].startswith("D-278/limites-descriptores@475fa2b"))
        edge["scopes"].append("anonimos")
        with self.assertRaisesRegex(Invalid, "alcance"):
            assess(doc, self.sources)

    def test_unrelated_citation_cannot_support_the_change(self):
        doc = copy.deepcopy(self.doc)
        edge = next(r for r in doc["batch"]["relations"] if r["origin"].startswith("D-278/limites-descriptores@475fa2b"))
        edge["citation"] = "texto-D-278-medicion-cerrojo-475fa2b"
        with self.assertRaisesRegex(Invalid, "procedencia"):
            assess(doc, self.sources)

    def test_whole_decision_replacement_fails_before_publication(self):
        def broaden(doc, topic):
            packet = query(doc, topic)
            if topic == "limites":
                packet["relations"] = [r | {"extent":"whole_decision"} for r in packet["relations"]]
            return packet

        with tempfile.TemporaryDirectory() as d:
            dest = Path(d)/"ldt.json"
            before = OUTPUT.read_bytes()
            dest.write_bytes(before)
            with patch("acceptance.query", side_effect=broaden), self.assertRaisesRegex(Invalid, "alcance"):
                publish(ROOT, dest)
            self.assertEqual(dest.read_bytes(), before)

    def test_bug_closure_cannot_be_transferred(self):
        doc = copy.deepcopy(self.doc)
        doc["bug_evidence"]["BUG-001"]["closure"] = doc["bug_evidence"]["BUG-008"]["closure"]
        with self.assertRaisesRegex(Invalid, "BUG-001"):
            assess(doc, self.sources)

    def test_pending_candidate_is_separate(self):
        candidate = read_json(CANDIDATES)["candidates"][0]
        self.assertEqual(candidate["validation"], "pending_review")
        self.assertNotIn(candidate["id"], OUTPUT.read_text())
        self.assertFalse(any(r["origin"] == candidate["origin"] and r["target"] == candidate["target"]
                             and r["type"] == candidate["type"] for r in self.doc["batch"]["relations"]))

    def test_rebuild_and_rejection_preserve_bytes(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/"ldt.json"
            subprocess.run([sys.executable, "-B", str(KNOWLEDGE/"pilot/ldt.py"), "build", "--output", str(path)],
                           env=os.environ | {"PYTHONHASHSEED":"391"}, check=True)
            before = path.read_bytes()
            self.assertEqual(before, OUTPUT.read_bytes())
            invalid = read_json(CANDIDATES)
            invalid["candidates"][0]["origin"] = "D-999"
            bad = Path(d)/"bad.json"
            bad.write_text(json.dumps(invalid))
            with self.assertRaises(Invalid):
                publish(ROOT, path, bad)
            self.assertEqual(before, path.read_bytes())
            self.assertEqual(sorted(x.name for x in Path(d).iterdir()), ["bad.json","ldt.json"])

    def test_validated_cut_and_fixture(self):
        self.assertEqual(self.doc["batch"]["revision"], BASE)
        self.assertEqual(self.doc["normalized_fixture"]["lines"], 160)
        runs = self.doc["ldt_runs"]
        self.assertEqual([[f["lines"] for f in r["outputs"]] for r in runs], [[147],[167,167],[168,168]])
        for run in runs[1:]:
            self.assertEqual(len({f["sha256"] for f in run["outputs"]}), 1)
