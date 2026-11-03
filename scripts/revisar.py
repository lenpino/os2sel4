#!/usr/bin/env python3
"""Independent review of N3 (Spec SQ, R7; D-234): runs Codex in read-only mode
over an isolated copy of the code, checks that it read nothing outside it,
validates its JSON against the fixed schema and writes docs/revisiones/<spec>.md.

Usage: revisar.sh [--agregar ARCHIVO]... [--sembrar] SPEC INICIAL FINAL PASADA [MODELO]
PASADA is mecanica (the whole diff), fondo (the critical files the diff touches,
plus --agregar) or completo (all the critical files, no diff). It runs on macOS,
where Codex is; the tests replace it with a stub through $CODEX_BIN.
"""

import argparse
import fnmatch
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import tomllib
from datetime import date
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROMPT = "docs/prompts/revision-codigo.md"
ESQUEMA = "docs/revisiones/esquema-hallazgos.json"
CRITICOS = "docs/revisiones/criticos.txt"
# Left out of the isolated copy: notes of the implementation, the other prompts, build output and the
# instructions for the implementing agent. The reviewer prompt is added back.
EXCLUIDOS = ("docs/sesiones", "docs/prompts", "out", "CLAUDE.md")
# Binaries Codex may name by absolute path.
BIN_PERMITIDOS = ("/bin/", "/usr/bin/", "/usr/local/bin/", "/opt/homebrew/bin/", "/dev/null", "/dev/stdin")

# Defect planted by --sembrar: a release dropped in an error path of mapeo_pagina.
SEMILLA = {
    "archivo": "servers/memory/mapeo.c",
    "viejo": '        pres_soltar(k);\n        memoria_error("mapear frame", err);',
    "nuevo": '        memoria_error("mapear frame", err);',
    "funcion": "enum os_status mapeo_pagina(",
}


class Falla(Exception):
    pass


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


# --- Previous checks ----------------------------------------------------------------------

def comprobar_previas(repo):
    """Fails on an AGENTS.md in the repository or in an ancestor, or on changes not committed."""
    repo = Path(repo).resolve()
    for d in [repo, *repo.parents]:
        if (d / "AGENTS.md").exists():
            raise Falla(f"existe {d / 'AGENTS.md'}: Codex lo leería como instrucciones (D-234)")
    out = run(["git", "status", "--porcelain"], cwd=repo)
    if out.returncode != 0:
        raise Falla("git status falló: " + out.stderr.strip())
    # The reports themselves (docs/revisiones/) are written between passes and committed later.
    sucios = [ln for ln in out.stdout.splitlines() if not ln[3:].startswith("docs/revisiones/")]
    if sucios:
        raise Falla("hay cambios sin commit; la revisión es de un commit: " + sucios[0].strip())
    ags = run(["git", "ls-files", "*AGENTS.md"], cwd=repo).stdout.strip()
    if ags:
        raise Falla("el repositorio versiona un AGENTS.md: " + ags)


def numeros(version):
    """(0, 166, 0) from «0.166.0»; None if it is not a dotted version."""
    m = re.fullmatch(r"(\d+)\.(\d+)\.(\d+)", version or "")
    return tuple(map(int, m.groups())) if m else None


def comprobar_version(repo, codex):
    """Accepts the minimum version of toolchain.lock or a later one (D-241); returns (lock, version used)."""
    lock = tomllib.loads((Path(repo) / "toolchain.lock").read_text())["codex"]
    out = run([codex, "--version"])
    version = out.stdout.split()[-1] if out.returncode == 0 and out.stdout.split() else None
    minima = lock["cli"]["minimum"]
    if numeros(version) is None or numeros(version) < numeros(minima):
        raise Falla(f"Codex CLI {version}; toolchain.lock pide {minima} o posterior (D-241)")
    return lock, version


# --- Isolated directory -------------------------------------------------------------------

def archivos_criticos(repo, commit):
    patrones = [ln.strip() for ln in (Path(repo) / CRITICOS).read_text().splitlines()
                if ln.strip() and not ln.startswith("#")]
    tracked = run(["git", "ls-tree", "-r", "--name-only", commit], cwd=repo).stdout.split("\n")
    return sorted(f for f in tracked if f and any(fnmatch.fnmatchcase(f, p) for p in patrones))


