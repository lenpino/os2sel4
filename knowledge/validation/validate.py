#!/usr/bin/env python3
"""Validate an explicitly supplied T0 v1 batch against immutable Git sources."""

import argparse
import json
import re
import sys
from collections import defaultdict
from pathlib import Path

from evolution import CONFLICTS, NORMATIVE, effective, provisions_at_cut, scope_set
from storage import Invalid, Sources, atomic_json, by_id, check_shape, read_json, require

STATES = {
    "decision": {"approved", "proposed", "rejected", "historical"},
    "rule": {"approved", "proposed", "historical"},
    "contract": {"approved", "proposed", "historical"},
    "spec": {"approved", "proposed", "closed", "implemented", "historical"},
    "round": {"proposed", "open", "implemented", "closed"},
    "bug": {"open", "confirmed", "fixed", "verified", "closed"},
    "test": {"active", "historical"},
    "evidence": {"observed", "historical"},
}
STAGES = {"implements": "implementation", "verifies": "verification", "closes": "closure"}
STAGE_AUTHORITY = {"implementation": "implementation", "verification": "evidence", "closure": "evidence"}


def check_entities(entities, citations):
    aliases = defaultdict(set)
    for eid, entity in entities.items():
        kind = entity["type"]
        cite = citations[entity["citation"]]
        allowed = STATES.get(kind, {"active", "historical", "proposed"})
        require(entity["status"] in allowed | {"unknown"}, f"{eid}: estado incompatible con {kind}")
        if entity["status"] == "approved":
            require(cite["authority"] in NORMATIVE, f"{eid}: aprobación sin fuente normativa")
        if kind == "evidence" and entity["status"] == "observed":
            require(cite["authority"] in {"evidence", "implementation"},
                    f"{eid}: observación sin fuente de evidencia o implementación")
        require(("round" in entity) == (kind == "round"), f"{eid}: ámbito de ronda inválido")
        if kind == "round":
            identity = entity["round"]
            parent = entities.get(identity["spec"])
            require(parent and parent["type"] == "spec", f"{eid}: falta Spec de la ronda")
            parts = [identity["spec"], *([identity["variant"]] if "variant" in identity else []),
                     identity["number"]]
            require(eid == "/".join(parts), f"{eid}: identidad compuesta de ronda inválida")
        else:
            require(re.fullmatch(r"[A-Za-z][A-Za-z0-9._-]*", eid), f"{eid}: se requiere ID lógico")
        if kind in {"decision", "bug"}:
            pattern = r"D-[0-9]+" if kind == "decision" else r"BUG-[0-9]+"
            require(re.fullmatch(pattern, eid), f"{eid}: ID ajeno al registro de {kind}")
        if kind == "concept" and entity["status"] == "active":
            aliases[entity["title"].casefold()].add(eid)
        if "aliases" in entity:
            require(kind == "concept", f"{eid}: aliases fuera de un concepto")
            labels = set()
            for alias in entity["aliases"]:
                label = alias["name"].casefold()
                support = citations.get(alias["citation"])
                require(label not in labels and support and support["authority"] != "proposal"
                        and label in support["quote"].casefold(),
                        f"{eid}: alias repetido o sin fuente")
                labels.add(label)
                if entity["status"] == "active":
                    aliases[label].add(eid)
    return aliases


def check_issues(issues, nodes, provisions, citations, sources):
    for iid, issue in issues.items():
        subjects = issue["subjects"]
        require(subjects and len(subjects) == len(set(subjects)) and set(subjects) <= nodes,
                f"{iid}: sujetos inexistentes o repetidos")
        scopes = scope_set(issue)
        require(("unresolved" in issue) == (issue["kind"] == "unresolved_reference"),
                f"{iid}: se requiere el literal solo para una referencia no resuelta")
        require(issue["citation"] in citations, f"{iid}: falta cita de la incertidumbre")
        if issue["kind"] in CONFLICTS:
            require(len(subjects) >= 2 and all(s in provisions and scopes <= set(provisions[s]["scopes"])
                                               for s in subjects), f"{iid}: conflicto sin disposiciones comunes")
        require(("resolution" in issue) == (issue["status"] == "resolved"),
                f"{iid}: estado y resolución incompatibles")
        if "resolution" in issue:
            cite = citations.get(issue["resolution"])
            require(cite and sources.ancestor(citations[issue["citation"]]["commit"], cite["commit"])
                    and (issue["kind"] not in CONFLICTS or
                         (cite["authority"] in NORMATIVE and cite.get("resolves") == iid)),
                    f"{iid}: resolución sin respaldo autorizado")


