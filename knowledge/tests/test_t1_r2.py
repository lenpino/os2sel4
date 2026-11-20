"""R2 tests on synthetic amendments above the real, pinned T0 publication."""

import copy
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from test_t1_r1 import (AUTH, REGISTER, SPEC_PATH, T0, T0_ADVANCE, T0_MANIFEST,
                        citation, git, pin, scope, snapshot, write)

KNOWLEDGE = Path(__file__).resolve().parents[1]
REPO = KNOWLEDGE.parent
CLI = KNOWLEDGE / "integration" / "semantic.py"
sys.path.insert(0, str(CLI.parent))
from provenance import digest, json_bytes, load_base
from semantic import integrate
from incremental import extract_delta
from storage import Invalid, Sources

CONDITION = "Precondición: dos hilos con la misma prioridad y escritor final bajo cerrojo."
EXCEPTION = "Exclusión: la medición no compara resultados crudos de LDTD."
OBSERVATION = "Resultado: el límite fue 2048 bytes exclusivamente en el banco sintético."
NEW = "En el banco sintético, D-278 precisa el límite exacto del entorno a 2048 bytes."
CONTRARY = "D-400 fija el límite del mismo entorno sintético en 4096 bytes."
EVIDENCE = "docs/investigacion/t1-r2/sintetico.md"
FOREIGN = "docs/fuera-de-s20.md"
AUDIT = "docs/revision-bugs/t1-r2-audit.md"
REVIEW = "t1-r2-review.json"
MISSING = "docs/investigacion/t1-r2/fuente-critica.md"
OLD = "D-278/limites-descriptores@475fa2b5ecfed11dbb6c2d75df897968ef6f8da0"

AUDIT_QUOTES = {
    "detection": "Detección individual de BUG-099 en el banco de prueba.",
    "implementation": "Corrección individual para BUG-099 aplicada en el corte revisado.",
    "verification": "Verificación individual de BUG-099: el caso dirigido pasó en host.",
    "closure": "Registro individual del cierre de BUG-099 en la auditoría.",
    "closure-authorization": "El responsable aprueba el cierre de BUG-099 tras la verificación individual.",
    "detection-100": "Detección individual de BUG-100 en el banco de prueba.",
    "deferred": "BUG-100 permanece diferido para una actualización posterior.",
    "deferred-authorization": "El responsable autoriza diferir BUG-100.",
    "other": "Verificación individual de BUG-008: caso dirigido correcto en host.",
}


def v1_citation(identifier, rev, path, quote, authority):
    return dict(id=identifier, **citation(rev, path, quote), authority=authority)


def provision(owner, key, rev, scopes, cite, status="approved"):
    return dict(id=f"{owner}/{key}@{rev}", schema_version=1, owner=owner,
                decision=owner, key=key, revision=rev, scopes=scopes, citation=cite, status=status)


def entity(identifier, kind, cite, status):
    return dict(id=identifier, schema_version=1, type=kind, title=identifier, citation=cite, status=status)


def relation(identifier, kind, origin, target, cite, **extra):
    return dict(id=identifier, type=kind, origin=origin, target=target, citation=cite,
                provenance="explicit", validation="accepted", **extra)


def unit(identifier, changes=()):
    return dict(id=identifier, changes=list(changes),
                records={k: [] for k in ("citations", "entities", "provisions", "relations", "issues")},
                candidates=[], impacts=[], dependencies=[], requires=[], evidence=[], audit_events=[])


def plan_bytes(repo, plan):
    write(repo, REVIEW, json_bytes(plan).decode())
    return snapshot(repo, "Pin synthetic semantic review")


