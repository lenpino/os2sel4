"""Independent documentary witnesses and measurements; the query never reads the oracle."""
import json
import time
try:
    import tomllib
except ModuleNotFoundError:   # Python 3.10 (docs/incidencias.md, I-3): the same API in tomli
    import tomli as tomllib
from math import ceil
from pathlib import Path

from ldt import BASE, KNOWLEDGE, TOPICS, full, query
from storage import require

ORACLE = KNOWLEDGE / "reports/T0-R4C/referencia.toml"


def check_capture(doc, packet, sources, expected):
    path = expected["ruta"]
    original = sources.blob(BASE, path)
    lines = set(expected["lineas"])
    require(sum(s.startswith(expected["cabecera"]) for s in original.splitlines()) == 1
            and lines <= set(original.splitlines()), f"captura primaria incoherente: {path}")
    targets = {r["target"] for r in packet["relations"] if r["type"] == "evidenced_by"
               and r["origin"].startswith(expected["disposicion"])}
    citations = {e["citation"] for e in doc["batch"]["entities"] if e["id"] in targets}
    require(any(r["id"] in citations and r["path"] == path and r["commit"] == BASE
                and r["quote"] in original and lines <= set(r["quote"].splitlines())
                for r in packet["sources"]), f"captura insuficiente para acreditar una misma ejecución: {path}")


def assess(doc, sources, reference=ORACLE):
    oracle = tomllib.loads(Path(reference).read_text())
    require(set(oracle) == set(TOPICS), "cobertura incompleta del control independiente")
    metrics = {}
    for topic, expected in oracle.items():
        start = time.perf_counter_ns()
        packet = query(doc, topic)
        duration = time.perf_counter_ns() - start
        records = packet["sources"]
        for capture in expected.get("capturas", []):
            check_capture(doc, packet, sources, capture)
        for path, literal, *version in expected["testigos"]:
            revision = full(sources, version[0]) if version else BASE
            require(literal in sources.blob(revision, path), f"{topic}: testigo ausente del original: {literal}")
            require(any(r["path"] == path and literal in r["quote"]
                        and (not version or r["commit"] == revision) for r in records),
                    f"{topic}: omisión documental: {literal}")
        for expectation in expected.get("estados", []):
            prefix, scope, state = expectation.split()
            require(any(p["id"].startswith(prefix) and p["scopes"].get(scope) == state
                        for p in packet["provisions"]), f"{topic}: estado incorrecto: {expectation}")
        change_sources = {r["id"]:r for r in records if r["authority"] == "normative" and r["path"] == "docs/decisiones.md"}
        for origin, target, verb, scopes, literal in expected.get("cambios", []):
            require(any(r["origin"].startswith(origin) and r["target"].startswith(target)
                        and r["type"] == verb and r.get("extent") == "partial"
                        and sorted(r["scopes"]) == sorted(scopes) and r["citation"] in change_sources
                        and change_sources[r["citation"]]["commit"] == r["origin"].split("@")[1]
                        and literal in change_sources[r["citation"]]["quote"] for r in packet["relations"]),
                    f"{topic}: alcance o procedencia incorrectos: {origin} → {target}")
        expected_issues = set(expected.get("expedientes", []))
        require(expected_issues == {i["id"] for i in packet["uncertainties"] if i["status"] == "open"},
                f"{topic}: incertidumbres incorrectas")
        require(all(r.get("provenance") in {"explicit","derived"} and r.get("extent") != "whole_decision"
                    for r in packet["relations"]), f"{topic}: relación inadmisible en el piloto")
        if topic == "atribucion":
            events = packet["evidence"]
            for name, short in [("BUG-001","3896fbd"), ("BUG-008","9c48bfc")]:
                require(events[name]["implementation"]["commit"] == full(sources, short), "corrección mal atribuida")
                for event in ("verification", "closure"):
                    cid = events[name][event]
                    if name == "BUG-001":
                        require(cid is None, "atribución no respaldada a BUG-001")
                    else:
                        literal = ("24 comprobaciones, 0 fallas" if event == "verification" else
                                   "BUG-008 está cerrado y verificado en host")
                        require(any(r["id"] == cid and literal in r["quote"]
                                    and r.get("attestation") == {"subject":name, "stage":event}
                                    for r in records), "falta acreditación individual de BUG-008")
        core_paths = {v[0] for v in expected["testigos"]}
        allowed = core_paths | set(expected.get("complementos", []))
        found = {r["path"] for r in records}
        documents = {(r["commit"],r["path"]) for r in records}
        baseline = sum(len(sources.blob(rev,path)) for rev,path in documents)
        # Count exactly the pretty JSON printed by the public query command, including its newline.
        packet_chars = len(json.dumps(packet, ensure_ascii=False, indent=2) + "\n")
        metrics[topic] = dict(witnesses=len(expected["testigos"]), states=len(expected.get("estados", [])),
                              scope_checks=len(expected.get("cambios", [])),
                              relevant_paths_retrieved=len(found & allowed), required_paths=len(core_paths),
                              required_paths_retrieved=len(found & core_paths), paths_retrieved=len(found),
                              additional_paths=sorted(found-allowed), documents_with_revision=len(documents),
                              relations=len(packet["relations"]), chars=packet_chars, estimated_tokens=ceil(packet_chars/4),
                              full_documents_estimated_tokens=ceil(baseline/4), query_microseconds=duration//1000)
    return metrics