def check_events(citations, entities):
    excerpts = {}
    for cid, cite in citations.items():
        if "whole_decision_replacement" in cite:
            declaration = cite["whole_decision_replacement"]
            pair = set(declaration.values())
            require(len(pair) == 2 and cite["authority"] in NORMATIVE
                    and all(entities.get(x, {}).get("type") == "decision" for x in pair)
                    and pair <= set(re.findall(r"\bD-[0-9]+\b", cite["quote"])),
                    f"{cid}: declaración de sustitución sin decisiones identificables")
        if "attestation" not in cite:
            continue
        event = cite["attestation"]
        subject = event["subject"]
        require(subject in entities and entities[subject]["type"] == "bug",
                f"{cid}: sujeto de evidencia de bug inexistente")
        # The excerpt must attribute this event unambiguously to the indicated bug.
        mentioned = set(re.findall(r"(?<![\w-])BUG-[0-9]+(?![\w-])", cite["quote"]))
        require(mentioned == {subject}, f"{cid}: atribución de evidencia ambigua o de otro bug")
        require(cite["authority"] == STAGE_AUTHORITY[event["stage"]],
                f"{cid}: autoridad incompatible con la etapa de evidencia")
        locator = (cite["commit"], cite["path"], cite["quote"])
        require(excerpts.setdefault(locator, event) == event,
                f"{cid}: misma cita atribuida a etapas o sujetos distintos")


def check_relations(relations, nodes, entities, citations, issues, sources):
    events = defaultdict(lambda: defaultdict(set))
    signatures = set()
    for rid, row in relations.items():
        a, b, kind = row["origin"], row["target"], row["type"]
        require(a in nodes and b in nodes and a != b, f"{rid}: extremos inexistentes o idénticos")
        source, target = nodes[a]["type"], nodes[b]["type"]
        cite = citations.get(row["citation"])
        require(cite, f"{rid}: cita inexistente")
        needs_basis = target == "bug" and kind in {"verifies", "closes"}
        require(("basis" in row) == needs_basis, f"{rid}: antecedente de evidencia improcedente o ausente")
        signature = (a, kind, b, tuple(sorted(row.get("scopes", []))), row["citation"])
        require(signature not in signatures, f"{rid}: relación duplicada")
        signatures.add(signature)
        if row["provenance"] == "derived":
            require(row.get("derivation") == "round-parent.v1" and kind == "belongs_to"
                    and source == "round" and entities[a]["round"]["spec"] == b
                    and entities[a]["citation"] == row["citation"], f"{rid}: derivación no reproducible")
        else:
            require("derivation" not in row, f"{rid}: derivación en relación explícita")

        if kind in {"refines", "supersedes"}:
            continue  # Full checks, including revision ancestry, in effective().
        require("extent" not in row and "scopes" not in row, f"{rid}: alcance de modificación improcedente")
        if kind in STAGES and target == "bug":
            event = cite.get("attestation", {})
            require(source == "evidence" and entities[a]["status"] == "observed"
                    and entities[a]["citation"] == row["citation"]
                    and event.get("stage") == STAGES[kind] and event.get("subject") == b,
                    f"{rid}: evidencia incompatible con {kind} de {b}")
            if needs_basis:
                basis = relations.get(row["basis"])
                expected = "implements" if kind == "verifies" else "verifies"
                require(basis and basis["type"] == expected and basis["target"] == b
                        and basis["citation"] in citations and basis["origin"] != a
                        and sources.ancestor(citations[basis["citation"]]["commit"], cite["commit"]),
                        f"{rid}: falta {expected} anterior y específica para {b}")
            events[b][STAGES[kind]].add(rid)
        elif kind == "implements":
            require(source in {"artifact", "subsystem", "round"} and target in {"provision", "contract"},
                    f"{rid}: implementación incompatible")
        elif kind == "verifies":
            require(source in {"test", "evidence"} and target in {"provision", "contract", "artifact"},
                    f"{rid}: verificación incompatible")
            require("attestation" not in citations[entities[a]["citation"]],
                    f"{rid}: evidencia de bug atribuida a otro objeto")
            require(cite["authority"] != "proposal"
                    and (source != "evidence" or cite["authority"] == "evidence"),
                    f"{rid}: verificación sin respaldo")
        elif kind == "closes":
            raise Invalid(f"{rid}: cierre requiere bug y evidencia de cierre")
        elif kind == "evidenced_by":
            require(target == "evidence", f"{rid}: el destino debe ser evidencia")
            attestation = citations[entities[b]["citation"]].get("attestation")
            require(not attestation or attestation["subject"] == a, f"{rid}: evidencia de otro sujeto")
        elif kind == "reported_in":
            require(target in {"source", "artifact"}, f"{rid}: destino documental inválido")
        elif kind == "introduced_by":
            require(target in {"round", "spec", "decision", "provision", "artifact"}, f"{rid}: origen histórico inválido")
        elif kind == "belongs_to" and source == "round":
            require(entities[a]["round"]["spec"] == b, f"{rid}: ronda de otra Spec")
        elif kind == "contradicts":
            require(any(i["kind"] in CONFLICTS and {a, b} <= set(i["subjects"]) for i in issues.values()),
                    f"{rid}: contradicción sin expediente")
    return events


