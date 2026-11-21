#!/usr/bin/env python3
"""T1-R1: extract a documentary delta from a pinned, reviewed Spec closure."""

import argparse
import hashlib
import json
import posixpath
import re
import sys
from bisect import bisect_left
from collections import Counter
from pathlib import Path
from urllib.parse import unquote

from extract import (DECISION, REGISTER, Extraction, command, d278_clauses, decision_declarations,
                     disposition, locator)
from storage import Invalid, Sources, require
from t1_authorization import T0, commits_at, read_authorization, read_trial

HUNK = re.compile(rb"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")
FILE_STATUS = {"A": "added", "M": "modified", "D": "deleted", "R": "renamed", "T": "type_changed"}
REGULAR = {"100644", "100755"}
T0_PILOT = {"D-205", "D-211", "D-275", "D-277", "D-278"}


def git_changes(sources, start, end):
    raw = command(sources, "-c", "diff.renameLimit=0", "diff", "--raw", "-z",
                  "--no-abbrev", "--no-ext-diff", "--no-relative", "--ignore-submodules=none",
                  "--find-renames=50%", start, end, "--")
    parts = iter(raw.split(b"\0")[:-1])
    changes = []
    for header in parts:
        old_mode, new_mode, old_oid, new_oid, status = header.decode("ascii")[1:].split()
        op = status[0]
        require(op in FILE_STATUS, f"estado Git inesperado: {status}")
        first = next(parts).decode()
        old_path = None if op == "A" else first
        new_path = next(parts).decode() if op == "R" else None if op == "D" else first
        row = dict(kind=FILE_STATUS[op])
        for side, path, revision, mode, oid in (
            ("before", old_path, start, old_mode, old_oid),
            ("after", new_path, end, new_mode, new_oid),
        ):
            row[side] = dict(path=path, commit=revision, mode=mode, object=oid) if path else None
        if op == "R":
            row["similarity"] = int(status[1:])
        changes.append(row)
    return changes


def read_side(sources, side):
    if side is None:
        return [], "absent"
    if side["mode"] not in REGULAR:
        return [], "unsupported_git_mode"
    path = side["path"]
    state, rule = disposition(path)
    if state == "excluded":
        return [], rule
    try:
        body = sources.blob(side["commit"], path)
    except UnicodeDecodeError:
        return [], "unsupported_encoding"
    if "\0" in body:
        return [], "binary"
    if state == "pending":
        return [], rule
    # Line positions match Git, which splits on LF.
    return body.removesuffix("\n").split("\n") if body else [], "text"


def line_numbers(sources, row, left, right):
    before, after = row["before"], row["after"]
    if row["readers"] != ["text", "text"]:
        return range(1, len(left) + 1), range(1, len(right) + 1)
    if before["object"] == after["object"]:
        return (), ()
    diff = command(sources, "diff", "--no-ext-diff", "--no-textconv", "--no-color",
                   "--text", "--diff-algorithm=myers", "--no-indent-heuristic",
                   "--inter-hunk-context=0", "--unified=0", before["object"], after["object"], "--")
    removed, added = [], []
    for line in diff.split(b"\n"):
        if match := HUNK.match(line):
            a, count_a, b, count_b = (int(x) if x is not None else 1 for x in match.groups())
            removed.extend(range(a, a + count_a))
            added.extend(range(b, b + count_b))
    return removed, added


def evidence_path(path):
    return path.startswith(("docs/investigacion/", "docs/revision-bugs/", "test/"))


def decisions(reader, side, lines):
    rows, provisions = {}, {}
    for number, line in enumerate(lines, 1):
        if not line.startswith("| D-"):
            continue
        source = locator(side["commit"], side["path"], number, line)
        match = DECISION.fullmatch(line)
        if not match:
            reader.problem("unsupported_decision_row", source, line)
            continue
        eid, label, _, status = match.groups()
        identity = eid if label is None else f"{eid}/{label}"
        require(identity not in rows, f"fila de decisión duplicada: {identity}")
        rows[identity] = dict(kind="decision", decision=eid, status_text=status.strip(), source=source)
        reader.declarations.extend(decision_declarations(source, match))
        if eid == "D-278" and label is None:
            clauses = list(d278_clauses(match[3]))
            if not clauses:
                reader.problem("unsupported_dispositions", source, eid)
            for key, offset, quote in clauses:
                cite = locator(side["commit"], side["path"], number, line, quote,
                               match.start(3) + offset)
                provisions[f"{eid}/{key}"] = dict(kind="provision", decision=eid, source=cite)
    return rows | provisions


class FileReader(Extraction):
    def __init__(self, sources, revision):
        super().__init__(sources, revision, index_history=False)
        self.entity_sources = {}

    def entity(self, eid, kind, source, title=None, **data):
        cite = super().entity(eid, kind, source, title, **data)
        self.entity_sources[eid] = source
        return cite


