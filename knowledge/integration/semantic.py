#!/usr/bin/env python3
"""Build a T1-R2 provisional dossier using the unchanged T0 v1 validators."""

import argparse
from collections import defaultdict
from itertools import combinations
from pathlib import Path
import re
import sys

from provenance import (UnitSources, commit, digest, fields, json_bytes,
                        load_base, load_inputs, same_location, text, unique_citation, unique_list)
from evolution import CONFLICTS, ELIGIBLE, NORMATIVE, reachable
from storage import Invalid, Sources, by_id, check_shape, read_json, require
from t1_authorization import read_trial
from validate import STAGES, STAGE_AUTHORITY, attested_bug_status, canonical, validate

RECORDS = ("citations", "entities", "provisions", "relations", "issues")
SCOPE_KINDS = {"spec", "related_documentation"}
BUG_TOKEN = re.compile(r"(?<![\w-])BUG-[0-9]+(?![\w-])")
TOKEN = re.compile(r"[A-Za-z][A-Za-z0-9._-]*")
ACTIONS = {stage: action for action, stage in STAGES.items()}


def put(table, row):
    identifier = row["id"]
    require(identifier not in table, f"registro existente o duplicado: {identifier}")
    table[identifier] = row


def check_unit(unit, files, unit_id):
    fields(unit, "id changes records candidates impacts dependencies requires evidence audit_events",
           "unidad semántica")
    require(TOKEN.fullmatch(unit_id), "ID de unidad inválido")
    changes = unique_list(unit["changes"], "cambios R1", allow_empty=True)
    require(changes <= files.keys(), f"{unit_id}: cambio ajeno al delta")
    selected = [files[key] for key in sorted(changes)]
    require(all(row["scope"]["category"] in SCOPE_KINDS for row in selected),
            f"{unit_id}: ámbito R1 ambiguo o ajeno")
    records = fields(unit["records"], " ".join(RECORDS), "registros v1")
    for field in ("candidates", "impacts", "dependencies", "evidence", "audit_events"):
        require(isinstance(unit[field], list), f"{unit_id}: {field} debe ser una lista")
    return selected, records


def put_audit(sources, cutoff, audit, events, tables):
    if not events:
        return []
    require(audit["state"] == "recorded", "auditoría pendiente: eventos de bug improcedentes")
    output = []
    for identifier, event in sorted(by_id(events, "evento de auditoría").items()):
        fields(event, "id bug stage source basis authorization revision", "evento de auditoría")
        require(TOKEN.fullmatch(identifier), "ID de evento inválido")
        bug, stage = event["bug"], event["stage"]
        source = unique_citation(sources, event["source"], cutoff)
        require(same_location(source, audit["report"]), "evento fuera del informe de auditoría acreditado")
        require(set(BUG_TOKEN.findall(source["quote"])) == {bug}, "evidencia atribuida a otro bug o ambigua")
        require(stage in (*ACTIONS, "detection", "deferred"), "etapa de auditoría inválida")
        require((event["revision"] is not None) == (stage in {"implementation", "verification"}),
                "la corrección y verificación requieren su revisión Git")
        if event["revision"] is not None:
            observed = commit(sources, event["revision"])
            require(sources.ancestor(observed, source["commit"]),
                    "revisión de la prueba o corrección ajena al informe")
        require((event["basis"] is not None) == (stage in {"verification", "closure"}),
                "antecedente de evento incorrecto")
        require((event["authorization"] is not None) == (stage in {"closure", "deferred"}),
                "etapa requiere acto de autoridad")
        if event["authorization"] is not None:
            authority = unique_citation(sources, event["authorization"], cutoff)
            require(set(BUG_TOKEN.findall(authority["quote"])) == {bug}
                    and sources.ancestor(source["commit"], authority["commit"]),
                    "acto de autoridad ajeno al bug o anterior al informe")
        cid = "cite-audit-" + identifier
        citation = dict(id=cid, **source, authority=STAGE_AUTHORITY.get(stage, "evidence"))
        if stage in ACTIONS:
            citation["attestation"] = dict(subject=bug, stage=stage)
        put(tables["citations"], citation)
        if stage == "detection" and bug not in tables["entities"]:
            put(tables["entities"], dict(id=bug, schema_version=1, type="bug", title=bug,
                                         status="open", citation=cid))
        if stage in ACTIONS:
            evidence = "evidence-audit-" + identifier
            put(tables["entities"], dict(id=evidence, schema_version=1, type="evidence", title=evidence,
                                         status="observed", citation=cid))
            relation = dict(id=identifier, type=ACTIONS[stage], origin=evidence, target=bug,
                            citation=cid, provenance="explicit", validation="accepted")
            if event["basis"]:
                relation["basis"] = event["basis"]
            put(tables["relations"], relation)
        output.append(event)
    return output


