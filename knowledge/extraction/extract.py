#!/usr/bin/env python3
"""T0-R2. Extract literal records from a fixed Git revision."""

import argparse
import hashlib
import posixpath
import re
import sys
try:
    import tomllib
except ModuleNotFoundError:   # Python 3.10 (docs/incidencias.md, I-3): the same API in tomli
    import tomli as tomllib
from collections import Counter
from pathlib import Path
from urllib.parse import unquote

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "validation"))
from storage import Sources, atomic_json, require
from validate import validate

BASE = "28c3608688ddc9df467828ae3b99958f97ef2553"
REGISTER = "docs/decisiones.md"
DECISION = re.compile(r"^\| (D-[0-9]+)(?: \(([^)]+)\))? \| (.+) \| ([^|]+) \|\s*$")
IDENTIFIER = re.compile(r"(?<![\w-])(?:D-\d+|BUG-\d+|A[1-8](?:\.[12])?)(?![\w.-])")
SPEC = re.compile(r"^(?:S[0-9]+[ab]?|S[KMPQT]|H[0-9]+b?)$")
ROUND = re.compile(r"^\s*(?:\d+\.\s+)?\*\*(?:(E\d+)-)?(R\d+[a-z]?)[.:]")
REQUIREMENTS = re.compile(r"^Requisitos(?: de (H5[ab])| \(etapa 1\))?$")
CHANGE = re.compile(
    r"(?:^|\(|(?<= y ))(precisa|modifica|sustituye|deja sin efecto) "
    r"(D-\d+(?:(?:, | y )D-\d+)*)(?=[.,;: )]|$)", re.IGNORECASE
)
D278_KEYS = {
    1: "limites-descriptores", 2: "selector-ldt", 3: "reserva-tib",
    4: "paginacion-ldt", 5: "reserva-critica", 6: "medicion-cerrojo",
}
LINK = re.compile(r"\]\(([^()\s]+)\)")
PATH = re.compile(r"`((?:docs|idl|api|test|scripts|tools|out|lib|servers|guest|monitor|roottask|include|configs)/[\w./-]+)`")
COMMIT = re.compile(r"`([0-9a-f]{7,40})`")


def command(sources, *args):
    result = sources.git(*args)
    require(result.returncode == 0, result.stderr.decode(errors="replace").strip())
    return result.stdout


def locator(revision, path, number, line, literal=None, offset=0):
    return {"commit": revision, "path": path, "line": number, "column": offset + 1,
            "text": line if literal is None else literal}


def decision_declarations(source, match):
    for change in CHANGE.finditer(match[3]):
        offset = match.start(3) + change.start(0) + (1 if change[0].startswith("(") else 0)
        claim = source | {"column": offset + 1, "text": f"{change[1]} {change[2]}"}
        for target in IDENTIFIER.findall(change[2]):
            yield dict(origin=match[1], target=target, verb=change[1].lower(),
                       kind="decision_declaration", source=claim)


def d278_clauses(body):
    points = list(re.finditer(r"(?:^|(?<=\. ))\(([1-6])\) ", body))
    if [int(p[1]) for p in points] != list(D278_KEYS):
        return
    for index, point in enumerate(points):
        end = points[index + 1].start() if index + 1 < len(points) else len(body)
        yield D278_KEYS[int(point[1])], point.start(), body[point.start():end].rstrip()


def disposition(path):
    if path.startswith("knowledge/"):
        return "excluded", "t0_output"
    if path.startswith("out/"):
        return "excluded", "generated"
    if Path(path).suffix.lower() in {".md", ".toml", ".json", ".lock"}:
        return "processed", "textual_and_supported_structural_rules"
    if path.startswith(("docs/investigacion/", "test/fixtures/")):
        return "pending", "raw_evidence_without_r2_parser"
    return "excluded", "outside_document_and_manifest_parsers"