def archivos_del_diff(repo, ini, fin):
    out = run(["git", "diff", "--name-only", "--diff-filter=AM", f"{ini}..{fin}"], cwd=repo)
    if out.returncode != 0:
        raise Falla("git diff falló: " + out.stderr.strip())
    return sorted(f for f in out.stdout.split("\n") if f)


def seleccionar(repo, ini, fin, pasada, agregar):
    """Files of revision/archivos.txt for the pass."""
    if pasada == "mecanica":
        return archivos_del_diff(repo, ini, fin)
    criticos = archivos_criticos(repo, fin)
    if pasada == "completo":
        return criticos
    tocados = set(archivos_del_diff(repo, ini, fin))
    return sorted({f for f in criticos if f in tocados} | set(agregar))


def armar_directorio(repo, spec, ini, fin, pasada, agregar):
    """Copy of the tree at fin plus revision/; returns (directory, files)."""
    repo = Path(repo)
    dest = Path(tempfile.mkdtemp(prefix="revisar-", dir="/tmp")).resolve()
    home = Path.home().resolve()
    if home == dest or home in dest.parents:
        raise Falla(f"el directorio temporal {dest} está bajo $HOME")
    tar = subprocess.run(f"git archive {fin} | tar -x -C {dest}", shell=True, cwd=repo, capture_output=True, text=True)
    if tar.returncode != 0:
        raise Falla("git archive falló: " + tar.stderr.strip())
    for ex in EXCLUIDOS:
        p = dest / ex
        shutil.rmtree(p) if p.is_dir() else p.unlink(missing_ok=True)
    (dest / PROMPT).parent.mkdir(parents=True, exist_ok=True)
    shutil.copy(repo / PROMPT, dest / PROMPT)
    rev = dest / "revision"
    rev.mkdir()
    if pasada != "completo":
        diff = run(["git", "diff", f"{ini}..{fin}"], cwd=repo)
        (rev / "diff.patch").write_text(diff.stdout)
    spec_md = run(["git", "show", f"{fin}:docs/specs/{spec}.md"], cwd=repo)
    (rev / "spec.md").write_text(spec_md.stdout if spec_md.returncode == 0 else f"(no hay docs/specs/{spec}.md)\n")
    archivos = seleccionar(repo, ini, fin, pasada, agregar)
    (rev / "archivos.txt").write_text("".join(f + "\n" for f in archivos))
    (rev / "pasada.txt").write_text("mecanica\n" if pasada == "mecanica" else "fondo\n")
    shutil.copy(repo / ESQUEMA, rev / "esquema.json")
    return dest, archivos


def sembrar(dest):
    """Plants the defect in the copy; returns the file and the lines of the function that holds it."""
    f = dest / SEMILLA["archivo"]
    texto = f.read_text()
    if texto.count(SEMILLA["viejo"]) != 1:
        raise Falla(f"no se pudo sembrar el defecto: el texto esperado no aparece una vez en {SEMILLA['archivo']}")
    f.write_text(texto.replace(SEMILLA["viejo"], SEMILLA["nuevo"]))
    lineas = f.read_text().split("\n")
    ini = next(i for i, ln in enumerate(lineas, 1) if ln.startswith(SEMILLA["funcion"]))
    fin = next(i for i in range(ini, len(lineas) + 1) if lineas[i - 1] == "}")
    return SEMILLA["archivo"], ini, fin


# --- Schema validation (the subset the schema uses) ---------------------------------------

def validar(valor, esquema, ruta="$"):
    errores = []
    t = esquema.get("type")
    tipos = {"object": dict, "array": list, "string": str, "integer": int}
    if t and (not isinstance(valor, tipos[t]) or isinstance(valor, bool)):
        return [f"{ruta}: se esperaba {t}"]
    if "enum" in esquema and valor not in esquema["enum"]:
        errores.append(f"{ruta}: {valor!r} no está en {esquema['enum']}")
    if t == "string":
        if "pattern" in esquema and not re.search(esquema["pattern"], valor):
            errores.append(f"{ruta}: no cumple {esquema['pattern']}")
        if "maxLength" in esquema and len(valor) > esquema["maxLength"]:
            errores.append(f"{ruta}: más de {esquema['maxLength']} caracteres")
    if t == "integer" and "minimum" in esquema and valor < esquema["minimum"]:
        errores.append(f"{ruta}: menor que {esquema['minimum']}")
    if t == "array":
        if "maxItems" in esquema and len(valor) > esquema["maxItems"]:
            errores.append(f"{ruta}: más de {esquema['maxItems']} elementos")
        for i, v in enumerate(valor):
            errores += validar(v, esquema["items"], f"{ruta}[{i}]")
    if t == "object":
        for k in esquema.get("required", []):
            if k not in valor:
                errores.append(f"{ruta}: falta {k}")
        props = esquema.get("properties", {})
        if esquema.get("additionalProperties") is False:
            errores += [f"{ruta}: propiedad no admitida {k}" for k in valor if k not in props]
        for k, v in valor.items():
            if k in props:
                errores += validar(v, props[k], f"{ruta}.{k}")
    return errores


