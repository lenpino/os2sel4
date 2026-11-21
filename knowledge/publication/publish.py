#!/usr/bin/env python3
"""Approve, verify and activate a reproducible T1 publication or recovery."""

import argparse
import sys
from time import perf_counter_ns
from dataclasses import dataclass
from pathlib import Path

from publication_store import (APPROVAL, ARTIFACT_FILES, MANIFEST, Entry, Store,
                               artifact, content_identity, identity, named)
from provenance import digest, json_bytes, read_object
from semantic import integrate
from storage import Invalid, Sources, read_json, require
from t1_authorization import commit, fields, read_trial, unique_citation
from validate import validate

REPORTS = ("vigency", "scope_coverage", "evidence", "units", "audit", "pending_changes",
           "missing_sources", "historical_dependencies", "automatic_conflicts")


@dataclass(frozen=True)
class Prepared:
    base: Entry
    manifest: dict
    files: dict
    catalog: dict
    review_commit: str

    @property
    def sha256(self):
        return digest(self.files[MANIFEST])


def prepare(store, delta, provisional):
    review = fields(provisional.get("review"), "commit path sha256", "expediente R2")
    rebuilt = integrate(store.sources.repository, delta, review["commit"], review["path"], store.trial)
    require(json_bytes(provisional) == json_bytes(rebuilt),
            "el candidato difiere del lote provisional R2 reproducido")
    base = store.entry(rebuilt["base"]["commit"])
    require(base.base() == rebuilt["base"], "identidad y manifiesto de base incompatibles")
    prior = store.snapshot(base)
    updates = prior.data("dependencies")["updates"]
    new = {key: rebuilt[key] for key in REPORTS}
    new.update(delta_sha256=rebuilt["delta_sha256"], review=review, spec=delta["spec"]["id"])
    require(all(item["delta_sha256"] != new["delta_sha256"] for item in updates),
            "el delta ya forma parte del contenido de base")
    validation = dict(status="validated", provisional_sha256=digest(json_bytes(rebuilt)),
                      review=review, unchanged_scopes=rebuilt["vigency"]["preserved_count"])
    payload = dict(delta=delta, dependencies=dict(updates=[*updates, new]),
                   knowledge=rebuilt["knowledge"], candidates=rebuilt["candidates"], validation=validation)
    artifacts = {key: json_bytes(value) for key, value in payload.items()}
    spec = delta["spec"]
    facts = {key: spec[key] for key in ("id", "approved_version", "scope")}
    facts.update(closure_commit=spec["closure"]["commit"], approval=spec["approval"]["source"],
                 closure=spec["closure"]["source"],
                 conditions=sorted(spec["conditions"], key=lambda item: json_bytes(item["condition"])))
    manifest = dict(
        manifest_version=1, knowledge_schema_version=1, kind="spec_close", base=base.base(),
        spec=facts, range=delta["range"], source_cut=delta["source_cut"], audit=delta["audit"],
        missing_sources=sorted(delta["missing_sources"],
                               key=lambda item: (item["source"], item["scope"], item["reason"])),
        artifacts={key: artifact(ARTIFACT_FILES[key], data) for key, data in artifacts.items()},
    )
    files = {ARTIFACT_FILES[key]: data for key, data in artifacts.items()}
    files[MANIFEST] = json_bytes(manifest)
    return Prepared(base, manifest, files, prior.entry.record["catalog"], review["commit"])


def approve(store, approval_commit, approval_path, operation, base_id, target, review=None):
    sources = store.sources
    commit(sources, approval_commit)
    receipt, sha = read_object(sources, approval_commit, approval_path)
    fields(receipt, "version operation base_publication_id target authority", "aprobación")
    require(type(receipt["version"]) is int and receipt["version"] == 1,
            "versión de aprobación no reconocida")
    require((receipt["operation"], receipt["base_publication_id"], receipt["target"])
            == (operation, base_id, target), "la aprobación corresponde a otra operación, base o candidato")
    cite = unique_citation(sources, receipt["authority"], approval_commit)
    require(base_id in cite["quote"] and target in cite["quote"],
            "el acto de aprobación debe identificar el candidato o destino y la base")
    if review:
        require(sources.ancestor(review, cite["commit"]), "aprobación anterior o ajena a la revisión R2")
    return dict(receipt=receipt, source=dict(commit=approval_commit, path=approval_path, sha256=sha))


def describe_outcome(outcome, publication, current):
    return dict(outcome=outcome, publication=publication.describe(), current=current.describe())


def accepted_attempt(store, head, base, request):
    for item in store.history(head):
        if item == base:
            break
        if item.record["request"] == request:
            require(store.active(head, item), f"publicación retirada por recuperación: {item.id}")
            return describe_outcome("already_accepted", item, head)
    return None


