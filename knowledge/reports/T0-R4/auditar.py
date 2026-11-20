"""Reproduce the documentary audit and the isolated naming-check experiment."""
import argparse
import csv
import hashlib
import io
import json
import re
import subprocess
import sys
import tempfile
import tomllib
import zipfile
from collections import Counter, defaultdict
from functools import lru_cache
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PILOT = "70632a5948a7a0371f751b18a1060e949d401c05"
BASE = "28c3608688ddc9df467828ae3b99958f97ef2553"
REGISTER = "docs/decisiones.md"
REPORT = HERE / "auditoria.json"
DECISIONS = {"D-205", "D-211", "D-275", "D-277", "D-278"}
S0 = "docs/investigacion/s0/"
OUTPUT = "knowledge/records/T0-R3-B/ldt.json"


def ensure(condition, message):
    if not condition:
        raise ValueError(message)


def git(*args):
    return subprocess.check_output(["git", "--no-replace-objects", "-C", str(ROOT), *args])


@lru_cache(maxsize=256)
def source(revision, path):
    return git("show", f"{revision}:{path}").decode()


def table(name):
    with (HERE / name).open(encoding="utf-8") as stream:
        return list(csv.DictReader(stream, delimiter="\t"))


def keyed(rows, field):
    result = {r[field]: r for r in rows}
    ensure(len(result) == len(rows), f"identidad repetida en {field}")
    return result


def matches(short, full):
    name, _, rev = full.partition("@")
    expected, _, prefix = short.partition("@")
    return name == expected and rev.startswith(prefix)


def original_history(doc, cites):
    # Independently reconstruct the register from integrated Git history, not from R2.
    changed = {}
    previous = {}
    commits = git("log", "--first-parent", "--reverse", "--format=%H", BASE, "--", REGISTER).decode().splitlines()
    for rev in commits:
        current = {}
        for line, text in enumerate(source(rev, REGISTER).splitlines(), 1):
            m = re.match(r"^\| (D-\d+) \| ", text)
            if m and m[1] in DECISIONS:
                key = m[1]
                ensure(key not in current, "dos filas principales")
                current[key] = text
                if previous.get(key) != text:
                    changed[key, rev] = (line, text)
        ensure(previous.keys() <= current.keys(), "baja histórica en el piloto")
        previous = current
    index = {(r["decision"], r["revision"]): r for r in doc["history"]}
    ensure(len(index) == len(doc["history"]) and index.keys() == changed.keys(), "diferencias en historia")
    provisions = keyed(doc["batch"]["provisions"], "id")
    result = []
    for key, (line, text) in changed.items():
        row = index[key]
        citation = cites[row["citation"]]
        ensure(row["line"] == line and citation["quote"] == text and citation["commit"] == key[1]
               and citation["path"] == REGISTER and row["status"] == text.rsplit("|",2)[1].strip(),
               "fila, revisión o estado histórico incorrectos")
        pieces = []
        for w in row["witnesses"]:
            segment = provisions[w["canonical"]]
            quote = cites[segment["citation"]]["quote"]
            begin = w["column"]-1
            ensure(text[begin:begin+w["length"]] == quote and
                   w["id"] == f"{key[0]}/{segment['key']}@{key[1]}", "testigo histórico incorrecto")
            pieces.append(quote)
        ensure(" ".join(pieces) == text.split("|")[2].strip(), "pérdida de texto histórico")
        result.append(dict(decision=key[0], commit=key[1], linea=line, estado_literal=row["status"],
                           cita=row["citation"], tramos=len(pieces)))
    return result


