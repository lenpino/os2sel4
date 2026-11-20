"""Test the R5 public packets against R4C and the underlying source witnesses."""
import copy
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

KNOWLEDGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(KNOWLEDGE / "query"))
from context import ACTIONS, Context, ROOT, Sources
from evaluate import read_reference, verify_context
from storage import Invalid


class ContextR5(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.sources = Sources(ROOT)
        cls.provider = Context.approved(cls.sources)
        cls.reference = read_reference()

    def packet(self, topic):
        return self.provider.collect("preparar", [topic], self.reference[topic]["pregunta"])

    def test_all_questions_against_documentary_expectations(self):
        for topic, expected in self.reference.items():
            with self.subTest(topic=topic):
                verify_context(self.packet(topic), expected, self.sources)

    def test_entity_views_and_all_public_actions(self):
        for action in ACTIONS:
            with self.subTest(action=action):
                result = self.provider.collect(action, ["contrato-LDT"], "Añadir una operación por hilo")
                self.assertEqual(result["request"]["query"], action)
                self.assertEqual(result["required_context"]["contracts"][0]["id"], "contrato-LDT")
        concept = self.provider.collect("entidad", ["LDT"])
        self.assertEqual(concept["related_context"]["concepts"][0]["id"], "LDT")
        rule = self.provider.collect("entidad", ["A8.2"])
        self.assertEqual(rule["required_context"]["rules"][0]["id"], "A8.2")
        with self.assertRaisesRegex(Invalid, "fuera del piloto"):
            self.provider.collect("entidad", ["D-999999"])

    def test_topics_preserve_known_and_disputed_scopes(self):
        result = self.provider.collect("incertidumbres", ["LDT", "BUG-001"])
        self.assertEqual({i["id"] for i in result["uncertainties"]["issues"]},
                         {"A8.2-D278", "BUG001-BUG008"})
        self.assertTrue(result["uncertainties"]["documented_pending"])
        candidate, = result["related_context"]["inferences"]
        self.assertEqual(candidate["validation"], "pending_review")
        self.assertNotIn(candidate["id"], {e["id"] for e in result["required_context"]["dependencies"]})
        self.assertTrue(all(p["scope"] != "retirada-hilo" for p in result["required_context"]["obligations"]))

    def test_coverage_distinguishes_pilot_extraction_inventory_and_pending(self):
        for target, level in [
            ("D-278", "pilot_semantic"),
            ("BUG-001", "pilot_evidence"),
            ("D-214", "extracted_uninterpreted"),
            ("monitor/ldt.c", "pilot_semantic"),
            (".gitignore", "inventoried"),
            ("docs/investigacion/h5/2026-11-08/HITO5.DLL.lxdump.txt", "pending_source"),
        ]:
            with self.subTest(target=target):
                packet = self.provider.collect("vigencia", [target])
                self.assertEqual(packet["coverage"]["targets"][0]["level"], level)
                self.assertTrue(packet["coverage"]["absence"])
                if level in {"extracted_uninterpreted", "inventoried", "pending_source"}:
                    source = packet["coverage"]["targets"][0]["source"]
                    self.assertTrue(self.sources.blob(source["commit"], source["path"]))
                    self.assertFalse(packet["required_context"]["obligations"])

    def test_mixed_scope_does_not_promote_extracted_decisions(self):
        packet = self.provider.collect("preparar", ["D-278", "D-214"], "Evaluar límites del alcance")
        self.assertEqual([t["level"] for t in packet["coverage"]["targets"]],
                         ["extracted_uninterpreted", "pilot_semantic"])
        self.assertTrue(packet["required_context"]["obligations"])
        self.assertTrue(all(not p["id"].startswith("D-214/")
                            for p in packet["required_context"]["obligations"]))

    def test_required_conditions_cannot_be_promoted_to_optional(self):
        for topic, cid in [("retirada", "argumentos-retiro"), ("medicion", "precondicion-cerrojo"),
                           ("medicion", "control-ldtd")]:
            with self.subTest(topic=topic, cite=cid):
                packet = self.packet(topic)
                next(r for r in packet["references"] if r["id"] == cid)["priority"] = "complementary"
                with self.assertRaisesRegex(Invalid, "omisión obligatoria"):
                    verify_context(packet, self.reference[topic], self.sources)

    def test_missing_partial_replacement_and_outdated_obligation_are_detected(self):
        packet = self.packet("paginacion")
        altered = copy.deepcopy(packet)
        changes = altered["required_context"]["dependencies"]
        change = next(e for e in changes if e["target"].startswith("D-205/acceso-supervisor@"))
        change["extent"] = "whole_decision"
        with self.assertRaisesRegex(Invalid, "alcance de modificación"):
            verify_context(altered, self.reference["paginacion"], self.sources)
        ctx = packet["required_context"]
        old = next(r for r in ctx["historical"] if r["id"].startswith("D-205/acceso-supervisor@"))
        ctx["historical"].remove(old)
        ctx["obligations"].append(old)
        with self.assertRaisesRegex(Invalid, "antecedente presentado como obligación"):
            verify_context(packet, self.reference["paginacion"], self.sources)

    def test_publication_is_deterministic_and_preserves_last_valid_packet(self):
        with tempfile.TemporaryDirectory() as directory:
            dest = Path(directory) / "contexto.json"
            cmd = [sys.executable, "-B", str(KNOWLEDGE/"query/context.py")]
            query = ["preparar", "retirada", "--objetivo", "Preparar una Spec", "--output", str(dest)]
            subprocess.run(cmd + query, cwd=ROOT, check=True)
            first = dest.read_bytes()
            subprocess.run(cmd + query, cwd=ROOT, check=True)
            self.assertEqual(first, dest.read_bytes())
            query[1] = "D-999999"
            invalid = subprocess.run(cmd + query, cwd=ROOT, capture_output=True)
            self.assertNotEqual(invalid.returncode, 0)
            self.assertEqual(first, dest.read_bytes())