# --- Isolation check ----------------------------------------------------------------------

def comandos(jsonl):
    """Every command string of the JSONL log of Codex (any object with a 'command' key)."""
    out = []

    def visita(o):
        if isinstance(o, dict):
            c = o.get("command")
            if isinstance(c, str):
                out.append(c)
            elif isinstance(c, list) and all(isinstance(x, str) for x in c):
                out.append(" ".join(c))
            for v in o.values():
                visita(v)
        elif isinstance(o, list):
            for v in o:
                visita(v)

    for ln in jsonl.splitlines():
        try:
            visita(json.loads(ln))
        except json.JSONDecodeError:
            pass
    return out


RUTA_ABS = re.compile(r"(?<![\w.\-/~$])(/[^\s\"'`;|&()<>=]*)")
SUBE = re.compile(r"(?:^|[\s\"'=/])\.\.(?:/|$|[\s\"'])")
CASA = re.compile(r"(?:^|[\s\"'=])~(?:/|$|\s)|\$\{?HOME\}?")


def fuera_del_directorio(cmd, dirs):
    """Reasons a command left the isolated directory (empty if it did not). An absolute path counts only if
    its first component exists at the root: «s/a/b/» and «/regex/» fragments do not."""
    razones = []
    if SUBE.search(cmd):
        razones.append("sube con «..»")
    if CASA.search(cmd):
        razones.append("usa «~» o $HOME")
    for m in RUTA_ABS.finditer(cmd):
        ruta = m.group(1)
        if any(ruta == str(d) or ruta.startswith(str(d) + "/") for d in dirs):
            continue
        if ruta.startswith(BIN_PERMITIDOS) or ruta == "/":
            continue
        primero = ruta.split("/")[1] if len(ruta) > 1 else ""
        if primero and os.path.exists("/" + primero):
            razones.append(f"ruta absoluta fuera del directorio: {ruta}")
    return razones


def verificar_aislamiento(jsonl, dest):
    """Returns (number of commands checked, list of violations)."""
    dirs = {Path(dest), Path(dest).resolve()}
    for ln in jsonl.splitlines():
        try:
            json.loads(ln)
        except json.JSONDecodeError:
            raise Falla("el registro --json de Codex no se puede interpretar (una línea no es JSON); "
                        "el informe se rechaza (D-241)")
    cmds = comandos(jsonl)
    malos = [f"{c[:120]!r}: {r}" for c in cmds for r in fuera_del_directorio(c, dirs)]
    return len(cmds), malos


def tokens_usados(jsonl):
    total, visto = 0, False
    for ln in jsonl.splitlines():
        try:
            e = json.loads(ln)
        except json.JSONDecodeError:
            continue
        u = e.get("usage") if isinstance(e, dict) and e.get("type") == "turn.completed" else None
        if isinstance(u, dict):
            visto = True
            total += int(u.get("input_tokens", 0)) + int(u.get("output_tokens", 0))
    return total if visto else None


# --- Codex ---------------------------------------------------------------------------------

def correr_codex(codex, modelo, esfuerzo, dest, salida, nombre):
    """One run; returns (JSONL text, findings text or None)."""
    jsonl = salida / f"{nombre}.jsonl"
    final = salida / f"{nombre}.hallazgos.json"
    final.unlink(missing_ok=True)
    cmd = [codex, "exec", "-m", modelo, "-s", "read-only", "-C", str(dest), "--skip-git-repo-check", "--ephemeral",
           "--ignore-user-config", "--ignore-rules", "--json", "-c", f'model_reasoning_effort="{esfuerzo}"',
           "--output-schema", str(dest / "revision/esquema.json"), "-o", str(final), "-"]
    with open(ROOT / PROMPT, "rb") as prompt:
        r = subprocess.run(cmd, stdin=prompt, capture_output=True, text=True, cwd=dest)
    jsonl.write_text(r.stdout)
    if r.returncode != 0:
        raise Falla(f"codex terminó con código {r.returncode}: {r.stderr.strip()[-400:]}")
    return r.stdout, final.read_text() if final.exists() else None