def set_audit_states(sources, events, tables):
    by_relation = by_id(events, "evento de auditoría")
    citations = tables["citations"]
    subjects = {event["bug"] for event in events}
    relations = tables["relations"]
    for event in events:
        if event["stage"] == "verification":
            basis = relations.get(event["basis"])
            require(basis and basis["type"] == "implements" and basis["target"] == event["bug"],
                    "verificación sin corrección del mismo bug")
            fix_rev = by_relation[event["basis"]]["revision"] if event["basis"] in by_relation else (
                citations[basis["citation"]]["commit"])
            require(sources.ancestor(fix_rev, event["revision"]),
                    "la revisión verificada no contiene la corrección")
    for bug in sorted(subjects):
        original = tables["entities"].get(bug)
        require(original and original["type"] == "bug", f"{bug}: falta detección o ficha base")
        stages = defaultdict(set)
        for row in relations.values():
            if row["target"] == bug and row["type"] in STAGES:
                stages[STAGES[row["type"]]].add(row["id"])
        state = attested_bug_status(stages, relations)
        if state:
            tables["entities"][bug] = original | {"status": state}


def protect_normative(unit_id, records, tables, sources):
    for item in records["entities"]:
        citation = tables["citations"].get(item["citation"])
        require(item["type"] != "bug", "los estados de bugs requieren actos auditados")
        if item["status"] == "approved":
            require(citation and (sources.changed(citation, only_spec=True)
                                  or sources.reviewed_primary(citation, item["id"])),
                    f'{item["id"]}: aprobación ajena a la Spec o a la dependencia revisada')
    coverage = []
    for item in records["provisions"]:
        citation = tables["citations"].get(item["citation"])
        require(citation, f'{item["id"]}: falta cita de disposición')
        origin = sources.provision_origin(item, citation)
        level = origin["level"] if item["status"] in ELIGIBLE else "source_located"
        for scope in sorted(item["scopes"]):
            coverage.append(dict(provision=item["id"], scope=scope, unit=unit_id,
                                 **(origin | {"level": level})))
    for item in records["relations"]:
        if item["type"] in {"refines", "supersedes"}:
            citation = tables["citations"].get(item["citation"])
            require(citation and sources.changed(citation, only_spec=True),
                    f'{item["id"]}: cambio de vigencia sin fuente propia acreditada')
        bugs = any(tables["entities"].get(item[side], {}).get("type") == "bug"
                   for side in ("origin", "target"))
        require(not (bugs and item["type"] in {*STAGES, "evidenced_by", "reported_in"}),
                "la cadena de bugs se integra mediante actos auditados")
    return coverage


def qualify_evidence(entries, relation_ids, tables, audit_scope):
    expected = set()
    for identifier in relation_ids:
        relation = tables["relations"][identifier]
        origin = tables["entities"].get(relation["origin"], {})
        if relation["type"] == "evidenced_by" or (relation["type"] == "verifies"
                                                  and origin.get("type") == "evidence"):
            expected.add(identifier)
    seen = set()
    for entry in entries:
        fields(entry, "relation scopes conditions exceptions run", "calificación de evidencia")
        identifier = text(entry["relation"], "relación de evidencia")
        require(identifier in expected and identifier not in seen,
                f"{identifier}: calificación sin relación de evidencia propia o duplicada")
        seen.add(identifier)
        scopes = unique_list(entry["scopes"], "ámbitos de evidencia")
        relation = tables["relations"][identifier]
        subject = relation["origin"] if relation["type"] == "evidenced_by" else relation["target"]
        if subject in tables["provisions"]:
            require(scopes <= set(tables["provisions"][subject]["scopes"]),
                    f"{identifier}: evidencia excede el ámbito de la disposición")
        elif tables["entities"].get(subject, {}).get("type") == "bug":
            require(scopes == {audit_scope}, f"{identifier}: evidencia fuera del ámbito auditado")
        require(isinstance(entry["run"], dict) and entry["run"].keys() <= {
            "program", "environment", "configuration", "revision", "result"},
            "metadatos de ejecución inválidos")
        references = unique_list(entry["conditions"], "precondiciones", allow_empty=True)
        references |= unique_list(entry["exceptions"], "excepciones", allow_empty=True)
        references |= {text(value, "cita de ejecución") for value in entry["run"].values()}
        require(references <= tables["citations"].keys(), f"{identifier}: calificación sin procedencia")
        if tables["entities"].get(subject, {}).get("type") == "bug":
            require({"result", "environment", "program"} <= entry["run"].keys() and
                    entry["run"]["result"] == relation["citation"],
                    f"{identifier}: falta programa, entorno o resultado específico del acto auditado")
    require(seen == expected, f"evidencias sin condiciones, exclusiones o ámbito declarados: {sorted(expected - seen)}")


