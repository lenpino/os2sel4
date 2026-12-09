"""Strict inputs, pinned Git sources and atomic output for T0 schema v1."""

import json
import os
import subprocess
import sys
import tempfile
from functools import lru_cache
from pathlib import Path, PurePosixPath

KNOWLEDGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(KNOWLEDGE.parent / "scripts"))
from revisar import validar  # Only the existing, pure schema checker is used.


class Invalid(ValueError):
    """The batch cannot be accepted."""


def require(condition, message):
    if not condition:
        raise Invalid(message)


def unique_keys(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"clave JSON duplicada: {key}")
        result[key] = value
    return result


def read_json(path):
    return json.loads(Path(path).read_text(encoding="utf-8"), object_pairs_hook=unique_keys)


@lru_cache
def schema(name):
    # Resolve the local, acyclic definitions before using the N3 checker.
    root = read_json(KNOWLEDGE / "schema" / "v1" / f"{name}.schema.json")

    def expand(value):
        if isinstance(value, list):
            return [expand(item) for item in value]
        if not isinstance(value, dict):
            return value
        if "$ref" in value:
            return expand(root["$defs"][value["$ref"].removeprefix("#/$defs/")])
        return {k: expand(v) for k, v in value.items() if k != "$defs"}

    return expand(root)


def check_shape(document, name):
    errors = validar(document, schema(name))
    if errors:
        raise Invalid("\n".join(errors))


def by_id(records, kind):
    result = {}
    for row in records:
        key = row["id"]
        require(key not in result, f"{kind}: id duplicado {key}")
        require(not any(c.isspace() for c in key), f"{kind}: id con espacio {key!r}")
        result[key] = row
    return result


class Sources:
    def __init__(self, repository):
        self.repository = repository

    def git(self, *arguments):
        return subprocess.run(
            ["git", "--no-replace-objects", "-C", str(self.repository), *arguments],
            capture_output=True, check=False,
        )

    def ref_exists(self, ref):
        """The exit codes of «git show-ref --exists REF» (0 exists, 2 does not
        exist, another one an error) with «git show-ref --verify -q REF», which
        git 2.34 has and --exists does not (docs/incidencias.md, I-3). --verify
        -q exits with 1 when the ref does not exist and with 128 on an error,
        so «does not exist» stays apart from «error»."""
        code = self.git("show-ref", "--verify", "-q", ref).returncode
        return {0: 0, 1: 2}.get(code, code if code not in (0, 1, 2) else 128)

    @lru_cache(maxsize=512)
    def commit(self, revision):
        result = self.git("cat-file", "-t", revision)
        require(result.returncode == 0 and result.stdout == b"commit\n",
                f"commit inexistente: {revision}")

    @lru_cache(maxsize=2048)
    def ancestor(self, older, newer):
        result = self.git("merge-base", "--is-ancestor", older, newer)
        require(result.returncode in (0, 1), f"ascendencia ilegible: {older}, {newer}")
        return result.returncode == 0

    @lru_cache(maxsize=128)
    def blob(self, revision, path):
        parts = PurePosixPath(path).parts
        require(parts and not path.startswith("/") and ".." not in parts
                and str(PurePosixPath(path)) == path, f"ruta Git inválida: {path}")
        obj = f"{revision}:{path}"
        kind = self.git("cat-file", "-t", obj)
        require(kind.returncode == 0 and kind.stdout == b"blob\n", f"blob inexistente: {obj}")
        result = self.git("cat-file", "blob", obj)
        require(result.returncode == 0, f"blob ilegible: {obj}")
        return result.stdout.decode("utf-8")

    def validate(self, citations, cutoff):
        self.commit(cutoff)
        for cid, citation in citations.items():
            revision = citation["commit"]
            self.commit(revision)
            require(self.ancestor(revision, cutoff), f"{cid}: fuente posterior o ajena al corte")
            body = self.blob(revision, citation["path"])
            quote = citation["quote"]
            first = body.find(quote)
            require(first >= 0 and body.find(quote, first + 1) < 0,
                    f"{cid}: cita ausente o ambigua en {revision}:{citation['path']}")


def atomic_json(path, document):
    data = (json.dumps(document, ensure_ascii=False, sort_keys=True, indent=2) + "\n").encode()
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
        temp = Path(stream.name)
        try:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        except BaseException:
            temp.unlink(missing_ok=True)
            raise
    try:
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)