def attested_bug_status(stages, relations):
    verified_fixes = {relations[r]["basis"] for r in stages["verification"]}
    closed_verifications = {relations[r]["basis"] for r in stages["closure"]}
    if stages["implementation"] - verified_fixes:
        return "fixed"
    if stages["verification"] - closed_verifications:
        return "verified"
    if stages["closure"]:
        return "closed"
    return None


def check_bug_states(entities, events, relations):
    for eid, entity in entities.items():
        if entity["type"] != "bug":
            continue
        actual = attested_bug_status(events[eid], relations)
        if actual or entity["status"] in {"fixed", "verified", "closed"}:
            require(actual == entity["status"], f"{eid}: estado sin su cadena de evidencia")


def canonical(value):
    # Every array in the v1 input contract is an unordered collection.
    if isinstance(value, dict):
        return {k: canonical(v) for k, v in sorted(value.items())}
    if isinstance(value, list):
        items = [canonical(v) for v in value]
        if items and isinstance(items[0], dict) and "id" in items[0]:
            return sorted(items, key=lambda v: v["id"])
        return sorted(items, key=lambda v: json.dumps(v, sort_keys=True, ensure_ascii=False))
    return value


def validate(batch, repository, candidates=None, *, sources=None):
    check_shape(batch, "batch")
    sources = sources or Sources(repository)
    citations = by_id(batch["citations"], "cita")
    entities = by_id(batch["entities"], "entidad")
    provisions = by_id(batch["provisions"], "disposición")
    relations = by_id(batch["relations"], "relación")
    issues = by_id(batch["issues"], "incertidumbre")
    sources.validate(citations, batch["revision"])
    for item in [*entities.values(), *provisions.values()]:
        require(item["citation"] in citations, f"{item['id']}: falta la cita {item['citation']}")
    nodes = {**entities, **{pid: {"type": "provision"} for pid in provisions}}
    require(len(nodes) == len(entities) + len(provisions), "colisión entre disposición y entidad")
    aliases = check_entities(entities, citations)
    check_events(citations, entities)
    provisions_at_cut(provisions, entities, citations)
    check_issues(issues, set(nodes), provisions, citations, sources)
    for cid, cite in citations.items():
        if "resolves" in cite:
            require(cite["resolves"] in issues and issues[cite["resolves"]].get("resolution") == cid,
                    f"{cid}: referencia de resolución inexistente o incoherente")
    events = check_relations(relations, nodes, entities, citations, issues, sources)
    check_bug_states(entities, events, relations)
    states = effective(provisions, relations, issues, citations, sources)
    for name, ids in aliases.items():
        if len(ids) > 1:
            require(any(i["kind"] == "ambiguous_identity" and i["status"] == "open"
                        and ids <= set(i["subjects"]) for i in issues.values()),
                    f"{name}: alias ambiguo sin expediente")
    if candidates is not None:
        check_shape(candidates, "candidates")
        require(candidates["revision"] == batch["revision"], "candidatos de otro corte")
        for rid, row in by_id(candidates["candidates"], "candidato").items():
            require(rid not in relations and row["origin"] in nodes and row["target"] in nodes
                    and row["citation"] in citations, f"{rid}: candidato sin extremos o cita propios del corte")

    incoming = defaultdict(list)
    for rid, rel in relations.items():
        incoming[rel["target"]].append(rid)
    return {"batch": canonical(batch), "indexes": {
        "by_target": {k: sorted(v) for k, v in incoming.items()},
        "concept_by_alias": {k: next(iter(v)) for k, v in aliases.items() if len(v) == 1},
        "provision_scopes": states,
    }}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("batch", type=Path)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    parser.add_argument("--candidates", type=Path)
    parser.add_argument("--output", type=Path, help="Atomically write the validated batch and indexes")
    args = parser.parse_args()
    try:
        candidates = read_json(args.candidates) if args.candidates else None
        result = validate(read_json(args.batch), args.repo, candidates)
        if args.output:
            inputs = [args.batch] + ([args.candidates] if args.candidates else [])
            require(all(args.output.resolve() != p.resolve() for p in inputs), "salida idéntica a una entrada")
            atomic_json(args.output, result)
    except (ValueError, OSError) as error:
        parser.exit(1, f"T0 v1: {error}\n")
    print("T0 v1: lote válido")


if __name__ == "__main__":
    main()
