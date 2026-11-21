"""One Git ref selects an immutable, complete knowledge publication."""

import json
import os
import subprocess
import sys
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path

KNOWLEDGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(KNOWLEDGE / "integration"))
from provenance import (T0, T0_CANDIDATES, T0_DOSSIER, T0_R6, digest, json_bytes, read_object)
from storage import Sources, require, unique_keys
from t1_authorization import OID, T0_ADVANCE, T0_MANIFEST, fields, read_trial, unique_citation

CURRENT = "refs/knowledge/current"
ZERO = "0" * 40
MANIFEST = "manifest.json"
RECORD = "publication.json"
APPROVAL = "approval.json"
CONTENT_FILES = {"knowledge", "candidates", "dependencies"}
ARTIFACT_FILES = {
    "knowledge": "knowledge.json",
    "candidates": "candidates.json",
    "dependencies": "annotations.json",
    "delta": "delta.json",
    "validation": "validation.json",
}


def artifact(path, data):
    return dict(path=path, sha256=digest(data))


def named(prefix, document):
    return prefix + digest(json_bytes(document))


def content_identity(manifest, catalog):
    parts = {key: manifest["artifacts"][key]["sha256"] for key in sorted(CONTENT_FILES)}
    return named("content-", dict(artifacts=parts, catalog=catalog))


def identity(record):
    return named("pub-", {key: value for key, value in record.items() if key != "id"})


@dataclass(frozen=True)
class Entry:
    git: str
    record: dict

    @property
    def id(self):
        return self.record["id"]

    def describe(self):
        return dict(id=self.id, content=self.record["content"], git=self.git)

    def base(self):
        return dict(commit=self.git, manifest=self.record["manifest"],
                    advance_commit=self.record["advance_commit"], source_cut=self.record["source_cut"])


@dataclass(frozen=True)
class Snapshot:
    entry: Entry
    manifest: dict
    files: dict

    def data(self, key):
        return json.loads(self.files[self.manifest["artifacts"][key]["path"]], object_pairs_hook=unique_keys)