def document_entities(reader, side, lines, numbers):
    path = side["path"]
    try:
        reader.scan_file(path, lines)
    except (IndexError, KeyError, StopIteration, ValueError) as error:
        # Preserve line evidence when a structural reader cannot identify the document.
        reader.problem("unsupported_document_structure", locator(side["commit"], path, 1, lines[0]),
                       type(error).__name__)
        return {}
    anchors = reader.entity_sources.copy()
    kinds = {eid: entity["type"] for eid, entity in reader.entities.items()}
    if path.endswith(".md") and path.startswith(("docs/specs/", "docs/contratos/")):
        owner = next(iter(anchors), path)
        headings = {}
        for number, line in enumerate(lines, 1):
            if match := re.fullmatch(r"#{2,6}\s+(.+?)\s*#*\s*", line):
                title = match[1].strip()
                digest = hashlib.sha256(title.encode()).hexdigest()
                eid = f"{owner}/section/{digest}"
                headings.setdefault(eid, []).append(locator(side["commit"], path, number, line))
        for eid, locations in headings.items():
            if len(locations) == 1:
                anchors[eid] = locations[0]
                kinds[eid] = "document_section"
            else:
                reader.problem("ambiguous_section", locations[0], eid)
        if owner in anchors and numbers:
            root = owner
        else:
            root = None
    else:
        root = None
    starts = sorted((cite["line"], eid) for eid, cite in anchors.items())
    rows = {}
    for index, (start, eid) in enumerate(starts):
        end = starts[index + 1][0] if index + 1 < len(starts) else len(lines) + 1
        relevant = bisect_left(numbers, start)
        rows[eid] = dict(kind=kinds[eid], source=anchors[eid],
                         affected=eid == root or (relevant < len(numbers) and numbers[relevant] < end))
    return rows


def scan(sources, side, lines, numbers, moved, decision_register):
    if not lines:
        return {}, [], [], []
    reader = FileReader(sources, side["commit"])
    reader.lines[side["commit"], side["path"]] = lines
    path = side["path"]
    if decision_register:
        records = decisions(reader, side, lines)
    else:
        records = document_entities(reader, side, lines, numbers)
    for number in range(1, len(lines) + 1) if moved else numbers:
        reader.scan_references(locator(side["commit"], path, number, lines[number - 1]))
    declarations = reader.declarations + [
        {k: rel[k] for k in ("origin", "target", "type", "derivation")}
        | {"kind": "derived_document_relation",
           "source": records[rel["origin"]]["source"]}
        for rel in reader.relations if rel["origin"] in records
    ]
    declarations.extend({"kind": "bug_report_claim", **claim} for claim in reader.bug_claims)
    return records, reader.references, declarations, reader.exceptions


def record_delta(before, after, moved, before_incomplete, after_incomplete):
    records = []
    unchanged = []
    for key in sorted(before.keys() | after.keys()):
        a, b = before.get(key), after.get(key)
        if a and b:
            edited = a["source"]["text"] != b["source"]["text"] or any(
                record.get("affected", False) for record in (a, b))
            if not (edited or moved):
                if b["kind"] == "provision":
                    unchanged.append(key)
                continue
            change = "modified" if edited else "moved"
        else:
            incomplete = before_incomplete if b else after_incomplete
            change = "unconfirmed" if incomplete else "added" if b else "removed"
        def snapshot(row):
            return {k: v for k, v in row.items() if k != "affected"} if row else None
        records.append(dict(id=key, kind=(b or a)["kind"], change=change,
                            before=snapshot(a), after=snapshot(b)))
    return records, unchanged


def documentary_delta(before, after, moved):
    def key(row):
        return json.dumps({k: v for k, v in row.items() if k != "source"}, sort_keys=True)

    def grouped(rows):
        result = {}
        for row in rows:
            result.setdefault(key(row), []).append(row)
        return result

    a, b = grouped(before), grouped(after)
    changes = []
    for k in sorted(a.keys() | b.keys()):
        left, right = a.get(k, []), b.get(k, [])
        if moved or [r["source"]["text"] for r in left] != [r["source"]["text"] for r in right]:
            changes.append(dict(before=left, after=right))
    return changes


