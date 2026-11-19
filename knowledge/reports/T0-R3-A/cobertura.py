"""Reproduce R3-A tables on stdout from the accepted Git objects."""
import csv
import hashlib
import io
import json
import re
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import PurePosixPath

R2 = "59e13744c91d1d16429e19876d60b2c062ec7ae1"
BASE = "28c3608688ddc9df467828ae3b99958f97ef2553"


def git(*args, data=None):
    return subprocess.run(["git", "--no-replace-objects", *args], input=data,
                          check=True, capture_output=True).stdout


def pending(path):
    name = path.name.lower()
    if name.startswith("recoleccion"):
        return "manifiesto de corrida"
    if name.endswith(".exe"):
        return "ejecutable de prueba"
    if name.endswith((".hex", ".bin")):
        return "muestra de bytes"
    if name.endswith(".tsv") or name.startswith(("dllscan", "doscall1-ordinales", "os2386-l")):
        return "inventario de importaciones o exportaciones"
    if name.endswith(".py"):
        return "lector de importaciones"
    if any(s in name for s in (".lxdump.", ".wdump.", "lxdump-", "dmpobj", "fixup", ".imports.", ".wlib.")):
        return "volcado de estructura"
    if path.parts[:2] == ("test", "fixtures"):
        return "referencia normalizada"
    if path.parts[2] == "s0":
        return "salida de sonda"
    if "serial" in name or "com1" in name or "com2" in name:
        return "registro serie"
    if name.startswith(("compare-", "metricas-", "mutacion")):
        return "resultado de calidad"
    if name == "version.txt":
        return "version del entorno"
    return "resultado de ejecucion"


def excluded(path):
    name = path.name
    if name.endswith("-LEEME.TXT"):
        return "condiciones de la prueba"
    if name.endswith("-exceptions.txt"):
        return "lista de excepciones"
    if name in {"reglas.txt", "reglas-comparacion.txt"}:
        return "regla de comparacion"
    if name == "exportaciones.txt":
        return "alcance de sonda"
    if name == "criticos.txt":
        return "alcance N3 diferido"
    if path.parts[0] == "kernel":
        return "gitlink"
    if path.parts[0] == "knowledge":
        return "metodo T0"
    if path.suffix == ".svg":
        return "diagrama"
    if name == "CMakeLists.txt" or path.suffix in {".mk", ".cmake", ".lnk"} or name in {
        ".gitignore", ".gitmodules", "Makefile", "Dockerfile"
    }:
        return "configuracion"
    if path.parts[0] == "test":
        return "implementacion de prueba"
    if path.parts[0] in {"scripts", "tools"}:
        return "herramienta"
    return "implementacion"


def main(mode):
    extraction = json.loads(git("show", R2 + ":knowledge/records/T0-R2/extraction.json"))
    assert extraction["batch"]["revision"] == BASE
    output = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
    if mode == "decisiones":
        output.writerow(["id", "linea_en_corte", "perfil", "marcas", "redacciones_R2", "enmiendas_en_corte"])
        register = git("show", BASE + ":docs/decisiones.md").decode().splitlines()
        versions = Counter(r["decision"] for r in extraction["decision_rows"])
        pending_ids = {e["detail"] for e in extraction["exceptions"] if e["kind"] == "dispositions_pending"}
        seen = set()
        for n, line in enumerate(register, 1):
            m = re.match(r"^\| (D-\d+) \| (.*) \| [^|]* \|$", line)
            if not m or m[1] not in pending_ids:
                continue
            assert m[1] not in seen
            marks = [int(v) for v in re.findall(r"(?:^|(?<=\. ))\((\d+)\) ", m[2])]
            if len(marks) >= 2 and marks == list(range(1, len(marks)+1)):
                kind = "secuencia"
            elif re.search(r"\(\d+\)", m[2]):
                kind = "numeros ambiguos"
            else:
                kind = "prosa"
            output.writerow([m[1], n, kind, ",".join(map(str, marks)), versions[m[1]],
                             sum(s.startswith(f"| {m[1]} (") for s in register)])
            seen.add(m[1])
        assert seen == pending_ids and len(seen) == 277
        return

    tree = {}
    for item in git("ls-tree", "-rz", BASE).rstrip(b"\0").split(b"\0"):
        meta, path = item.decode().split("\t", 1)
        tree[path] = meta.split()[1:]
    rows = [r for r in extraction["inventory"] if r["state"] in {"pending", "excluded"}]
    assert Counter(r["state"] for r in rows) == {"pending": 335, "excluded": 591}
    assert len({r["path"] for r in rows}) == 926
    ids = sorted({r["object"] for r in rows if tree[r["path"]][0] == "blob"})
    stream = io.BytesIO(git("cat-file", "--batch", data="".join(i+"\n" for i in ids).encode()))
    blobs = {}
    for oid in ids:
        actual, kind, size = stream.readline().split()
        data = stream.read(int(size))
        assert actual.decode() == oid and kind == b"blob" and stream.read(1) == b"\n"
        assert hashlib.sha1(b"blob "+size+b"\0"+data).hexdigest() == oid
        blobs[oid] = data
    cites = defaultdict(set)
    for r in extraction["references"]:
        if r["target"] and r["source"]["commit"] == BASE and r["source"]["path"].startswith(
            ("docs/decisiones.md", "docs/specs/", "docs/contratos/", "docs/fuentes.md")
        ):
            cites[r["target"]].add(f"{r['source']['path']}:{r['source']['line']}")
    output.writerow(["estado_R2", "ruta", "objeto", "bytes", "clase", "prioridad", "motivo_R2",
                     "ids_D_literales_en_blob", "citas_directas_R2_al_corte"])
    for row in sorted(rows, key=lambda r: r["path"]):
        path = PurePosixPath(row["path"])
        oid = row["object"]
        assert tree[str(path)][1] == oid
        data = blobs.get(oid)
        kind = pending(path) if row["state"] == "pending" else excluded(path)
        references = sorted(cites[str(path)])
        priority = "por subsistema"
        if kind in {"regla de comparacion", "lista de excepciones"}:
            priority = "control obligatorio en su ambito"
        elif str(path) in {"scripts/s0-compare.py", "scripts/test-h6b.sh",
                           "test/h6b/CMakeLists.txt", "test/s0/ldt/ldt.c", "test/s0/ldt/ldtasm.asm"}:
            priority = "piloto LDT"
        elif kind in {"alcance de sonda", "condiciones de la prueba"}:
            priority = "condicion de evidencia en su ambito"
        elif ("2026-11-16b" in path.parts or path.name.upper().startswith("LDTD")
              or ("2026-11-17" in str(path) or "2026-11-18" in str(path)) and path.name.startswith("RECOLECCION")):
            priority = "piloto LDT"
        elif kind in {"metodo T0", "gitlink", "alcance N3 diferido", "ejecutable de prueba", "diagrama"}:
            priority = "diferible para el piloto"
        if data == b"":
            kind += " (vacio)"
        ids_in_text = set()
        if data and b"\0" not in data and path.suffix.lower() not in {".exe", ".bin"}:
            ids_in_text.update(re.findall(rb"\bD-\d+\b", data))
        output.writerow([row["state"], path, oid, len(data) if data is not None else "", kind, priority,
                         row["rule"], ",".join(x.decode() for x in sorted(ids_in_text)), ",".join(references) or "-"])


if __name__ == "__main__":
    if sys.argv[1:] not in (["archivos"], ["decisiones"]):
        sys.exit("Uso: cobertura.py archivos|decisiones")
    main(sys.argv[1])
