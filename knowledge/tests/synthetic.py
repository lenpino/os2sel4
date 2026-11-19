"""Invented statements for R1, stored only in a temporary two-commit Git repo."""

import os
import subprocess

OLD = {
    "limits-v1": "Synthetic D-278 approves the page rule for environment and stack.",
    "reserve": "Synthetic D-211 approves the reserve clause.",
    "rule": "Synthetic decision D-277 authorizes rule A8.2 on thread exit.",
    "previous": "Synthetic D-163 has two clauses, reference and platform.",
    "names": "Synthetic glossary: Local Descriptor Table (LDT) and Global Descriptor Table (GDT).",
    "rounds": "Synthetic H5 includes H5a/R0 and H5b/R0.",
    "bugs": "Synthetic audit opens BUG-001 and BUG-008.",
    "fix-one": "Synthetic implementation for BUG-001.",
    "fix-eight": "Synthetic implementation for BUG-008.",
    "rejected": "Synthetic rejected alternative about the size limit.",
}
NEW = {
    "limits-v2": "Synthetic D-278 now approves the exact environment limit.",
    "exit": "Synthetic D-278 approves the stack-only exit clause.",
    "conflict": "Synthetic architect leaves the A8.2 and D-278 exit conflict open.",
    "replace": "Synthetic D-178 expressly supersedes all of D-163 for reference and platform.",
    "verify-eight": "Synthetic independent verification for BUG-008.",
    "close-eight": "Synthetic auditor closes BUG-008.",
    "observation": "Synthetic observation on platform B with an accepted deviation.",
}


def git(repo, *args):
    env = dict(os.environ, GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull,
               GIT_AUTHOR_NAME="R1", GIT_COMMITTER_NAME="R1",
               GIT_AUTHOR_EMAIL="r1@example.invalid", GIT_COMMITTER_EMAIL="r1@example.invalid",
               GIT_AUTHOR_DATE="2001-01-01T00:00:00Z", GIT_COMMITTER_DATE="2001-01-01T00:00:00Z")
    result = subprocess.run(["git", "-C", str(repo), *args], check=True,
                            env=env, capture_output=True, text=True)
    return result.stdout.strip()


def history(repo):
    git(repo, "init", "-q", "--object-format=sha1")
    path = repo / "first.txt"
    path.write_text("\n".join(OLD.values()) + "\nRepeated.\nRepeated.\n", encoding="utf-8")
    git(repo, "add", "first.txt")
    git(repo, "commit", "-qm", "Synthetic original")
    previous = git(repo, "rev-parse", "HEAD")
    git(repo, "mv", "first.txt", "renamed.txt")
    (repo / "review.txt").write_text("\n".join(NEW.values()) + "\n", encoding="utf-8")
    git(repo, "add", "review.txt")
    git(repo, "commit", "-qm", "Synthetic revision")
    return previous, git(repo, "rev-parse", "HEAD")


