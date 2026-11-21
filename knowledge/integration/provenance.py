"""R2 admission of immutable R1 inputs, dossier artifacts and primary sources."""

import hashlib
import json
from pathlib import Path
import sys

KNOWLEDGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(KNOWLEDGE / "extraction"))
from incremental import extract_delta
from storage import Sources, require, unique_keys
from t1_authorization import T0, commit, fields, regular_blob, text, unique_citation
from validate import validate

T0_R6 = "79309275f58456fbcb654d633baed1a5827f6b00"
T0_DOSSIER = "knowledge/records/T0-R4C/ldt.json"
T0_CANDIDATES = "knowledge/records/T0-R3-B/candidates.json"


def json_bytes(value):
    return (json.dumps(value, ensure_ascii=False, sort_keys=True, indent=2) + "\n").encode("utf-8")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_object(sources, revision, path, sha256=None):
    raw = regular_blob(sources, revision, path).encode("utf-8")
    require(sha256 is None or digest(raw) == sha256, f"huella incorrecta: {path}")
    value = json.loads(raw, object_pairs_hook=unique_keys)
    require(isinstance(value, dict), f"se requiere objeto JSON: {path}")
    return value, digest(raw)


def load_inputs(repository, delta, plan_commit, plan_path, trial=None):
    sources = Sources(repository)
    require(isinstance(delta, dict), "delta debe ser un objeto")
    authorization = fields(delta.get("authorization"), "commit path sha256", "autorización R1")
    regenerated = extract_delta(repository, authorization["commit"], authorization["path"], trial)
    require(json_bytes(delta) == json_bytes(regenerated), "el delta difiere del extractor R1 acreditado")
    commit(sources, plan_commit)
    require(sources.ancestor(authorization["commit"], plan_commit),
            "el expediente semántico debe descender de la autorización R1")
    plan, sha = read_object(sources, plan_commit, plan_path)
    fields(plan, "version delta_sha256 units", "expediente semántico")
    require(type(plan["version"]) is int and plan["version"] == 1, "versión de expediente incompatible")
    require(plan["delta_sha256"] == digest(json_bytes(regenerated)), "el expediente acredita otro delta")
    return sources, regenerated, plan, dict(commit=plan_commit, path=plan_path, sha256=sha)


def load_base(sources, base, trial=None):
    manifest, _ = read_object(sources, base["commit"], base["manifest"]["path"], base["manifest"]["sha256"])
    if manifest.get("kind") == "retrospective":
        require(trial and manifest == trial["manifest"], "dossier retrospectivo sin acreditación")
    if base["commit"] == T0:
        require(manifest["referencia_r6"] == T0_R6, "referencia de R6 incompatible")
        refs, _ = read_object(sources, T0_R6, "knowledge/reports/T0-R6/manifiesto.json")
        artifacts = {item["ruta"]: item["sha256"] for item in refs["artefactos"]}
        dossier, _ = read_object(sources, T0_R6, T0_DOSSIER, artifacts[T0_DOSSIER])
        candidates, _ = read_object(sources, T0_R6, T0_CANDIDATES, artifacts[T0_CANDIDATES])
    else:
        artifacts = manifest.get("artifacts", {})
        require(isinstance(artifacts, dict), "artefactos de base inválidos")
        result = []
        for name in ("knowledge", "candidates"):
            artifact = fields(artifacts.get(name), "path sha256", f"artefacto base {name}")
            text(artifact["sha256"], "huella de artefacto")
            result.append(read_object(sources, base["commit"], artifact["path"], artifact["sha256"])[0])
        dossier, candidates = result
    require("batch" in dossier and "indexes" in dossier, "dossier base incompleto")
    validated = validate(dossier["batch"], sources.repository, candidates, sources=sources)
    require(validated["indexes"] == dossier["indexes"], "los índices de la base difieren del lote")
    require(sources.ancestor(dossier["batch"]["revision"], base["source_cut"]),
            "el corte del lote base queda fuera de la publicación acreditada")
    return dossier, candidates


def citation_source(row):
    return {key: row[key] for key in ("commit", "path", "quote")}


def same_location(left, right):
    return (left["commit"], left["path"]) == (right["commit"], right["path"])