def citations_and_states(doc):
    batch = doc["batch"]
    cites = keyed(batch["citations"], "id")
    history = original_history(doc, cites)
    uses = defaultdict(list)
    for section in ["entities", "provisions", "relations", "issues"]:
        for row in batch[section]:
            uses[row["citation"]].append(f"{section}/{row['id']}")
    for row in doc["history"]:
        uses[row["citation"]].append("history/"+row["decision"])
    for topic, ids in doc["sources_by_topic"].items():
        for cid in ids:
            uses[cid].append("query/"+topic)

    notes = keyed(table("evidencia.tsv"), "cita")
    readings = keyed(table("lecturas.tsv"), "clave")
    states = {(s["provision"], s["scope"]): s["state"] for s in doc["indexes"]["provision_scopes"]}
    scope_audit = []
    used_readings = set()
    for row in batch["provisions"]:
        pid = row["id"]
        reading, = [v for k,v in readings.items() if matches(k,pid)]
        used_readings.add(reading["clave"])
        expected = dict(word.split(":") for word in reading["estados_por_ambito"].split())
        ensure(set(expected) == set(row["scopes"]), f"ámbitos sin auditar: {pid}")
        for scope, outcome in expected.items():
            observed = states[pid, scope]
            scope_audit.append(dict(id=pid, ambito=scope, publicado=observed, lectura_R4=outcome))
        # The external rule has its own independent reading as a citation as well.
        if row["owner"] != "A8.2":
            notes[row["citation"]] = dict(dictamen=reading["dictamen"],
                                          afirmacion_y_limite=reading["lectura_del_original"])
    ensure(len(scope_audit) == len(states) and used_readings == readings.keys(), "cobertura de disposiciones")
    for r in history:
        notes[r["cita"]] = dict(dictamen="redaccion",
                                afirmacion_y_limite=f"Fila íntegra de {r['decision']}, estado literal {r['estado_literal']}.")
    for run in doc["ldt_runs"]:
        cid = run["manifest"]
        for output in run["outputs"]:
            raw = git("show", BASE+":"+output["path"])
            ensure(hashlib.sha256(raw).hexdigest() == output["sha256"] and
                   len(raw.splitlines()) == output["lines"], "captura distinta del manifiesto del piloto")
        notes[cid] = dict(dictamen="procedencia",
                          afirmacion_y_limite="El manifiesto atribuye el binario y enumera las salidas. "
                          "El SHA del ejecutable es declarado, el de las capturas se recalculó.")
    for cid, c in cites.items():
        if cid.startswith("sldt-"):
            # Distinguish the main thread, new thread and acquisition in the statement itself.
            m = re.fullmatch(r"S0 LDTD\.(sldt selector|hilo[23] sldt)=0x1528", c["quote"])
            ensure(m and c["path"].endswith(".TXT"), "evidencia SLDT inesperada")
            notes[cid] = dict(dictamen="observacion",
                              afirmacion_y_limite=f"{m[1]} vale 0x1528 en esta salida concreta. "
                              "La estabilidad requiere cotejar hilos y corridas.")
    ensure(notes.keys() == cites.keys(), "faltan dictámenes de cita")
    result = []
    for cid, c in sorted(cites.items()):
        text = source(c["commit"], c["path"])
        quote = c["quote"]
        ensure(text.count(quote) == 1 and uses[cid], f"cita ausente, ambigua o sin uso: {cid}")
        offset = text.index(quote)
        result.append(dict(id=cid, ruta=c["path"], commit=c["commit"], autoridad=c["authority"],
                           linea=text.count("\n",0,offset)+1, usos=sorted(uses[cid]),
                           dictamen=notes[cid]["dictamen"], lectura=notes[cid]["afirmacion_y_limite"]))
    return history, result, scope_audit


def review_edges(doc):
    rows = doc["batch"]["relations"]
    results = []
    for review in table("relaciones.tsv"):
        edge, = [r for r in rows if r["type"] == review["tipo"] and matches(review["origen"],r["origin"])
                 and matches(review["destino"],r["target"])]
        results.append(edge | {"lectura_R4":review["lectura"]})
    ensure(len(results) == len(keyed(results, "id")) == len(rows), "relaciones sin revisar")
    return results


