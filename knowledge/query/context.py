"""Local queries pinned to a single current knowledge publication."""
import argparse
import json
import sys
from collections import defaultdict
from pathlib import Path

KNOWLEDGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(KNOWLEDGE / "pilot"))
sys.path.insert(0, str(KNOWLEDGE / "publication"))

from ldt import ROOT, TOPICS, query
from publication_store import Store, T0
from storage import Sources, atomic_json, check_shape, require
from t1_authorization import read_trial

PILOT = "8f407b1c27800e051d22c02f43cf72deb1cfe406"
ACTIONS = ("entidad", "vigencia", "dependencias", "impacto", "preparar", "incertidumbres")
VIEWS = {
    "LDT": ("concept", "texto-D-275-ldt-proceso-526e282", TOPICS[:-1]),
    "contrato-LDT": ("contract", "texto-D-275-tiles-comprometidos-526e282", TOPICS[:-1]),
    "H6b": ("spec", "region-D76", TOPICS[:-1]),
    "monitor/ldt.c": ("component", "regla-escritores", ("retirada", "medicion")),
    "LDTD": ("test", "condiciones-prueba", ("limites", "selector", "medicion")),
}

# Keep the application and evidence constraints alongside the relevant packet.
CONDITIONS = {
    "limites": ("control-ldtd", "desvio-entorno", "ldt2", "entorno-arcaos"),
    "selector": ("repeticion", "condicion-selector", "manifiesto-17b"),
    "retirada": ("regla-escritores", "operacion-retiro", "argumentos-retiro", "precondicion-cerrojo"),
    "medicion": ("precondicion-cerrojo", "condiciones-prueba", "control-ldtd", "normalizador-s0"),
}
OPTIONAL = {
    "limites": {"manifiesto-18"},
    "selector": {"manifiesto-17"},
}
DOCUMENTARY = {
    "alternativas", "presentacion", "resultados", "configuracion-inicial", "medicion-cerrojo",
}
PENDING_SCOPES = {"lx-sin-medir", "desvio-os2mem", "compromiso-parcial"}
PILOT_DECISIONS = ["D-205", "D-211", "D-275", "D-277", "D-278"]


