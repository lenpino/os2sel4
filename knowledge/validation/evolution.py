"""Resolve explicit changes at the granularity of one provision and one scope."""

from collections import defaultdict
from itertools import combinations
import re

from storage import require

NORMATIVE = {"normative", "approved_spec"}
ELIGIBLE = {"approved", "provisional"}
CONFLICTS = {"possible_conflict", "confirmed_conflict"}


def scope_set(row):
    scopes = row["scopes"]
    require(scopes and len(scopes) == len(set(scopes)), f"{row['id']}: ámbitos vacíos o repetidos")
    return set(scopes)


def provisions_at_cut(provisions, entities, citations):
    for pid, row in provisions.items():
        owner = entities.get(row["owner"])
        require(owner and owner["type"] in {"decision", "rule", "contract", "spec"},
                f"{pid}: titular normativo inexistente o inválido")
        decision = entities.get(row["decision"])
        require(decision and decision["type"] == "decision"
                and (owner["type"] != "decision" or owner == decision),
                f"{pid}: decisión de origen incompatible")
        namespace = row["decision"] if owner == decision else f"{row['decision']}/{row['owner']}"
        require(not re.fullmatch(r"(?:L|line|linea|línea|offset|row)[._-]?[0-9]+", row["key"], re.I),
                f"{pid}: clave de disposición puramente posicional")
        require(pid == f"{namespace}/{row['key']}@{row['revision']}",
                f"{pid}: identidad de disposición incoherente")
        cite = citations[row["citation"]]
        require(row["revision"] == cite["commit"], f"{pid}: revisión distinta de la cita")
        scope_set(row)
        if row["status"] in ELIGIBLE:
            require(owner["status"] in {"approved", "active", "closed", "implemented"}
                    and decision["status"] == "approved" and cite["authority"] in NORMATIVE,
                    f"{pid}: falta respaldo normativo aprobado")


def reachable(graph, start):
    found = set()
    queue = list(graph.get(start, ()))
    while queue:
        node = queue.pop()
        if node not in found:
            found.add(node)
            queue.extend(graph.get(node, ()))
    return found


def effective(provisions, relations, issues, citations, sources):
    # Edges run from an earlier disposition to its explicit refinement or replacement.
    graphs = defaultdict(lambda: defaultdict(set))
    complete = defaultdict(set)
    declarations_used = set()
    replaced = set()
    seen = set()
    for row in relations.values():
        if row["type"] not in {"refines", "supersedes"}:
            continue
        rid = row["id"]
        new, old = row["origin"], row["target"]
        require(new in provisions and old in provisions and old != new,
                f"{rid}: evolución requiere dos disposiciones distintas")
        newer, older = provisions[new], provisions[old]
        cite = citations[row["citation"]]
        require(newer["status"] in ELIGIBLE and older["status"] in ELIGIBLE
                and row["provenance"] == "explicit" and cite["authority"] in NORMATIVE,
                f"{rid}: cambio sin autoridad normativa explícita")
        require(cite["commit"] == newer["revision"]
                and sources.ancestor(older["revision"], newer["revision"]),
                f"{rid}: revisión de efecto o ascendencia inválida")
        require("extent" in row and "scopes" in row, f"{rid}: falta alcance del cambio")
        scopes = scope_set(row)
        require(scopes <= set(older["scopes"]) and scopes <= set(newer["scopes"]),
                f"{rid}: ámbito fuera de la disposición")
        if row["extent"] == "whole_provision":
            require(row["type"] == "supersedes" and scopes == set(older["scopes"]),
                    f"{rid}: sustitución íntegra sin cobertura explícita")
        if row["extent"] == "whole_decision":
            require(row["type"] == "supersedes", f"{rid}: sustitución total requiere supersedes")
            require(cite.get("whole_decision_replacement") == {
                "prior": older["owner"], "successor": newer["owner"]},
                f"{rid}: falta declaración expresa de sustitución total")
            require(older["revision"] != newer["revision"] and older["owner"] != newer["owner"],
                    f"{rid}: sustitución de decisión sin antecedente distinto")
            complete[newer["owner"], newer["revision"], older["owner"]].update((old, s) for s in scopes)
            declarations_used.add(row["citation"])
        for scope in scopes:
            edge = (old, new, scope)
            require(edge not in seen, f"{rid}: modificación duplicada en {scope}")
            seen.add(edge)
            graphs[scope][old].add(new)
            if row["type"] == "supersedes":
                replaced.add((old, scope))

    blocked = defaultdict(set)
    conflict_groups = defaultdict(list)
    for issue in issues.values():
        if issue["kind"] in CONFLICTS and issue["status"] == "open":
            subjects = set(issue["subjects"])
            for scope in issue["scopes"]:
                conflict_groups[scope].append(subjects)
                for subject in subjects:
                    blocked[subject, scope].add(issue["id"])
                    for successor in reachable(graphs[scope], subject):
                        blocked[successor, scope].add(issue["id"])

    groups = defaultdict(list)
    for pid, row in provisions.items():
        if row["status"] in ELIGIBLE:
            for scope in row["scopes"]:
                groups[row["owner"], row["key"], scope].append(pid)

    def recorded(scope, a, b):
        return any({a, b} <= group for group in conflict_groups[scope])

    for (_, _, scope), ids in groups.items():
        for a, b in combinations(ids, 2):
            graph = graphs[scope]
            require(b in reachable(graph, a) or a in reachable(graph, b) or recorded(scope, a, b),
                    f"{a}, {b}: revisiones solapadas sin relación ni conflicto en {scope}")

    for scope, graph in graphs.items():
        for start in graph:
            subsequent = reachable(graph, start)
            require(start not in subsequent, f"{start}: ciclo de precedencia en {scope}")
            leaves = sorted(x for x in subsequent if not graph.get(x))
            for a, b in combinations(leaves, 2):
                require(recorded(scope, a, b), f"{a}, {b}: sucesores incompatibles en {scope}")

    for (new_owner, rev, old_owner), declared in complete.items():
        prior = set()
        for pid, row in provisions.items():
            if (row["owner"] != old_owner or row["status"] not in ELIGIBLE
                    or row["revision"] == rev or not sources.ancestor(row["revision"], rev)):
                continue
            for scope in row["scopes"]:
                earlier_changes = (provisions[node]["revision"] for node in graphs[scope].get(pid, ()))
                if not any(r != rev and sources.ancestor(r, rev) for r in earlier_changes):
                    prior.add((pid, scope))
        require(prior == declared, f"{new_owner}: sustitución de decisión incompleta para {old_owner}")
    for cid, cite in citations.items():
        if "whole_decision_replacement" in cite:
            require(cid in declarations_used, f"{cid}: sustitución declarada sin disposiciones")

    result = []
    for pid in sorted(provisions):
        row = provisions[pid]
        for scope in sorted(row["scopes"]):
            state = row["status"]
            changes = sorted(graphs[scope].get(pid, ()))
            pending = sorted(blocked[pid, scope])
            if pending:
                state = "conflict"
            elif changes:
                state = "superseded" if (pid, scope) in replaced else "refined"
            elif state == "approved":
                state = "current"
            result.append({"provision": pid, "scope": scope, "state": state,
                           "changed_by": changes, "open_conflicts": pending})
    return result