def detect_conflicts(tables, added):
    provisions, relations = tables["provisions"], tables["relations"]
    groups, graphs = defaultdict(list), defaultdict(lambda: defaultdict(set))
    existing = defaultdict(set)
    for issue in tables["issues"].values():
        if issue["kind"] in CONFLICTS and issue["status"] == "open":
            for scope in issue["scopes"]:
                existing[scope].update(frozenset(pair) for pair in combinations(issue["subjects"], 2))
    for row in provisions.values():
        if row["status"] in ELIGIBLE:
            for scope in row["scopes"]:
                groups[row["owner"], row["key"], scope].append(row["id"])
    for row in relations.values():
        if row["type"] in {"refines", "supersedes"}:
            for scope in row.get("scopes", []):
                graphs[scope][row["target"]].add(row["origin"])

    generated = set()

    def record(a, b, scope):
        pair = frozenset((a, b))
        if not (pair & added) or pair in existing[scope]:
            return
        subjects = sorted(pair)
        identifier = "conflict-" + digest(json_bytes([scope, *subjects]))
        cited = next(pid for pid in subjects if pid in added)
        put(tables["issues"], dict(id=identifier, kind="possible_conflict", severity="review_required",
                                  status="open", subjects=subjects, scopes=[scope],
                                  reason="Solapamiento de revisiones sin precedencia acreditada para el ámbito.",
                                  citation=provisions[cited]["citation"]))
        existing[scope].add(pair)
        generated.add(identifier)

    for (_, _, scope), ids in sorted(groups.items()):
        graph = graphs[scope]
        for a, b in combinations(sorted(ids), 2):
            if b not in reachable(graph, a) and a not in reachable(graph, b):
                record(a, b, scope)
    for scope, graph in sorted(graphs.items()):
        for start in sorted(graph):
            leaves = sorted(node for node in reachable(graph, start) if not graph.get(node))
            for a, b in combinations(leaves, 2):
                record(a, b, scope)
    return generated


def compare_vigency(before, after, impacts, generated):
    old = {(row["provision"], row["scope"]): row for row in before}
    new = {(row["provision"], row["scope"]): row for row in after}
    require(old.keys() <= new.keys(), "disposición o ámbito histórico omitido")
    actual = {key for key in old if old[key] != new[key]}
    automatic = {key for key in actual if generated.intersection(new[key]["open_conflicts"])}
    require(set(impacts) <= actual and actual <= set(impacts) | automatic,
            f"impactos de vigencia fuera de lo revisado: {sorted(actual ^ set(impacts))}")
    for key, state in impacts.items():
        require(new[key]["state"] == state or key in automatic, f"{key}: vigencia distinta de la revisada")
    changes = [dict(before=old.get(key), after=new[key], automatic_conflict=key in automatic)
               for key in sorted(actual | (new.keys() - old.keys()))]
    return dict(changes=changes, preserved_count=len(old) - len(actual))