class References:
    def __init__(self, sources, start, base_is_t0):
        self.sources = sources
        self.start = start
        self.base_is_t0 = base_is_t0
        self.paths = {}
        self.lookups = {}
        self.decision_sources = {}
        self.dependencies = {}

    def path_object(self, revision, path):
        key = (revision, path)
        if key not in self.paths:
            result = self.sources.git("cat-file", "-t", f"{revision}:{path}")
            self.paths[key] = result.stdout.decode().strip() if result.returncode == 0 else None
        return self.paths[key]

    def entity_source(self, revision, target):
        if target.startswith("D-"):
            if revision not in self.decision_sources:
                records = {}
                if self.path_object(revision, REGISTER) == "blob":
                    for number, line in enumerate(self.sources.blob(revision, REGISTER).split("\n"), 1):
                        if match := DECISION.fullmatch(line):
                            if match[2] is None:
                                identity = match[1]
                                records[identity] = (None if identity in records else
                                                     locator(revision, REGISTER, number, line))
                self.decision_sources[revision] = records
            return self.decision_sources[revision].get(target)
        if re.fullmatch(r"A\d+(?:\.\d+)?", target):
            path = "docs/reglas-arquitectura.toml"
            pattern = re.compile(r'^id\s*=\s*"' + re.escape(target) + r'"\s*(?:#.*)?$')
        elif re.fullmatch(r"(?:S\d+[ab]?|S[KMPQT]|H\d+b?)", target):
            path = "docs/specs/" + target + ".md"
            pattern = re.compile(r"^# ")
        elif re.fullmatch(r"BUG-\d+", target):
            heading = f"## {target} — "
            result = self.sources.git("grep", "-l", "-z", "-F", "-e", heading,
                                      revision, "--", "docs/revision-bugs/componentes/")
            require(result.returncode in (0, 1), f"búsqueda de expediente ilegible: {target}")
            paths = result.stdout.decode().split("\0")[:-1]
            if len(paths) != 1:
                return None
            path = paths[0].removeprefix(revision + ":")
            pattern = re.compile("^" + re.escape(heading))
        elif target.startswith("server."):
            path = "idl/servers.toml"
            if target == "server.root":
                pattern = re.compile(r"^\[root\]\s*$")
            else:
                pattern = re.compile(r'^name\s*=\s*"' + re.escape(target[7:]) + r'"\s*(?:#.*)?$')
        else:
            return None
        if self.path_object(revision, path) != "blob":
            return None
        for number, line in enumerate(self.sources.blob(revision, path).split("\n"), 1):
            if pattern.match(line):
                return locator(revision, path, number, line)
        return None

    def resolve(self, kind, target, revision):
        key = (kind, target, revision)
        if key in self.lookups:
            return self.lookups[key]
        result = None
        if kind == "commit":
            candidates = commits_at(self.sources, target, revision)
            if len(candidates) == 1:
                result = dict(commit=candidates[0])
        elif kind == "path":
            if self.path_object(revision, target) in {"blob", "tree"}:
                result = dict(commit=revision, path=target)
        else:
            try:
                result = self.entity_source(revision, target)
            except UnicodeDecodeError:
                pass
        self.lookups[key] = result
        return result

    def observation(self, kind, literal, source):
        target = literal
        if kind == "link":
            target = posixpath.normpath(posixpath.join(posixpath.dirname(source["path"]),
                                                      unquote(literal.split("#", 1)[0])))
        elif kind == "path":
            target = literal.rstrip("/")
        lookup = "path" if kind == "link" else kind
        if lookup == "path" and (target.startswith(("/", "../")) or target == ".." or "\0" in target):
            current = historical = None
        else:
            current = self.resolve(lookup, target, source["commit"])
            historical = self.resolve(lookup, target, self.start)
        state = "historical" if historical else "at_source_cut" if current else "unresolved"
        coverage = "unknown"
        if historical:
            coverage = "pilot_semantic" if self.base_is_t0 and target in T0_PILOT else "source_located"
        observation = dict(target=target, state=state, at_source=current, at_base=historical,
                           coverage=coverage)
        if state in {"historical", "unresolved"}:
            key = (lookup, target, state)
            self.dependencies.setdefault(key, dict(kind=lookup, target=target, state=state,
                                                   coverage=coverage, at_base=historical,
                                                   occurrences=[]))["occurrences"].append(source)
        return observation