def kal42(temp):
    # Run the original checker with its entire original exception list. Including
    # that tracked list in stdin satisfies the check for unused exceptions.
    names = "scripts/kal42-exceptions.txt"
    checker = temp/"scripts/check_kal42.py"
    equivalence = next(l for l in source(BASE,"docs/specs/SK.md").splitlines() if "`kal42_boot()` |" in l)
    original, renamed = re.findall(r"`([a-z_0-9]+)\(\)`", equivalence)[:2]
    path = Path("knowledge/testigo.json")
    cases = {}
    for case, location, word, expected in [
        ("control_actual",path,renamed,0), ("cita_historica",path,original,1),
        ("control_documental",Path("docs/testigo.json"),original,0),
        ("control_codigo",Path("lib/testigo.c"),original,1),
    ]:
        file = temp/location
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text((json.dumps({"quote":word}) if location.suffix == ".json" else f"void {word}(void);")+"\n")
        result = subprocess.run([sys.executable,"-I",str(checker),"names",names],cwd=temp,capture_output=True,
                                input=(names+"\0"+str(location)+"\0").encode())
        ensure(result.returncode == expected and (not expected or str(location).encode() in result.stdout
               and word.encode() in result.stdout), f"resultado kal42 inesperado en {case}")
        cases[case] = dict(ruta=str(location), salida=result.returncode)
        file.unlink()
    # Classify every offending value in R2 and check the actual historical substring.
    prefix = original.removesuffix("boot")
    illegal = re.compile("(?:"+re.escape(prefix)+"|"+re.escape(prefix.upper())+r")\w*")
    allowed = set(re.findall(r"^(\w+)\s+#", (temp/names).read_text(),re.M))
    r2 = json.loads(source(PILOT,"knowledge/records/T0-R2/extraction.json"))
    fields = Counter()
    words = set()
    def visit(value, parts, parent):
        if isinstance(value, dict):
            for key,item in value.items():
                visit(item,parts+[key],value)
        elif isinstance(value, list):
            for item in value:
                visit(item,parts,parent)
        elif isinstance(value, str):
            found = set(illegal.findall(value))-allowed
            if found:
                locator = parent.get("source", parent)
                text = source(locator["commit"],locator["path"])
                ensure(value in text, "el valor denunciado no es texto original")
                fields["/".join(parts)] += 1
                words.update(found)
    visit(r2,[],{})
    pathname = "knowledge/records/T0-R2/extraction.json"
    actual = subprocess.run([sys.executable,"-I",str(checker),"names",names],cwd=temp,capture_output=True,
                            input=(names+"\0"+pathname+"\0").encode())
    ensure(actual.returncode == 1 and actual.stdout.decode().strip() ==
           f"kal42: {pathname} usa {' '.join(sorted(words))}", "hallazgos distintos del verificador original")
    return dict(casos=cases, nombres_distintos=len(words), campos_con_hallazgos=dict(sorted(fields.items())),
                fuente_minima="docs/specs/SK.md:44")


def cli(snapshot, *args):
    return json.loads(subprocess.check_output([sys.executable, "-B", str(snapshot/"knowledge/pilot/ldt.py"),
                                               *args],cwd=snapshot))


