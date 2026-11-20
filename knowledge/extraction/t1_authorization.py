"""Verify the pinned inputs for a T1-R1 extraction."""

import hashlib
import json
import re
from pathlib import PurePosixPath

from extract import command
from storage import require, unique_keys

OID = re.compile(r"[0-9a-f]{40}")
SHA256 = re.compile(r"[0-9a-f]{64}")
T0 = "da0c55ca53b6c129c5b247dbc63033ba88c164aa"
T0_ADVANCE = "f7276d649c5a58cb0b6927d87bd9e4b9078bc05a"
T0_MANIFEST = "knowledge/reports/T0-integracion/manifiesto.json"
CATEGORIES = {"spec", "related_documentation", "already_published",
              "other_spec", "independent", "ambiguous"}


def fields(value, expected, label):
    require(isinstance(value, dict) and value.keys() == set(expected.split()),
            f"{label}: campos esperados: {expected}")
    return value


def text(value, label):
    require(isinstance(value, str) and value.strip(), f"{label}: texto obligatorio")
    return value


def commit(sources, value):
    require(isinstance(value, str) and OID.fullmatch(value), f"se requiere OID Git completo: {value!r}")
    sources.commit(value)
    return value


def path(value):
    text(value, "ruta")
    parsed = PurePosixPath(value)
    require(parsed.parts and not parsed.is_absolute()
            and ".." not in parsed.parts and "\0" not in value and str(parsed) == value,
            f"ruta Git inválida: {value!r}")
    return value


def regular_blob(sources, revision, name):
    raw = command(sources, "ls-tree", "-z", revision, "--", ":(literal)" + path(name))
    require(raw.startswith((b"100644 blob ", b"100755 blob ")),
            f"archivo regular ausente: {revision}:{name}")
    return sources.blob(revision, name)


def unique_citation(sources, source, cutoff):
    fields(source, "commit path quote", "cita")
    commit(sources, source["commit"])
    text(source["quote"], "cita")
    regular_blob(sources, source["commit"], source["path"])
    sources.validate({"t1": source}, cutoff)
    return source


def read_authorization(sources, revision, name):
    """The caller selects the architect's trusted receipt by its exact Git object."""
    commit(sources, revision)
    raw = regular_blob(sources, revision, name)
    receipt = json.loads(raw, object_pairs_hook=unique_keys)
    fields(receipt, "version base source_cut spec audit missing_sources scope", "autorización")
    require(type(receipt["version"]) is int and receipt["version"] == 1,
            "versión de autorización incompatible")
    cutoff = commit(sources, receipt["source_cut"])
    require(sources.ancestor(cutoff, revision), "el corte de fuentes no es ancestro de la autorización")

    base = fields(receipt["base"], "commit manifest advance_commit source_cut", "base")
    for key in ("commit", "advance_commit", "source_cut"):
        commit(sources, base[key])
    manifest = fields(base["manifest"], "path sha256", "manifiesto base")
    require(isinstance(manifest["sha256"], str) and SHA256.fullmatch(manifest["sha256"]),
            "huella de manifiesto inválida")
    manifest_bytes = regular_blob(sources, base["commit"], manifest["path"]).encode()
    require(hashlib.sha256(manifest_bytes).hexdigest() == manifest["sha256"],
            "huella del manifiesto base no coincide")
    published = json.loads(manifest_bytes, object_pairs_hook=unique_keys)
    require(isinstance(published, dict), "manifiesto base debe ser un objeto")
    if base["commit"] == T0:
        require((base["advance_commit"], base["source_cut"], manifest["path"])
                == (T0_ADVANCE, T0, T0_MANIFEST), "identidad de la base T0 incorrecta")
    else:
        check_publication_cuts(published, base)
    require(sources.ancestor(base["advance_commit"], base["source_cut"])
            and sources.ancestor(base["source_cut"], cutoff), "cortes de la base incompatibles")

    spec = fields(receipt["spec"], "id scope approved_version approval closure conditions", "Spec")
    text(spec["id"], "ID de Spec")
    text(spec["scope"], "ámbito de Spec")
    unique_citation(sources, spec["approved_version"], cutoff)
    approval = fields(spec["approval"], "kind spec scope source", "aprobación")
    closure = fields(spec["closure"], "kind spec scope commit source", "cierre")
    for act in (approval, closure):
        require((act["spec"], act["scope"]) == (spec["id"], spec["scope"]),
                "ámbito o Spec del acto no coincide")
        unique_citation(sources, act["source"], cutoff)
    require(closure["kind"] == "definitive", "se exige cierre definitivo")
    close = commit(sources, closure["commit"])
    require(close != base["advance_commit"] and sources.ancestor(base["advance_commit"], close),
            "el cierre debe avanzar el corte base en la misma historia")
    require(sources.ancestor(close, closure["source"]["commit"])
            and sources.ancestor(approval["source"]["commit"], close)
            and sources.ancestor(spec["approved_version"]["commit"], close),
            "aprobación, versión y acta no forman un cierre recuperable")
    if closure["source"]["commit"] != close:
        require(act_names_closure(sources, closure["source"], close),
                "el acta posterior debe identificar unívocamente el commit de cierre")
    validate_conditions(sources, spec, close)

    audit = receipt["audit"]
    require(isinstance(audit, dict), "auditoría debe ser un objeto")
    if audit.get("state") == "pending":
        fields(audit, "state scope reason", "auditoría pendiente")
        text(audit["reason"], "motivo de auditoría pendiente")
    else:
        fields(audit, "state scope report reviewed_commit", "auditoría registrada")
        require(audit["state"] == "recorded", "estado de auditoría inválido")
        unique_citation(sources, audit["report"], cutoff)
        reviewed = commit(sources, audit["reviewed_commit"])
        require(sources.ancestor(reviewed, audit["report"]["commit"]),
                "revisión auditada ajena al informe")
    text(audit["scope"], "ámbito de auditoría")

    require(isinstance(receipt["missing_sources"], list), "fuentes faltantes deben declararse")
    missing = set()
    for row in receipt["missing_sources"]:
        fields(row, "source scope reason critical", "fuente faltante")
        key = tuple(text(row[k], k) for k in ("source", "scope", "reason"))
        require(key not in missing and type(row["critical"]) is bool, "fuente faltante inválida o duplicada")
        missing.add(key)

    require(isinstance(receipt["scope"], list), "la clasificación de ámbito debe ser una lista")
    scopes = {}
    for row in receipt["scope"]:
        fields(row, "old_path new_path category reason", "clasificación")
        key = tuple(path(row[k]) if row[k] is not None else None for k in ("old_path", "new_path"))
        require(key != (None, None) and key not in scopes, "clasificación duplicada o vacía")
        require(isinstance(row["category"], str) and row["category"] in CATEGORIES,
                "clase de ámbito inválida")
        text(row["reason"], "justificación de ámbito")
        scopes[key] = row
    return receipt, scopes


