#!/usr/bin/env python3
"""Run the authorized retrospective S12 experiment in a remote-free bare Git lab."""

import argparse
import copy
import json
import re
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from time import perf_counter_ns
from unittest.mock import patch

from verificar_s12 import ACT, APPROVED, APPROVAL_QUOTE, BASE, CLOSE, CLOSURE_QUOTE, MINUTES, PROBE, REGISTER, RUN, SPEC, ROOT, documentary, git, row, source

sys.path.insert(0, str(ROOT / "knowledge/publication"))
sys.path.insert(0, str(ROOT / "knowledge/query"))
from context import ACTIONS, Context
from incremental import extract_delta, git_changes
from provenance import digest, json_bytes
from publication_store import CURRENT, Store, artifact
from publish import prepare, publication_info, publish, recover
from semantic import integrate
from storage import Invalid, Sources, require
from t1_authorization import read_trial
from validate import validate

LABEL = "s12-r4"
TRIAL_RECEIPT = "acreditacion-retrospectiva.json"
R1_RECEIPT = "autorizacion-r1.json"
REVIEW = "revision-r2.json"
APPROVAL = "aprobacion-r3.json"
GROUP = "D-255"
SPACE = "falta-espacio"
ATOMIC = "atomicidad-por-trozo"
LATE = "fallo-tardio"


def write_commit(store, parent, documents, message):
    tree = []
    for path, text in sorted(documents.items()):
        raw = text.encode() if isinstance(text, str) else json_bytes(text)
        oid = store.write("hash-object", "-w", "--stdin", data=raw)
        tree.append(f"100644 blob {oid}\t{path}\n")
    tree_oid = store.write("mktree", data="".join(tree).encode())
    oid = store.write("commit-tree", tree_oid, "-p", parent, data=(message + "\n").encode())
    # Keep evidence reachable in this disposable repository, including rejected attempts.
    store.write("update-ref", f"refs/ensayo/objetos/{oid}", oid)
    return oid


def cited(identifier, path, revision, quote, authority="normative"):
    return dict(id=identifier, **source(revision, path, quote), authority=authority)


def entity(identifier, kind, citation, status="approved"):
    return dict(id=identifier, schema_version=1, type=kind, title=identifier, citation=citation, status=status)


def provision(owner, key, revision, scopes, citation, status="approved"):
    return dict(id=f"{owner}/{key}@{revision}", schema_version=1, owner=owner, decision=owner,
                key=key, revision=revision, scopes=scopes, citation=citation, status=status)


def relation(identifier, kind, origin, target, citation, **extra):
    return dict(id=identifier, type=kind, origin=origin, target=target, citation=citation,
                provenance="explicit", validation="accepted", **extra)


def clauses(sources, revision, identifier):
    line = row(sources.blob(revision, REGISTER), identifier)
    require(line, f"fuente primaria ausente: {identifier}")
    return line, re.split(r"(?:^|(?<=[.:] ))\(([1-9])\) ", line.split(" | ", 2)[1])


def clause(sources, revision, identifier, part):
    _, split = clauses(sources, revision, identifier)
    start = split.index(str(part), 1)
    return f"({part}) " + split[start + 1].strip()