def batch(old, new):
    citations, entities, provisions, relations = [], [], [], []
    for quotes, rev, path in [(OLD, old, "first.txt"), (NEW, new, "review.txt")]:
        for cid, quote in quotes.items():
            citation = dict(id=cid, commit=rev, path=path, quote=quote, authority="normative")
            if cid in {"bugs", "names", "verify-eight", "close-eight", "observation"}:
                citation["authority"] = "evidence"
            if cid.startswith("fix-"):
                citation["authority"] = "implementation"
            if cid == "rejected":
                citation["authority"] = "proposal"
            citations.append(citation)
    cites = {c["id"]: c for c in citations}
    cites["replace"]["whole_decision_replacement"] = dict(prior="D-163", successor="D-178")

    def entity(eid, kind, status, citation, **extra):
        entities.append(dict(schema_version=1, id=eid, type=kind, title=eid,
                             status=status, citation=citation) | extra)

    def provision(owner, key, rev, scopes, citation, decision=None, status="approved"):
        decision = decision or owner
        namespace = owner if owner == decision else f"{decision}/{owner}"
        pid = f"{namespace}/{key}@{rev}"
        provisions.append(dict(schema_version=1, id=pid, owner=owner, decision=decision, key=key,
                               revision=rev, scopes=scopes, status=status, citation=citation))
        return pid

    def link(rid, kind, origin, target, citation, **extra):
        row = dict(id=rid, type=kind, origin=origin, target=target, citation=citation,
                   validation="accepted", provenance="explicit")
        relations.append(row | extra)

    for eid, cid in [("D-278", "limits-v1"), ("D-277", "rule"), ("D-211", "reserve"),
                     ("D-163", "previous"), ("D-178", "replace")]:
        entity(eid, "decision", "approved", cid)
    entity("A8.2", "rule", "approved", "rule")
    prior = provision("D-278", "limit", old, ["environment", "stack"], "limits-v1")
    current = provision("D-278", "limit", new, ["environment"], "limits-v2")
    provision("D-211", "reserve", old, ["reserve"], "reserve")
    rule = provision("A8.2", "exit", old, ["exit"], "rule", decision="D-277")
    exit_policy = provision("D-278", "exit", new, ["exit"], "exit")
    provision("D-278", "alternative", old, ["environment"], "rejected", status="rejected")
    link("environment-change", "refines", current, prior, "limits-v2",
         scopes=["environment"], extent="partial")
    link("topical", "related_to", "D-277", "D-211", "rule")
    for scope in ("reference", "platform"):
        before = provision("D-163", scope, old, [scope], "previous")
        after = provision("D-178", scope, new, [scope], "replace")
        link(f"replace-{scope}", "supersedes", after, before, "replace",
             scopes=[scope], extent="whole_decision")
    issues = [dict(id="exit-conflict", kind="possible_conflict", severity="review_required",
                   status="open", subjects=[rule, exit_policy], scopes=["exit"],
                   reason="Synthetic exit clauses differ; architectural review is pending.",
                   citation="conflict")]
    entity("H5", "spec", "approved", "rounds")
    for variant in ("H5a", "H5b"):
        eid = f"H5/{variant}/R0"
        entity(eid, "round", "open", "rounds", round=dict(spec="H5", variant=variant, number="R0"))
        link(f"parent-{variant}", "belongs_to", eid, "H5", "rounds",
             provenance="derived", derivation="round-parent.v1")
    entity("LDT", "concept", "active", "names", aliases=[dict(name="Local Descriptor Table", citation="names")])
    entity("GDT", "concept", "active", "names", aliases=[dict(name="Global Descriptor Table", citation="names")])
    for bug, status in [("BUG-001", "fixed"), ("BUG-008", "closed")]:
        entity(bug, "bug", status, "bugs")
    for cid, bug, stage, action in [
        ("fix-one", "BUG-001", "implementation", "implements"),
        ("fix-eight", "BUG-008", "implementation", "implements"),
        ("verify-eight", "BUG-008", "verification", "verifies"),
        ("close-eight", "BUG-008", "closure", "closes"),
    ]:
        cites[cid]["attestation"] = dict(subject=bug, stage=stage)
        entity(f"proof-{cid}", "evidence", "observed", cid)
        basis = {"verification": "event-fix-eight", "closure": "event-verify-eight"}.get(stage)
        link(f"event-{cid}", action, f"proof-{cid}", bug, cid, **({"basis": basis} if basis else {}))
    entity("run-B", "evidence", "observed", "observation")
    link("run-limit", "evidenced_by", current, "run-B", "observation")
    return dict(schema_version=1, revision=new, citations=citations, entities=entities,
                provisions=provisions, relations=relations, issues=issues)


def candidates(rev):
    return dict(schema_version=1, revision=rev, candidates=[
        dict(id="suggestion", type="depends_on", origin="LDT", target="GDT", citation="names",
             provenance="inferred", validation="pending_review", reason="Synthetic AI hypothesis.")
    ])