def act_names_closure(sources, act, close):
    for token in re.findall(r"\b[0-9a-f]{7,40}\b", act["quote"]):
        if not close.startswith(token):
            continue
        if token == close:
            return True
        if commits_at(sources, token, act["commit"]) == [close]:
            return True
    return False


def commits_at(sources, prefix, cutoff):
    matches = command(sources, "rev-parse", "--disambiguate=" + prefix).decode().splitlines()
    return [oid for oid in matches
            if sources.git("cat-file", "-t", oid).stdout == b"commit\n" and sources.ancestor(oid, cutoff)]


def validate_conditions(sources, spec, close):
    conditions = spec["conditions"]
    kind = spec["approval"]["kind"]
    require(isinstance(conditions, list)
            and ((kind == "conditional" and conditions) or (kind == "unconditional" and not conditions)),
            "la aprobación exige inventario y acreditación de sus condiciones")
    seen = set()
    for row in conditions:
        fields(row, "condition disposition evidence", "condición")
        condition = unique_citation(sources, row["condition"], spec["approval"]["source"]["commit"])
        key = (condition["commit"], condition["path"], condition["quote"])
        require(key not in seen and row["disposition"] in ("fulfilled", "authorized_exception"),
                "condición duplicada o sin resolución acreditada")
        seen.add(key)
        evidence = unique_citation(sources, row["evidence"], close)
        require(sources.ancestor(condition["commit"], evidence["commit"]),
                "evidencia anterior o ajena a su condición")


def check_publication_cuts(published, base):
    kind = published.get("kind")
    require(published.get("manifest_version") == 1 and published.get("knowledge_schema_version") == 1,
            "formato de publicación base no reconocido")
    if kind == "baseline":
        advance = published.get("advance_commit")
        require((advance, published.get("source_cut")) == (T0_ADVANCE, T0),
                "cortes restaurados de T0 incorrectos")
    else:
        require(kind in ("spec_close", "audit_followup"), "formato de publicación base no reconocido")
        parent = published.get("range" if kind == "spec_close" else "base")
        require(isinstance(parent, dict), "publicación base sin corte de avance")
        advance = parent.get("to_commit" if kind == "spec_close" else "advance_commit")
    require((advance, published.get("source_cut")) == (base["advance_commit"], base["source_cut"]),
            "cortes de la base difieren del manifiesto publicado")