class Store:
    def __init__(self, repo, trial=None):
        self.sources = Sources(repo)
        self.trial = read_trial(self.sources, trial["receipt_commit"], trial["receipt_path"]) if trial else None
        self.initial = self.trial["root"] if self.trial else T0
        self.channel = f'refs/knowledge/trials/{self.trial["id"]}/current' if self.trial else CURRENT

    def ref(self):
        sym = self.sources.git("symbolic-ref", "-q", self.channel)
        require(sym.returncode == 1, "la referencia de publicación debe ser directa")
        exists = self.sources.git("show-ref", "--exists", self.channel)
        if exists.returncode == 2:
            return None
        require(exists.returncode == 0, "referencia de publicación ilegible")
        resolved = self.sources.git("show-ref", "--verify", "--hash", self.channel)
        oid = resolved.stdout.decode().strip()
        require(resolved.returncode == 0 and OID.fullmatch(oid),
                "la referencia de publicación no resuelve a un objeto")
        return oid

    def current(self):
        oid = self.ref()
        require(oid != self.initial, "una referencia vigente debe apuntar a un registro de publicación")
        return self.entry(oid or self.initial)

    def blob(self, oid, descriptor):
        _, sha = read_object(self.sources, oid, descriptor["path"], descriptor["sha256"])
        require(sha == descriptor["sha256"], "huella de artefacto incorrecta")
        return self.sources.blob(oid, descriptor["path"]).encode("utf-8")

    @lru_cache(maxsize=4)
    def baseline(self):
        if self.trial:
            trial, root = self.trial, self.initial
            manifest = trial["manifest"]
            artifacts = manifest["artifacts"]
            files = {ARTIFACT_FILES[key]: self.blob(root, artifacts[key]) for key in CONTENT_FILES}
            files[MANIFEST] = self.sources.blob(root, MANIFEST).encode()
            catalog = artifacts["catalog"] | {"commit": root}
            record = dict(version=1, operation="retrospective", predecessor=None, restored_from=None,
                          request=None, approval=dict(commit=trial["receipt_commit"], path=trial["receipt_path"]),
                          advance_commit=manifest["advance_commit"], source_cut=manifest["source_cut"],
                          catalog=catalog, manifest=artifact(MANIFEST, files[MANIFEST]),
                          content=content_identity(manifest, catalog), trial=trial["id"])
            record["id"] = identity(record)
            return Snapshot(Entry(root, record), manifest, files)
        integration, manifest_sha = read_object(self.sources, T0, T0_MANIFEST)
        require(integration["referencia_r6"] == T0_R6, "referencia R6 inválida")
        inventory, _ = read_object(self.sources, T0_R6, "knowledge/reports/T0-R6/manifiesto.json")
        hashes = {row["ruta"]: row["sha256"] for row in inventory["artefactos"]}
        payload = {
            "knowledge": self.blob(T0_R6, dict(path=T0_DOSSIER, sha256=hashes[T0_DOSSIER])),
            "candidates": self.blob(T0_R6, dict(path=T0_CANDIDATES, sha256=hashes[T0_CANDIDATES])),
            "dependencies": json_bytes(dict(updates=[])),
        }
        original = integration["artefacto_r2"]
        catalog = dict(commit=original["publicacion_original"], path=original["ruta_historica"],
                       sha256=original["sha256"])
        manifest = dict(manifest_version=1, knowledge_schema_version=1, kind="baseline",
                        advance_commit=T0_ADVANCE, source_cut=T0,
                        artifacts={key: artifact(ARTIFACT_FILES[key], raw) for key, raw in payload.items()})
        record = dict(version=1, operation="baseline", predecessor=None, restored_from=None,
                      request=None, approval=None, advance_commit=T0_ADVANCE, source_cut=T0, catalog=catalog,
                      manifest=dict(path=T0_MANIFEST, sha256=manifest_sha),
                      content=content_identity(manifest, catalog))
        record["id"] = identity(record)
        files = {ARTIFACT_FILES[key]: raw for key, raw in payload.items()}
        # Used for a physical recovery of T0. The original T0 base descriptor
        # above continues to identify the approved integration manifest.
        files[MANIFEST] = json_bytes(manifest)
        return Snapshot(Entry(T0, record), manifest, files)

    @lru_cache(maxsize=64)
    def entry(self, oid):
        if oid == self.initial:
            return self.baseline().entry
        self.sources.commit(oid)
        record, _ = read_object(self.sources, oid, RECORD)
        expected_trial = self.trial["id"] if self.trial else None
        require(record.get("trial") == expected_trial and ("trial" in record) == bool(self.trial),
                "publicación de ensayo fuera de su canal")
        fields(record, "version id operation predecessor restored_from request approval advance_commit "
               "source_cut catalog manifest content" + (" trial" if self.trial else ""), "registro de publicación")
        require(record["version"] == 1 and record["operation"] in ("publish", "recover")
                and record["id"] == identity(record), "identidad de publicación inválida")
        parent = fields(record["predecessor"], "id content git", "publicación predecesora")
        parents = self.sources.git("show", "-s", "--format=%P", oid)
        require(parents.returncode == 0 and parents.stdout.decode().split()[:1] == [parent["git"]],
                "la cadena Git difiere de la predecesora registrada")
        require(record["manifest"]["path"] == MANIFEST and record["approval"]["path"] == APPROVAL,
                "rutas de publicación inválidas")
        approval, _ = read_object(self.sources, oid, APPROVAL, record["approval"]["sha256"])
        fields(approval, "receipt source", "prueba de aprobación")
        source = fields(approval["source"], "commit path sha256", "origen de aprobación")
        original, _ = read_object(self.sources, source["commit"], source["path"], source["sha256"])
        require(original == approval["receipt"] and self.sources.ancestor(source["commit"], oid),
                "la fuente de aprobación no coincide o no se conserva")
        if record["operation"] == "recover":
            target = fields(record["restored_from"], "id content git", "origen restaurado")
            require(record["content"] == target["content"] and target["git"] != oid,
                    "la recuperación no conserva la identidad de contenido")
            destination = target["id"]
        else:
            require(record["restored_from"] is None, "origen de recuperación improcedente")
            destination = record["manifest"]["sha256"]
        receipt = approval["receipt"]
        require((receipt["operation"], receipt["base_publication_id"], receipt["target"])
                == (record["operation"], parent["id"], destination)
                and record["request"] == named("request-", [record["operation"], parent["id"], destination]),
                "aprobación o solicitud de publicación inconsistente")
        cite = unique_citation(self.sources, receipt["authority"], source["commit"])
        require(parent["id"] in cite["quote"] and destination in cite["quote"],
                "el acto archivado no acredita la base y el destino")
        return Entry(oid, record)

    def snapshot(self, entry):
        if entry.git == self.initial:
            return self.baseline()
        record = entry.record
        manifest, _ = read_object(self.sources, entry.git, MANIFEST, record["manifest"]["sha256"])
        require(manifest["manifest_version"] == 1 and manifest["knowledge_schema_version"] == 1,
                "versión de manifiesto incompatible")
        if manifest["kind"] == "spec_close":
            advance = manifest["range"]["to_commit"]
            expected = set(ARTIFACT_FILES)
            if record["operation"] == "publish":
                require(manifest["base"]["commit"] == record["predecessor"]["git"],
                        "el manifiesto pertenece a otra predecesora")
        elif manifest["kind"] in ("baseline", "retrospective"):
            require(record["operation"] == "recover" and manifest == self.baseline().manifest,
                    "manifiesto de restauración inicial no reconocido")
            advance = manifest["advance_commit"]
            expected = CONTENT_FILES
        else:
            raise ValueError("tipo de manifiesto de publicación desconocido")
        require((advance, manifest["source_cut"]) == (record["advance_commit"], record["source_cut"]),
                "cortes inconsistentes en la publicación")
        descriptors = manifest["artifacts"]
        extra = {"catalog"} if manifest["kind"] == "retrospective" else set()
        require(descriptors.keys() == expected | extra, "publicación incompleta")
        files = {}
        for key in expected:
            desc = descriptors[key]
            require(desc["path"] == ARTIFACT_FILES[key], "ruta de artefacto incorrecta")
            files[desc["path"]] = self.blob(entry.git, desc)
        require(content_identity(manifest, record["catalog"]) == record["content"],
                "identidad de contenido inválida")
        files[MANIFEST] = self.sources.blob(entry.git, MANIFEST).encode("utf-8")
        return Snapshot(entry, manifest, files)

    def catalog(self, entry):
        descriptor = entry.record["catalog"]
        return read_object(self.sources, descriptor["commit"], descriptor["path"], descriptor["sha256"])[0]

    def parent(self, entry):
        parent = entry.record["predecessor"]
        if parent is None:
            return None
        preceding = self.entry(parent["git"])
        require(preceding.describe() == parent, "identidad de la predecesora no coincide")
        return preceding

    def history(self, head):
        row = head
        while row:
            yield row
            row = self.parent(row)

    def active(self, head, accepted):
        row = head
        while row:
            if row.id == accepted.id:
                return True
            target = row.record["restored_from"]
            if target:
                restored = self.entry(target["git"])
                require(restored.describe() == target and
                        restored.git != row.git and self.sources.ancestor(restored.git, row.git),
                        "origen de recuperación inválido")
                row = restored
            else:
                row = self.parent(row)
        return False

    def git_write(self, *args, data=b""):
        env = dict(os.environ, GIT_AUTHOR_NAME="os2sel4 knowledge", GIT_COMMITTER_NAME="os2sel4 knowledge",
                   GIT_AUTHOR_EMAIL="knowledge@os2sel4.invalid", GIT_COMMITTER_EMAIL="knowledge@os2sel4.invalid",
                   GIT_AUTHOR_DATE="2000-01-01T00:00:00Z", GIT_COMMITTER_DATE="2000-01-01T00:00:00Z")
        return subprocess.run(
            ["git", "--no-replace-objects", "-C", str(self.sources.repository),
             "-c", "commit.gpgsign=false", "-c", "i18n.commitEncoding=UTF-8",
             "-c", "core.fsync=loose-object,reference",
             "-c", "core.fsyncMethod=fsync", "-c", "core.filesRefLockTimeout=5000", *args],
            input=data, env=env, capture_output=True,
        )

    def write(self, *args, data=b""):
        result = self.git_write(*args, data=data)
        require(result.returncode == 0, result.stderr.decode(errors="replace").strip())
        return result.stdout.decode().strip()

    def materialize(self, files, record, parent, authority):
        blobs = []
        for path, data in sorted((files | {RECORD: json_bytes(record)}).items()):
            oid = self.write("hash-object", "-w", "--stdin", data=data)
            blobs.append(f"100644 blob {oid}\t{path}\n")
        tree = self.write("mktree", data="".join(blobs).encode())
        parents = [part for oid in dict.fromkeys([parent.git, authority]) for part in ("-p", oid)]
        oid = self.write("commit-tree", tree, *parents, data=f'T1 {record["id"]}\n'.encode())
        return self.entry(oid)

    def activate(self, entry, predecessor):
        if self.trial:
            require(self.channel == f'refs/knowledge/trials/{self.trial["id"]}/current' and
                    self.sources.git("show-ref", "--exists", CURRENT).returncode == 2,
                    "la publicación retrospectiva debe quedar fuera del canal oficial")
        expected = ZERO if predecessor.git == self.initial else predecessor.git
        return self.git_write("update-ref", "--no-deref", self.channel, entry.git, expected)