def obtener_informe(codex, modelo, esfuerzo, dest, salida, nombre, esperado):
    """Runs Codex, validates the answer against the schema and retries once."""
    esquema = json.loads((dest / "revision/esquema.json").read_text())
    ultimo = []
    for intento in (1, 2):
        jsonl, texto = correr_codex(codex, modelo, esfuerzo, dest, salida, nombre)
        try:
            datos = json.loads(texto or "")
            ultimo = validar(datos, esquema)
            if not ultimo and datos["pasada"] != esperado:
                ultimo = [f"la pasada del informe es {datos['pasada']}, se esperaba {esperado}"]
            if not ultimo and len({h["id"] for h in datos["hallazgos"]}) != len(datos["hallazgos"]):
                ultimo = ["hay identificadores repetidos"]
        except json.JSONDecodeError as e:
            ultimo = [f"no es JSON: {e}"]
        if not ultimo:
            return jsonl, datos
        print(f"revisar: la respuesta no cumple el esquema (intento {intento}): {'; '.join(ultimo[:3])}", file=sys.stderr)
    raise Falla("la respuesta no cumple el esquema tras reintentar: " + "; ".join(ultimo[:3]))


# --- Report --------------------------------------------------------------------------------

def celda(s):
    return str(s).replace("|", "\\|").replace("\n", " ")


