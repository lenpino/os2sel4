"""Publication contracts exercised only in disposable knowledge repositories."""

import copy
import json
import os
import subprocess
import sys
import tempfile
import threading
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from unittest.mock import patch

from test_t1_r1 import AUTH, citation, git, pin, scope, snapshot, write
from test_t1_r2 import REVIEW, fixture, plan_bytes

KNOWLEDGE = Path(__file__).resolve().parents[1]
CLI = KNOWLEDGE / "publication" / "publish.py"
QUERY = KNOWLEDGE / "query" / "context.py"
sys.path.insert(0, str(CLI.parent))
sys.path.insert(0, str(QUERY.parent))
from context import Context
from incremental import extract_delta
from provenance import digest, json_bytes
from publication_store import CURRENT, Store
from publish import prepare, publish, recover
from semantic import integrate
from storage import Invalid, Sources


def pin_approval(repo, operation, base, target, quote=None):
    key = digest(json_bytes([operation, base, target, quote]))
    act = "docs/aprobaciones/sinteticas/" + key + ".md"
    name = "docs/aprobaciones/sinteticas/" + key + ".json"
    if (repo / name).exists():
        return git(repo, "log", "-1", "--format=%H", "--", name), name
    if quote is None:
        quote = f"Aprobación sintética de {operation} para {target} sobre {base}."
    write(repo, act, quote + "\n")
    adopted = snapshot(repo, "Synthetic approval act")
    receipt = dict(version=1, operation=operation, base_publication_id=base, target=target,
                   authority=citation(adopted, act, quote))
    write(repo, name, json_bytes(receipt).decode())
    return snapshot(repo, "Pin synthetic approval"), name


def run_cli(repo, *args):
    return subprocess.run([sys.executable, "-B", str(CLI), "--repo", str(repo), *args],
                          capture_output=True)


def query_cli(repo, action, *targets):
    return subprocess.run([sys.executable, "-B", str(QUERY), "--repo", str(repo),
                           "--with-publication", action, *targets], capture_output=True, check=True)


def next_candidate(repo, base):
    path = "docs/specs/S21.md"
    act = "El arquitecto aprueba y declara cerrada la Spec S21 sintética."
    write(repo, path, "# Spec S21 sintética\n" + act + "\n")
    closure = snapshot(repo, "Synthetic second Spec closure")
    source = citation(closure, path, act)
    receipt = dict(version=1, base=base, source_cut=closure,
                   spec=dict(id="S21", scope="S21", approved_version=citation(closure, path, "# Spec S21 sintética"),
                             approval=dict(kind="unconditional", spec="S21", scope="S21", source=source),
                             closure=dict(kind="definitive", spec="S21", scope="S21", source=source, commit=closure),
                             conditions=[]),
                   audit=dict(state="pending", scope="S21", reason="pendiente en el ensayo"),
                   missing_sources=[], scope=[scope(None, path, "spec")])
    approval = pin(repo, receipt)
    delta = extract_delta(repo, approval, AUTH)
    plan = dict(version=1, delta_sha256=digest(json_bytes(delta)), units=[])
    review = plan_bytes(repo, plan)
    return delta, integrate(repo, delta, review, REVIEW)