def fixture(repo, recorded=False):
    git(repo.parent, "clone", "--shared", "--no-checkout", "-q", str(REPO), str(repo))
    git(repo, "config", "user.name", "Architect fixture")
    git(repo, "config", "user.email", "architect@example.invalid")
    git(repo, "config", "commit.gpgsign", "false")
    git(repo, "checkout", "-qb", "r2-fixture", T0)
    body = (repo / REGISTER).read_text()
    old_row = next(line for line in body.splitlines() if line.startswith("| D-214 |"))
    clause = old_row.split(" | ", 2)[1]
    target = next(line for line in body.splitlines() if line.startswith("| D-278 |"))
    marker = target.index("(1) ")
    amended = target[:marker + 4] + NEW + " " + target[marker + 4:]
    write(repo, REGISTER, body.replace(target, amended, 1) + f"\n| D-400 | {CONTRARY} | Aprobada |\n")
    decision = "El arquitecto aprueba y cierra definitivamente la Spec S20 sintética."
    write(repo, SPEC_PATH, "# Spec S20 sintética\n" + decision
          + "\nD-214 y D-999; [fuente fuera de alcance](../fuera-de-s20.md).\n")
    write(repo, EVIDENCE, "# Sonda sintética\n" + "\n".join((CONDITION, EXCEPTION, OBSERVATION)) + "\n")
    write(repo, FOREIGN, "# Otra Spec\nTexto ajeno a S20.\n")
    end = snapshot(repo, "Synthetic S20 technical closure")
    cutoff = end
    if recorded:
        write(repo, AUDIT, "# Informe Codex S20\n" + "\n".join(AUDIT_QUOTES.values()) + "\n")
        cutoff = snapshot(repo, "Synthetic Codex audit")
        audit = dict(state="recorded", scope="S20", reviewed_commit=end,
                     report=citation(cutoff, AUDIT, "# Informe Codex S20"))
    else:
        audit = dict(state="pending", scope="S20", reason="informe pendiente")
    base = dict(commit=T0, advance_commit=T0_ADVANCE, source_cut=T0,
                manifest=dict(path=T0_MANIFEST, sha256=digest((repo / T0_MANIFEST).read_bytes())))
    act = citation(end, SPEC_PATH, decision)
    receipt = dict(version=1, base=base, source_cut=cutoff, spec=dict(
        id="S20", scope="S20", approved_version=citation(end, SPEC_PATH, "# Spec S20 sintética"),
        approval=dict(kind="unconditional", spec="S20", scope="S20", source=act),
        closure=dict(kind="definitive", spec="S20", scope="S20", commit=end, source=act), conditions=[]),
        audit=audit, missing_sources=[dict(source=MISSING, scope="reserva", reason="fuente ausente", critical=True)],
        scope=[scope(REGISTER, REGISTER, "spec"), scope(None, SPEC_PATH, "spec"),
               scope(None, EVIDENCE, "related_documentation")])
    auth_rev = pin(repo, receipt)
    delta = extract_delta(repo, auth_rev, AUTH)
    changes = {entry["after"]["path"]: entry["id"] for entry in delta["files"] if entry["after"]}

    normative = unit("normative", [changes[REGISTER], changes[EVIDENCE]])
    edited = provision("D-278", "limites-descriptores", end, ["entorno"], "exact-env")
    normative["records"].update(
        citations=[v1_citation("exact-env", end, REGISTER, NEW, "normative"),
                   v1_citation("observed-env", end, EVIDENCE, OBSERVATION, "evidence"),
                   v1_citation("condition-env", end, EVIDENCE, CONDITION, "evidence"),
                   v1_citation("exception-env", end, EVIDENCE, EXCEPTION, "evidence")],
        entities=[entity("trial-env", "evidence", "observed-env", "observed")],
        provisions=[edited],
        relations=[relation("env-precision", "refines", edited["id"], OLD, "exact-env",
                            scopes=["entorno"], extent="partial"),
                   relation("env-evidence", "evidenced_by", edited["id"], "trial-env", "observed-env")])
    normative["impacts"] = [dict(provision=OLD, scope="entorno", state="refined")]
    normative["evidence"] = [dict(relation="env-evidence", scopes=["entorno"],
                                 conditions=["condition-env"], exceptions=["exception-env"],
                                 run={"result": "observed-env"})]

    history = unit("historic", [changes[SPEC_PATH]])
    historic = v1_citation("row-d214", T0_ADVANCE, REGISTER, old_row, "normative")
    history["dependencies"] = [dict(kind="identifier", target="D-214", scopes=["criterio-citado"],
                                    status="reviewed", source=citation(T0_ADVANCE, REGISTER, old_row),
                                    reason="Revisión de una disposición del registro en la prueba")]
    history["records"].update(citations=[historic, v1_citation("clause-d214", T0_ADVANCE, REGISTER,
                                                               clause, "normative")],
                              entities=[entity("D-214", "decision", "row-d214", "approved")],
                              provisions=[provision("D-214", "criterio", T0_ADVANCE,
                                                    ["criterio-citado"], "clause-d214")])
    deferred = unit("missing", [changes[SPEC_PATH]])
    deferred["requires"] = [MISSING]
    deferred["dependencies"] = [dict(kind="identifier", target="D-999", scopes=["reserva"], status="unresolved",
                                      source=None, reason="El registro carece de una fuente para D-999")]
    units = [normative, history, deferred]
    if recorded:
        audit_unit = unit("audit")
        audit_unit["audit_events"] = [
            dict(id="evt-" + stage, bug="BUG-099", stage=stage,
                 source=citation(cutoff, AUDIT, AUDIT_QUOTES[stage]),
                 basis={"verification": "evt-implementation", "closure": "evt-verification"}.get(stage),
                 revision=end if stage in ("implementation", "verification") else None,
                 authorization=(citation(cutoff, AUDIT, AUDIT_QUOTES["closure-authorization"])
                                if stage == "closure" else None))
            for stage in ("detection", "implementation", "verification", "closure")
        ]
        for stage in ("detection", "deferred"):
            audit_unit["audit_events"].append(
                dict(id="evt-100-" + stage, bug="BUG-100", stage=stage,
                     source=citation(cutoff, AUDIT, AUDIT_QUOTES["detection-100" if stage == "detection" else stage]),
                     basis=None, revision=None, authorization=(citation(cutoff, AUDIT, AUDIT_QUOTES["deferred-authorization"])
                                                if stage == "deferred" else None)))
        audit_unit["evidence"] = [dict(relation="evt-verification", scopes=["S20"], conditions=[], exceptions=[],
                                      run={key: "cite-audit-evt-verification"
                                           for key in ("result", "program", "environment")})]
        units.append(audit_unit)
    plan = dict(version=1, delta_sha256=digest(json_bytes(delta)), units=units)
    return delta, plan, plan_bytes(repo, plan)