def integrate(repository, delta, plan_commit, plan_path, trial=None):
    sources, delta, plan, review = load_inputs(repository, delta, plan_commit, plan_path, trial)
    dossier, base_candidates = load_base(sources, delta["base"], trial)
    revision = delta["source_cut"]
    original = dossier["batch"]
    tables = {name: by_id(original[name], name) for name in RECORDS}
    alternatives = by_id(base_candidates["candidates"], "candidato")
    files = {row["id"]: row for row in delta["files"]}
    audit_events, units, admitted, coverage, evidence = [], [], [], [], []
    required_sources, added_provisions, impacts, effect_units = set(), set(), {}, {}

    require(isinstance(plan["units"], list), "se requiere lista de unidades")
    for unit_id, unit in sorted(by_id(plan["units"], "unidad").items()):
        selected, records = check_unit(unit, files, unit_id)
        scope_sources = UnitSources(sources, delta, unit, selected)
        required_sources |= scope_sources.required
        # Check v1 shapes before interpreting any field of a provisional unit.
        check_shape(dict(schema_version=1, revision=revision, **records), "batch")
        check_shape(dict(schema_version=1, revision=revision, candidates=unit["candidates"]), "candidates")
        if any(p["status"] in ELIGIBLE for p in records["provisions"]):
            for dependency in scope_sources.dependencies:
                if dependency["status"] == "located":
                    scope_sources.blocked.append(dict(source=dependency["target"],
                                                      reason="alcance normativo histórico aún en revisión"))
        report = dict(id=unit_id, changes=unit["changes"], dependencies=scope_sources.dependencies,
                      uncertainties=scope_sources.blocked, state="deferred" if scope_sources.blocked else "integrated")
        units.append(report)
        if scope_sources.blocked:
            continue
        for citation in records["citations"]:
            require("attestation" not in citation and "resolves" not in citation
                    and scope_sources.admits(citation), f'{citation["id"]}: cita ajena a la unidad')
        require(all(issue["status"] == "open" for issue in records["issues"]),
                "R2 conserva los expedientes y registra incertidumbres nuevas abiertas")
        for name in RECORDS:
            for row in records[name]:
                put(tables[name], row)
        for row in unit["candidates"]:
            put(alternatives, row)
        admitted.append((unit, records, scope_sources, report))
        added_provisions.update(row["id"] for row in records["provisions"])
        for entry in unit["impacts"]:
            fields(entry, "provision scope state", "impacto")
            key = tuple(text(entry[k], k) for k in ("provision", "scope"))
            require(key not in impacts, f"{key}: impacto duplicado")
            impacts[key] = text(entry["state"], "estado esperado")
            effect_units[key] = unit_id
        report["added_records"] = {name: [row["id"] for row in records[name]] for name in RECORDS}
        report["candidate_relations"] = [row["id"] for row in unit["candidates"]]

    for unit, _, _, report in admitted:
        normalized = put_audit(sources, revision, delta["audit"], unit["audit_events"], tables)
        audit_events.extend(event | {"unit": report["id"]} for event in normalized)
        report["audit_events"] = [row["id"] for row in normalized]

    for unit, records, scope_sources, report in admitted:
        coverage.extend(protect_normative(unit["id"], records, tables, scope_sources))
        relations = {row["id"] for row in records["relations"]} | {
            identifier for identifier in report["audit_events"] if identifier in tables["relations"]}
        qualify_evidence(unit["evidence"], relations, tables, delta["audit"]["scope"])
        evidence.extend(entry | {"unit": report["id"]} for entry in unit["evidence"])

    missing = {row["source"] for row in delta["missing_sources"] if row["critical"]}
    require(required_sources == missing, "cada fuente crítica del delta requiere una unidad afectada")
    set_audit_states(sources, audit_events, tables)
    generated = detect_conflicts(tables, added_provisions)
    batch = dict(schema_version=1, revision=revision, **{name: list(rows.values()) for name, rows in tables.items()})
    candidates = canonical(dict(schema_version=1, revision=revision, candidates=list(alternatives.values())))
    validated = validate(batch, repository, candidates, sources=sources)
    vigency = compare_vigency(dossier["indexes"]["provision_scopes"],
                              validated["indexes"]["provision_scopes"], impacts, generated)
    new_units = {(item["provision"], item["scope"]): item["unit"] for item in coverage}
    for row in vigency["changes"]:
        key = row["after"]["provision"], row["after"]["scope"]
        row["review_unit"] = effect_units.get(key, new_units.get(key))
    legacy = dossier | validated
    # The envelope keeps old annotations as well as both v1 artifacts. It is a
    # review product, not a publication manifest or a pointer update.
    return canonical(dict(
        provisional_version=1, status="provisional", base=delta["base"],
        delta_sha256=plan["delta_sha256"], review=review,
        vigency=vigency, scope_coverage=coverage, evidence=evidence, units=units,
        audit=dict(record=delta["audit"], events=audit_events), pending_changes=delta["pending_changes"],
        missing_sources=delta["missing_sources"], historical_dependencies=delta["dependencies"],
        automatic_conflicts=sorted(generated),
    )) | {"knowledge": legacy, "candidates": candidates}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    parser.add_argument("--delta", type=Path, required=True)
    parser.add_argument("--review-commit", required=True)
    parser.add_argument("--review-path", required=True)
    parser.add_argument("--trial-commit")
    parser.add_argument("--trial-path")
    args = parser.parse_args()
    try:
        trial = read_trial(Sources(args.repo), args.trial_commit, args.trial_path)
        result = integrate(args.repo, read_json(args.delta), args.review_commit, args.review_path, trial)
    except (Invalid, OSError, ValueError, KeyError, TypeError, AttributeError) as error:
        parser.exit(1, f"T1-R2: {error}\n")
    sys.stdout.buffer.write(json_bytes(result))


if __name__ == "__main__":
    main()