class PublicationR3(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        cls.root = Path(directory.name)
        cls.source = cls.root / "source"
        cls.delta, plan, review = fixture(cls.source, recorded=True)
        cls.provisional = integrate(cls.source, cls.delta, review, REVIEW)
        cls.prepared = prepare(Store(cls.source), cls.delta, cls.provisional)
        alternate = copy.deepcopy(plan)
        alternate["units"][0]["records"]["relations"][0]["type"] = "supersedes"
        alternate["units"][0]["impacts"][0]["state"] = "superseded"
        alt_review = plan_bytes(cls.source, alternate)
        alt = integrate(cls.source, cls.delta, alt_review, REVIEW)
        cls.alternate = prepare(Store(cls.source), cls.delta, alt)
        cls.approval = pin_approval(cls.source, "publish", cls.prepared.base.id, cls.prepared.sha256)
        cls.approval_alt = pin_approval(cls.source, "publish", cls.alternate.base.id, cls.alternate.sha256)
        cls.bad_approval = pin_approval(cls.source, "publish", cls.prepared.base.id, cls.prepared.sha256,
                                       quote="La validación técnica terminó.")
        cls.delta_path = cls.root / "delta.json"
        cls.provisional_path = cls.root / "provisional.json"
        cls.delta_path.write_bytes(json_bytes(cls.delta))
        cls.provisional_path.write_bytes(json_bytes(cls.provisional))

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name)
        self.repo = self.directory / "shared"
        git(self.directory, "clone", "--shared", "--bare", "-q", str(self.source), str(self.repo))
        self.store = Store(self.repo)
        self.base = self.store.current()
        self.assertIsNone(self.store.ref())

    def publish(self):
        return publish(self.store, self.prepared, *self.approval)

    def restore(self, current=None, target=None):
        current = current or self.store.current()
        target = target or self.base
        receipt = pin_approval(self.source, "recover", current.id, target.id)
        return recover(self.store, current.id, target.id, *receipt), receipt

    def test_publication_has_three_distinct_identities_and_a_complete_manifest(self):
        result = self.publish()
        self.assertEqual(result["outcome"], "published")
        current = self.store.current()
        self.assertEqual(result["publication"], current.describe())
        self.assertEqual(len(set(current.describe().values())), 3)
        snapshot = self.store.snapshot(current)
        self.assertEqual(current.record["predecessor"], self.base.describe())
        self.assertEqual(snapshot.manifest, self.prepared.manifest)
        self.assertEqual(digest(snapshot.files["manifest.json"]), self.prepared.sha256)
        self.assertEqual(snapshot.data("knowledge"), self.provisional["knowledge"])
        annotations = snapshot.data("dependencies")["updates"]
        self.assertEqual(annotations[0]["units"], self.provisional["units"])
        self.assertEqual(annotations[0]["missing_sources"], self.provisional["missing_sources"])
        self.assertEqual([row.id for row in self.store.history(current)], [current.id, self.base.id])

    def test_publisher_cli_requires_approval_and_preserves_the_previous_ref(self):
        args = ("--delta", str(self.delta_path), "--provisional", str(self.provisional_path))
        pending = run_cli(self.repo, "prepare", *args)
        self.assertEqual(pending.returncode, 0, pending.stderr)
        self.assertEqual(json.loads(pending.stdout)["candidate_sha256"], self.prepared.sha256)
        self.assertIsNone(self.store.ref())
        no_approval = run_cli(self.repo, "publish", *args)
        self.assertNotEqual(no_approval.returncode, 0)
        self.assertIsNone(self.store.ref())
        valid = run_cli(self.repo, "publish", *args, "--approval-commit", self.approval[0],
                        "--approval-path", self.approval[1])
        self.assertEqual(valid.returncode, 0, valid.stderr)
        self.assertEqual(json.loads(valid.stdout)["publication"], self.store.current().describe())

    def test_validation_and_mismatched_approval_leave_current_intact(self):
        bad = copy.deepcopy(self.provisional)
        bad["missing_sources"] = []
        with self.assertRaisesRegex(Invalid, "difiere del lote"):
            prepare(self.store, self.delta, bad)
        with self.assertRaisesRegex(Invalid, "otra operación, base o candidato"):
            publish(self.store, self.prepared, *self.approval_alt)
        with self.assertRaisesRegex(Invalid, "acto de aprobación"):
            publish(self.store, self.prepared, *self.bad_approval)
        self.assertEqual(self.store.current(), self.base)

    def test_repeat_publication_does_not_create_another_revision(self):
        first = self.publish()
        repeat = self.publish()
        self.assertEqual(repeat["outcome"], "already_accepted")
        self.assertEqual(first["publication"], repeat["publication"])
        self.assertEqual(len(list(self.store.history(self.store.current()))), 2)

    def test_manifest_content_and_commit_reproduce_in_two_stores(self):
        first = self.publish()["publication"]
        other = self.directory / "second-store"
        git(self.directory, "clone", "--shared", "--bare", "-q", str(self.source), str(other))
        second = Store(other)
        rebuilt = prepare(second, self.delta, self.provisional)
        self.assertEqual(rebuilt.files, self.prepared.files)
        result = publish(second, rebuilt, *self.approval)
        self.assertEqual(result["publication"], first)

    def test_two_distinct_publishers_using_the_same_ref_only_one_wins(self):
        rendezvous = threading.Barrier(2, timeout=20)

        def run(prepared, approval):
            return publish(Store(self.repo), prepared, *approval, before_activate=lambda _: rendezvous.wait())

        with ThreadPoolExecutor(max_workers=2) as pool:
            requests = [pool.submit(run, p, a) for p, a in
                        ((self.prepared, self.approval), (self.alternate, self.approval_alt))]
            outcomes = []
            for request in requests:
                try:
                    outcomes.append(request.result()["outcome"])
                except Invalid as error:
                    self.assertIn("base obsoleta", str(error))
                    outcomes.append("stale")
        self.assertCountEqual(outcomes, ["published", "stale"])
        self.assertEqual(len(list(self.store.history(self.store.current()))), 2)

    def test_concurrent_retry_converges_to_one_accepted_identity(self):
        rendezvous = threading.Barrier(2, timeout=20)

        def run():
            return publish(Store(self.repo), self.prepared, *self.approval,
                           before_activate=lambda _: rendezvous.wait())

        with ThreadPoolExecutor(max_workers=2) as pool:
            first, second = [request.result() for request in (pool.submit(run), pool.submit(run))]
        self.assertCountEqual([first["outcome"], second["outcome"]], ["published", "already_accepted"])
        self.assertEqual(first["publication"], second["publication"])

    def test_actual_process_interruption_before_and_after_git_ref(self):
        script = """
import os
import sys
from pathlib import Path
from publish import prepare, publish
from publication_store import Store
from storage import read_json

class Interrupted(Store):
    def activate(self, entry, predecessor):
        result = super().activate(entry, predecessor)
        os._exit(74 if result.returncode == 0 else 75)

repo, delta, provisional, commit, path, when = sys.argv[1:]
store = Store(Path(repo)) if when == 'before' else Interrupted(Path(repo))
candidate = prepare(store, read_json(delta), read_json(provisional))
publish(store, candidate, commit, path, before_activate=(lambda _: os._exit(73)) if when == 'before' else None)
"""
        env = dict(os.environ, PYTHONPATH=str(CLI.parent))
        args = [str(self.repo), str(self.delta_path), str(self.provisional_path), *self.approval]
        for when, code in (("before", 73), ("after", 74)):
            result = subprocess.run([sys.executable, "-B", "-c", script, *args, when], env=env, capture_output=True)
            self.assertEqual(result.returncode, code, result.stderr)
            self.assertEqual(self.store.current() == self.base, when == "before")
        result = self.publish()
        self.assertEqual(result["outcome"], "already_accepted")
        self.assertEqual(len(list(self.store.history(self.store.current()))), 2)

    def test_compare_and_swap_rejects_after_recovery_even_when_content_matches(self):
        first = self.publish()
        previous = self.store.current()
        result, receipt = self.restore(previous)
        current = self.store.current()
        self.assertEqual(result["outcome"], "recovered")
        self.assertEqual(current.record["restored_from"], self.base.describe())
        self.assertEqual(current.record["content"], self.base.record["content"])
        self.assertNotEqual(current.id, self.base.id)
        self.assertNotEqual(current.git, self.base.git)
        self.assertEqual(current.record["predecessor"], first["publication"])
        with self.assertRaisesRegex(Invalid, "base obsoleta"):
            publish(self.store, self.alternate, *self.approval_alt)
        with self.assertRaisesRegex(Invalid, "retirada por recuperación"):
            self.publish()
        repeat = recover(self.store, previous.id, self.base.id, *receipt)
        self.assertEqual(repeat["publication"], result["publication"])
        self.assertEqual(repeat["outcome"], "already_accepted")
        self.assertEqual(len(list(self.store.history(current))), 3)

    def test_recovery_rejects_an_unknown_or_unauthorized_target(self):
        self.publish()
        current = self.store.current()
        with self.assertRaisesRegex(Invalid, "ajeno al historial"):
            recover(self.store, current.id, "pub-unknown", *self.approval)
        with self.assertRaisesRegex(Invalid, "otra operación"):
            recover(self.store, current.id, self.base.id, *self.approval)
        self.assertEqual(self.store.current(), current)

    def test_restored_t0_is_a_usable_new_base_for_r1_and_r2(self):
        self.publish()
        self.restore()
        current = self.store.current()
        work = self.directory / "sources-after-recovery"
        git(self.directory, "clone", "--shared", "-q", str(self.repo), str(work))
        git(work, "config", "user.name", "Architect fixture")
        git(work, "config", "user.email", "architect@example.invalid")
        delta, provisional = next_candidate(work, current.base())
        self.assertEqual(delta["base"]["commit"], current.git)
        self.assertEqual(provisional["base"]["commit"], current.git)
        self.assertEqual(provisional["knowledge"]["batch"]["issues"],
                         self.store.snapshot(self.base).data("knowledge")["batch"]["issues"])

    def test_second_publication_preserves_cumulative_annotations_then_recovers_first(self):
        self.publish()
        first = self.store.current()
        work = self.directory / "next-sources"
        git(self.directory, "clone", "--shared", "-q", str(self.repo), str(work))
        git(work, "config", "user.name", "Architect fixture")
        git(work, "config", "user.email", "architect@example.invalid")
        delta, provisional = next_candidate(work, first.base())
        candidate = prepare(Store(work), delta, provisional)
        approval = pin_approval(work, "publish", first.id, candidate.sha256)
        git(self.repo, "fetch", "-q", str(work), "HEAD:refs/heads/second-source")
        second = publish(self.store, candidate, *approval)
        updates = self.store.snapshot(self.store.current()).data("dependencies")["updates"]
        self.assertEqual([update["spec"] for update in updates], ["S20", "S21"])
        restored, _ = self.restore(self.store.current(), first)
        self.assertEqual(restored["publication"]["content"], first.record["content"])
        self.assertNotEqual(restored["publication"]["id"], first.id)
        self.assertEqual(self.store.snapshot(self.store.current()).files, self.store.snapshot(first).files)
        self.assertEqual(self.store.parent(self.store.current()).describe(), second["publication"])

    def test_reader_pins_one_commit_through_recovery(self):
        self.publish()
        original = self.store.current()
        reached = threading.Event()
        resume = threading.Event()
        load = Store.blob

        def pause(store, oid, descriptor):
            data = load(store, oid, descriptor)
            if oid == original.git and descriptor["path"] == "knowledge.json":
                reached.set()
                if not resume.wait(25):
                    raise AssertionError("reader timed out")
            return data

        def read():
            reader = Context.approved(Sources(self.repo))
            return reader.entry, reader.collect("vigencia", ["D-278"])

        with patch.object(Store, "blob", pause), ThreadPoolExecutor(max_workers=1) as pool:
            current_packet = pool.submit(read)
            try:
                self.assertTrue(reached.wait(20))
                self.restore(original)
            finally:
                resume.set()
            entry, packet = current_packet.result()
        self.assertEqual(entry, original)
        updated = next(row for row in packet["required_context"]["obligations"]
                       if row["citation"] == "exact-env")
        self.assertEqual(updated["scope"], "entorno")
        self.assertEqual(updated["support"], ["observed-env"])
        self.assertEqual(updated["application_context"], ["condition-env", "exception-env"])
        restored = json.loads(query_cli(self.repo, "vigencia", "D-278").stdout)
        self.assertEqual(restored["publication"], self.store.current().describe())
        self.assertNotIn("condition-env", {item["id"] for item in restored["context"]["references"]})

    def test_queries_expose_partial_review_without_promoting_whole_historical_decision(self):
        self.publish()
        query = json.loads(query_cli(self.repo, "vigencia", "D-214").stdout)
        coverage, = query["context"]["coverage"]["targets"]
        self.assertEqual(coverage["level"], "extracted_uninterpreted")
        self.assertEqual([scope["scope"] for scope in coverage["reviewed_scopes"]], ["criterio-citado"])
        self.assertEqual(query["publication"], self.store.current().describe())
        historical = run_cli(self.repo, "show", self.base.id)
        self.assertEqual(historical.returncode, 0, historical.stderr)
        self.assertEqual(json.loads(historical.stdout)["publication"], self.base.describe())

    def test_broken_current_fails_closed(self):
        git(self.repo, "update-ref", CURRENT, self.base.git)
        with self.assertRaisesRegex(Invalid, "registro de publicación"):
            self.publish()
        reader = run_cli(self.repo, "current")
        self.assertEqual(reader.returncode, 1)
        self.assertEqual(reader.stdout, b"")
        self.assertEqual(self.store.ref(), self.base.git)

    def test_bad_materialized_bytes_cannot_activate(self):
        original = self.store.materialize

        def corrupt(files, *args):
            return original(files | {"knowledge.json": b"{}\n"}, *args)

        with patch.object(self.store, "materialize", corrupt):
            with self.assertRaisesRegex(Invalid, "huella incorrecta"):
                self.publish()
        self.assertIsNone(self.store.ref())

    def test_git_ref_transaction_can_fail_without_exposing_artifacts(self):
        name = "hooks/reference-transaction"
        write(self.repo, name, '#!/bin/sh\nif test "$1" = prepared; then exit 1; fi\n')
        (self.repo / name).chmod(0o755)
        git(self.repo, "config", "core.hooksPath", str(self.repo / "hooks"))
        with self.assertRaisesRegex(Invalid, "falló la activación Git"):
            self.publish()
        self.assertEqual(self.store.current(), self.base)

    def test_volatile_measurements_are_separate(self):
        plain = run_cli(self.repo, "current")
        timed = run_cli(self.repo, "--timings", "current")
        self.assertEqual((plain.returncode, timed.returncode), (0, 0), timed.stderr)
        self.assertEqual(plain.stdout, timed.stdout)
        self.assertGreater(json.loads(timed.stderr)["elapsed_ns"], 0)
