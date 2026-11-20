"""Synthetic and pinned-document checks for the T1-R1 extractor."""

import copy
import hashlib
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

KNOWLEDGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(KNOWLEDGE / "extraction"))
from incremental import References, extract_delta, git_changes, process_file
from storage import Invalid, Sources
from t1_authorization import T0, T0_ADVANCE, T0_MANIFEST, unique_citation

REPO = KNOWLEDGE.parent
CLI = KNOWLEDGE / "extraction" / "incremental.py"
AUTH = "authorization.json"
SPEC_PATH = "docs/specs/S20.md"
ACT = "docs/sesiones/s20.md"
REGISTER = "docs/decisiones.md"
ENV = dict(os.environ, GIT_AUTHOR_DATE="2026-11-20T14:00:00Z",
           GIT_COMMITTER_DATE="2026-11-20T14:00:00Z", GIT_CONFIG_NOSYSTEM="1",
           GIT_CONFIG_GLOBAL=os.devnull)


def git(repo, *args):
    return subprocess.check_output(["git", "-C", str(repo), *args], env=ENV).decode().strip()


def write(repo, path, text):
    file = repo / path
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_text(text, encoding="utf-8")


def snapshot(repo, message):
    git(repo, "add", "-A")
    git(repo, "commit", "-qm", message)
    return git(repo, "rev-parse", "HEAD")


def init(repo):
    git(repo, "init", "-q", "-b", "main", "--object-format=sha1")
    git(repo, "config", "user.name", "Architect fixture")
    git(repo, "config", "user.email", "architect@example.invalid")
    git(repo, "config", "commit.gpgsign", "false")


def citation(rev, path, quote):
    return dict(commit=rev, path=path, quote=quote)


def scope(before, after, category):
    return dict(old_path=before, new_path=after, category=category, reason=f"Ámbito sintético {category}")


def pin(repo, receipt):
    write(repo, AUTH, json.dumps(receipt, ensure_ascii=False, sort_keys=True, indent=2) + "\n")
    return snapshot(repo, "Pin fixture authorization")


def fixture(repo):
    init(repo)
    write(repo, REGISTER, "| D-200 | Fuente histórica. | Aprobada |\n"
          "| D-278 | (1) Límite inicial. (2) Selector fijo. (3) Reserva fija. "
          "(4) Mapeo fijo. (5) Reserva crítica. (6) Medición existente. | Aprobada |\n")
    write(repo, "docs/old/conditions.md", "# Condiciones\n\n[Origen](../source.md)\n")
    write(repo, "docs/source.md", "# Origen histórico\n")
    write(repo, "docs/removed.md", "# Retirado\n")
    write(repo, "docs/foreign.md", "# Otra Spec\nInicio\n")
    write(repo, "idl/clock.toml", '[service]\nname = "clock"\n[[op]]\nname = "wait"\nnumber = 0\n')
    base = snapshot(repo, "Synthetic technical base")
    git(repo, "checkout", "-qb", "published-base")
    manifest = json.dumps(dict(manifest_version=1, knowledge_schema_version=1,
                               kind="spec_close", range=dict(to_commit=base), source_cut=base)) + "\n"
    write(repo, "base.json", manifest)
    publication = snapshot(repo, "Synthetic accepted publication")
    git(repo, "checkout", "-q", "main")

    write(repo, SPEC_PATH, "# Spec S20\n\n## Diseño\nCambio aprobado.\n")
    write(repo, ACT, "El arquitecto aprueba S20 completa con condición C1.\nC1: conservar la prueba.\n")
    approval = snapshot(repo, "Record conditional approval")
    write(repo, ACT, (repo / ACT).read_text() + "C1 cumplida mediante la prueba registrada.\n")
    register = (repo / REGISTER).read_text().replace("Límite inicial.", "Límite nuevo (precisa D-200).")
    write(repo, REGISTER, register)
    write(repo, SPEC_PATH, (repo / SPEC_PATH).read_text() +
          "- Depende de: S11.\nReferencia D-200, D-999 y [fuente faltante](../missing.md).\n")
    target = repo / "docs/new/deep/conditions.md"
    target.parent.mkdir(parents=True)
    (repo / "docs/old/conditions.md").rename(target)
    (repo / "docs/removed.md").unlink()
    write(repo, "docs/foreign.md", "# Otra Spec\nCambio de S21.\n")
    write(repo, "docs/unknown.md", "# Cambio sin atribución\n")
    write(repo, "idl/clock.toml", (repo / "idl/clock.toml").read_text().replace("number = 0", "number = 1"))
    write(repo, "test/fixtures/sample.bin", "\u0000raw")
    close = snapshot(repo, "Technical closure S20")
    statement = f"El arquitecto declara el cierre definitivo de S20 completa en {close}."
    write(repo, ACT, (repo / ACT).read_text() + statement + "\n")
    cutoff = snapshot(repo, "Record definitive closure in minutes")
    approved = dict(kind="conditional", spec="S20", scope="S20 completa",
                    source=citation(approval, ACT, "El arquitecto aprueba S20 completa con condición C1."))
    closed = dict(kind="definitive", spec="S20", scope="S20 completa", commit=close,
                  source=citation(cutoff, ACT, statement))
    receipt = dict(
        version=1,
        base=dict(commit=publication, manifest=dict(path="base.json", sha256=hashlib.sha256(manifest.encode()).hexdigest()),
                  advance_commit=base, source_cut=base),
        source_cut=cutoff,
        spec=dict(id="S20", scope="S20 completa",
                  approved_version=citation(approval, SPEC_PATH, "# Spec S20"),
                  approval=approved, closure=closed,
                  conditions=[dict(condition=citation(approval, ACT, "C1: conservar la prueba."),
                                   disposition="fulfilled",
                                   evidence=citation(close, ACT, "C1 cumplida mediante la prueba registrada."))]),
        audit=dict(state="pending", scope="S20 completa", reason="informe pendiente"),
        missing_sources=[dict(source="docs/missing.md", scope="S20", reason="declarada ausente", critical=True)],
        scope=[scope(REGISTER, REGISTER, "spec"), scope(None, SPEC_PATH, "spec"),
               scope(None, ACT, "related_documentation"), scope("idl/clock.toml", "idl/clock.toml", "spec"),
               scope("docs/old/conditions.md", "docs/new/deep/conditions.md", "related_documentation"),
               scope("docs/removed.md", None, "independent"), scope("docs/foreign.md", "docs/foreign.md", "other_spec"),
               scope(None, "test/fixtures/sample.bin", "spec")],
    )
    return receipt, pin(repo, receipt)


