"""Build and query the bounded T0-R3-B LDT dossier from pinned Git objects."""
import argparse
import hashlib
import json
import re
import sys
import tempfile
from collections import Counter, defaultdict
from pathlib import Path

from ldt_map import CHANGED, EDGES, LAYOUT, QUALIFICATIONS

KNOWLEDGE = Path(__file__).resolve().parents[1]
ROOT = KNOWLEDGE.parent
sys.path.insert(0, str(KNOWLEDGE / "validation"))
from storage import Sources, atomic_json, read_json, require
from validate import validate

BASE = "28c3608688ddc9df467828ae3b99958f97ef2553"
R2 = "59e13744c91d1d16429e19876d60b2c062ec7ae1"
REGISTER = "docs/decisiones.md"
OUTPUT = KNOWLEDGE / "records/T0-R4C/ldt.json"
CANDIDATES = KNOWLEDGE / "records/T0-R3-B/candidates.json"
SPEC = "docs/specs/H6b.md"
RAW = "docs/investigacion/s0/"
TOPICS = ("limites", "selector", "retirada", "paginacion", "reserva", "medicion", "atribucion")


def git(sources, *args):
    result = sources.git(*args)
    require(result.returncode == 0, result.stderr.decode())
    return result.stdout


def full(sources, commit):
    return git(sources, "rev-parse", "--verify", commit + "^{commit}").decode().strip()


def cut_segments(body, layout):
    starts = []
    for key, literal, scopes, topics in layout:
        pos = body.find(literal)
        if pos < 0:
            continue
        require(body.count(literal) == 1 and (not starts or pos > starts[-1][0]),
                f"frontera ambigua o desordenada: {literal}")
        starts.append((pos, key, scopes, topics))
    require(starts and starts[0][0] == 0, "falta el inicio de la fila")
    for i, (pos, key, scopes, topics) in enumerate(starts):
        end = starts[i+1][0] if i+1 < len(starts) else len(body)
        yield key, body[pos:end].rstrip(), pos, scopes, topics