class Extraction:
    def __init__(self, sources, revision, *, index_history=True):
        self.sources = sources
        self.revision = revision
        self.inventory = {}
        self.lines = {}
        self.entities = {}
        self.citations = {}
        self.provisions = []
        self.relations = []
        self.decision_rows = []
        self.declarations = []
        self.references = []
        self.exceptions = []
        self.history = []
        self.commits = command(sources, "rev-list", revision).decode().splitlines() if index_history else []
        self.path_history = {}
        self.contracts = []
        self.bug_claims = []

    def problem(self, kind, source, detail):
        self.exceptions.append(dict(kind=kind, source=source, detail=detail))

    def entity(self, eid, kind, source, title=None, **data):
        require(eid not in self.entities, f"entidad duplicada: {eid}")
        cite = self.cite(source)
        self.entities[eid] = dict(schema_version=1, id=eid, type=kind,
                                  title=title or eid, status="unknown", citation=cite) | data
        return cite

    def cite(self, source):
        text = source["text"]
        body = self.sources.blob(source["commit"], source["path"])
        # Fields such as name = "wait" can recur in a TOML source.
        # Widen the exact quote around the offset already identified by the parser.
        if body.find(text) != body.rfind(text):
            lines = body.splitlines(keepends=True)
            start = source["line"] - 1
            end = start + 1
            while body.find(text) != body.rfind(text):
                text = "".join(lines[start:end]).rstrip("\r\n")
                start = max(start - 1, 0)
                end = min(end + 1, len(lines))
        data = dict(commit=source["commit"], path=source["path"], quote=text, authority="historical")
        digest = hashlib.sha256(repr(tuple(data.values())).encode()).hexdigest()
        cid = "cite-" + digest
        self.citations[cid] = dict(id=cid, **data)
        return cid

    def read(self, revision, path):
        key = revision, path
        if key not in self.lines:
            self.lines[key] = self.sources.blob(revision, path).splitlines()
        return self.lines[key]

    def inventory_at_cut(self):
        for item in command(self.sources, "ls-tree", "-r", "-z", self.revision).split(b"\0"):
            if not item:
                continue
            meta, path = item.decode().split("\t", 1)
            mode, kind, oid = meta.split()
            state, rule = disposition(path) if mode in {"100644", "100755"} else ("excluded", kind + "_entry")
            self.inventory[path] = dict(path=path, object=oid, state=state, rule=rule)

    def decisions(self):
        revisions = command(self.sources, "log", "--first-parent", "--reverse", "--format=%H",
                            self.revision, "--", REGISTER).decode().splitlines()
        previous = {}
        for commit in revisions:
            lines = self.read(commit, REGISTER)
            current = {}
            for n, line in enumerate(lines, 1):
                if not re.match(r"^\| D-\d", line):
                    continue
                source = locator(commit, REGISTER, n, line)
                match = DECISION.fullmatch(line)
                if not match:
                    self.problem("unsupported_decision_row", source, line)
                    continue
                eid, label, _, status = match.groups()
                key = eid, label or ""
                if key in current:
                    self.problem("ambiguous_decision_row", source, eid)
                    continue
                if key in previous and previous[key]["source"]["text"] == line:
                    current[key] = previous[key]
                    continue
                record = dict(decision=eid, label=key[1], status_text=status.strip(), source=source)
                current[key] = record
                self.decision_rows.append(record)
                self.declarations.extend(decision_declarations(source, match))
                if eid == "D-278" and label is None:
                    self.split_d278(record, match)
            removed = [{"decision": key[0], "label": key[1], "previous_source": previous[key]["source"]}
                       for key in sorted(previous.keys() - current.keys())]
            self.history.append(dict(commit=commit, active_rows=len(current), removed=removed))
            previous = current
        for (eid, label), record in previous.items():
            if not label:
                self.entity(eid, "decision", record["source"], status_text=record["status_text"])
        for eid in sorted({eid for eid, label in previous if not label} - {"D-278"}):
            self.problem("dispositions_pending", previous[eid, ""]["source"], eid)

    def split_d278(self, record, match):
        clauses = list(d278_clauses(match[3]))
        if not clauses:
            self.problem("unsupported_dispositions", record["source"], "D-278")
            return
        for key, _, text in clauses:
            source = record["source"]
            cite = self.cite(source | {"text": text})
            rev = source["commit"]
            self.provisions.append(dict(schema_version=1, id=f"D-278/{key}@{rev}", owner="D-278",
                                        decision="D-278", key=key, revision=rev, scopes=[key],
                                        status="unknown", citation=cite))

    def files(self):
        for path, row in self.inventory.items():
            if row["state"] != "processed":
                continue
            try:
                lines = self.read(self.revision, path)
            except UnicodeDecodeError:
                row.update(state="pending", rule="unsupported_encoding")
                continue
            for number, line in enumerate(lines, 1):
                self.scan_references(locator(self.revision, path, number, line))
            self.scan_file(path, lines)
        # Older changed rows keep their distinct mentions and link locations.
        for record in self.decision_rows:
            self.scan_references(record["source"])

    def scan_file(self, path, lines):
        if path.startswith("docs/specs/") and path.endswith(".md"):
            self.spec(path, lines)
        elif path.startswith("docs/revision-bugs/componentes/"):
            for n, line in enumerate(lines, 1):
                if match := re.match(r"^## (BUG-\d+) — (.+)", line):
                    self.entity(match[1], "bug", locator(self.revision, path, n, line), title=match[2])
        elif path.startswith("docs/revision-bugs/cierre-"):
            for n, line in enumerate(lines, 1):
                if match := re.match(r"^\*\*(BUG-\d+) está cerrado y verificado en host\*\*", line):
                    for stage in ("verification", "closure"):
                        self.bug_claims.append(dict(subject=match[1], stage=stage,
                                                    source=locator(self.revision, path, n, line)))
        elif path in {"docs/reglas-arquitectura.toml", "idl/servers.toml"}:
            self.manifest(path, lines)
        elif path.startswith(("idl/", "api/")) and path.endswith(".toml"):
            self.interfaces(path, lines)
        elif path.startswith("docs/contratos/") and path.endswith(".md"):
            self.entity("contract." + Path(path).stem, "contract",
                        locator(self.revision, path, 1, lines[0]))

    def spec(self, path, lines):
        eid = Path(path).stem
        if not SPEC.fullmatch(eid):
            if eid.startswith("T0-"):
                self.entity("T0", "spec", locator(self.revision, path, 1, lines[0]))
            else:
                self.problem("unsupported_spec", locator(self.revision, path, 1, lines[0]), eid)
            return
        header = locator(self.revision, path, 1, lines[0])
        self.entity(eid, "spec", header, title=lines[0].lstrip("# "))
        for n, line in enumerate(lines, 1):
            if line.startswith("- Depende de: "):
                for clause in line.removeprefix("- Depende de: ").split("; "):
                    # H5 names the owning stage after each clause.
                    stage = re.search(r" \((H5[ab])\)\.?$", clause) if eid == "H5" else None
                    targets = clause[:stage.start()] if stage else clause
                    for match in re.finditer(r"\b(?:S\d+[ab]?|S[KMPQT]|H\d+[ab]?)\b", targets):
                        edge = dict(origin=eid, target=match[0], kind="spec_dependency_text",
                                    source=locator(self.revision, path, n, line))
                        if stage:
                            edge["origin_variant"] = stage[1]
                        self.declarations.append(edge)
        requirements = None
        for n, line in enumerate(lines, 1):
            if line.startswith("#"):
                requirements = REQUIREMENTS.fullmatch(line.lstrip("# "))
            match = ROUND.match(line)
            if not match:
                continue
            source = locator(self.revision, path, n, line)
            if not requirements:
                self.problem("round_outside_requirement_heading", source, eid)
                continue
            variant = requirements[1] or match[1]
            parts = [eid, variant, match[2]] if variant else [eid, match[2]]
            rid = "/".join(parts)
            if rid in self.entities:
                self.problem("duplicate_round_declaration", source, rid)
                continue
            identity = dict(spec=eid, number=match[2])
            if variant:
                identity["variant"] = variant
            cite = self.entity(rid, "round", source, round=identity)
            self.relations.append(dict(id=f"parent-{'-'.join(parts)}", type="belongs_to",
                                       origin=rid, target=eid, citation=cite, provenance="derived",
                                       derivation="round-parent.v1", validation="accepted"))

    def manifest(self, path, lines):
        table = tomllib.loads("\n".join(lines))
        source_at = lambda n: locator(self.revision, path, n, lines[n-1])
        if path.startswith("docs/"):
            positions = [n for n, line in enumerate(lines, 1) if re.match(r"^id\s*=", line)]
            require(len(positions) == len(table["rule"]), "localizadores de reglas TOML")
            for rule, n in zip(table["rule"], positions):
                self.entity(rule["id"], "rule", source_at(n))
            return
        root_line = lines.index("[root]") + 1
        self.entity("server.root", "subsystem", source_at(root_line))
        starts = [n for n, line in enumerate(lines, 1) if line.strip() == "[[server]]"]
        require(len(starts) == len(table["server"]), "localizadores de servidores TOML")
        for entry, start, end in zip(table["server"], starts, starts[1:] + [len(lines) + 1]):
            name = entry["name"]
            self.entity("server." + name, "subsystem", source_at(start + 1))
            if "calls" in entry:
                call = next(n for n in range(start, end) if re.match(r"^calls\s*=", lines[n-1]))
                for target in entry["calls"]:
                    self.declarations.append(dict(origin="server." + name, target="server." + target,
                                                  kind="toml_calls", source=source_at(call)))

    def scan_references(self, source):
        line = source["text"]
        for regex, kind in [(IDENTIFIER, "identifier"), (LINK, "link"), (PATH, "path"), (COMMIT, "commit")]:
            for match in regex.finditer(line):
                group = 0 if kind == "identifier" else 1
                value = match[group]
                if kind == "link" and re.match(r"\w+:|#", value):
                    continue
                cite = source | dict(column=match.start(group)+1, text=value)
                self.references.append(dict(kind=kind, literal=value, source=cite))

    def interfaces(self, path, lines):
        table = tomllib.loads("\n".join(lines))
        for header, child, key, prefix in [("service", "op", "name", "idl"), ("dll", "export", "ordinal", "api")]:
            if header not in table:
                continue
            namespace = table[header]["name"]
            n = lines.index(f"[{header}]") + 1
            self.entity(f"{prefix}.{namespace}", "contract", locator(self.revision, path, n, lines[n-1]))
            starts = [i for i, line in enumerate(lines, 1) if line.strip() == f"[[{child}]]"]
            entries = table.get(child, [])
            require(len(starts) == len(entries), f"localizadores de interfaces: {path}")
            for start, end, entry in zip(starts, starts[1:] + [len(lines)+1], entries):
                n = next(i for i in range(start+1, end) if re.match(rf"^{key}\s*=", lines[i-1]))
                eid = f"{prefix}.{namespace}.{entry[key]}"
                self.entity(eid, "contract", locator(self.revision, path, n, lines[n-1]),
                            title=entry.get("name", eid))
                self.contracts.append(dict(entity=eid, field=key, value=entry[key],
                                           source=locator(self.revision, path, n, lines[n-1])))

    def resolve(self, ref):
        kind, literal, source = (ref[k] for k in ("kind", "literal", "source"))
        if kind == "identifier":
            return literal if literal in self.entities else None
        if kind == "commit":
            matches = [c for c in self.commits if c.startswith(literal)]
            if len(matches) > 1:
                self.problem("ambiguous_commit", source, literal)
            return matches[0] if len(matches) == 1 else None
        if kind == "link":
            dest = unquote(literal.split("#", 1)[0])
            target = posixpath.normpath(posixpath.join(posixpath.dirname(source["path"]), dest))
        else:
            target = literal.rstrip("/")
        revision = source["commit"]
        if revision != self.revision:
            if revision not in self.path_history:
                self.path_history[revision] = set(command(self.sources, "ls-tree", "-r", "-z", "--name-only",
                                                          revision).decode().split("\0"))
            paths = self.path_history[revision]
            if target in paths or any(p.startswith(target + "/") for p in paths):
                ref["target_revision"] = revision
                return target
        elif target in self.inventory or any(p.startswith(target + "/") for p in self.inventory):
            ref["target_revision"] = revision
            return target
        return None

    def finish(self):
        unique = {}
        for ref in self.references:
            source = ref["source"]
            key = (source["commit"], source["path"], source["line"], source["column"], ref["kind"])
            unique[key] = ref
        self.references = [unique[key] for key in sorted(unique)]
        for ref in self.references:
            ref["target"] = self.resolve(ref)
        for declaration in self.declarations:
            require(declaration["origin"] in self.entities,
                    f"origen de declaración no registrado: {declaration['origin']}")
            literal = declaration["target"]
            if declaration["kind"] == "spec_dependency_text" and literal in {"H5a", "H5b"}:
                if any(eid.startswith(f"H5/{literal}/") for eid in self.entities):
                    declaration.update(target="H5", target_variant=literal)
            declaration["resolved"] = declaration["target"] in self.entities
            if not declaration["resolved"]:
                self.problem("unresolved_declaration", declaration["source"], declaration["target"])

        report = "knowledge/reports/T0-R0/E0.6-riesgos.md"
        for needle, kind in [("**Posible conflicto normativo abierto.**", "possible_normative_conflict"),
                             ("| La bitácora de 13 de noviembre", "bug_evidence_attribution_pending")]:
            lines = self.read(self.revision, report)
            n, line = next((n, line) for n, line in enumerate(lines, 1) if line.startswith(needle))
            self.problem(kind, locator(self.revision, report, n, line), "pending_architect_review")

        require(all(c["subject"] in self.entities for c in self.bug_claims), "evidencia de bug sin sujeto")
        for record in (self.decision_rows + self.declarations + self.references + self.exceptions
                       + self.contracts + self.bug_claims):
            source = record["source"]
            line = self.read(source["commit"], source["path"])[source["line"]-1]
            start = source["column"] - 1
            require(line[start:start+len(source["text"])] == source["text"], f"localizador inválido: {source}")
        batch = dict(schema_version=1, revision=self.revision, citations=list(self.citations.values()),
                     entities=list(self.entities.values()), provisions=self.provisions, relations=self.relations,
                     issues=[])
        validated = validate(batch, self.sources.repository)
        return dict(extraction_version=1, **validated, inventory=list(self.inventory.values()),
                    decision_history=self.history, decision_rows=self.decision_rows,
                    declarations=self.declarations, references=self.references, exceptions=self.exceptions,
                    interface_keys=self.contracts, bug_claims=self.bug_claims,
                    coverage=dict(
                        inventory=dict(Counter(r["state"] for r in self.inventory.values())),
                        entities=dict(Counter(r["type"] for r in self.entities.values())),
                        references={kind: dict(Counter("unresolved" if r["target"] is None else "resolved"
                                                       for r in self.references if r["kind"] == kind))
                                    for kind in sorted({r["kind"] for r in self.references})},
                        declarations=dict(Counter(r["kind"] for r in self.declarations)),
                        exceptions=dict(Counter(r["kind"] for r in self.exceptions)),
                    ))


def extract(repo, revision):
    sources = Sources(repo)
    require(re.fullmatch(r"[0-9a-f]{40}", revision), "se requiere un commit Git completo")
    sources.commit(revision)
    result = Extraction(sources, revision)
    result.inventory_at_cut()
    result.decisions()
    result.files()
    return result.finish()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    parser.add_argument("--revision", default=BASE)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        result = extract(args.repo, args.revision)
        atomic_json(args.output, result)
    except (ValueError, OSError, StopIteration, KeyError, IndexError) as error:
        parser.exit(1, f"T0-R2: {error}\n")
    print(f"T0-R2: extracción validada en {args.output}")


if __name__ == "__main__":
    main()
