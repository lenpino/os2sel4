"""Compare R5 packets with a fixed documentary reading procedure."""
import argparse
import json
import re
import subprocess
import sys
import time
try:
    import tomllib
except ModuleNotFoundError:   # Python 3.10 (docs/incidencias.md, I-3): the same API in tomli
    import tomli as tomllib
from collections import defaultdict
from pathlib import Path

from context import Context, KNOWLEDGE, ROOT, Sources, require
from ldt import BASE, REGISTER, RAW, full, git

REFERENCE = KNOWLEDGE / "reports/T0-R4C/referencia.toml"
# Conventional reading starts from the decision identifiers and documents for
# each subject. It looks up the whole matching rows and the full companion files.
H6 = "docs/specs/H6b.md"
RULES = "test/s0/ldtd/reglas.txt"
D17 = RAW + "2026-11-17/"
D17B = RAW + "2026-11-17b/"
D18 = RAW + "2026-11-18/"
BUG_REPORT = "docs/revision-bugs/cierre-bug008-2026-11-13.md"
READING = {
    "limites": (("D-275", "D-278"), (H6, RULES, D17+"LDTD.TXT", D17B+"LDTD.TXT",
                RAW+"2026-11-16b/LDT2.TXT", D17B+"RECOLECCION.txt")),
    "selector": (("D-275", "D-278"), (H6, "docs/fuentes.md", D17B+"LDTD.TXT",
                 D17B+"LDTD-SEGUNDA.TXT", D17B+"RECOLECCION.txt", D18+"LDTD.TXT", D18+"LDTD-SEGUNDA.TXT")),
    "retirada": (("D-275", "D-277", "D-278"), (H6, "docs/reglas-arquitectura.toml")),
    "paginacion": (("D-205", "D-278"), (H6,)),
    "reserva": (("D-211", "D-278"), (H6,)),
    "medicion": (("D-275", "D-277", "D-278"), (H6, RULES, "scripts/s0-compare.py",
                  "test/h6b/README.md", "test/fixtures/s0/LDTD.txt", D18+"RECOLECCION.txt")),
    "atribucion": ((), ("docs/sesiones/2026-11-02.md", BUG_REPORT, "docs/revision-bugs/componentes/os2exec.md",
                        ("lib/os2exec/README.md", "3896fbd"), ("servers/objects/README.md", "9c48bfc"))),
}


def read_reference():
    return tomllib.loads(REFERENCE.read_text(encoding="utf-8"))


def history_rows(sources):
    result = defaultdict(list)
    previous = {}
    commits = git(sources, "log", "--first-parent", "--reverse", "--format=%H", BASE, "--", REGISTER)
    for rev in commits.decode().splitlines():
        for line in sources.blob(rev, REGISTER).splitlines():
            m = re.match(r"^\| (D-\d+) \|", line)
            if m and m[1] in {"D-205", "D-211", "D-275", "D-277", "D-278"} and previous.get(m[1]) != line:
                result[m[1]].append({"path": REGISTER, "commit": rev, "quote": line})
                previous[m[1]] = line
    return result


def documentary(topic, objective, sources, history):
    decisions, paths = READING[topic]
    records = [r for d in decisions for r in history[d]]
    for item in paths:
        path, rev = (item, BASE) if isinstance(item, str) else (item[0], full(sources, item[1]))
        records.append({"path": path, "commit": rev, "quote": sources.blob(rev, path)})
    return {"request": {"query": "preparar", "targets": [topic], "objective": objective},
            "repository": {"commit": BASE}, "references": records}


def score(packet, expected, sources):
    references = packet["references"]
    witnesses = [any(r["path"] == path and literal in r["quote"]
                     and (not rev or r["commit"] == full(sources, rev[0])) for r in references)
                 for path, literal, *rev in expected["testigos"]]
    required = {x[0] for x in expected["testigos"]}
    found = {r["path"] for r in references}
    captures = expected.get("capturas", [])
    captured = sum(any(r["path"] == capture["ruta"] and r["commit"] == BASE
                       and set(capture["lineas"]) <= set(r["quote"].splitlines()) for r in references)
                   for capture in captures)
    return {
        "testigos": sum(witnesses), "testigos_esperados": len(witnesses),
        "omisiones": [w[1] for w, ok in zip(expected["testigos"], witnesses) if not ok],
        "rutas_obligatorias_recuperadas": len(required & found), "rutas_obligatorias": len(required),
        "rutas": len(found), "rutas_adicionales": sorted(found-required),
        "documentos_por_revision": len({(r["path"], r["commit"]) for r in references}),
        "capturas": captured, "capturas_esperadas": len(captures),
    }