class Pilot:
    def __init__(self, repo):
        self.repo = repo
        self.sources = Sources(repo)
        self.citations = {}
        self.entities = {}
        self.provisions = {}
        self.issues = []
        self.edges = []
        self.history = []
        self.topics = defaultdict(set)
        self.seen = {}
        self.sources_by_topic = defaultdict(list)

    def cite(self, cid, commit, path, quote, authority):
        require(cid not in self.citations and quote.strip(), f"cita repetida o vacía: {cid}")
        self.citations[cid] = dict(id=cid, commit=commit, path=path, quote=quote, authority=authority)
        return cid

    def entity(self, eid, typ, citation, status):
        self.entities[eid] = dict(schema_version=1, id=eid, type=typ, title=eid, status=status, citation=citation)

    def provision(self, decision, key, rev, scopes, cid, topics, status="approved", owner=None):
        owner = owner or decision
        prefix = decision if owner == decision else f"{decision}/{owner}"
        pid = f"{prefix}/{key}@{rev}"
        self.provisions[pid] = dict(schema_version=1, id=pid, decision=decision, owner=owner, key=key,
                                    revision=rev, scopes=scopes.split(), citation=cid, status=status)
        for topic in topics.split():
            self.topics[topic].add(pid)
        return pid

    def rows(self):
        data = json.loads(git(self.sources, "show", R2 + ":knowledge/records/T0-R2/extraction.json"))
        require(data["batch"]["revision"] == BASE, "corte de R2 incorrecto")
        counts = Counter()
        for row in data["decision_rows"]:
            dec = row["decision"]
            if dec not in LAYOUT:
                continue
            src = row["source"]
            rev, raw = src["commit"], src["text"]
            require(src["path"] == REGISTER and self.sources.blob(rev, REGISTER).splitlines()[src["line"]-1] == raw,
                    "la redacción difiere del registro")
            _, name, body, status, _ = [v.strip() for v in raw.split("|")]
            require(name == dec and status == row["status_text"], "fila del piloto inesperada")
            cid = self.cite(f"fila-{dec}-{rev[:7]}", rev, REGISTER, raw, "normative")
            self.entity(dec, "decision", cid, "approved")
            witnesses = []
            counts[dec] += 1
            for key, quote, start, scopes, topics in cut_segments(body, LAYOUT[dec]):
                signature = dec, key, quote
                if signature not in self.seen:
                    seg_cid = self.cite(f"texto-{dec}-{key}-{rev[:7]}", rev, REGISTER, quote, "normative")
                    scopes = CHANGED.get((dec, key, rev[:7]), scopes)
                    status_value = "historical" if key == "alternativas" else "approved"
                    if key == "ept-tablas":
                        status_value = "provisional"
                    pid = self.provision(dec, key, rev, scopes, seg_cid, topics, status_value)
                    self.seen[signature] = pid
                pid = self.seen[signature]
                witnesses.append(dict(id=f"{dec}/{key}@{rev}", canonical=pid,
                                      column=raw.index(body)+start+1, length=len(quote)))
            self.history.append(dict(decision=dec, revision=rev, line=src["line"], citation=cid,
                                     status=status, witnesses=witnesses))
        require(counts == {"D-205": 3, "D-211": 4, "D-275": 3, "D-277": 2, "D-278": 2},
                "historial del piloto incompleto")
        require({(d,k) for d,k,_ in self.seen} == {(d,k) for d,layout in LAYOUT.items() for k,*_ in layout},
                "falta una disposición")
        # A complete partition of each original body, including the preamble and final text.
        for row in self.history:
            raw = self.citations[row["citation"]]["quote"]
            parts = []
            for w in row["witnesses"]:
                quote = self.citations[self.provisions[w["canonical"]]["citation"]]["quote"]
                require(raw[w["column"]-1:w["column"]-1+w["length"]] == quote, "localizador incorrecto")
                parts.append(quote)
            require(" ".join(parts) == raw.split("|")[2].strip(), "texto no contabilizado")
        # Keep the R2 identities of all twelve numbered D-278 witnesses.
        witnesses = {w["id"] for r in self.history for w in r["witnesses"]}
        require({p["id"] for p in data["batch"]["provisions"]} <= witnesses, "faltan identidades de R2")

    def resolve(self, prefix):
        logical, _, rev = prefix.partition("@")
        matches = [pid for pid in self.provisions if pid.split("@")[0] == logical
                   and pid.split("@")[1].startswith(rev)]
        require(len(matches) == 1, f"extremo ambiguo o ausente: {prefix}")
        return matches[0]

    def extract(self, label, path, start, end, authority, topics, rev=BASE):
        lines = self.sources.blob(rev, path).splitlines(keepends=True)
        require(1 <= start <= end <= len(lines), f"intervalo inválido: {path}:{start}-{end}")
        quote = "".join(lines[start-1:end]).rstrip("\r\n")
        cid = self.cite(label, rev, path, quote, authority)
        for topic in topics.split():
            self.sources_by_topic[topic].append(cid)
        return cid

    def evidence(self):
        for name, start, end, topics in [
            ("region-D76",97,106,"paginacion reserva selector"),
            ("argumentos-retiro",173,177,"retirada"),
            ("precondicion-cerrojo",188,191,"medicion"),
            ("cierre-dual",319,326,"medicion"), ("retiro-spec",327,331,"retirada"),
            ("bytes-liberados",332,334,"limites"), ("selector-spec",335,336,"selector"),
            ("minimo-spec",337,338,"reserva"), ("medida-imagen",339,341,"medicion"),
            ("limites-spec",342,346,"limites"), ("bloque-ldt",347,349,"paginacion"),
            ("repeticion",350,357,"selector medicion"), ("desvio-entorno",358,364,"limites medicion"),
        ]:
            self.extract(name, SPEC, start, end, "approved_spec", topics)
        self.extract("control-ldtd", "test/s0/ldtd/reglas.txt", 1, 19, "evidence", "limites medicion")
        self.extract("normalizador-s0", "scripts/s0-compare.py", 20, 33, "implementation", "medicion")
        self.extract("objetos-comprometidos", RAW+"2026-11-17/LDTD.TXT", 65, 82, "evidence", "limites")
        self.extract("condiciones-prueba", "test/h6b/README.md", 1, 21, "evidence", "medicion")
        self.extract("condicion-selector", "docs/fuentes.md", 179, 179, "evidence", "selector")
        self.extract("fixture-entorno", "test/fixtures/s0/LDTD.txt", 82, 88, "evidence", "medicion limites")
        self.extract("ldt2", RAW+"2026-11-16b/LDT2.TXT", 3, 58, "evidence", "limites")
        self.extract("regla-escritores", "docs/reglas-arquitectura.toml", 179, 181, "normative", "retirada",
                     full(self.sources, "2c89dbc"))
        self.extract("operacion-retiro", "docs/reglas-arquitectura.toml", 189, 199, "normative", "retirada")
        self.extract("bitacora-bugs", "docs/sesiones/2026-11-02.md", 421, 423, "historical", "atribucion")
        self.extract("ficha-001", "docs/revision-bugs/componentes/os2exec.md", 3, 5, "historical", "atribucion")
        review = full(self.sources, "e085c1c")
        self.extract("cierre-008", "docs/revision-bugs/cierre-bug008-2026-11-13.md", 1, 5, "evidence", "atribucion", review)
        self.extract("verificacion-008", "docs/revision-bugs/cierre-bug008-2026-11-13.md", 29, 35,
                     "evidence", "atribucion", review)
        self.extract("alcance-008", "docs/revision-bugs/cierre-bug008-2026-11-13.md", 55, 58, "evidence", "atribucion")
        self.runs = []
        for day in ["17", "17b", "18"]:
            directory = RAW + "2026-11-" + day + "/"
            path = directory + "RECOLECCION.txt"
            manifest = self.sources.blob(BASE, path)
            cid = self.extract("manifiesto-"+day, path, 1, len(manifest.splitlines()), "evidence", "selector medicion limites")
            match = re.search(r"binario=LDTD.EXE sha256=([0-9a-f]{64}) commit=([0-9a-f]+)", manifest)
            require(match, "manifiesto LDTD incompleto")
            binary_commit = full(self.sources, match[2])
            require(self.sources.ancestor(binary_commit, BASE), "versión de sonda ajena al corte")
            runs = []
            for file, n in re.findall(r"^salida=(\S+) lineas=(\d+)", manifest, flags=re.M):
                blob = git(self.sources, "show", BASE+":"+directory+file)
                lines = blob.decode().splitlines()
                require(len(lines) == int(n), f"conteo inválido para {file}")
                token = day + ("-segunda" if "SEGUNDA" in file else "")
                for field in [".sldt selector=", ".hilo2 sldt=", ".hilo3 sldt="]:
                    positions = [i for i,s in enumerate(lines,1) if field in s]
                    if day == "17" and not positions:
                        continue
                    require(len(positions) == 1, "falta observación individual de SLDT")
                    context = field.split()[0].removeprefix(".")
                    self.extract("sldt-"+token+"-"+context,
                                 directory+file, positions[0], positions[0], "evidence", "selector")
                if day == "17b" and file == "LDTD.TXT":
                    self.extract("entorno-arcaos", directory+file, 83, 91, "evidence", "limites")
                runs.append(dict(path=directory+file, lines=len(lines), sha256=hashlib.sha256(blob).hexdigest()))
            require(len(runs) == (1 if day == "17" else 2) and len({x["sha256"] for x in runs}) == 1,
                    "pareja de corrida incompleta o distinta")
            self.runs.append(dict(manifest=cid, binary_sha256_declared=match[1], binary_commit=binary_commit, outputs=runs))
        self.verify_fixture()

    def verify_fixture(self):
        # Execute the pinned normalizer with a private copy of its pinned input and rules.
        import subprocess
        with tempfile.TemporaryDirectory() as tmp:
            temp = Path(tmp)
            rules = temp / "ldtd"
            rules.mkdir()
            for path, dest in [("scripts/s0-compare.py", temp/"normalizar.py"),
                               ("test/s0/ldtd/reglas.txt", rules/"reglas.txt"),
                               (self.runs[-1]["outputs"][0]["path"], temp/"LDTD.TXT")]:
                dest.write_bytes(git(self.sources, "show", BASE+":"+path))
            result = subprocess.run([sys.executable, "-B", str(temp/"normalizar.py"), "--reglas", str(temp),
                                     "--normalizar", str(temp/"LDTD.TXT")], capture_output=True)
            fixture = git(self.sources, "show", BASE+":test/fixtures/s0/LDTD.txt")
            require(result.returncode == 0 and result.stdout == fixture,
                    "la normalización fijada no reproduce el fixture: " + result.stderr.decode())
            self.fixture = dict(path="test/fixtures/s0/LDTD.txt", lines=len(fixture.splitlines()),
                                sha256=hashlib.sha256(fixture).hexdigest())

    def relations(self):
        for a,b,kind,scopes in EDGES:
            origin, target = self.resolve(a), self.resolve(b)
            identity = "\n".join([origin, target, kind, *sorted(scopes.split())]).encode()
            rid = "cambio-" + hashlib.sha256(identity).hexdigest()[:20]
            self.edges.append(dict(id=rid, type=kind, origin=origin, target=target,
                                   scopes=scopes.split(), extent="partial", provenance="explicit", validation="accepted",
                                   citation=self.provisions[origin]["citation"]))
        # D-278(2) names D-275 as a whole, without assigning the old GDT selector to D-275(4).
        selector = self.resolve("D-278/selector-ldt")
        self.edges.append(dict(id="selector-antecedente", type="related_to", origin=selector, target="D-275",
                               citation=self.provisions[selector]["citation"], provenance="explicit", validation="accepted"))
        for point, excerpt, declaration in [
            ("D-275/medicion-tiles@5828ac6", "ldt2", "texto-D-275-medicion-tiles-5828ac6"),
            ("D-278/limites-descriptores@475fa2b", "entorno-arcaos", "texto-D-278-limites-descriptores-475fa2b"),
            ("D-278/selector-ldt", "sldt-17-sldt", "condicion-selector"),
        ]:
            evidence = "evidencia-" + excerpt
            self.entity(evidence, "evidence", excerpt, "observed")
            self.edges.append(dict(id="observado-"+excerpt, type="evidenced_by", origin=self.resolve(point),
                                   target=evidence, citation=declaration, provenance="explicit", validation="accepted"))
        self.entity("A8.2", "rule", "regla-escritores", "approved")
        rule = self.provision("D-277", "retiro", self.citations["regla-escritores"]["commit"],
                              "retirada-hilo", "regla-escritores", "retirada", owner="A8.2")
        self.issues.append(dict(id="A8.2-D278", kind="possible_conflict", severity="blocking", status="open",
                                subjects=[rule,self.resolve("D-277/escritores"),self.resolve("D-278/reserva-tib")],
                                scopes=["retirada-hilo"], reason="A8.2 conserva pila y bloque; D-278 (3) retira solo la pila.",
                                citation="operacion-retiro"))
        self.entity("BUG-001", "bug", "ficha-001", "fixed")
        self.entity("BUG-008", "bug", "cierre-008", "closed")
        self.issues.append(dict(id="BUG001-BUG008", kind="incomplete_source", severity="review_required", status="open",
                                subjects=["BUG-001", "BUG-008"], scopes=["atribucion-verificacion"],
                                reason="La bitácora agrupa ambos. El informe individual verifica y cierra BUG-008. "
                                       "Para BUG-001 falta respaldo individual para esos dos actos.", citation="bitacora-bugs"))
        self.events = {}
        for name, rev, path, first, last in [
            ("BUG-001", "3896fbd", "lib/os2exec/README.md", 40, 40),
            ("BUG-008", "9c48bfc", "servers/objects/README.md", 50, 53),
        ]:
            commit = full(self.sources, rev)
            subject = git(self.sources, "show", "-s", "--format=%s", commit).decode().strip()
            require(name in subject and self.sources.ancestor(commit, BASE), "falta el commit de corrección")
            cid = self.extract("fix-" + name, path, first, last, "implementation", "atribucion", commit)
            self.bug_event(name, cid, "implementation", "implements")
            self.events[name] = {"implementation": {"commit":commit, "subject":subject, "citation":cid},
                                 "verification":None, "closure":None}
        self.bug_event("BUG-008", "verificacion-008", "verification", "verifies", "implements-BUG-008")
        self.bug_event("BUG-008", "cierre-008", "closure", "closes", "verifies-BUG-008")
        self.events["BUG-008"].update(verification="verificacion-008", closure="cierre-008")

    def bug_event(self, bug, cid, stage, verb, basis=None):
        self.citations[cid]["attestation"] = {"subject":bug, "stage":stage}
        eid = "evidencia-" + cid
        self.entity(eid, "evidence", cid, "observed")
        edge = dict(id=verb+"-"+bug, type=verb, origin=eid, target=bug, citation=cid,
                    provenance="explicit", validation="accepted")
        if basis:
            edge["basis"] = basis
        self.edges.append(edge)

    def build(self, candidates):
        self.rows()
        self.evidence()
        self.relations()
        batch = dict(schema_version=1, revision=BASE, citations=list(self.citations.values()),
                     entities=list(self.entities.values()), provisions=list(self.provisions.values()),
                     issues=self.issues, relations=self.edges)
        result = validate(batch, self.repo, candidates)
        qualifications = {self.resolve(key+"@"+revision):note for (key,revision),note in QUALIFICATIONS.items()}
        result.update(history=self.history, ldt_runs=self.runs, normalized_fixture=self.fixture,
                      documentary_qualifications=qualifications,
                      bug_evidence=self.events, topics={t:sorted(ids) for t,ids in self.topics.items()},
                      sources_by_topic=dict(self.sources_by_topic))
        return result