def change(store, operation, base, target, manifest, files, catalog, approval, restored=None,
           before_activate=None):
    request = named("request-", [operation, base.id, target])
    head = store.current()
    if head != base:
        accepted = accepted_attempt(store, head, base, request)
        if accepted:
            return accepted
        raise Invalid(f"base obsoleta: esperaba {base.id}, vigente {head.id}")

    approval_bytes = json_bytes(approval)
    payload = files | {APPROVAL: approval_bytes}
    record = dict(
        version=1, operation=operation, predecessor=base.describe(), request=request,
        restored_from=restored.describe() if restored else None,
        approval=artifact(APPROVAL, approval_bytes), manifest=artifact(MANIFEST, payload[MANIFEST]),
        source_cut=manifest["source_cut"], catalog=catalog,
        advance_commit=manifest["range"]["to_commit"] if manifest["kind"] == "spec_close"
        else manifest["advance_commit"], content=content_identity(manifest, catalog),
    )
    if store.trial:
        record["trial"] = store.trial["id"]
    record["id"] = identity(record)
    written = store.materialize(payload, record, base, approval["source"]["commit"])
    store.snapshot(written)
    if before_activate:
        before_activate(written)
    result = store.activate(written, base)
    if result.returncode == 0:
        return describe_outcome("published" if operation == "publish" else "recovered", written, written)

    head = store.current()
    if head != base:
        accepted = accepted_attempt(store, head, base, request)
        if accepted:
            return accepted
        raise Invalid(f"base obsoleta tras el cambio concurrente: vigente {head.id}")
    raise Invalid("falló la activación Git: " + result.stderr.decode(errors="replace").strip())


def publish(store, prepared, approval_commit, approval_path, *, before_activate=None):
    approval = approve(store, approval_commit, approval_path, "publish",
                       prepared.base.id, prepared.sha256, prepared.review_commit)
    return change(store, "publish", prepared.base, prepared.sha256, prepared.manifest,
                  prepared.files, prepared.catalog, approval, before_activate=before_activate)


def recover(store, base_id, target_id, approval_commit, approval_path, *, before_activate=None):
    history = {entry.id: entry for entry in store.history(store.current())}
    require(base_id in history and target_id in history, "base o destino ajeno al historial de publicación")
    base, target = history[base_id], history[target_id]
    require(base != target and any(entry == target for entry in store.history(base)),
            "la recuperación requiere una publicación anterior a su base")
    approval = approve(store, approval_commit, approval_path, "recover", base_id, target_id)
    snapshot = store.snapshot(target)
    knowledge, candidates = snapshot.data("knowledge"), snapshot.data("candidates")
    checked = validate(knowledge["batch"], store.sources.repository, candidates, sources=store.sources)
    require(checked["indexes"] == knowledge["indexes"], "los índices restaurados difieren del lote")
    store.catalog(target)
    return change(store, "recover", base, target.id, snapshot.manifest, snapshot.files,
                  target.record["catalog"], approval, restored=target, before_activate=before_activate)


def publication_info(store, entry):
    return dict(publication=entry.describe(), base=entry.base(), record=entry.record,
                manifest=store.snapshot(entry).manifest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, required=True)
    parser.add_argument("--trial-commit")
    parser.add_argument("--trial-path")
    parser.add_argument("--timings", action="store_true", help="emite mediciones volátiles en stderr")
    subcommands = parser.add_subparsers(dest="command", required=True)
    subcommands.add_parser("current")
    history = subcommands.add_parser("show")
    history.add_argument("publication_id")
    for command in ("prepare", "publish", "recover"):
        subparser = subcommands.add_parser(command)
        if command != "recover":
            subparser.add_argument("--delta", type=Path, required=True)
            subparser.add_argument("--provisional", type=Path, required=True)
        else:
            subparser.add_argument("--base", required=True)
            subparser.add_argument("--target", required=True)
        if command != "prepare":
            subparser.add_argument("--approval-commit", required=True)
            subparser.add_argument("--approval-path", required=True)
    args = parser.parse_args()
    start = perf_counter_ns()

    def timings(status):
        if args.timings:
            data = dict(command=args.command, status=status, elapsed_ns=perf_counter_ns() - start)
            sys.stderr.buffer.write(json_bytes(data))

    try:
        trial = read_trial(Sources(args.repo), args.trial_commit, args.trial_path)
        store = Store(args.repo, trial)
        if args.command == "current":
            result = publication_info(store, store.current())
        elif args.command == "show":
            entry = next((row for row in store.history(store.current()) if row.id == args.publication_id), None)
            require(entry is not None, "publicación ajena al historial")
            result = publication_info(store, entry)
        elif args.command == "recover":
            result = recover(store, args.base, args.target, args.approval_commit, args.approval_path)
        else:
            prepared = prepare(store, read_json(args.delta), read_json(args.provisional))
            if args.command == "prepare":
                require(prepared.base == store.current(), "base obsoleta")
                result = dict(candidate_sha256=prepared.sha256, base_publication_id=prepared.base.id,
                              manifest=prepared.manifest)
            else:
                result = publish(store, prepared, args.approval_commit, args.approval_path)
    except (Invalid, OSError, ValueError, KeyError, TypeError, AttributeError) as error:
        timings("failed")
        parser.exit(1, f"T1-R3: {error}\n")
    timings("ok")
    sys.stdout.buffer.write(json_bytes(result))


if __name__ == "__main__":
    main()