def root_artifacts(repo):
    reader = Sources(repo)
    batch = dict(schema_version=1, revision=BASE, citations=[], entities=[], provisions=[], relations=[], issues=[])
    for identifier in ("D-223", "D-224", "D-253", "D-254"):
        lit, _ = clauses(reader, BASE, identifier)
        cid = "fila-" + identifier
        batch["entities"].append(entity(identifier, "decision", cid))
        batch["citations"].append(cited(cid, REGISTER, BASE, lit))
    witnesses = (
        ("D-223", "drenaje", ["ventana"], "ninguna ventana se reutiliza, se pone en cero ni se desmapea mientras exista una operación que pueda acceder a ella.", "approved"),
        ("D-224", "parciales", [SPACE, LATE], clause(reader, BASE, "D-224", 3), "provisional"),
        ("D-224", "responsabilidad-atomicidad", [ATOMIC], clause(reader, BASE, "D-224", 4), "approved"),
        ("D-253", "tamano-ventana", ["ventana"], clause(reader, BASE, "D-253", 1), "approved"),
        ("D-254", "espacio", [SPACE], clause(reader, BASE, "D-254", 1), "approved"),
        ("D-254", "plan-atomicidad", [ATOMIC], clause(reader, BASE, "D-254", 3), "provisional"),
    )
    for owner, key, scopes, quote, status in witnesses:
        cid = "base-" + key
        batch["citations"].append(cited(cid, REGISTER, BASE, quote))
        batch["provisions"].append(provision(owner, key, BASE, scopes, cid, status))
    batch["relations"].append(relation(
        "s12-origen-espacio", "supersedes", f"D-254/espacio@{BASE}", f"D-224/parciales@{BASE}",
        "base-espacio", extent="partial", scopes=[SPACE]))
    candidates = dict(schema_version=1, revision=BASE, candidates=[])
    dossier = validate(batch, repo, candidates)
    dossier.update(documentary_qualifications={}, topics={}, sources_by_topic={})
    return {
        "knowledge.json": dossier, "candidates.json": candidates, "annotations.json": {"updates": []},
        "catalog.json": {"batch": {"revision": BASE, "entities": [], "citations": []}, "inventory": []},
    }


def root_manifest(store, files):
    names = {"knowledge": "knowledge.json", "candidates": "candidates.json",
             "dependencies": "annotations.json", "catalog": "catalog.json"}
    raw = store.sources.blob(BASE, REGISTER).encode()
    return dict(manifest_version=1, knowledge_schema_version=1, kind="retrospective",
                advance_commit=BASE, source_cut=BASE, target=CLOSE,
                reconstruction=dict(
                    sources=[dict(commit=BASE, path=REGISTER, sha256=digest(raw))],
                    limitations=["Reconstrucción retrospectiva de ensayo; el corte no tenía publicación propia.",
                                 "Solo falta de espacio, fallos tardíos, atomicidad y dependencias D-223 y D-253.",
                                 "El catálogo es vacío y la ausencia de otras entidades no acredita cobertura.",
                                 "La base carece de resultados y de estados de bugs posteriores al corte."]),
                artifacts={key: artifact(name, json_bytes(files[name])) for key, name in names.items()})


def accredit(store, files, manifest):
    root = write_commit(store, BASE, files | {"manifest.json": manifest}, "Raíz retrospectiva S12")
    sha = digest(json_bytes(manifest))
    quote = (f"Acto explícito del ensayo {LABEL} autorizado en T1-R4. Acredita la raíz retrospectiva "
             f"{root} para S12 {CLOSE} con manifiesto {sha}.")
    act = write_commit(store, ACT, {"acto.txt": quote + "\n"}, "Acreditación de ensayo")
    receipt = dict(version=1, id=LABEL, root=root, target=CLOSE, manifest_sha256=sha,
                   authority=source(act, "acto.txt", quote))
    return write_commit(store, act, {TRIAL_RECEIPT: receipt}, "Recibo de acreditación")


def specification_delta(store, trial):
    base = store.current().base()
    scopes = []
    for file in git_changes(store.sources, BASE, CLOSE):
        left = file["before"]["path"] if file["before"] else None
        right = file["after"]["path"] if file["after"] else None
        if right in {REGISTER, SPEC}:
            category = "spec"
            reason = "Cambios documentados en S12, incluidos los cierres de D-173 y las precisiones de D-128"
        elif right == PROBE + "README.md":
            category = "related_documentation"
            reason = "Procedencia de ARCHIVOS en S12 R4"
        else:
            continue
        scopes.append(dict(old_path=left, new_path=right, category=category, reason=reason))
    receipt = dict(version=1, base=base, source_cut=ACT, scope=scopes, missing_sources=[],
                   audit=dict(state="pending", scope="S12 al cierre",
                              reason="La revisión de BUG-008 tiene su propio corte posterior"),
                   spec=dict(id="S12", scope="S12 completa", conditions=[],
                             approved_version=source(APPROVED, SPEC, APPROVAL_QUOTE),
                             approval=dict(kind="unconditional", spec="S12", scope="S12 completa",
                                           source=source(APPROVED, SPEC, APPROVAL_QUOTE)),
                             closure=dict(kind="definitive", spec="S12", scope="S12 completa", commit=CLOSE,
                                          source=source(ACT, MINUTES, CLOSURE_QUOTE))))
    commit = write_commit(store, trial["receipt_commit"], {R1_RECEIPT: receipt}, "Ámbito acreditado de S12")
    return extract_delta(store.sources.repository, commit, R1_RECEIPT, trial)