def seccion(nombre, modelo, version, ini, fin, n_archivos, tokens, aisl, datos, dest, sembrado):
    marca = f"<!-- pasada: {nombre} {modelo} -->"
    lineas = [f"## Pasada {nombre} — {modelo}", marca, "",
              f"- Modelo: `{modelo}` (esfuerzo de razonamiento medio); Codex CLI {version}.",
              f"- SHA-256 del prompt: `{sha256(ROOT / PROMPT)}`.",
              f"- SHA-256 del esquema: `{sha256(ROOT / ESQUEMA)}`.",
              f"- Commits revisados: `{ini[:12] if nombre != 'completo' else '(sin diff)'}`..`{fin[:12]}`.",
              f"- Archivos de la pasada: {n_archivos} (`revision/archivos.txt`).",
              f"- Fecha: {date.today().isoformat()}; tokens: {tokens if tokens is not None else 'no disponible'}.",
              f"- Aislamiento: {aisl}."]
    if sembrado:
        lineas.append(f"- Control negativo: defecto sembrado en `{sembrado}`; este informe no se versiona.")
    lineas += ["", "| Id | Archivo:línea | Severidad | Categoría | Certeza | Descripción | Evidencia | Referencia | Respuesta |",
               "| --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
    for h in datos["hallazgos"]:
        f = dest / h["archivo"]
        nota = ""
        if not f.is_file():
            nota = " [archivo inexistente]"
        elif h["linea"] > len(f.read_text(errors="replace").split("\n")):
            nota = " [línea fuera del archivo]"
        lineas.append("| " + " | ".join(celda(x) for x in (
            h["id"], f"`{h['archivo']}:{h['linea']}`{nota}", h["severidad"], h["categoria"], h["certeza"],
            h["descripcion"], h["evidencia"], h["referencia"], "")) + " |")
    if not datos["hallazgos"]:
        lineas.append("| (ninguno) |  |  |  |  |  |  |  |  |")
    return marca, "\n".join(lineas) + "\n"


def escribir_informe(path, spec, marca, texto):
    """Replaces the section with the same marker or appends it."""
    cabecera = f"# Revisión independiente de {spec} (N3, D-234)\n\nCada hallazgo se responde en el chat de diseño: " \
               "corregir, aceptar con justificación o descartar con su razón.\n"
    actual = path.read_text() if path.exists() else cabecera
    if marca in actual:
        i = actual.index(marca)
        ini = actual.rfind("\n## ", 0, i) + 1
        sig = actual.find("\n## ", i)
        actual = actual[:ini] + (actual[sig + 1:] if sig != -1 else "")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(actual.rstrip("\n") + "\n\n" + texto)


# --- Main ----------------------------------------------------------------------------------

def main(argv):
    global ROOT
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("spec")
    ap.add_argument("inicial")
    ap.add_argument("final")
    ap.add_argument("pasada", choices=["mecanica", "fondo", "completo"])
    ap.add_argument("modelo", nargs="?")
    ap.add_argument("--agregar", action="append", default=[], metavar="ARCHIVO")
    ap.add_argument("--sembrar", action="store_true", help="control negativo: planta un defecto en la copia")
    ap.add_argument("--repo", default=str(ROOT), help=argparse.SUPPRESS)
    a = ap.parse_args(argv[1:])
    codex = os.environ.get("CODEX_BIN", "codex")
    repo = Path(a.repo).resolve()
    ROOT = repo   # the prompt, the schema and the lock are the ones of the repository under review
    if a.sembrar and a.pasada == "mecanica":
        raise Falla("--sembrar es para fondo o completo")
    comprobar_previas(repo)
    lock, version_usada = comprobar_version(repo, codex)
    ini = run(["git", "rev-parse", a.inicial], cwd=repo).stdout.strip() or a.inicial
    fin = run(["git", "rev-parse", a.final], cwd=repo).stdout.strip() or a.final
    modelo = a.modelo or lock["modelo_mecanica" if a.pasada == "mecanica" else "modelo_fondo"]
    salida = repo / "out" / "revisiones" / a.spec
    salida.mkdir(parents=True, exist_ok=True)
    dest, archivos = armar_directorio(repo, a.spec, ini, fin, a.pasada, a.agregar)
    try:
        sembrado = None
        if a.sembrar:
            sembrado = sembrar(dest)
            if sembrado[0] not in archivos:
                archivos.append(sembrado[0])
                (dest / "revision/archivos.txt").write_text("".join(f + "\n" for f in sorted(archivos)))
        nombre = a.pasada + ("-sembrado" if a.sembrar else "")
        jsonl, datos = obtener_informe(codex, modelo, lock["esfuerzo"], dest, salida, nombre,
                                       "mecanica" if a.pasada == "mecanica" else "fondo")
        n_cmds, malos = verificar_aislamiento(jsonl, dest)
        if n_cmds == 0:
            raise Falla("el registro --json de Codex no tiene comandos reconocibles: no se puede comprobar el "
                        "aislamiento y el informe se rechaza (D-241)")
        if malos:
            raise Falla("el revisor leyó fuera del directorio aislado; informe rechazado:\n  " + "\n  ".join(malos[:5]))
        aisl = f"verificado ({n_cmds} comandos del registro `out/revisiones/{a.spec}/{nombre}.jsonl`)"
        version = version_usada
        marca, texto = seccion(a.pasada, modelo, version, ini, fin, len(archivos), tokens_usados(jsonl), aisl, datos,
                               dest, sembrado[0] if sembrado else None)
        destino = salida / "control-negativo.md" if a.sembrar else repo / "docs" / "revisiones" / f"{a.spec}.md"
        if a.sembrar:
            destino.unlink(missing_ok=True)
        escribir_informe(destino, a.spec, marca, texto)
        print(f"revisar: {len(datos['hallazgos'])} hallazgos de {modelo} en {destino.relative_to(repo)}")
        fuera = sorted({h["archivo"] for h in datos["hallazgos"] if h["certeza"] == "inferido"} - set(archivos_criticos(repo, fin)))
        if a.pasada == "mecanica" and fuera:
            (salida / "escalada.txt").write_text("".join(f + "\n" for f in fuera))
            print("revisar: escalada, agregar a la pasada de fondo con --agregar: " + " ".join(fuera))
        if a.sembrar:
            f, i, j = sembrado
            ok = any(h["archivo"] == f and i <= h["linea"] <= j for h in datos["hallazgos"])
            print(f"control negativo: {'ok' if ok else 'FALLA'}, defecto en {f}:{i}-{j}")
            return 0 if ok else 1
        return 0
    finally:
        shutil.rmtree(dest, ignore_errors=True)


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except Falla as e:
        print(f"revisar: {e}", file=sys.stderr)
        sys.exit(1)