# Per-question importance relative to the architectural question, not total file count.
EXTRA = {
    "limites": {
        S0+"2026-11-16b/LDT2.TXT":"útil para límites por tile, extracto incompleto",
        S0+"2026-11-17/RECOLECCION.txt":"trazabilidad del pedido de 5000 bytes",
        S0+"2026-11-17b/RECOLECCION.txt":"trazabilidad de la revisión del entorno",
        S0+"2026-11-18/RECOLECCION.txt":"diferible si solo se consulta el cambio del entorno",
        "test/fixtures/s0/LDTD.txt":"expectativa normalizada, complementaria a la captura cruda",
    },
    "selector": {
        S0+"2026-11-17/LDTD.TXT":"útil para la observación inicial, insuficiente para estabilidad",
        S0+"2026-11-17/RECOLECCION.txt":"diferible si ya se identifica la observación inicial",
        S0+"2026-11-17b/LDTD.TXT":"necesaria para atribuir el cumplimiento a la segunda campaña",
        S0+"2026-11-17b/LDTD-SEGUNDA.TXT":"necesaria para contrastar dos ejecuciones de esa campaña",
        S0+"2026-11-17b/RECOLECCION.txt":"trazabilidad de esa pareja y binario",
        S0+"2026-11-18/RECOLECCION.txt":"trazabilidad de repetición posterior, complementaria",
    },
    "medicion": {
        S0+"2026-11-17/RECOLECCION.txt":"procedencia de la primera campaña, sin tiempos",
        S0+"2026-11-17b/RECOLECCION.txt":"procedencia de la segunda campaña, sin tiempos",
        S0+"2026-11-18/RECOLECCION.txt":"procedencia del cierre dual, sin tiempos",
    }
}

# Independent discriminators from complete primary sources. Record misses as audit findings.
PROBES = [
    ("limites",S0+"2026-11-16b/LDT2.TXT","c100_t1 lsl=0x00008FFF"),
    ("limites",S0+"2026-11-17b/LDTD.TXT","entorno comprometido=0x00000A37"),
    ("selector",S0+"2026-11-17b/LDTD-SEGUNDA.TXT","hilo3 sldt=0x1528"),
    ("retirada","docs/reglas-arquitectura.toml",'function = "ldt_escribir_tiles"'),
    ("retirada","docs/specs/H6b.md","Si `DosExit` no se puede enviar"),
    ("paginacion",REGISTER,"«supervisor» solo habilita los accesos implícitos de la CPU a la GDT"),
    ("reserva",REGISTER,"las demás páginas se cargan a la reserva crítica cuando se usan"),
    ("medicion","docs/specs/H6b.md","los hilos de un proceso tienen la misma prioridad"),
    ("atribucion","docs/revision-bugs/cierre-bug008-2026-11-13.md","No cambia el estado de los demás hallazgos"),
]


def recovery(snapshot, states, edges):
    oracle = tomllib.loads(source(PILOT,"knowledge/reports/T0-R3-B/referencia.toml"))
    results = {}
    notes = {(r["consulta"],int(r["numero"])):r["que_acredita_y_que_falta"] for r in table("testigos.tsv")}
    for topic, expected in oracle.items():
        packet = cli(snapshot,"query",topic)
        sources = packet["sources"]
        required_paths = {w[0] for w in expected["testigos"]}
        found_paths = {r["path"] for r in sources}
        ensure(found_paths-required_paths == EXTRA.get(topic,{}).keys(), f"complementos distintos en {topic}")
        witnesses = []
        for i, (path, literal, *version) in enumerate(expected["testigos"],1):
            rev = version[0] if version else BASE
            blob = source(rev,path)
            hits = [r["id"] for r in sources if r["path"] == path and literal in r["quote"]
                    and (not version or r["commit"].startswith(rev))]
            ensure(literal in blob and hits, f"testigo sin origen o ausente: {literal}")
            witnesses.append(dict(ruta=path, literal=literal, commit=git("rev-parse",rev).decode().strip(),
                                  linea=blob.count("\n",0,blob.index(literal))+1, citas=hits,
                                  apariciones_en_fuente=blob.count(literal), lectura_R4=notes.pop((topic,i))))
        checks = []
        for task,path,needle in PROBES:
            if topic != task:
                continue
            blob = source(BASE,path)
            ensure(needle in blob, "control independiente sin respaldo")
            checks.append(dict(ruta=path, texto=needle, linea=blob.count("\n",0,blob.index(needle))+1,
                               recuperado=any(r["path"]==path and needle in r["quote"] for r in sources)))
        state_checks = []
        for check in expected.get("estados",[]):
            key, scope, wanted = check.split()
            independent, = [s for s in states if matches(key,s["id"]) and s["ambito"] == scope]
            state_checks.append(independent | {"expectativa_R3B":wanted})
        edge_checks = []
        for origin, target, verb, scopes, literal in expected.get("cambios", []):
            edge, = [r for r in edges if r["type"] == verb and matches(origin,r["origin"])
                     and matches(target,r["target"])]
            cite, = [c for c in sources if c["id"] == edge["citation"]]
            ensure(literal in source(cite["commit"],cite["path"]) and literal in cite["quote"] and
                   set(edge["scopes"]) == set(scopes), "expectativa de cambio sin fuente")
            edge_checks.append(dict(id=edge["id"], cita=cite["id"], lectura_R4=edge["lectura_R4"]))
        results[topic] = dict(testigos=witnesses, rutas_obligatorias=sorted(required_paths),
                              complementos=EXTRA.get(topic,{}), controles_R4=checks,
                              expectativas_estado=state_checks, expectativas_cambio=edge_checks)
    ensure(not notes, "testigos de R4 sobrantes")
    return results