def process_file(sources, row, resolver):
    before, after = row["before"], row["after"]
    left, left_reader = read_side(sources, before)
    right, right_reader = read_side(sources, after)
    row["readers"] = [left_reader, right_reader]
    old_lines, new_lines = line_numbers(sources, row, left, right)
    moved = row["kind"] == "renamed"
    decision_register = any(side and side["path"] == REGISTER for side in (before, after))
    old, old_refs, old_docs, old_gaps = scan(sources, before, left, old_lines, moved, decision_register)
    new, new_refs, new_docs, new_gaps = scan(sources, after, right, new_lines, moved, decision_register)
    entities, retained = record_delta(
        old, new, moved,
        bool(old_gaps) or left_reader not in {"text", "absent"},
        bool(new_gaps) or right_reader not in {"text", "absent"},
    )
    mentions = sorted(old_refs + new_refs, key=lambda r: (
        r["source"]["commit"], r["source"]["path"], r["source"]["line"],
        r["source"]["column"], r["kind"]))
    references = [ref | {"resolution": resolver.observation(ref["kind"], ref["literal"], ref["source"])}
                  for ref in mentions]
    relations = documentary_delta(old_docs, new_docs, moved)
    for relation in relations:
        for group in relation.values():
            for claim in group:
                identifier = claim.get("target", claim.get("subject"))
                if identifier:
                    claim["resolution"] = resolver.observation("identifier", identifier, claim["source"])

    gaps = [dict(side=side, **gap) for side, group in (("before", old_gaps), ("after", new_gaps))
            for gap in group]
    unsupported = {"unsupported_encoding", "binary", "unsupported_git_mode", "raw_evidence_without_r2_parser"}
    for side, reader in (("before", left_reader), ("after", right_reader)):
        if reader in unsupported:
            gaps.append(dict(side=side, kind=reader, source=row[side]["path"]))
    return row | {
        "facts": dict(
            lines_before=[locator(before["commit"], before["path"], n, left[n - 1]) for n in old_lines],
            lines_after=[locator(after["commit"], after["path"], n, right[n - 1]) for n in new_lines],
            potentially_affected=entities, identical_dispositions=retained,
            evidence_sources=[side for side in (before, after) if side and evidence_path(side["path"])]),
        "documentary": dict(relations=relations, references=references),
        "coverage_gaps": gaps,
    }


def extract_delta(repository, authorization_commit, authorization_path, trial=None):
    sources = Sources(repository)
    if trial:
        trial = read_trial(sources, trial["receipt_commit"], trial["receipt_path"])
    receipt, scopes = read_authorization(sources, authorization_commit, authorization_path, trial)
    base, spec = receipt["base"], receipt["spec"]
    start, end = base["advance_commit"], spec["closure"]["commit"]
    resolver = References(sources, start, base["commit"] == T0)
    rows = git_changes(sources, start, end)
    paths = {tuple(row[side]["path"] if row[side] else None for side in ("before", "after")): row
             for row in rows}
    unused = scopes.keys() - paths.keys()
    require(not unused, f"la autorización clasifica rutas ajenas al delta: {sorted(map(repr, unused))}")

    files, pending = [], []
    for key in sorted(paths, key=lambda pair: tuple(x or "" for x in pair)):
        row = paths[key]
        scope = scopes.get(key, dict(old_path=key[0], new_path=key[1], category="ambiguous",
                                     reason="sin atribución acreditada"))
        change_id = hashlib.sha256(json.dumps([start, end, *key], ensure_ascii=False).encode()).hexdigest()
        row.update(id=change_id, scope=scope)
        files.append(process_file(sources, row, resolver))
        if scope["category"] in {"other_spec", "independent", "ambiguous"}:
            pending.append(dict(change=change_id, scope=scope))
    authorization = dict(commit=authorization_commit, path=authorization_path,
                         sha256=hashlib.sha256(sources.blob(authorization_commit, authorization_path).encode()).hexdigest())
    return dict(
        delta_version=1, knowledge_schema_version=1, authorization=authorization, base=base, spec=spec,
        source_cut=receipt["source_cut"], audit=receipt["audit"], missing_sources=receipt["missing_sources"],
        range=dict(from_commit=start, to_commit=end), files=files, pending_changes=pending,
        dependencies=[resolver.dependencies[key] for key in sorted(resolver.dependencies)], hypotheses=[],
        coverage=dict(files_by_scope=dict(Counter(row["scope"]["category"] for row in files)),
                      files_by_kind=dict(Counter(row["kind"] for row in files)),
                      side_readers=dict(Counter(reader for row in files for reader in row["readers"])),
                      gaps=sum(len(row["coverage_gaps"]) for row in files)),
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    parser.add_argument("--authorization-commit", required=True)
    parser.add_argument("--authorization-path", required=True)
    parser.add_argument("--trial-commit")
    parser.add_argument("--trial-path")
    args = parser.parse_args()
    try:
        trial = (dict(receipt_commit=args.trial_commit, receipt_path=args.trial_path)
                 if args.trial_commit is not None or args.trial_path is not None else None)
        delta = extract_delta(args.repo, args.authorization_commit, args.authorization_path, trial)
        data = json.dumps(delta, ensure_ascii=False, sort_keys=True, indent=2)
    except (Invalid, OSError, ValueError) as error:
        parser.exit(1, f"T1-R1: {error}\n")
    sys.stdout.buffer.write((data + "\n").encode("utf-8"))


if __name__ == "__main__":
    main()