def cli(repo, delta_path, rev):
    return subprocess.run([sys.executable, "-B", str(CLI), "--repo", str(repo), "--delta", str(delta_path),
                           "--review-commit", rev, "--review-path", REVIEW], capture_output=True)


class SemanticR2(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.directory = Path(temp.name)
        cls.repo = cls.directory / "pending"
        cls.data, cls.plan, cls.review = fixture(cls.repo)
        cls.recorded_repo = cls.directory / "recorded"
        cls.audit_data, cls.audit_plan, cls.audit_review = fixture(cls.recorded_repo, recorded=True)
        cls.delta_path = cls.directory / "delta.json"
        cls.delta_path.write_bytes(json_bytes(cls.data))
        cls.base, _ = load_base(Sources(cls.repo), cls.data["base"])

    def mutation(self, transform, recorded=False, delta=None):
        repo, source, plan = ((self.recorded_repo, self.audit_data, self.audit_plan)
                              if recorded else (self.repo, self.data, self.plan))
        new = copy.deepcopy(plan)
        transform(new)
        path = "variant-" + digest(json_bytes(new)) + ".json"
        existing = repo / path
        if not existing.exists():
            write(repo, path, json_bytes(new).decode())
            snapshot(repo, "Pin variant " + path)
        rev = git(repo, "rev-parse", "HEAD")
        return integrate(repo, source if delta is None else delta, rev, path)

    def test_provisional_reconstruction_preserves_unaffected_rows(self):
        result = integrate(self.repo, self.data, self.review, REVIEW)
        self.assertEqual(result["status"], "provisional")
        actual = result["knowledge"]
        old_index = {(r["provision"], r["scope"]): r for r in self.base["indexes"]["provision_scopes"]}
        new_index = {(r["provision"], r["scope"]): r for r in actual["indexes"]["provision_scopes"]}
        self.assertEqual({key for key in old_index if old_index[key] != new_index[key]}, {(OLD, "entorno")})
        self.assertEqual(new_index[OLD, "entorno"]["state"], "refined")
        for name in ("provisions", "relations", "issues", "citations", "entities"):
            old = {v["id"]: v for v in self.base["batch"][name]}
            actual_rows = {v["id"]: v for v in actual["batch"][name]}
            self.assertEqual({k: actual_rows[k] for k in old}, old)
        for field in set(self.base) - {"batch", "indexes"}:
            self.assertEqual(actual[field], self.base[field])
        self.assertEqual({r["state"] for r in result["units"]}, {"integrated", "deferred"})
        self.assertEqual(result["audit"]["record"]["state"], "pending")
        for issue in ("A8.2-D278", "BUG001-BUG008"):
            self.assertEqual(next(i for i in actual["batch"]["issues"] if i["id"] == issue)["status"], "open")

    def test_verified_history_promotes_only_reviewed_scope(self):
        result = integrate(self.repo, self.data, self.review, REVIEW)
        history = [r for r in result["scope_coverage"] if r["origin"] == "historical"]
        self.assertEqual([(r["dependency"], r["scope"], r["level"]) for r in history],
                         [("D-214", "criterio-citado", "reviewed_provision")])
        self.assertEqual(result["evidence"][0]["conditions"], ["condition-env"])
        self.assertEqual(result["evidence"][0]["exceptions"], ["exception-env"])
        self.assertEqual(result["evidence"][0]["scopes"], ["entorno"])

    def test_refinement_can_be_substitution_with_specific_scope(self):
        def replace(plan):
            change = plan["units"][0]
            change["records"]["relations"][0]["type"] = "supersedes"
            change["impacts"][0]["state"] = "superseded"

        result = self.mutation(replace)
        history = next(r for r in result["vigency"]["changes"] if r["before"])
        self.assertEqual((history["after"]["state"], history["after"]["scope"]), ("superseded", "entorno"))

    def test_competing_revision_becomes_reviewable_conflict(self):
        def overlap(plan):
            change = plan["units"][0]
            del change["records"]["relations"][0]
            change["impacts"] = []

        result = self.mutation(overlap)
        old = next(r["after"] for r in result["vigency"]["changes"]
                   if r["after"]["provision"] == OLD and r["after"]["scope"] == "entorno")
        self.assertEqual(old["state"], "conflict")
        self.assertTrue(set(old["open_conflicts"]) <= set(result["automatic_conflicts"]))
        self.assertTrue(old["open_conflicts"])

    def test_cross_decision_conflict_is_preserved_as_open(self):
        def contradict(plan):
            change = plan["units"][0]
            rev = self.data["range"]["to_commit"]
            contrary = provision("D-400", "limite", rev, ["entorno"], "contrary-cite")
            change["records"]["citations"].append(
                v1_citation("contrary-cite", rev, REGISTER, CONTRARY, "normative"))
            change["records"]["entities"].append(entity("D-400", "decision", "contrary-cite", "approved"))
            change["records"]["provisions"].append(contrary)
            change["records"]["relations"].append(
                relation("contrary-env", "contradicts", contrary["id"], OLD, "contrary-cite"))
            change["records"]["issues"].append(dict(
                id="t1-open-env-conflict", kind="possible_conflict", severity="review_required",
                status="open", subjects=[contrary["id"], OLD], scopes=["entorno"],
                reason="Dos decisiones citan límites distintos para ese ámbito.", citation="contrary-cite"))
            change["impacts"][0]["state"] = "conflict"

        result = self.mutation(contradict)
        issue = next(i for i in result["knowledge"]["batch"]["issues"] if i["id"] == "t1-open-env-conflict")
        self.assertEqual(issue["status"], "open")
        self.assertEqual(result["automatic_conflicts"], [])

    def test_unreviewed_history_defers_that_unit(self):
        def located(plan):
            plan["units"][1]["dependencies"][0]["status"] = "located"

        result = self.mutation(located)
        self.assertFalse(any(r["provision"].startswith("D-214") for r in result["scope_coverage"]))
        self.assertEqual(next(unit["state"] for unit in result["units"] if unit["id"] == "historic"), "deferred")

    def test_inferences_are_separate(self):
        def inferred(plan):
            candidate = dict(id="infer-d214", type="depends_on", origin="D-278", target="D-214",
                             citation="row-d214", provenance="inferred", validation="pending_review",
                             reason="Relación posible a revisar")
            plan["units"][1]["candidates"].append(candidate)

        result = self.mutation(inferred)
        self.assertIn("infer-d214", {r["id"] for r in result["candidates"]["candidates"]})
        self.assertNotIn("infer-d214", {r["id"] for r in result["knowledge"]["batch"]["relations"]})

    def test_recorded_audit_keeps_stages_and_authority_separate(self):
        result = integrate(self.recorded_repo, self.audit_data, self.audit_review, REVIEW)
        bug = {row["id"]: row["status"] for row in result["knowledge"]["batch"]["entities"] if row["type"] == "bug"}
        self.assertEqual(bug, {"BUG-001": "fixed", "BUG-008": "closed", "BUG-099": "closed", "BUG-100": "open"})
        self.assertEqual({e["stage"] for e in result["audit"]["events"]},
                         {"detection", "implementation", "verification", "closure", "deferred"})
        self.assertEqual(next(e for e in result["audit"]["events"] if e["stage"] == "closure")["basis"],
                         "evt-verification")

    def test_replay_processes_and_a_clean_clone(self):
        first = cli(self.repo, self.delta_path, self.review)
        second = cli(self.repo, self.delta_path, self.review)
        clone = self.directory / "clean"
        git(self.directory, "clone", "--shared", "-q", str(self.repo), str(clone))
        third = cli(clone, self.delta_path, self.review)
        self.assertEqual([run.returncode for run in (first, second, third)], [0, 0, 0], third.stderr)
        self.assertEqual(first.stdout, second.stdout)
        self.assertEqual(first.stdout, third.stdout)
        self.assertEqual(git(clone, "status", "--porcelain"), "")

    def test_tampered_r1_delta_rejected_without_result(self):
        dirty = copy.deepcopy(self.data)
        dirty["pending_changes"] = []
        path = self.directory / "tampered.json"
        path.write_bytes(json_bytes(dirty))
        result = cli(self.repo, path, self.review)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, b"")
        self.assertIn(b"difiere del extractor R1", result.stderr)

    def test_review_cannot_accredit_another_delta(self):
        with self.assertRaisesRegex(Invalid, "acredita otro delta"):
            self.mutation(lambda p: p.update(delta_sha256="0" * 64))

    def test_ambiguous_change_cannot_be_selected(self):
        foreign = next(row["id"] for row in self.data["files"] if row["after"]["path"] == FOREIGN)
        with self.assertRaisesRegex(Invalid, "ambiguo o ajeno"):
            self.mutation(lambda p: p["units"][0]["changes"].append(foreign))

    def test_link_to_ambiguous_file_cannot_accredit_it(self):
        def borrow(plan):
            plan["units"][1]["records"]["citations"].append(
                v1_citation("outside-source", self.data["range"]["to_commit"], FOREIGN,
                            "Texto ajeno a S20.", "evidence"))

        with self.assertRaisesRegex(Invalid, "cita ajena"):
            self.mutation(borrow)

    def test_scope_does_not_expand_to_unaffected_obligation(self):
        with self.assertRaisesRegex(Invalid, "ámbito fuera"):
            self.mutation(lambda p: p["units"][0]["records"]["relations"][0]["scopes"].append("comparacion-entorno"))

    def test_unlisted_vigency_change_rejected(self):
        with self.assertRaisesRegex(Invalid, "impactos de vigencia"):
            self.mutation(lambda p: p["units"][0].update(impacts=[]))

    def test_existing_revision_cannot_be_overwritten(self):
        old = next(r for r in self.base["batch"]["provisions"] if r["id"] == OLD)
        with self.assertRaisesRegex(Invalid, "existente o duplicado"):
            self.mutation(lambda p: p["units"][0]["records"]["provisions"].append(old))

    def test_promotion_beyond_historical_scope_rejected(self):
        with self.assertRaisesRegex(Invalid, "excede el ámbito histórico"):
            self.mutation(lambda p: p["units"][1]["records"]["provisions"][0]["scopes"].append("otra-plataforma"))

    def test_critical_missing_source_cannot_disappear(self):
        with self.assertRaisesRegex(Invalid, "fuente crítica del delta"):
            self.mutation(lambda p: p["units"].pop(2))

    def test_qualifications_cannot_be_omitted_or_widened(self):
        with self.assertRaisesRegex(Invalid, "evidencias sin condiciones"):
            self.mutation(lambda p: p["units"][0].update(evidence=[]))
        with self.assertRaisesRegex(Invalid, "evidencia excede"):
            self.mutation(lambda p: p["units"][0]["evidence"][0]["scopes"].append("modulos"))

    def test_pending_audit_rejects_stages(self):
        with self.assertRaisesRegex(Invalid, "auditoría pendiente"):
            self.mutation(lambda p: p["units"].append(copy.deepcopy(self.audit_plan["units"][3])))

    def test_borrowing_evidence_between_inherited_bugs_is_rejected(self):
        def borrow(plan):
            event = plan["units"][3]["audit_events"][2]
            event["bug"] = "BUG-001"
            event["source"]["quote"] = AUDIT_QUOTES["other"]

        with self.assertRaisesRegex(Invalid, "atribuida a otro bug"):
            self.mutation(borrow, recorded=True)

    def test_closure_requires_separate_authority(self):
        with self.assertRaisesRegex(Invalid, "etapa requiere acto"):
            self.mutation(lambda p: p["units"][3]["audit_events"][3].update(authorization=None), recorded=True)

    def test_verification_revision_must_include_its_fix(self):
        with self.assertRaisesRegex(Invalid, "no contiene la corrección"):
            self.mutation(lambda p: p["units"][3]["audit_events"][2].update(revision=T0_ADVANCE), recorded=True)


if __name__ == "__main__":
    unittest.main()