def query(doc, topic):
    require(topic in TOPICS, "consulta desconocida")
    batch = doc["batch"]
    provisions = {p["id"]:p for p in batch["provisions"]}
    citations = {c["id"]:c for c in batch["citations"]}
    wanted = set(doc["topics"].get(topic, []))
    subjects = wanted | ({"BUG-001", "BUG-008"} if topic == "atribucion" else set())
    relations = [r for r in batch["relations"] if r["origin"] in subjects or r["target"] in subjects]
    for r in relations:
        wanted.update(p for p in [r["origin"],r["target"]] if p in provisions)
    states = defaultdict(dict)
    for row in doc["indexes"]["provision_scopes"]:
        if row["provision"] in wanted:
            states[row["provision"]][row["scope"]] = row["state"]
    selected = set(doc["sources_by_topic"][topic])
    records = []
    for pid in sorted(wanted):
        p = provisions[pid]
        selected.add(p["citation"])
        record = dict(id=pid, scopes=states[pid], citation=p["citation"], kind=category(p),
                      interpretation={scope: ("sin resolver" if state == "conflict" else "respaldada por texto")
                                      for scope, state in states[pid].items()})
        if pid in doc["documentary_qualifications"]:
            record["qualification"] = doc["documentary_qualifications"][pid]
        records.append(record)
    selected.update(r["citation"] for r in relations)
    evidence_targets = {r["target"] for r in relations if r["type"] == "evidenced_by"}
    selected.update(e["citation"] for e in batch["entities"] if e["id"] in evidence_targets)
    issues = [i for i in batch["issues"] if wanted.intersection(i["subjects"])
              or topic == "atribucion" and "BUG-001" in i["subjects"]]
    selected.update(i["citation"] for i in issues)
    return dict(topic=topic, provisions=records, relations=relations, uncertainties=issues,
                evidence=doc["bug_evidence"] if topic == "atribucion" else {},
                sources=[citations[c] for c in sorted(selected)])