def review_plan(store, delta):
    paths = {file["after"]["path"]: file["id"] for file in delta["files"] if file["after"]}
    end = delta["range"]["to_commit"]
    row255, _ = clauses(store.sources, end, GROUP)
    compat = clause(store.sources, end, GROUP, 1)
    atomic = "se mantiene la atomicidad por trozo de (4) como desviación documentada"
    citations = [cited("fila-D-255", REGISTER, end, row255),
                 cited("s12-espacio", REGISTER, end, compat), cited("s12-atomicidad", REGISTER, end, atomic),
                 cited("archivos-fuera-fat", REGISTER, end, "Provisional para JFS y HPFS, que no se observaron.")]
    evidence_details = {
        "archivos-entorno": "Grupo J completo (`S0.CMD J`) en ArcaOS 20.45, con la VM en **4\nprocesadores**",
        "archivos-config": "Unidad de trabajo `C:` con JFS; disquete FAT de 1,44 MB en `A:`",
        "archivos-exclusion": "solo para archivos regulares (D-254, 5)",
        "archivos-limite": "el solapamiento de las marcas no\ngarantiza que las dos llamadas compitieran dentro del sistema de archivos",
        "archivos-caso": "con el mismo handle, es decir, la única corrida de `mismo_1m`",
        "archivos-revision": "Sonda en el commit `ff3af76`",
        "archivos-lleno": "El resultado es el mismo: APIRET 0 con\n  `pcbActual` = 0, sin cambios en el tamaño ni en la posición.",
        "archivos-solapamiento": "En las 34 corridas con solapamiento, todas las llamadas\n"
                                 "devolvieron 0 con todos los bytes, y ninguna tuvo intercalado",
    }
    require(store.sources.ancestor(RUN, end), "la sonda no pertenece al cierre")
    for cid, quote in evidence_details.items():
        # R1 reads the immutable closure snapshot of this added document.
        citations.append(cited(cid, PROBE + "README.md", end, quote, "evidence"))
    provisions = [provision(GROUP, "espacio", end, [SPACE], "s12-espacio"),
                  provision(GROUP, "atomicidad", end, [ATOMIC], "s12-atomicidad")]
    entities = [entity(GROUP, "decision", "fila-D-255"),
                entity("ensayo-archivos-lleno", "evidence", "archivos-lleno", "observed"),
                entity("ensayo-archivos-hilos", "evidence", "archivos-solapamiento", "observed")]
    relations, impacts = [], []
    effects = [
        (provisions[0], f"D-254/espacio@{BASE}", SPACE, "ensayo-archivos-lleno", "archivos-lleno"),
        (provisions[1], f"D-254/plan-atomicidad@{BASE}", ATOMIC, "ensayo-archivos-hilos", "archivos-solapamiento"),
    ]
    evidence = []
    for new, prior, scope, subject, result in effects:
        relations.append(relation("precision-" + scope, "refines", new["id"], prior, new["citation"],
                                  extent="partial", scopes=[scope]))
        evidence_id = "observacion-" + scope
        relations.append(relation(evidence_id, "evidenced_by", new["id"], subject, result))
        impacts.append(dict(provision=prior, scope=scope, state="refined"))
        evidence.append(dict(relation=evidence_id, scopes=[scope],
                             conditions=["archivos-config"], exceptions=["archivos-exclusion"] +
                             (["archivos-limite", "archivos-caso"] if scope == ATOMIC else ["archivos-fuera-fat"]),
                             run=dict(program="archivos-entorno", environment="archivos-entorno",
                                      configuration="archivos-config", revision="archivos-revision", result=result)))
    relations.append(relation("atomicidad-ventana", "depends_on", provisions[1]["id"],
                              f"D-253/tamano-ventana@{BASE}", "fila-D-255"))
    dep = next(item for item in delta["dependencies"] if item["target"] == "D-253")
    located = dep["at_base"]
    dependency = dict(kind=dep["kind"], target="D-253", scopes=["ventana"], status="reviewed",
                      source=source(located["commit"], located["path"], located["text"]),
                      reason="Solo el tamaño de ventana aplicable a los trozos de S12")
    unit = dict(id="s12-ventana-files", changes=[paths[p] for p in (REGISTER, SPEC, PROBE + "README.md")],
                records=dict(citations=citations, entities=entities, provisions=provisions,
                             relations=relations, issues=[]),
                candidates=[], impacts=impacts, dependencies=[dependency], requires=[], evidence=evidence, audit_events=[])
    return dict(version=1, delta_sha256=digest(json_bytes(delta)), units=[unit])