def run():
    doc = json.loads(source(PILOT,OUTPUT))
    history, cites, states = citations_and_states(doc)
    edges = review_edges(doc)
    with tempfile.TemporaryDirectory() as directory:
        temp = Path(directory)
        # Only the public entry point of the older release is used to collect query packets.
        archive = git("archive","--format=zip",PILOT,"knowledge","scripts")
        zipfile.ZipFile(io.BytesIO(archive)).extractall(temp)
        queries = recovery(temp, states, edges)
        diagnostic = kal42(temp)
        # Try a weaker but genuine excerpt, in memory, against the actual R3-B gates.
        # Its original document still contains both values; the citation now shows only one.
        sys.path.insert(0,str(temp/"knowledge/pilot"))
        from acceptance import assess
        from storage import Sources
        from validate import validate
        altered = json.loads(source(PILOT,OUTPUT))
        capture, = [c for c in altered["batch"]["citations"] if c["id"] == "entorno-arcaos"]
        capture["quote"] = "S0 LDTD.entorno lsl=0x00000A36"
        validate(altered["batch"], ROOT, json.loads(source(PILOT,"knowledge/records/T0-R3-B/candidates.json")))
        controls = assess(altered,Sources(ROOT))
        ensure(len(controls) == 7 and "0x00000A37" not in capture["quote"], "contraprueba inesperada")
    return dict(piloto=PILOT, corte_documental=BASE, redacciones=history, citas=cites,
                ambitos=states, relaciones=edges, consultas=queries, kal42=diagnostic,
                contraprueba=dict(cita="entorno-arcaos", testigos_aceptados=sum(v["witnesses"] for v in controls.values()),
                                  campo_crudo_omitido="entorno comprometido=0x00000A37"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--publicar", action="store_true", help="Sustituir atómicamente solo el anexo de R4")
    mode.add_argument("--kal42", action="store_true", help="Ejecutar solo el caso mínimo y contrastarlo con R2")
    args = parser.parse_args()
    if args.kal42:
        with tempfile.TemporaryDirectory() as directory:
            temp = Path(directory)
            files = ["scripts/check_kal42.py", "scripts/kal42-exceptions.txt", "knowledge/records/T0-R2/extraction.json"]
            zipfile.ZipFile(io.BytesIO(git("archive","--format=zip",PILOT,*files))).extractall(temp)
            print(json.dumps(kal42(temp),ensure_ascii=False,indent=2))
        sys.exit(0)
    result = run()
    if args.publicar:
        sys.path.insert(0,str(ROOT/"knowledge/validation"))
        from storage import atomic_json
        atomic_json(REPORT,result)
    else:
        data = (json.dumps(result,ensure_ascii=False,sort_keys=True,indent=2)+"\n").encode()
        ensure(data == REPORT.read_bytes(), "el anexo difiere de la auditoría reproducida")
    print("T0-R4: anexo verificado", hashlib.sha256(REPORT.read_bytes()).hexdigest())