def verify_context(packet, expected, sources):
    # Acceptance comes from the R4C documentary reference, independently of R5 selection.
    required = [r for r in packet["references"] if r["priority"] == "required"]
    scored = score({"references": required}, expected, sources)
    require(not scored["omisiones"], f"omisión obligatoria: {scored['omisiones']}")
    refs = {r["id"]: r for r in required}
    context = packet["required_context"]
    classified = [(part, row) for part, rows in [
        ("obligations", context["obligations"]), ("historical", context["historical"]),
        ("evidence", context["evidence"]), ("disputed", packet["uncertainties"]["disputed"]),
    ] for row in rows]
    for part, row in classified:
        require(row["citation"] in refs and set(row["support"] + row["application_context"]) <= refs.keys(),
                "disposición sin procedencia")
        if part == "obligations":
            require(row["state"] in {"current", "provisional"}, "antecedente presentado como obligación")
    for entry in expected.get("estados", []):
        prefix, scope, state = entry.split()
        require(any(r["id"].startswith(prefix) and r["scope"] == scope and r["state"] == state
                    for _, r in classified), f"vigencia ausente o errónea: {entry}")
    for origin, target, verb, scopes, literal in expected.get("cambios", []):
        require(any(e["origin"].startswith(origin) and e["target"].startswith(target) and e["type"] == verb
                    and e["extent"] == "partial" and set(e["scopes"]) == set(scopes)
                    and literal in refs[e["citation"]]["quote"] for e in context["dependencies"]),
                f"alcance de modificación ausente o erróneo: {origin} → {target}")
    for capture in expected.get("capturas", []):
        linked = {e["target"] for e in context["dependencies"] if e["type"] == "evidenced_by"
                  and e["origin"].startswith(capture["disposicion"])}
        cite_ids = {e["citation"] for e in packet["related_context"]["evidence"] if e["id"] in linked}
        require(any(r["id"] in cite_ids and r["path"] == capture["ruta"] and r["commit"] == BASE
                    and r["quote"] in sources.blob(BASE, r["path"])
                    and set(capture["lineas"]) <= set(r["quote"].splitlines()) for r in required),
                "captura enlazada incompleta")
    for witness in expected.get("expedientes", []):
        require(any(r["id"] == witness and r["status"] == "open" for r in packet["uncertainties"]["issues"]),
                f"incertidumbre omitida: {witness}")


def count_tokens(package, packets):
    version = json.loads((package / "package.json").read_text())["version"]
    require(version == "3.4.0", "se requiere gpt-tokenizer 3.4.0")
    script = """const fs = require('node:fs');
const tokenizer = require(process.argv[1]);
const packets = JSON.parse(fs.readFileSync(0, 'utf8'));
console.log(JSON.stringify(packets.map(packet => tokenizer.encode(packet).length)));
"""
    rendered = [json.dumps(p, ensure_ascii=False, sort_keys=True, indent=2) + "\n" for p in packets]
    counts = subprocess.check_output(
        ["node", "-e", script, str((package / "cjs/model/gpt-4o.js").resolve())],
        input=json.dumps(rendered, ensure_ascii=False).encode())
    return json.loads(counts)


def compare(package, timings=False):
    sources = Sources(ROOT)
    provider = Context.approved(sources)
    history = history_rows(sources)
    cases, packets = {}, []
    for topic, expected in read_reference().items():
        objective = expected["pregunta"]
        begin = time.perf_counter_ns()
        metadata = provider.collect("preparar", [topic], objective)
        meta_ms = (time.perf_counter_ns() - begin) / 1_000_000
        begin = time.perf_counter_ns()
        conventional = documentary(topic, objective, sources, history)
        doc_ms = (time.perf_counter_ns() - begin) / 1_000_000
        verify_context(metadata, expected, sources)
        cases[topic] = {
            "metadata": score(metadata, expected, sources),
            "documental": score(conventional, expected, sources),
            "estados_verificados_en_metadata": len(expected.get("estados", [])),
            "cambios_verificados_en_metadata": len(expected.get("cambios", [])),
            "relaciones_entregadas_en_metadata": len(metadata["required_context"]["dependencies"]),
        }
        if timings:
            cases[topic]["tiempo_ms"] = {"metadata": round(meta_ms, 3), "documental": round(doc_ms, 3)}
        packets.extend([metadata, conventional])
    counts = iter(count_tokens(package, packets))
    for case in cases.values():
        for method in ("metadata", "documental"):
            case[method]["tokens"] = next(counts)
    return {"modelo": "gpt-4o", "codificacion": "o200k_base", "tokenizador": "gpt-tokenizer 3.4.0",
            "corte": BASE, "consultas": cases}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tokenizador", type=Path, required=True)
    parser.add_argument("--tiempos", action="store_true")
    args = parser.parse_args()
    print(json.dumps(compare(args.tokenizador, args.tiempos), ensure_ascii=False, sort_keys=True, indent=2))