def approval(store, parent, operation, base, target):
    quote = f"Autorización de ejecución aislada de {operation} en {LABEL}, base {base}, destino {target}."
    act = write_commit(store, parent, {"acto.txt": quote + "\n"}, "Acto explícito del ensayo")
    proof = dict(version=1, operation=operation, base_publication_id=base, target=target,
                 authority=source(act, "acto.txt", quote))
    return write_commit(store, act, {APPROVAL: proof}, "Recibo vinculado al destino exacto")


def queries(repo, trial, target="D-224"):
    reader = Context.approved(Sources(repo), trial)
    return {action: reader.collect(action, [target], "Preservar los ámbitos acreditados de S12")
            for action in ACTIONS}


def expect_failure(function, message):
    try:
        function()
    except Invalid as error:
        require(message in str(error), str(error))
        return message
    raise Invalid(f"se aceptó una operación inválida: {message}")


def comparable(packets):
    return {action: value | {"repository": {"commit": value["repository"]["commit"]}}
            for action, value in packets.items()}


def experiment(repo, lab):
    require(not lab.exists() and not lab.resolve().is_relative_to(repo.resolve()),
            "el laboratorio debe ser una ruta nueva fuera del repositorio de fuentes")
    measurements = {}

    def timed(name, action):
        start = perf_counter_ns()
        value = action()
        measurements[name] = perf_counter_ns() - start
        return value

    started = perf_counter_ns()
    git(lab.parent, "init", "-q", "--bare", str(lab))
    git(lab, "fetch", "-q", str(repo), f"{ACT}:refs/heads/fuentes")
    git(lab, "config", "--local", "knowledge.retrospective", LABEL)
    measurements["historical_source_recovery_ns"] = perf_counter_ns() - started
    raw = Store(lab)
    base_files = timed("retrospective_reconstruction_and_v1_ns", lambda: root_artifacts(lab))
    manifest = root_manifest(raw, base_files)
    accredited = timed("root_accreditation_ns", lambda: accredit(raw, base_files, manifest))
    trial = timed("root_validation_ns", lambda: read_trial(raw.sources, accredited, TRIAL_RECEIPT))
    store = Store(lab, trial)
    baseline = store.current()
    before = timed("before_queries_ns", lambda: queries(lab, trial))
    delta = timed("extraction_ns", lambda: specification_delta(store, trial))
    plan = timed("review_packet_preparation_ns", lambda: review_plan(store, delta))
    review = write_commit(store, delta["authorization"]["commit"], {REVIEW: plan}, "Revisión acotada del ensayo S12")
    candidate = timed("semantic_integration_and_v1_ns", lambda: integrate(lab, delta, review, REVIEW, trial))
    prepared = timed("publication_validation_and_rebuild_ns", lambda: prepare(store, delta, candidate))
    proof = timed("candidate_review_receipt_ns",
                  lambda: approval(store, review, "publish", baseline.id, prepared.sha256))

    # Pin the first reader before two writers contend for the same Git reference.
    reading, resume = threading.Event(), threading.Event()
    original_blob = Store.blob
    gate = threading.Barrier(2, timeout=35)

    def paused_blob(local, oid, descriptor):
        data = original_blob(local, oid, descriptor)
        if threading.current_thread().name.startswith("lector") and oid == baseline.git and descriptor["path"] == "knowledge.json":
            reading.set()
            require(resume.wait(45), "el lector excedió el plazo del ensayo")
        return data

    def writer():
        return publish(Store(lab, trial), prepared, proof, APPROVAL, before_activate=lambda _: gate.wait())

    with patch.object(Store, "blob", paused_blob), ThreadPoolExecutor(max_workers=1, thread_name_prefix="lector") as pool:
        reader = pool.submit(queries, lab, trial)
        try:
            require(reading.wait(35), "el lector no fijó su publicación")
            def contested():
                with ThreadPoolExecutor(max_workers=2) as authors:
                    futures = [authors.submit(writer) for _ in range(2)]
                    return [future.result() for future in futures]
            outcomes = timed("publication_with_concurrent_retry_ns", contested)
        finally:
            resume.set()
        require(reader.result() == before, "la consulta mezcló publicaciones")
    require(sorted(item["outcome"] for item in outcomes) == ["already_accepted", "published"]
            and outcomes[0]["publication"] == outcomes[1]["publication"], "publicación concurrente incoherente")
    published = store.current()
    after = timed("after_queries_ns", lambda: queries(lab, trial))
    details = Context.approved(Sources(lab), trial).collect("vigencia", ["D-255"])
    scope_evidence = {item["scope"]: item for item in details["required_context"]["obligations"]
                      if item["id"].startswith("D-255/")}
    require("archivos-limite" in scope_evidence[ATOMIC]["application_context"]
            and "archivos-limite" not in scope_evidence[SPACE]["application_context"],
            "la evidencia se extendió fuera de su ámbito")
    impacts = [item for item in candidate["vigency"]["changes"] if item["before"]]
    require({(item["before"]["provision"].split("@")[0], item["before"]["scope"]) for item in impacts}
            == {("D-254/espacio", SPACE), ("D-254/plan-atomicidad", ATOMIC)},
            "el ensayo alteró ámbitos previos ajenos")
    require(candidate["audit"]["record"]["state"] == "pending" and not candidate["audit"]["events"],
            "aparecieron actos de auditoría posteriores al cierre")

    unaccredited = expect_failure(
        lambda: extract_delta(lab, delta["authorization"]["commit"], R1_RECEIPT), "base retrospectiva fuera")
    official = expect_failure(lambda: raw.entry(published.git), "fuera de su canal")
    official_publish = expect_failure(lambda: prepare(raw, delta, candidate), "base retrospectiva fuera")
    with patch.object(store, "channel", CURRENT):
        official_target = expect_failure(lambda: store.activate(published, baseline), "fuera del canal oficial")
    tampered = expect_failure(lambda: prepare(store, delta, candidate | {"units": []}), "difiere del lote")
    bad_approval = expect_failure(lambda: publish(store, prepared, proof, REVIEW), "archivo regular ausente")
    future = copy.deepcopy(manifest)
    future["reconstruction"]["sources"].append(
        dict(commit=CLOSE, path=SPEC, sha256=digest(raw.sources.blob(CLOSE, SPEC).encode())))
    bad_root = accredit(raw, base_files, future)
    late = expect_failure(lambda: read_trial(raw.sources, bad_root, TRIAL_RECEIPT), "fuente retrospectiva posterior")
    require(store.current() == published, "una entrada inválida alteró la publicación")

    # Simultaneously approved sibling candidate, prepared over the same initial
    # identity with one additional inferential candidate, never made visible.
    sibling = copy.deepcopy(plan)
    sibling["units"][0]["candidates"].append(dict(
        id="posible-vinculo-ventana", origin="D-255", target="D-223", type="depends_on",
        provenance="inferred", validation="pending_review", citation="fila-D-255",
        reason="Solo contraprueba de concurrencia histórica"))
    alternative = write_commit(store, review, {REVIEW: sibling}, "Candidato alternativo aislado")
    sibling_lot = integrate(lab, delta, alternative, REVIEW, trial)
    stale_candidate = prepare(store, delta, sibling_lot)
    stale_proof = approval(store, alternative, "publish", baseline.id, stale_candidate.sha256)
    recovery_proof = approval(store, proof, "recover", published.id, baseline.id)
    outcome = timed("recovery_ns", lambda: recover(store, published.id, baseline.id, recovery_proof, APPROVAL))
    restored = store.current()
    require(restored.id != baseline.id and restored.record["content"] == baseline.record["content"]
            and restored.record["restored_from"] == baseline.describe(), "restauración sin identidad nueva")
    stale = expect_failure(lambda: publish(store, stale_candidate, stale_proof, APPROVAL), "base obsoleta")
    withdrawn = expect_failure(lambda: publish(store, prepared, proof, APPROVAL), "retirada por recuperación")
    require(recover(store, published.id, baseline.id, recovery_proof, APPROVAL)["outcome"] == "already_accepted",
            "recuperación no idempotente")
    restored_packets = timed("recovered_queries_ns", lambda: queries(lab, trial))
    require(comparable(restored_packets) == comparable(before), "la restauración cambió el contexto v1")
    require(raw.sources.git("show-ref", "--exists", CURRENT).returncode == 2,
            "se creó una referencia en el canal oficial")
    measurements["experiment_wall_ns"] = perf_counter_ns() - started
    measurements["documentary_reference_ns"] = 0
    timed("documentary_reference_ns", lambda: documentary(repo))

    comparison = dict(vigency=candidate["vigency"], audit=candidate["audit"],
                      evidence=scope_evidence, queries_before=before, queries_after=after,
                      queries_recovered=restored_packets,
                      negative_controls=dict(unaccredited=unaccredited, official=official,
                                             official_publish=official_publish, official_target=official_target,
                                             tampered=tampered, bad_approval=bad_approval,
                                             late=late, stale=stale, withdrawn=withdrawn),
                      coherent_reader=True, concurrent_results=sorted(r["outcome"] for r in outcomes),
                      recovered=outcome["publication"])
    artifacts = {
        **{"base/" + path: document for path, document in base_files.items()},
        "base/manifest.json": manifest,
        "delta.json": delta, "expediente.json": plan, "lote.json": candidate,
        "aprobacion-base.json": json.loads(raw.sources.blob(accredited, TRIAL_RECEIPT)),
        "aprobacion-candidato.json": json.loads(raw.sources.blob(proof, APPROVAL)),
        "manifiestos.json": {key: publication_info(store, item)
                             for key, item in (("base", baseline), ("published", published), ("restored", restored))},
        "comparacion.json": comparison,
    }
    artifacts["huellas.json"] = {name: digest(json_bytes(payload)) for name, payload in sorted(artifacts.items())}
    return artifacts, measurements


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=ROOT)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--lab", type=Path, help="conserva el repositorio de ensayo en esta ruta nueva")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    if args.lab:
        artifacts, times = experiment(args.repo.resolve(), args.lab.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix="os2sel4-s12-replay-") as path:
            artifacts, times = experiment(args.repo.resolve(), Path(path) / "lab.git")
    for name, content in artifacts.items():
        path = args.out / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(json_bytes(content))
    (args.out / "mediciones-integrales.json").write_bytes(json_bytes(times))


if __name__ == "__main__":
    main()