def category(p):
    if p["key"] in {"medicion-cerrojo", "medicion-tiles"}:
        return "medición o condición registrada"
    if p["key"] == "alternativas":
        return "opciones descartadas"
    return "disposición documental"


def history(doc, decision):
    sources = {c["id"]:c for c in doc["batch"]["citations"]}
    return [row | {"source":sources[row["citation"]]} for row in doc["history"] if row["decision"] == decision]


def publish(repo, dest, candidate_path=CANDIDATES):
    from acceptance import ORACLE, assess
    require(dest.resolve() not in {candidate_path.resolve(), ORACLE.resolve()}, "destino coincide con una entrada")
    if dest.resolve().is_relative_to(repo.resolve()) and dest.resolve() != OUTPUT.resolve():
        path = dest.resolve().relative_to(repo.resolve())
        require(not git(Sources(repo), "ls-files", "--", str(path)), "el destino es otra fuente versionada")
    pilot = Pilot(repo)
    result = pilot.build(read_json(candidate_path))
    assess(result, pilot.sources)
    atomic_json(dest, result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    build = commands.add_parser("build")
    build.add_argument("--output", type=Path, default=OUTPUT)
    build.add_argument("--candidates", type=Path, default=CANDIDATES)
    command = commands.add_parser("query")
    command.add_argument("topic", choices=TOPICS)
    historical = commands.add_parser("history")
    historical.add_argument("decision", choices=LAYOUT)
    commands.add_parser("evaluate")
    args = parser.parse_args()
    try:
        if args.command == "build":
            publish(ROOT, args.output, args.candidates)
        elif args.command == "query":
            print(json.dumps(query(read_json(OUTPUT), args.topic), ensure_ascii=False, indent=2))
        elif args.command == "history":
            print(json.dumps(history(read_json(OUTPUT), args.decision), ensure_ascii=False, indent=2))
        else:
            from acceptance import assess
            print(json.dumps(assess(read_json(OUTPUT), Sources(ROOT)), ensure_ascii=False, indent=2))
    except (ValueError, OSError) as error:
        parser.exit(1, f"T0-R3-B: {error}\n")