def cli(repo, revision):
    return subprocess.run([sys.executable, "-B", str(CLI), "--repo", str(repo),
                           "--authorization-commit", revision, "--authorization-path", AUTH],
                          check=False, capture_output=True)


class IncrementalR1(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.repo = self.root / "fixture"
        self.repo.mkdir()
        self.receipt, self.authorization = fixture(self.repo)

    def delta(self):
        return extract_delta(self.repo, self.authorization, AUTH)

    def test_closed_scope_and_git_changes(self):
        result = self.delta()
        self.assertEqual(result["range"], dict(from_commit=self.receipt["base"]["advance_commit"],
                                              to_commit=self.receipt["spec"]["closure"]["commit"]))
        self.assertGreater(len(result["files"]), 5)
        self.assertEqual({item["kind"] for item in result["files"]}, {"added", "modified", "deleted", "renamed"})
        self.assertEqual({item["scope"]["category"] for item in result["pending_changes"]},
                         {"other_spec", "independent", "ambiguous"})
        self.assertTrue(result["missing_sources"][0]["critical"])
        self.assertEqual(result["hypotheses"], [])
        self.assertEqual(result["audit"]["state"], "pending")

    def test_partial_change_preserves_literal_clauses(self):
        result = self.delta()
        file = next(row for row in result["files"] if row["after"] and row["after"]["path"] == REGISTER)
        changes = file["facts"]["potentially_affected"]
        expected = "D-278/limites-descriptores"
        self.assertEqual({row["id"] for row in changes}, {expected, "D-278"})
        clauses = file["facts"]["identical_dispositions"]
        self.assertEqual(len(clauses), 5)
        self.assertNotIn(expected, clauses)
        provision = next(row for row in changes if row["id"] == expected)
        self.assertIn("Límite inicial", provision["before"]["source"]["text"])
        self.assertIn("Límite nuevo", provision["after"]["source"]["text"])
        self.assertNotIn("Selector", provision["after"]["source"]["text"])
        declarations = [claim for relation in file["documentary"]["relations"] for claim in relation["after"]]
        self.assertEqual([(claim["origin"], claim["target"]) for claim in declarations], [("D-278", "D-200")])

    def test_incomplete_partial_syntax_does_not_claim_removal(self):
        original = (self.repo / REGISTER).read_text()
        write(self.repo, REGISTER, original.replace("(6) Medición", "(7) Medición"))
        changed = snapshot(self.repo, "Unsupported numbering")
        start = self.receipt["spec"]["closure"]["commit"]
        sources = Sources(self.repo)
        raw = next(row for row in git_changes(sources, start, changed)
                   if row["after"]["path"] == REGISTER)
        document = process_file(sources, raw, References(sources, start, False))
        self.assertIn("unsupported_dispositions", {gap["kind"] for gap in document["coverage_gaps"]})
        self.assertEqual({row["change"] for row in document["facts"]["potentially_affected"]
                          if row["kind"] == "provision"}, {"unconfirmed"})

    def test_rename_rechecks_relative_reference(self):
        file = next(row for row in self.delta()["files"] if row["kind"] == "renamed")
        self.assertEqual(file["before"]["object"], file["after"]["object"])
        self.assertEqual(file["similarity"], 100)
        self.assertEqual(file["facts"]["lines_after"], [])
        refs = {ref["source"]["path"]: ref["resolution"]["state"] for ref in file["documentary"]["references"]}
        self.assertEqual(refs, {"docs/old/conditions.md": "historical",
                                "docs/new/deep/conditions.md": "unresolved"})

    def test_historical_missing_contract_and_evidence(self):
        data = self.delta()
        dependencies = {(row["kind"], row["target"]): row for row in data["dependencies"]}
        self.assertEqual(dependencies["identifier", "D-200"]["coverage"], "source_located")
        self.assertEqual(dependencies["identifier", "D-999"]["state"], "unresolved")
        self.assertEqual(dependencies["path", "docs/missing.md"]["state"], "unresolved")
        contract = next(row for row in data["files"] if row["after"] and row["after"]["path"] == "idl/clock.toml")
        self.assertIn("idl.clock.wait", {r["id"] for r in contract["facts"]["potentially_affected"]})
        raw = next(row for row in data["files"] if row["after"] and row["after"]["path"].endswith(".bin"))
        self.assertEqual(len(raw["facts"]["evidence_sources"]), 1)
        self.assertEqual(raw["coverage_gaps"][0]["kind"], "binary")

    def test_two_processes_and_fresh_clone_reproduce_bytes(self):
        one = cli(self.repo, self.authorization)
        clone = self.root / "clean"
        git(self.root, "clone", "--no-local", "-q", str(self.repo), str(clone))
        write(self.repo, REGISTER, "Cambios locales fuera del corte")
        for other in (cli(self.repo, self.authorization), cli(clone, self.authorization)):
            self.assertEqual((one.returncode, other.returncode), (0, 0), other.stderr)
            self.assertEqual(one.stdout, other.stdout)
        self.assertEqual(git(clone, "status", "--porcelain"), "")

    def test_each_literal_locator_matches_git(self):
        sources = Sources(self.repo)

        def verify(node):
            if isinstance(node, list):
                return sum(verify(child) for child in node)
            if not isinstance(node, dict):
                return 0
            if {"commit", "path", "line", "column", "text"} <= node.keys():
                body = sources.blob(node["commit"], node["path"])
                line = body.split("\n")[node["line"] - 1]
                column = node["column"] - 1
                self.assertEqual(line[column:column + len(node["text"])], node["text"])
                return 1
            return sum(verify(child) for child in node.values())

        self.assertGreater(verify(self.delta()), 35)

    def reject(self, transform, diagnostic):
        receipt = copy.deepcopy(self.receipt)
        transform(receipt)
        revision = pin(self.repo, receipt)
        run = cli(self.repo, revision)
        self.assertEqual(run.returncode, 1)
        self.assertEqual(run.stdout, b"")
        self.assertIn(diagnostic, run.stderr.decode())

    def test_no_approval_even_with_closure(self):
        self.reject(lambda r: r["spec"].pop("approval"), "Spec: campos esperados")

    def test_approval_literal_absent(self):
        self.reject(lambda r: r["spec"]["approval"]["source"].update(quote="Título sin aprobación"),
                    "cita ausente o ambigua")

    def test_approval_for_other_scope(self):
        self.reject(lambda r: r["spec"]["approval"].update(scope="R1 solamente"), "ámbito o Spec")

    def test_condition_without_accreditation(self):
        self.reject(lambda r: r["spec"].update(conditions=[]), "inventario y acreditación")

    def test_round_is_not_definitive(self):
        self.reject(lambda r: r["spec"]["closure"].update(kind="round"), "cierre definitivo")

    def test_later_act_must_identify_the_closure(self):
        self.reject(lambda r: r["spec"]["closure"]["source"].update(
            quote="C1 cumplida mediante la prueba registrada."), "acta posterior")

    def test_nonexistent_commit(self):
        self.reject(lambda r: r["spec"]["closure"].update(commit="0" * 40), "commit inexistente")

    def test_blob_cannot_be_closure(self):
        blob = git(self.repo, "rev-parse", f"{self.authorization}:{AUTH}")
        self.reject(lambda r: r["spec"]["closure"].update(commit=blob), "commit inexistente")

    def test_wrong_range(self):
        self.reject(lambda r: r["base"].update(advance_commit=r["source_cut"]),
                    "cortes de la base difieren del manifiesto")

    def test_divergence_between_range_endpoints(self):
        git(self.repo, "checkout", "-qb", "divergent", self.receipt["base"]["advance_commit"])
        write(self.repo, "divergence.md", "Separate line")
        divergent = snapshot(self.repo, "Divergent closure")
        git(self.repo, "checkout", "-q", "main")
        self.reject(lambda r: r["spec"]["closure"].update(commit=divergent), "cierre recuperable")

    def test_wrong_base_hash(self):
        self.reject(lambda r: r["base"]["manifest"].update(sha256="0" * 64), "huella del manifiesto base")

    def test_scope_cannot_claim_path_outside_delta(self):
        self.reject(lambda r: r["scope"].append(scope(None, "elsewhere", "spec")), "rutas ajenas")


class HistoricalAccreditation(unittest.TestCase):
    def test_s12_records_are_independent_and_recoverable(self):
        sources = Sources(REPO)
        act = "7a8e37c21748c641a1409b43a439d634fa695aea"
        close = "80fdde2a525a0aa731a2b6c1255f1373e108a7d7"
        minutes = "docs/sesiones/2026-11-02.md"
        unique_citation(sources, citation(close, "docs/specs/S12.md",
                                         "R1 a R6 aprobados para implementar (10 de noviembre de 2026)"), act)
        unique_citation(sources, citation(act, minutes,
                                         "**S12 cerrada (12 de noviembre de 2026; `42e46bb`, `80fdde2`):**"), act)
        self.assertTrue(sources.ancestor(close, act))
        self.assertTrue(sources.ancestor(close, T0_ADVANCE))

    def test_t0_base_receipt_with_synthetic_closure(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            repo = root / "t0-copy"
            git(root, "clone", "--shared", "-q", str(REPO), str(repo))
            git(repo, "config", "user.name", "Architect fixture")
            git(repo, "config", "user.email", "architect@example.invalid")
            git(repo, "config", "commit.gpgsign", "false")
            git(repo, "checkout", "-qb", "t0-example", T0)
            write(repo, SPEC_PATH, "# S20 sintética\nAprobada y cerrada definitivamente en la prueba.\n")
            close = snapshot(repo, "Synthetic authorized closure above T0")
            source = citation(close, SPEC_PATH, "Aprobada y cerrada definitivamente en la prueba.")
            manifest = (repo / T0_MANIFEST).read_bytes()
            receipt = dict(
                version=1, source_cut=close, scope=[scope(None, SPEC_PATH, "spec")],
                base=dict(commit=T0, advance_commit=T0_ADVANCE, source_cut=T0,
                          manifest=dict(path=T0_MANIFEST, sha256=hashlib.sha256(manifest).hexdigest())),
                spec=dict(id="S20", scope="S20", approved_version=citation(close, SPEC_PATH, "# S20 sintética"),
                          approval=dict(kind="unconditional", spec="S20", scope="S20", source=source),
                          closure=dict(kind="definitive", spec="S20", scope="S20", commit=close, source=source),
                          conditions=[]),
                audit=dict(state="pending", scope="S20", reason="prueba sintética"), missing_sources=[],
            )
            authorized = pin(repo, receipt)
            data = extract_delta(repo, authorized, AUTH)
            self.assertEqual(data["range"]["from_commit"], T0_ADVANCE)
            self.assertIn("ambiguous", data["coverage"]["files_by_scope"])


if __name__ == "__main__":
    unittest.main()
