"""R1 acceptance: run with python3 -m unittest discover -s knowledge/tests -v."""

import json
import os
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import unittest

import synthetic

VALIDATION = Path(__file__).resolve().parents[1] / "validation"
sys.path.insert(0, str(VALIDATION))
from validate import Invalid, validate


def item(rows, key):
    return next(r for r in rows if r["id"] == key)


class KnowledgeV1(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.repo = Path(folder.name)
        cls.old, cls.new = synthetic.history(cls.repo)

    def setUp(self):
        self.batch = synthetic.batch(self.old, self.new)

    def check(self, candidates=None):
        return validate(self.batch, self.repo, candidates)

    def rejects(self, reason):
        with self.assertRaisesRegex(Invalid, reason):
            self.check()

    def rel(self, rid):
        return item(self.batch["relations"], rid)

    def test_partial_revision_retains_other_scopes(self):
        indexes = self.check()["indexes"]
        states = {(r["provision"], r["scope"]): r["state"] for r in indexes["provision_scopes"]}
        before, after = [f"D-278/limit@{r}" for r in [self.old, self.new]]
        self.assertEqual("refined", states[before, "environment"])
        self.assertEqual("current", states[before, "stack"])
        self.assertEqual("current", states[after, "environment"])
        self.assertEqual("current", states[f"D-211/reserve@{self.old}", "reserve"])
        self.assertEqual("rejected", states[f"D-278/alternative@{self.old}", "environment"])

    def test_total_substitution_covers_all_prior_clauses(self):
        states = self.check()["indexes"]["provision_scopes"]
        self.assertTrue(all(r["state"] == "superseded" for r in states if r["provision"].startswith("D-163/")))
        self.batch["relations"].remove(self.rel("replace-platform"))
        self.rejects("sustitución de decisión incompleta")

    def test_total_requires_an_express_declaration(self):
        del item(self.batch["citations"], "replace")["whole_decision_replacement"]
        self.rejects("declaración expresa")

    def test_related_decisions_do_not_imply_precedence(self):
        self.rel("topical")["type"] = "refines"
        self.rejects("requiere dos disposiciones")

    def test_unrecorded_revision_overlap(self):
        self.batch["relations"].remove(self.rel("environment-change"))
        self.rejects("revisiones solapadas")

    def test_modification_outside_the_source_or_target(self):
        self.rel("environment-change")["scopes"] = ["reserve"]
        self.rejects("fuera de la disposición")

    def test_empty_scope(self):
        self.rel("environment-change")["scopes"] = []
        self.rejects("ámbitos vacíos")

    def test_missing_decision_owner(self):
        self.batch["provisions"][0]["decision"] = "A8.2"
        self.rejects("decisión de origen")

    def test_line_number_is_not_a_provision_key(self):
        row = self.batch["provisions"][0]
        row.update(key="L42", id=f"D-278/L42@{self.old}")
        self.rejects("puramente posicional")

    def test_earlier_revision_cannot_modify_a_later_revision(self):
        change = self.rel("environment-change")
        change["origin"], change["target"] = change["target"], change["origin"]
        change["citation"] = "limits-v1"
        self.rejects("ascendencia inválida")

    def test_cycle_at_same_commit(self):
        first = self.batch["provisions"][0]
        second = first | {"id": f"D-278/second@{self.old}", "key": "second"}
        self.batch["provisions"].append(second)
        for a, b in ((first, second), (second, first)):
            self.batch["relations"].append(self.rel("environment-change") | dict(
                id="loop-" + a["key"], origin=a["id"], target=b["id"], citation="limits-v1"))
        self.rejects("ciclo de precedencia")

    def test_possible_conflict_blocks_both_sides_only_in_disputed_scope(self):
        result = self.check()["indexes"]["provision_scopes"]
        conflicts = [r for r in result if r["state"] == "conflict"]
        self.assertEqual({f"D-277/A8.2/exit@{self.old}", f"D-278/exit@{self.new}"},
                         {r["provision"] for r in conflicts})
        self.assertTrue(all(r["open_conflicts"] == ["exit-conflict"] for r in conflicts))
        self.assertTrue(any(r["state"] == "current" for r in result))
        issue = self.batch["issues"][0]
        issue.update(status="resolved", resolution="observation")
        self.rejects("resolución sin respaldo autorizado")

    def test_rounds_and_verified_derivation(self):
        rounds = self.check()["indexes"]["by_target"]["H5"]
        self.assertEqual(["parent-H5a", "parent-H5b"], rounds)
        self.rel("parent-H5a")["target"] = "LDT"
        self.rejects("derivación no reproducible")

    def test_unresolved_conflict_follows_an_explicit_refinement(self):
        contested = item(self.batch["provisions"], f"D-278/exit@{self.new}")
        later = contested | dict(key="clarified-exit", id=f"D-278/clarified-exit@{self.new}")
        self.batch["provisions"].append(later)
        self.batch["relations"].append(self.rel("environment-change") | dict(
            id="clarify-exit", origin=later["id"], target=contested["id"], scopes=["exit"], citation="exit"))
        states = self.check()["indexes"]["provision_scopes"]
        self.assertEqual(["exit-conflict"], next(r["open_conflicts"] for r in states if r["provision"] == later["id"]))

    def test_divergent_successors_require_an_issue(self):
        change = self.rel("environment-change")
        rival = item(self.batch["provisions"], change["origin"]) | dict(
            key="other", id=f"D-278/other@{self.new}")
        self.batch["provisions"].append(rival)
        self.batch["relations"].append(change | dict(id="alternative-outcome", origin=rival["id"]))
        self.rejects("sucesores incompatibles")

    def test_unresolved_reference_is_kept_outside_valid_edges(self):
        self.batch["issues"].append(dict(id="missing-report", kind="unresolved_reference",
            severity="review_required", status="open", subjects=["BUG-001"], scopes=["audit"],
            reason="Synthetic missing report", citation="bugs", unresolved="absent.md"))
        result = self.check()
        self.assertNotIn("absent.md", result["indexes"]["by_target"])
        self.assertIn("absent.md", [i.get("unresolved") for i in result["batch"]["issues"]])

    def test_unqualified_round_or_physical_identifier(self):
        item(self.batch["entities"], "H5/H5a/R0")["id"] = "R0"
        self.rejects("identidad compuesta")
        item(self.batch["entities"], "R0")["id"] = "H5/H5a/R0"
        item(self.batch["entities"], "GDT")["id"] = "source/file.txt"
        self.rejects("ID lógico")

    def test_aliases_and_ambiguous_equivalence(self):
        index = self.check()["indexes"]["concept_by_alias"]
        self.assertEqual("LDT", index["local descriptor table"])
        self.assertEqual("GDT", index["global descriptor table"])
        item(self.batch["entities"], "GDT")["aliases"][0]["name"] = "Local Descriptor Table"
        self.rejects("alias ambiguo")
        self.batch["issues"].append(dict(id="names-conflict", subjects=["LDT", "GDT"], status="open",
            scopes=["identity"], severity="review_required", kind="ambiguous_identity",
            reason="Synthetic alias collision", citation="names"))
        self.assertNotIn("local descriptor table", self.check()["indexes"]["concept_by_alias"])

    def test_bug_001_cannot_borrow_bug_008_verification_or_closure(self):
        for rid in ["event-verify-eight", "event-close-eight"]:
            with self.subTest(rid=rid):
                self.rel(rid)["target"] = "BUG-001"
                self.rejects("evidencia incompatible")
                self.rel(rid)["target"] = "BUG-008"

    def test_evidence_cannot_be_relabelled_to_another_bug(self):
        item(self.batch["citations"], "verify-eight")["attestation"]["subject"] = "BUG-001"
        self.rejects("atribución de evidencia")

    def test_fix_cannot_be_used_as_verification(self):
        self.rel("event-fix-one")["type"] = "verifies"
        self.rel("event-fix-one")["basis"] = "event-fix-eight"
        self.rejects("evidencia incompatible")

    def test_close_requires_individual_verification(self):
        self.batch["relations"].remove(self.rel("event-verify-eight"))
        self.rejects("falta verifies anterior")

    def test_verification_requires_the_specific_fix(self):
        self.rel("event-verify-eight")["basis"] = "event-fix-one"
        self.rejects("falta implements anterior y específica para BUG-008")

    def test_verification_cannot_be_reused_as_closure(self):
        cite = item(self.batch["citations"], "verify-eight")
        item(self.batch["citations"], "close-eight")["quote"] = cite["quote"]
        self.rejects("misma cita atribuida a etapas")

    def test_bug_status_requires_events(self):
        item(self.batch["entities"], "BUG-001")["status"] = "closed"
        self.rejects("estado sin su cadena")

    def test_open_bug_can_affect_a_later_capability(self):
        self.batch["relations"].remove(self.rel("event-fix-one"))
        item(self.batch["entities"], "BUG-001")["status"] = "open"
        self.batch["relations"].append(self.rel("topical") | dict(
            id="pending-impact", type="affects", origin="BUG-001", target="H5", citation="bugs"))
        self.assertIn("pending-impact", self.check()["indexes"]["by_target"]["H5"])

    def test_observation_is_not_normative(self):
        item(self.batch["provisions"], f"D-278/limit@{self.new}")["citation"] = "observation"
        self.rejects("respaldo normativo")

    def test_inference_is_external_and_excluded_from_accepted_indexes(self):
        candidate = synthetic.candidates(self.new)
        self.assertEqual(self.check(), self.check(candidate))
        self.batch["relations"].append(candidate["candidates"][0])
        self.rejects("'inferred' no está en")

    def test_candidate_cannot_be_preapproved(self):
        candidate = synthetic.candidates(self.new)
        candidate["candidates"][0]["validation"] = "accepted"
        with self.assertRaisesRegex(Invalid, "'accepted' no está en"):
            self.check(candidate)

    def test_references_must_resolve(self):
        self.rel("topical")["target"] = "D-999"
        self.rejects("extremos inexistentes")

    def test_invalid_relation_kind(self):
        self.rel("topical")["type"] = "approves_everything"
        self.rejects("'approves_everything' no está en")

    def test_wrong_relation_signature(self):
        self.rel("topical")["type"] = "implements"
        self.rejects("implementación incompatible")

    def test_cite_is_pinned_to_its_historical_blob(self):
        self.assertFalse((self.repo / "first.txt").exists())
        self.check()
        item(self.batch["citations"], "limits-v1")["commit"] = self.new
        self.rejects("blob inexistente")

    def test_ambiguous_quote_and_untracked_path(self):
        cite = item(self.batch["citations"], "limits-v1")
        cite["quote"] = "Repeated."
        self.rejects("cita ausente o ambigua")
        cite["path"] = "untracked.txt"
        (self.repo / "untracked.txt").write_text("Repeated.", encoding="utf-8")
        self.rejects("blob inexistente")

    def test_missing_or_future_commit(self):
        self.batch["revision"] = "0" * 40
        self.rejects("commit inexistente")
        self.batch["revision"] = self.old
        self.rejects("posterior o ajena")

    def test_duplicate_entity_and_unrecognised_schema(self):
        self.batch["entities"].append(self.batch["entities"][0])
        self.rejects("id duplicado")
        self.batch["schema_version"] = True
        self.rejects("integer")

    def test_unsupported_version_and_extra_field(self):
        self.batch["schema_version"] = 2
        self.rejects("2 no está en")
        self.batch["schema_version"] = 1
        self.batch["entities"][0]["ai_guess"] = "accepted"
        self.rejects("propiedad no admitida")

    def test_all_accepted_relations_remain_available_without_candidates(self):
        first = self.check()
        with tempfile.TemporaryDirectory() as tmp:
            other_repo = Path(tmp)
            old, new = synthetic.history(other_repo)
            self.assertEqual((self.old, self.new), (old, new))
            self.assertEqual(first, validate(synthetic.batch(old, new), other_repo))

    def test_cli_is_deterministic_and_preserves_last_good_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            inputs, output, pending = [base / name for name in ("batch.json", "checked.json", "ai.json")]
            command = [sys.executable, "-B", str(VALIDATION / "validate.py"), str(inputs),
                       "--repo", str(self.repo), "--output", str(output)]

            def invoke(*extra, seed="1"):
                return subprocess.run(command + list(extra), capture_output=True, text=True,
                                      env=dict(os.environ, PYTHONHASHSEED=seed))

            inputs.write_text(json.dumps(self.batch), encoding="utf-8")
            run = invoke()
            self.assertEqual(0, run.returncode, run.stderr)
            accepted = output.read_bytes()
            rng = random.Random(42)

            def permute(value):
                if isinstance(value, list):
                    rng.shuffle(value)
                    for v in value:
                        permute(v)
                elif isinstance(value, dict):
                    for v in value.values():
                        permute(v)

            permute(self.batch)
            inputs.write_text(json.dumps(self.batch), encoding="utf-8")
            pending.write_text(json.dumps(synthetic.candidates(self.new)), encoding="utf-8")
            run = invoke("--candidates", str(pending), seed="123")
            self.assertEqual(0, run.returncode, run.stderr)
            self.assertEqual(accepted, output.read_bytes())
            self.rel("topical")["target"] = "missing"
            inputs.write_text(json.dumps(self.batch), encoding="utf-8")
            bad = invoke()
            self.assertNotEqual(0, bad.returncode)
            self.assertIn("topical", bad.stderr)
            self.assertEqual(accepted, output.read_bytes())
            inputs.write_text('{"id":1,"id":2}', encoding="utf-8")
            self.assertIn("clave JSON duplicada", invoke().stderr)
            self.assertEqual(accepted, output.read_bytes())


if __name__ == "__main__":
    unittest.main()