class Context:
    def __init__(self, doc, candidates, sources, extraction, entry, updates):
        self.doc = doc
        self.batch = doc["batch"]
        self.candidates = candidates["candidates"]
        self.sources = sources
        self.entry = entry
        self.updates = updates
        self.trial = "trial" in entry.record
        self.qualifications = {row["relation"]: row for update in updates for row in update["evidence"]}
        self.reviewed = defaultdict(list)
        for update in updates:
            for row in update["scope_coverage"]:
                self.reviewed[row["provision"]].append(row)
        self.provisions = {p["id"]: p for p in self.batch["provisions"]}
        self.entities = {e["id"]: e for e in self.batch["entities"]}
        self.citations = {c["id"]: c for c in self.batch["citations"]}
        self.extracted = {e["id"]: e for e in extraction["batch"]["entities"]}
        self.extracted_citations = {c["id"]: c for c in extraction["batch"]["citations"]}
        self.extraction_cut = extraction["batch"]["revision"]
        self.inventory = {row["path"]: row for row in extraction["inventory"]}
        self.states = defaultdict(dict)
        for row in doc["indexes"]["provision_scopes"]:
            self.states[row["provision"]][row["scope"]] = row["state"]

    @classmethod
    def approved(cls, sources, trial=None):
        store = Store(sources.repository, trial)
        entry = store.current()
        snapshot = store.snapshot(entry)
        return cls(snapshot.data("knowledge"), snapshot.data("candidates"), sources,
                   store.catalog(entry), entry, snapshot.data("dependencies")["updates"])

    def target_coverage(self, target, topics, provisions):
        reviewed = [row for pid in sorted(provisions) for row in self.reviewed.get(pid, [])]
        if self.trial and provisions and not reviewed:
            reviewed = [dict(provision=pid, scope=scope, level="historical_reconstruction")
                        for pid in sorted(provisions) for scope in sorted(self.states[pid])]
        if reviewed and not topics:
            citation = self.citations[self.provisions[reviewed[0]["provision"]]["citation"]]
            return {"target": target, "level": "extracted_uninterpreted",
                    "source": {k: citation[k] for k in ("commit", "path")},
                    "reviewed_scopes": reviewed}
        if topics or provisions or target in self.entities:
            kind = self.entities.get(target, {}).get("type")
            level = "pilot_evidence" if target in {"atribucion", "LDTD"} or kind in {"bug", "evidence"} else "pilot_semantic"
            return {"target": target, "level": level} | ({"reviewed_scopes": reviewed} if reviewed else {})
        if target in self.extracted:
            citation = self.extracted_citations[self.extracted[target]["citation"]]
            return {"target": target, "level": "extracted_uninterpreted",
                    "source": {k: citation[k] for k in ("commit", "path")}}
        item = self.inventory[target]
        level = {"processed": "extracted_uninterpreted", "pending": "pending_source", "excluded": "inventoried"}[item["state"]]
        return {"target": target, "level": level, "inventory_reason": item["rule"],
                "source": {"commit": self.extraction_cut, "path": target}}

    def topics_for(self, target):
        if not self.trial and target in TOPICS:
            return {target}, set()
        if not self.trial and target in VIEWS:
            return set(VIEWS[target][2]), set()
        if not self.trial and target in {"BUG-001", "BUG-008"}:
            return {"atribucion"}, set()
        key, _, revision = target.partition("@")
        direct = {pid for pid, p in self.provisions.items()
                  if (p["owner"] == key or pid.split("@")[0] == key)
                  and p["revision"].startswith(revision)}
        require(direct or target in self.entities or target in self.extracted or target in self.inventory,
                f"identificador fuera del piloto y sin cobertura conocida: {target}")
        topics = {t for t, ids in self.doc["topics"].items() if direct.intersection(ids)}
        # An individual provision can carry no topic of its own.
        if direct and not topics:
            owners = {self.provisions[p]["decision"] for p in direct}
            topics = {t for t, ids in self.doc["topics"].items()
                      if any(self.provisions[p]["decision"] in owners for p in ids)}
        return topics, direct

    def locate(self, cid):
        cite = self.citations[cid]
        blob = self.sources.blob(cite["commit"], cite["path"])
        offset = blob.find(cite["quote"])
        require(offset >= 0 and blob.find(cite["quote"], offset + 1) < 0, f"cita no recuperable: {cid}")
        return cite | {"line": blob.count("\n", 0, offset) + 1}

    def collect(self, action, targets, objective=None):
        require(action in ACTIONS and targets, "consulta u objetivo vacío")
        if action == "entidad":
            require(len(targets) == 1 and targets[0] not in TOPICS, "indique una entidad o disposición")
        if action == "preparar":
            require(objective and objective.strip(), "falta el objetivo de desarrollo")
        topics, direct, coverage = set(), set(), []
        for target in sorted(set(targets)):
            matched_topics, matched_provisions = self.topics_for(target)
            topics.update(matched_topics)
            direct.update(matched_provisions)
            coverage.append(self.target_coverage(target, matched_topics, matched_provisions))

        selected, required, links, issues = set(direct), set(), {}, {}
        support = defaultdict(set)
        scoped_support = defaultdict(set)
        scoped_conditions = defaultdict(set)
        application_context = defaultdict(set)
        for topic in sorted(topics):
            packet = query(self.doc, topic)
            ids = {p["id"] for p in packet["provisions"]}
            selected.update(ids)
            conditions = set(CONDITIONS.get(topic, ()))
            required.update(conditions)
            for pid in ids:
                if pid not in self.reviewed:
                    application_context[pid].update(conditions)
            for row in packet["relations"]:
                links[row["id"]] = row
            for row in packet["uncertainties"]:
                issues[row["id"]] = row

        if self.updates or self.trial:
            evolution = defaultdict(set)
            for row in self.batch["relations"]:
                if row["type"] in {"refines", "supersedes"}:
                    a, b = row["origin"], row["target"]
                    evolution[a].add(b)
                    evolution[b].add(a)
            queue = list(selected)
            while queue:
                for endpoint in evolution[queue.pop()] - selected:
                    selected.add(endpoint)
                    queue.append(endpoint)

        # Close the graph across the selected scopes, retaining the direction of each recorded edge.
        nodes = selected | set(targets)
        for row in self.batch["relations"]:
            if row["origin"] in nodes or row["target"] in nodes:
                links[row["id"]] = row
        for row in links.values():
            required.add(row["citation"])
            qualifier = self.qualifications.get(row["id"])
            if qualifier:
                conditions = set(qualifier["conditions"] + qualifier["exceptions"])
                required.update(conditions | set(qualifier["run"].values()))
                for scope in qualifier["scopes"]:
                    subject = row["origin"] if row["type"] == "evidenced_by" else row["target"]
                    scoped_conditions[subject, scope].update(conditions)
            if row["type"] == "evidenced_by":
                cid = self.entities[row["target"]]["citation"]
                if qualifier:
                    for scope in qualifier["scopes"]:
                        scoped_support[row["origin"], scope].add(cid)
                else:
                    support[row["origin"]].add(cid)
            selected.update({row["origin"], row["target"]} & self.provisions.keys())
        for issue in self.batch["issues"]:
            if set(issue["subjects"]).intersection(selected | nodes):
                issues[issue["id"]] = issue
        for issue in issues.values():
            selected.update(set(issue["subjects"]) & self.provisions.keys())
            required.add(issue["citation"])

        obligations, history, evidence, unresolved, pending = [], [], [], [], []
        for pid in sorted(selected):
            provision = self.provisions[pid]
            cid = provision["citation"]
            key = pid.split("@")[0]
            required.add(cid)
            required.update(support[pid])
            documentary = provision["key"] in DOCUMENTARY or (
                key == "D-275/medicion-tiles" and provision["revision"].startswith("5828ac6"))
            for scope, state in sorted(self.states[pid].items()):
                supported = support[pid] | scoped_support[pid, scope]
                conditions = application_context[pid] | scoped_conditions[pid, scope]
                required.update(supported)
                entry = {"id": pid, "scope": scope, "state": state, "citation": cid,
                         "support": sorted(supported), "application_context": sorted(conditions)}
                note = self.doc["documentary_qualifications"].get(pid)
                if note:
                    entry["qualification"] = note
                if state == "conflict":
                    unresolved.append(entry)
                elif state in {"superseded", "refined", "historical"}:
                    history.append(entry)
                elif documentary or scope in {"lx-sin-medir", "desvio-os2mem", "antecedentes", "comparacion-entorno"}:
                    evidence.append(entry)
                elif not (self.updates or self.trial) or state == "current":
                    obligations.append(entry)
                if (state == "provisional" or scope in PENDING_SCOPES
                        or (self.updates or self.trial) and state in {"proposed", "unknown"}):
                    pending.append({"id": pid, "scope": scope, "citation": cid,
                                    "qualification": note or f"Estado registrado: {state}."})

        represented = {self.provisions[p]["owner"] for p in selected}
        for row in links.values():
            represented.update({row["origin"], row["target"]} & self.entities.keys())
        represented.update(set(targets) & self.entities.keys())
        entities = [dict(self.entities[k]) for k in sorted(represented)]
        views = {k for k, (_, _, t) in VIEWS.items() if topics.intersection(t)}
        if action == "entidad":
            views.intersection_update(targets)
        for view in sorted(views):
            kind, citation, _ = VIEWS[view]
            entities.append({"id": view, "type": kind, "citation": citation, "status": "vista-documental"})
        # Full decision rows stay opt-in for individual entity queries.
        for item in entities:
            if item["type"] == "decision" and not (action == "entidad" and item["id"] in targets):
                item["citation"] = next((self.provisions[p]["citation"] for p in sorted(selected)
                                         if self.provisions[p]["decision"] == item["id"]), item["citation"])
            required.add(item["citation"])

        anchors = direct | (set(targets) & self.entities.keys())
        if not anchors:
            anchors = {pid for topic in topics for pid in self.doc["topics"].get(topic, [])}
        focus = {}
        if action == "entidad":
            known = self.entities.keys() | VIEWS.keys() | self.extracted.keys() | self.inventory.keys()
            focus["matches"] = sorted(set(targets) & known or direct)
        elif action == "vigencia":
            focus["provisions"] = sorted(anchors & self.provisions.keys())
            focus["changes"] = sorted(r["id"] for r in links.values()
                                      if r["type"] in {"refines", "supersedes"}
                                      and {r["origin"], r["target"]}.intersection(anchors))
        elif action in {"dependencias", "impacto"}:
            focus["outgoing"] = sorted(r["id"] for r in links.values() if r["origin"] in anchors)
            focus["incoming"] = sorted(r["id"] for r in links.values() if r["target"] in anchors)
            if action == "impacto":
                adjacent = {b for r in links.values() for a, b in
                            ((r["origin"],r["target"]), (r["target"],r["origin"])) if a in anchors}
                focus["impact_candidates"] = sorted(adjacent - anchors)
                focus["related_views"] = sorted(views)
        elif action == "incertidumbres":
            focus["issues"] = sorted(issues)
            focus["pending_provisions"] = sorted({row["id"] for row in pending + unresolved})
        else:
            focus["topics"] = sorted(topics)

        extra = set().union(*(set(self.doc["sources_by_topic"].get(t, [])) for t in topics))
        mandatory_sources = set().union(*(set(self.doc["sources_by_topic"].get(t, [])) - OPTIONAL.get(t, set())
                                          for t in topics))
        required.update(mandatory_sources)
        inferences = [r for r in self.candidates if {r["origin"], r["target"]}.intersection(selected)]
        for row in inferences:
            extra.add(row["citation"])

        grouped = defaultdict(list)
        for item in entities:
            grouped[item["type"]].append(item)
        result = {
            "schema_version": 1,
            "request": {"query": action, "targets": sorted(set(targets)), "objective": objective or ""},
            "focus": focus,
            "coverage": {
                "targets": coverage,
                "normative_scope": [] if self.trial else PILOT_DECISIONS,
                "absence": "Un resultado vacío o parcial no descarta obligaciones, dependencias ni incertidumbres fuera del alcance validado.",
                "extraction": self.entry.record["catalog"]["commit"],
            },
            "repository": {"commit": self.batch["revision"],
                           "pilot": PILOT if self.entry.git == T0 else self.entry.git},
            "required_context": {
                "decisions": grouped["decision"], "rules": grouped["rule"], "contracts": grouped["contract"],
                "specifications": grouped["spec"], "obligations": obligations, "historical": history,
                "conditions": sorted({c for t in topics for c in CONDITIONS.get(t, ())}
                                     | set().union(*scoped_conditions.values())),
                "evidence": evidence, "dependencies": [links[r] for r in sorted(links)],
            },
            "related_context": {
                "concepts": grouped["concept"], "components": grouped["component"], "tests": grouped["test"],
                "bugs": grouped["bug"], "evidence": grouped["evidence"], "inferences": inferences,
            },
            "uncertainties": {"issues": [issues[k] for k in sorted(issues)], "disputed": unresolved,
                              "documented_pending": pending,
                              "pending_review": [i["id"] for i in inferences]},
            "references": [self.locate(cid) | {"priority": "required" if cid in required else "complementary"} for cid in sorted(required | extra)],
        }
        check_shape(result, "context")
        return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("consulta", choices=ACTIONS)
    parser.add_argument("objetivos", nargs="+", metavar="ENTIDAD_O_TEMA")
    parser.add_argument("--objetivo", help="Objetivo de la nueva Spec o del cambio")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--repo", type=Path, default=ROOT)
    parser.add_argument("--with-publication", action="store_true")
    parser.add_argument("--trial-commit")
    parser.add_argument("--trial-path")
    args = parser.parse_args()
    try:
        root = args.repo.resolve()
        sources = Sources(root)
        trial = read_trial(sources, args.trial_commit, args.trial_path)
        reader = Context.approved(sources, trial)
        result = reader.collect(args.consulta, args.objetivos, args.objetivo)
        if args.with_publication:
            result = dict(publication=reader.entry.describe(),
                          restored_from=reader.entry.record["restored_from"], context=result)
        if args.output:
            path = args.output.resolve()
            require(not path.is_relative_to(root) or path.is_relative_to(root / "out"),
                    "destino de paquete dentro de Git. Use out/ o un directorio externo")
            atomic_json(path, result)
        else:
            print(json.dumps(result, ensure_ascii=False, indent=2, sort_keys=True))
    except (ValueError, OSError, KeyError, TypeError, AttributeError) as error:
        parser.exit(1, f"consulta de conocimiento: {error}\n")


if __name__ == "__main__":
    main()