class UnitSources:
    def __init__(self, sources, delta, unit, files):
        self.sources = sources
        self.cutoff = delta["source_cut"]
        self.audit_report = delta["audit"].get("report")
        self.files = files
        self.out_of_scope = {(row["after"]["commit"], row["after"]["path"])
                             for row in delta["files"] if row["after"]
                             and row["scope"]["category"] not in {"spec", "related_documentation"}}
        self.dependencies = []
        self.historical = {}
        self.blocked = []
        historical = {(row["kind"], row["target"]): row for row in delta["dependencies"]}
        missing = {row["source"] for row in delta["missing_sources"] if row["critical"]}
        self.required = unique_list(unit["requires"], "fuentes críticas", allow_empty=True)
        require(self.required <= missing, "fuente crítica ajena al delta")
        for source in sorted(self.required):
            self.blocked.append(dict(source=source, reason="fuente crítica declarada ausente"))
        file_paths = {side["path"] for row in files for side in (row["before"], row["after"]) if side}
        seen = set()
        for entry in unit["dependencies"]:
            fields(entry, "kind target scopes status source reason", "dependencia")
            key = (text(entry["kind"], "tipo"), text(entry["target"], "destino"))
            require(key not in seen and key in historical, "dependencia ajena al delta o repetida")
            seen.add(key)
            row = historical[key]
            require(any(occurrence["path"] in file_paths for occurrence in row["occurrences"]),
                    f"{key[1]}: dependencia ajena a los archivos de la unidad")
            scopes = unique_list(entry["scopes"], "ámbitos de dependencia")
            text(entry["reason"], "justificación")
            status = entry["status"]
            require(status in ("located", "reviewed", "unresolved"), "estado de dependencia inválido")
            if status == "unresolved":
                require(entry["source"] is None, "una dependencia sin resolver carece de fuente acreditada")
                self.blocked.append(dict(source=entry["target"], reason=entry["reason"]))
            else:
                origin = row["at_base"]
                require(origin and origin.get("path"), f"{key[1]}: falta fuente primaria histórica localizada")
                source = unique_citation(sources, entry["source"], origin["commit"])
                require(source["path"] == origin["path"]
                        and ("text" not in origin or source["quote"] in origin["text"]),
                        f"{key[1]}: cita ajena a su fuente primaria")
                self.historical[key] = (source, status, scopes)
            self.dependencies.append(entry)

    def admits(self, citation):
        source = citation_source(citation)
        unique_citation(self.sources, source, self.cutoff)
        if (source["commit"], source["path"]) in self.out_of_scope:
            return False
        if self.changed(citation):
            return True
        if any(same_location(source, primary) and source["quote"] in primary["quote"]
               for primary, _, _ in self.historical.values()):
            return True
        if self.audit_report and citation["authority"] not in {"normative", "approved_spec"}:
            if same_location(source, self.audit_report):
                return True
        return any(
            target and "path" in target and same_location(source, target)
            for row in self.files for ref in row["documentary"]["references"]
            if row["scope"]["category"] in {"spec", "related_documentation"}
            for target in [ref["resolution"]["at_source"]]
        )

    def changed(self, citation, only_spec=False):
        return any(same_location(citation, line) and line["text"].strip()
                   and self.overlaps_changed_line(citation, line)
                   for row in self.files if not only_spec or row["scope"]["category"] == "spec"
                   for line in row["facts"]["lines_after"])

    def reviewed_primary(self, citation, identifier):
        return any(target == identifier and status == "reviewed" and same_location(citation, primary)
                   and citation["quote"] in primary["quote"]
                   for (_, target), (primary, status, _) in self.historical.items())

    def overlaps_changed_line(self, source, line):
        body = self.sources.blob(source["commit"], source["path"])
        start = body.index(source["quote"])
        first = body.count("\n", 0, start) + 1
        last = body.count("\n", 0, start + len(source["quote"]) - 1) + 1
        return first <= line["line"] <= last

    def provision_origin(self, row, citation):
        source = citation_source(citation)
        for (_, target), (primary, status, scopes) in self.historical.items():
            if (target in {row["owner"], row["decision"]} and same_location(source, primary)
                    and source["quote"] in primary["quote"]):
                require(set(row["scopes"]) <= scopes, f'{row["id"]}: excede el ámbito histórico revisado')
                require(row["status"] not in {"approved", "provisional"} or status == "reviewed",
                        f'{row["id"]}: cobertura normativa histórica sin revisión')
                return {"origin": "historical", "dependency": target,
                        "level": "reviewed_provision" if status == "reviewed" else "source_located"}
        logical = row["id"].split("@")[0]
        for file in self.files:
            if file["scope"]["category"] != "spec":
                continue
            for item in file["facts"]["potentially_affected"]:
                after = item["after"]
                if (item["id"] == logical and item["change"] in {"modified", "added"}
                        and after and same_location(source, after["source"])
                        and source["quote"] in after["source"]["text"]):
                    return {"origin": "delta", "change": file["id"], "level": "reviewed_provision"}
            if row["decision"] == "D-278" or logical in file["facts"]["identical_dispositions"]:
                continue
            # New provision keys in a Spec or decision may lack a reader. Require
            # both the declared owner in R1 and an exact changed line for the text.
            owner = any(item["after"] and item["id"] == row["owner"]
                        and item["kind"] in {"decision", "spec", "rule", "contract"}
                        for item in file["facts"]["potentially_affected"])
            if owner and any(same_location(source, line) and source["quote"] in line["text"]
                             for line in file["facts"]["lines_after"]):
                return {"origin": "delta", "change": file["id"], "level": "reviewed_provision"}
        require(False, f'{row["id"]}: disposición sin cambio propio o dependencia primaria acreditada')


def unique_list(value, label, allow_empty=False):
    require(isinstance(value, list) and (allow_empty or value), f"{label}: se requiere lista")
    items = {text(item, label) for item in value}
    require(len(items) == len(value), f"{label}: entradas duplicadas")
    return items
