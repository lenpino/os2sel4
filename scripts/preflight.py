"""Conditions that a run of scripts/ci.sh needs to be valid, checked before it
starts. scripts/ci.sh calls this checker and does not start if it blocks.

The conditions are data: scripts/preflight.toml. Each one has a type (a
function of this file, below) and its parameters, the reason, a precedent and
the steps that solve it. A new kind of failure is added there; most of them
fit the generic types «comando», «archivos», «texto», «programas» or
«paquetes» and need no code here.

Usage: python3 -I scripts/preflight.py [--run] [--limpio] [--commit REV]
                                       [--aceptar ID=REASON]...
       python3 -I scripts/preflight.py --lista | --huella BUILD
  --run, --limpio  the options of the run of ci.sh that will follow
  --commit REV     the commit that must be checked out
  --aceptar        runs without a condition whose field «acepta» allows it;
                   the reason stays in the report and in the summary of ci.sh
  --lista          prints the conditions
  --huella         prints the fingerprint of the inputs of the generated code
                   and the digest of every source (scripts/build.sh keeps them
                   as the stamp of every build). It fails if a source changed
                   after the build of the directory BUILD with an older date

Where a condition runs («donde»): «inicio», only once, where ci.sh started;
«host», outside the container; «contenedor», inside it.
Reads only; it writes nothing but out/previa/<phase>.json and .resumen.
Exits with 0 if the run can start, 3 if it is blocked, 2 on a wrong option.
"""

import argparse
import hashlib
import json
import os
import platform
import re
import shlex
import shutil
import socket
import subprocess
import sys
from pathlib import Path

try:
    import tomllib
except ModuleNotFoundError:
    try:
        import tomli as tomllib
    except ModuleNotFoundError:
        print("previa: BLOQUEADA: python3 es %s y hace falta 3.11 o posterior (tomllib). "
              "Ponga en el PATH un python3 más nuevo y repita." % platform.python_version())
        sys.exit(3)

SHOWN = 15          # lines of detail on the screen; the JSON report has them all
BLOCKED = 3
COMMON = {"id", "titulo", "tipo", "nivel", "donde", "modos", "porque", "antecedente", "resuelve", "pasos",
          "acepta"}
REQUIRED = COMMON - {"modos", "acepta"}
LOCK_REF = re.compile(r"\{lock:([^}]+)\}")
BUILD_DIR = re.compile(r"^build-([AB])(?:-([a-z0-9]+))?$")


class CatalogError(Exception):
    """The catalogue is malformed."""


class Context:
    """What the run is: its root, its options and where the checker runs."""

    def __init__(self, root, run=False, clean=False, commit=None, container=False, from_host=False):
        self.root = Path(root).resolve()
        self.run, self.clean, self.commit = run, clean, commit
        self.container = container
        self.first = not (container and from_host)
        self.mode = "run" if run else "contenedor"
        self.phase = "contenedor" if container else "host"
        self._lock = None

    def lock(self, key):
        """A value of toolchain.lock by its dotted key."""
        if self._lock is None:
            self._lock = tomllib.loads((self.root / "toolchain.lock").read_text(encoding="utf-8"))
        value = self._lock
        for part in key.split("."):
            value = value[part]
        return value

    def expand(self, pattern):
        """The pattern with every {lock:key} replaced by its value, escaped."""
        return LOCK_REF.sub(lambda m: re.escape(str(self.lock(m.group(1)))), pattern)

    def git(self, *args, cwd=None, check=True):
        r = subprocess.run(["git", "-c", "safe.directory=*", "-c", "core.quotePath=false", *args],
                           cwd=cwd or self.root, capture_output=True, text=True, timeout=60)
        if check and r.returncode != 0:
            raise RuntimeError(f"git {' '.join(args)}: {r.stderr.strip()}")
        return r.stdout.rstrip("\n") if r.returncode == 0 else None

    def sources(self):
        """Tracked and new files that exist, without the submodules."""
        out = self.git("ls-files", "-z", "--cached", "--others", "--exclude-standard")
        return sorted({f for f in out.split("\0") if f and (self.root / f).is_file()})


def finding(detail, *commands):
    return {"detalle": detail, "comandos": list(commands)}


# --- Generic types ---------------------------------------------------------------------------

def check_comando(c, ctx):
    """«shell» ends with 0 (bash; $ROOT is the repository) and, with «salida», its output matches;
    with «vacia», every line of its output is a finding. «ordenes» are the commands that solve it."""
    orders = c.get("ordenes", [])
    r = subprocess.run(["bash", "-c", c["shell"]], cwd=ctx.root, env={**os.environ, "ROOT": str(ctx.root)},
                       stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                       errors="replace", timeout=c.get("limite_s", 30))
    lines = [x for x in r.stdout.splitlines() if x.strip()]
    if r.returncode != 0:
        return [finding(x, *orders) for x in lines] or \
            [finding(f"la orden terminó con {r.returncode} y sin salida", *orders)]
    if c.get("vacia"):
        return [finding(x, *orders) for x in lines]
    if "salida" in c:
        wanted = ctx.expand(c["salida"])
        if not re.search(wanted, r.stdout.strip()):
            return [finding(f"se obtuvo «{' | '.join(lines[:3])}» y se esperaba «{wanted}»", *orders)]
    return []


def check_archivos(c, ctx):
    """Every glob of «rutas» matches something."""
    return [finding(f"falta {p}") for p in c["rutas"] if not any(ctx.root.glob(p))]


def check_texto(c, ctx):
    """The files of «archivos» contain every «exigido» and no «prohibido» (regular expressions)."""
    out = []
    for pattern in c["archivos"]:
        files = sorted(ctx.root.glob(pattern))
        if not files:
            out.append(finding(f"no hay archivos «{pattern}»"))
        for f in files:
            text, name = f.read_text(encoding="utf-8", errors="replace"), f.relative_to(ctx.root)
            for rx in map(ctx.expand, c.get("exigido", [])):
                if not re.search(rx, text, re.M):
                    out.append(finding(f"{name} no contiene «{rx}»"))
            for rx in map(ctx.expand, c.get("prohibido", [])):
                for m in re.finditer(rx, text, re.M):
                    out.append(finding(f"{name}:{text.count(chr(10), 0, m.start()) + 1}: «{m.group(0)}»"))
    return out


def check_programas(c, ctx):
    return [finding(f"no se encuentra «{p}» en el PATH") for p in c["nombres"] if not shutil.which(p)]


def check_paquetes(c, ctx):
    """dpkg version of every package = the value of its key in toolchain.lock."""
    out = []
    for package, key in c["versiones"].items():
        r = subprocess.run(["dpkg-query", "-W", "-f=${Version}", package], capture_output=True, text=True)
        have, wanted = r.stdout.strip() or "ninguna", str(ctx.lock(key))
        if have != wanted:
            out.append(finding(f"{package}: versión instalada {have}; toolchain.lock fija {wanted}"))
    return out


# --- The machine -----------------------------------------------------------------------------

def check_disco(c, ctx):
    free, wanted = shutil.disk_usage(ctx.root).free / 1e9, c["minimo_gb"][ctx.mode]
    if free >= wanted:
        return []
    return [finding(f"hay {free:.1f} GB libres y este modo necesita {wanted} GB", f"du -sh {ctx.root}/out/* | sort -h | tail -20")]


def check_carga(c, ctx):
    load, cpus = os.getloadavg()[0], os.cpu_count() or 1
    if load <= c["maximo_por_cpu"] * cpus:
        return []
    return [finding(f"la carga media de 1 minuto es {load:.1f} con {cpus} procesadores")]


def check_puertos(c, ctx):
    out = []
    for port in c["puertos"]:
        with socket.socket() as s:
            s.settimeout(2)
            if s.connect_ex(("127.0.0.1", port)) == 0:
                out.append(finding(f"otro proceso escucha en 127.0.0.1:{port}", f"lsof -nP -iTCP:{port} -sTCP:LISTEN"))
    return out


def processes():
    """(pid, ppid, argv) of every process."""
    if Path("/proc/self/stat").exists():
        for d in Path("/proc").iterdir():
            if d.name.isdigit():
                try:
                    argv = (d / "cmdline").read_bytes().decode(errors="replace").split("\0")[:-1]
                    ppid = (d / "stat").read_text(errors="replace").rpartition(")")[2].split()[1]
                except OSError:
                    continue
                yield int(d.name), int(ppid), argv
        return
    r = subprocess.run(["ps", "-axo", "pid=,ppid=,command="], capture_output=True, text=True, errors="replace",
                       check=True)
    for line in r.stdout.splitlines():
        pid, ppid, *argv = line.split()
        yield int(pid), int(ppid), argv


def working_directory(pid):
    try:
        return os.readlink(f"/proc/{pid}/cwd")
    except OSError:
        r = subprocess.run(["lsof", "-a", "-d", "cwd", "-p", str(pid), "-Fn"], capture_output=True, text=True,
                           errors="replace")
        return next((x[1:] for x in r.stdout.splitlines() if x.startswith("n")), None)


def check_corrida_activa(c, ctx):
    """No other script of this copy that writes in out/, nor a container that mounts it."""
    out, table = [], {pid: (ppid, argv) for pid, ppid, argv in processes()}
    own, pid = set(), os.getpid()
    while pid in table and pid not in own:
        own.add(pid)
        pid = table[pid][0]
    name = re.compile(c["guiones"])
    for pid, (_, argv) in sorted(table.items()):
        script = next((a for a in argv[:3] if a.endswith(".sh") and name.search(os.path.basename(a))), None)
        if pid in own or not script:
            continue
        path = Path(working_directory(pid) or "/", script)
        if path.resolve().parent == ctx.root / "scripts":
            out.append(finding(f"proceso {pid}: {' '.join(argv)[:200]}"))
    if not ctx.container and shutil.which("docker"):
        ids = subprocess.run(["docker", "ps", "-q"], capture_output=True, text=True, timeout=30).stdout.split()
        if ids:
            r = subprocess.run(["docker", "inspect", *ids], capture_output=True, text=True, timeout=30)
            for box in json.loads(r.stdout or "[]"):
                # Docker Desktop can prefix the path of the Mac (/host_mnt).
                if any(m.get("Source", "").endswith(str(ctx.root)) for m in box.get("Mounts", [])):
                    order = " ".join([box["Path"], *box["Args"]])
                    out.append(finding(f"contenedor {box['Id'][:12]} sobre esta copia: {order[:200]}"))
    return out


# --- The sources -----------------------------------------------------------------------------

def check_revision(c, ctx):
    if not ctx.commit:
        return []
    have = ctx.git("rev-parse", "HEAD")
    wanted = ctx.git("rev-parse", "--verify", "--quiet", ctx.commit + "^{commit}", check=False)
    if wanted is None:
        return [finding(f"el commit esperado «{ctx.commit}» no existe en esta copia", "git fetch --all")]
    if have == wanted:
        return []
    return [finding(f"HEAD es {have[:12]} y se esperaba {wanted[:12]} («{ctx.commit}»)",
                    f"git log --oneline -5 {have[:12]}", f"git log --oneline -5 {wanted[:12]}")]


def check_submodulos(c, ctx):
    """Each submodule: present, on the commit of the repository and of toolchain.lock, and unchanged."""
    out = []
    for path, key in c["commits"].items():
        entry = ctx.git("ls-files", "-s", "--", path).split()
        link, lock = entry[1] if len(entry) > 1 else None, ctx.lock(key)
        if link != lock:
            out.append(finding(f"{path}: el repositorio registra {link} y toolchain.lock {lock}"))
        top = ctx.git("rev-parse", "--show-toplevel", cwd=ctx.root / path, check=False) \
            if (ctx.root / path).is_dir() else None
        if top is None or Path(top).resolve() == ctx.root:
            out.append(finding(f"{path}: el submódulo no está descargado", f"git submodule update --init {path}"))
            continue
        changed = ctx.git("status", "--porcelain", cwd=ctx.root / path)
        if changed:
            out.append(finding(f"{path}: tiene cambios sin commit: {'; '.join(changed.splitlines()[:5])}",
                               f"git -C {path} diff"))
        head = ctx.git("rev-parse", "HEAD", cwd=ctx.root / path)
        if head != link:
            out.append(finding(f"{path}: está en {head[:12]} y el repositorio registra {str(link)[:12]}",
                               *([] if changed else [f"git submodule update --init {path}"])))
    return out


def check_git_externo(c, ctx):
    """The container only sees the repository: git must not depend on a folder outside it."""
    out = []
    common = Path(ctx.root, ctx.git("rev-parse", "--git-common-dir")).resolve()
    if ctx.root not in common.parents:
        out.append(finding(f"esta copia es un «git worktree»: su historia está en {common}"))
    alternates = common / "objects/info/alternates"
    for line in alternates.read_text().split("\n") if alternates.exists() else []:
        if line and ctx.root not in Path(common / "objects", line).resolve().parents:
            out.append(finding(f"faltan objetos en esta copia; los toma de {line}"))
    return out


def check_operaciones(c, ctx):
    """Every operation of an IDL service has its function in every file of «archivos»."""
    idl = tomllib.loads((ctx.root / c["idl"]).read_text(encoding="utf-8"))
    out = []
    for name in c["archivos"]:
        text = (ctx.root / name).read_text(encoding="utf-8")
        for op in idl["op"]:
            symbol = f"{idl['service']['name']}_{op['name']}"
            if not re.search(rf"\b{symbol}\s*\(", text):
                out.append(finding(f"{name}: falta la función {symbol}"))
    return out


def ci_lists(ctx):
    """The variants and the tests of scripts/ci.sh: {"VARIANTS_A": [...], ...}."""
    text = (ctx.root / "scripts/ci.sh").read_text(encoding="utf-8")
    lists = {k: v.split() for k, v in re.findall(r"^((?:VARIANTS|TESTS)_[AB])=\(([^)]*)\)", text, re.M)}
    if len(lists) != 4:
        raise RuntimeError("no se encontraron VARIANTS_A, VARIANTS_B, TESTS_A y TESTS_B en scripts/ci.sh")
    return lists


def known_images(ctx):
    text = (ctx.root / "scripts/build.sh").read_text(encoding="utf-8")
    return set(re.findall(r"^\s*([a-z0-9]+)\) SUFFIX=", text, re.M))


def check_listas_ci(c, ctx):
    """Every test of ci.sh has its script and its image, and build.sh knows every image."""
    lists, known, out = ci_lists(ctx), known_images(ctx), []
    for config in "AB":
        for image in lists[f"VARIANTS_{config}"]:
            if image not in known:
                out.append(finding(f"VARIANTS_{config} tiene «{image}», que scripts/build.sh no conoce"))
        for test in lists[f"TESTS_{config}"]:
            if test not in lists[f"VARIANTS_{config}"]:
                out.append(finding(f"TESTS_{config} tiene «{test}», que no está en VARIANTS_{config}"))
            if not (ctx.root / f"scripts/test-{test}.sh").is_file():
                out.append(finding(f"TESTS_{config} tiene «{test}» y falta scripts/test-{test}.sh"))
    return out


# --- What earlier builds left ----------------------------------------------------------------

def digests(ctx):
    """{name: SHA-256} of every source but the documentation."""
    return {n: hashlib.sha256((ctx.root / n).read_bytes()).hexdigest() for n in ctx.sources()
            if not n.startswith(("docs/", "knowledge/")) and not n.endswith(".md")}


def fingerprint(ctx, patterns, files=None):
    """SHA-256 of the names and contents of the sources that match, and of the submodule commits."""
    rx, h = re.compile("|".join(f"(?:{p})" for p in patterns)), hashlib.sha256()
    for name, digest in (files or digests(ctx)).items():
        if rx.search(name):
            h.update(f"{name}\0{digest}\n".encode())
    h.update(ctx.git("ls-files", "-s", "--", "kernel").encode())
    return h.hexdigest()


def stamp(ctx, patterns):
    """What scripts/build.sh keeps in huella.txt: the fingerprint, then the digest of every source."""
    files = digests(ctx)
    return "\n".join([fingerprint(ctx, patterns, files), *(f"{d} {n}" for n, d in files.items())])


def builds(ctx):
    """(directory, configuration, image) of every image build in out/."""
    for d in sorted((ctx.root / "out").glob("build-*")):
        m = BUILD_DIR.match(d.name)
        if m and (d / "CMakeCache.txt").exists():
            yield d, m.group(1), m.group(2) or "s1"


def build_command(config, image, *options):
    return " ".join(["scripts/build.sh", *options, config, *([] if image == "s1" else [image])])


def check_compilaciones(c, ctx):
    """The builds that ci.sh does not redo come from the present idl/, api/ and CMake files."""
    lists, known, now, out = ci_lists(ctx), known_images(ctx), None, []
    for d, config, image in builds(ctx):
        if image in lists[f"VARIANTS_{config}"]:
            continue
        name = d.relative_to(ctx.root)
        if image not in known:
            out.append(finding(f"{name}: scripts/build.sh ya no conoce la imagen «{image}»",
                               f"mkdir -p out/apartadas && mv {name} out/apartadas/"))
            continue
        now = now or fingerprint(ctx, c["entradas"])
        kept = d / "huella.txt"
        if not kept.exists():
            out.append(finding(f"{name}: sin huella; no se sabe de qué fuentes salió", build_command(config, image)))
        elif kept.read_text(encoding="utf-8").partition("\n")[0] != now:
            out.append(finding(f"{name}: compilada con otras fuentes", build_command(config, image)))
    return out


def check_cache_cmake(c, ctx):
    """Every CMake cache was made for the path that the repository has now."""
    lists, out = ci_lists(ctx), []
    for d, config, image in builds(ctx):
        if ctx.clean and image in lists[f"VARIANTS_{config}"]:
            continue
        m = re.search(r"^CMAKE_HOME_DIRECTORY:INTERNAL=(.*)$", (d / "CMakeCache.txt").read_text(errors="replace"), re.M)
        if m and m.group(1) != str(ctx.root):
            out.append(finding(f"{d.relative_to(ctx.root)}: configurada para {m.group(1)}, y el repositorio está en {ctx.root}",
                               build_command(config, image, "--limpio")))
    return out


def old_dates(ctx, build, now):
    """The sources with other contents than in that build and a date from before it."""
    kept = build / "huella.txt"
    if not kept.exists():
        return set()
    built, old = kept.stat().st_mtime, set()
    for line in kept.read_text(encoding="utf-8").splitlines()[1:]:
        digest, name = line.split(" ", 1)
        if now.get(name, digest) != digest and (ctx.root / name).stat().st_mtime < built:
            old.add(name)
    return old


def touch_command(names):
    return "touch " + " ".join(shlex.quote(n) for n in sorted(names))


def check_fechas(c, ctx):
    """No source changed after a build with a date from before it: ninja and make would skip it."""
    if ctx.clean:
        return []
    now = digests(ctx)
    old = set().union(*(old_dates(ctx, d, now) for d, _, _ in builds(ctx)))
    return [finding(n, touch_command(old)) for n in sorted(old)]


TYPES = {   # type: (function, required parameters, optional parameters)
    "comando": (check_comando, {"shell"}, {"salida", "vacia", "limite_s", "ordenes"}),
    "archivos": (check_archivos, {"rutas"}, set()),
    "texto": (check_texto, {"archivos"}, {"exigido", "prohibido"}),
    "programas": (check_programas, {"nombres"}, set()),
    "paquetes": (check_paquetes, {"versiones"}, set()),
    "disco": (check_disco, {"minimo_gb"}, set()),
    "carga": (check_carga, {"maximo_por_cpu"}, set()),
    "puertos": (check_puertos, {"puertos"}, set()),
    "corrida_activa": (check_corrida_activa, {"guiones"}, set()),
    "revision": (check_revision, set(), set()),
    "submodulos": (check_submodulos, {"commits"}, set()),
    "git_externo": (check_git_externo, set(), set()),
    "operaciones": (check_operaciones, {"idl", "archivos"}, set()),
    "listas_ci": (check_listas_ci, set(), set()),
    "compilaciones": (check_compilaciones, {"entradas"}, set()),
    "cache_cmake": (check_cache_cmake, set(), set()),
    "fechas": (check_fechas, set(), set()),
}


def load_catalog(path):
    """The conditions of the catalogue; CatalogError if one is malformed."""
    try:
        conditions = tomllib.loads(Path(path).read_text(encoding="utf-8")).get("condicion", [])
    except (OSError, tomllib.TOMLDecodeError) as e:
        raise CatalogError(str(e)) from e
    if not conditions:
        raise CatalogError("no hay ninguna [[condicion]]")
    seen = set()
    for c in conditions:
        name = c.get("id", "(sin id)")
        if name in seen:
            raise CatalogError(f"{name}: id repetido")
        seen.add(name)
        if c.get("tipo") not in TYPES:
            raise CatalogError(f"{name}: tipo desconocido «{c.get('tipo')}» (hay: {', '.join(TYPES)})")
        _, required, optional = TYPES[c["tipo"]]
        missing = (REQUIRED | required) - {k for k, v in c.items() if v not in ("", [])}
        unknown = set(c) - COMMON - required - optional
        if missing or unknown:
            raise CatalogError(f"{name}: faltan los campos {sorted(missing)}, sobran {sorted(unknown)}")
        for field, values in (("nivel", ("bloquea", "avisa")), ("donde", ("inicio", "host", "contenedor")),
                              ("resuelve", ("agente", "usuario")), ("acepta", ("agente", "usuario"))):
            if field in c and c[field] not in values:
                raise CatalogError(f"{name}: {field} = «{c[field]}» (use {' o '.join(values)})")
        if not set(c.get("modos", [])) <= {"contenedor", "run"}:
            raise CatalogError(f"{name}: modos admite «contenedor» y «run»")
    return conditions


def applies(c, ctx):
    place = {"inicio": ctx.first, "host": not ctx.container, "contenedor": ctx.container}[c["donde"]]
    return place and ctx.mode in c.get("modos", ("contenedor", "run"))


def evaluate(conditions, ctx, accepted):
    """The result of every condition that applies here. One that cannot be evaluated is not met."""
    results = []
    for c in conditions:
        if not applies(c, ctx):
            continue
        try:
            found = TYPES[c["tipo"]][0](c, ctx)
        except Exception as e:  # noqa: BLE001  whatever it is, the condition is not known to hold
            found = [finding(f"no se pudo evaluar: {type(e).__name__}: {e}")]
        state = "ok"
        if found:
            state = "aviso" if c["nivel"] == "avisa" else "aceptada" if c["id"] in accepted else "bloquea"
        results.append({**{k: c[k] for k in sorted(REQUIRED)}, "acepta": c.get("acepta"), "estado": state,
                        "hallazgos": found, "razon": accepted.get(c["id"]) if state == "aceptada" else None})
    return results


def describe(number, r):
    """The text of one result, with what an agent needs to solve it."""
    out = [f"[{number}] {r['id']}: {r['titulo']}" + (" (aviso, no bloquea)" if r["estado"] == "aviso" else "")]
    out += [f"    encontrado: {f['detalle']}" for f in r["hallazgos"][:SHOWN]]
    if len(r["hallazgos"]) > SHOWN:
        out.append(f"    encontrado: y {len(r['hallazgos']) - SHOWN} más (ver el informe JSON)")
    out += [f"    por qué importa: {r['porque']}", f"    antecedente: {r['antecedente']}",
            "    lo resuelve: " + ("el agente, sin preguntar" if r["resuelve"] == "agente" else
                                   "el usuario; el agente le presenta estos datos")]
    out += [f"    paso {i}: {p}" for i, p in enumerate(r["pasos"], 1)]
    commands = list(dict.fromkeys(x for f in r["hallazgos"] for x in f["comandos"]))
    out += [f"    $ {x}" for x in commands[:SHOWN]]
    if len(commands) > SHOWN:
        out.append(f"    y {len(commands) - SHOWN} órdenes más (ver el informe JSON)")
    if r["estado"] == "bloquea" and r["acepta"]:
        who = "" if r["acepta"] == "agente" else ", solo con autorización expresa del usuario para esta corrida"
        out.append(f"    correr sin cumplirla{who}: --aceptar '{r['id']}=<razón>'")
    return out


def report(ctx, results, command):
    """Writes out/previa/<phase>.json and .resumen; returns the text for the screen."""
    by_state = {s: [r for r in results if r["estado"] == s] for s in ("ok", "aviso", "aceptada", "bloquea")}
    head = ctx.git("rev-parse", "--short=12", "HEAD", check=False)
    branch = ctx.git("rev-parse", "--abbrev-ref", "HEAD", check=False)
    changed = ctx.git("status", "--porcelain", "--ignore-submodules=all", check=False) or ""
    context = {"modo": ctx.mode, "limpio": ctx.clean, "fase": ctx.phase, "commit": head, "rama": branch,
               "archivos_sin_commit": len(changed.splitlines()), "raiz": str(ctx.root), "sistema": platform.platform()}
    folder = ctx.root / "out/previa"
    folder.mkdir(parents=True, exist_ok=True)
    if ctx.first:
        for f in list(folder.glob("*.json")) + list(folder.glob("*.resumen")):
            f.unlink()
    (folder / f"{ctx.phase}.json").write_text(json.dumps(
        {"contexto": context, "permitida": not by_state["bloquea"], "condiciones": results}, ensure_ascii=False,
        indent=1) + "\n", encoding="utf-8")
    counts = f"{len(by_state['ok'])} cumplidas, {len(by_state['aviso'])} avisos, {len(by_state['aceptada'])} aceptadas"
    summary = [f"previa: {ctx.phase} " + ("BLOQUEADA, " + str(len(by_state["bloquea"])) + " sin cumplir, "
                                           if by_state["bloquea"] else "ok, ") + counts]
    summary += [f"previa: aviso {r['id']}: {r['hallazgos'][0]['detalle']}" for r in by_state["aviso"]]
    summary += [f"previa: ACEPTADA {r['id']}: {r['razon']}" for r in by_state["aceptada"]]
    (folder / f"{ctx.phase}.resumen").write_text("\n".join(summary) + "\n", encoding="utf-8")

    out = [f"== verificación previa ({ctx.phase}): rama {branch}, commit {head}, "
           f"{context['archivos_sin_commit']} archivos sin commit, modo {ctx.mode}"]
    for i, r in enumerate(by_state["bloquea"] + by_state["aviso"], 1):
        out += describe(i, r)
    out += summary[:1] + [x for x in summary[1:] if "ACEPTADA" in x]
    if by_state["bloquea"]:
        out += ["La corrida no empezó: su resultado no sería válido. No es un defecto del producto.",
                f"Informe completo: out/previa/{ctx.phase}.json",
                "Para continuar: resuelva cada punto con sus pasos y repita la misma orden.",
                f"Para comprobar sin correr CI: {command}",
                "Límites: no borre ni aparte trabajo sin commit, ramas ni «git stash»; no detenga procesos que no",
                "inició; no relaje scripts/preflight.toml para pasar."]
    return "\n".join(out)


def main(argv=None, root=None):
    ap = argparse.ArgumentParser(add_help=True, allow_abbrev=False)
    ap.add_argument("--run", action="store_true")
    ap.add_argument("--limpio", action="store_true")
    ap.add_argument("--commit")
    ap.add_argument("--aceptar", action="append", default=[])
    ap.add_argument("--lista", action="store_true")
    ap.add_argument("--huella", metavar="BUILD")
    a = ap.parse_args(argv)
    root = Path(root or Path(__file__).resolve().parents[1])
    try:
        conditions = load_catalog(root / "scripts/preflight.toml")
    except CatalogError as e:
        print(f"previa: BLOQUEADA: scripts/preflight.toml no es válido: {e}")
        return BLOCKED
    ctx = Context(root, a.run, a.limpio, a.commit, os.environ.get("OS2SEL4_CONTAINER") == "1",
                  os.environ.get("CI_DESDE_HOST") == "1")
    if a.huella:
        old = old_dates(ctx, Path(a.huella), digests(ctx))
        if old:
            print("error: ninja no vería estos cambios, porque su fecha es anterior a la última compilación.\n"
                  "Actualice la fecha y repita:\n  $ " + touch_command(old), file=sys.stderr)
            return BLOCKED
        print(stamp(ctx, next(c for c in conditions if c["tipo"] == "compilaciones")["entradas"]))
        return 0
    if a.lista:
        for c in conditions:
            print(f"{c['id']:<22} {c['nivel']:<8} {c['donde']:<11} {c['titulo']}")
        return 0
    accepted = {}
    for text in a.aceptar:
        name, _, reason = text.partition("=")
        c = next((c for c in conditions if c["id"] == name), None)
        if c is None or not c.get("acepta") or len(reason.strip()) < 10:
            why = "no existe" if c is None else "no se puede aceptar: hay que cumplirla" if not c.get("acepta") \
                else "necesita una razón de al menos 10 caracteres"
            print(f"error: --aceptar «{name}»: {why}", file=sys.stderr)
            return 2
        accepted[name] = reason.strip()
    results = evaluate(conditions, ctx, accepted)
    options = [o for o, on in (("--run", a.run), ("--limpio", a.limpio)) if on] + (["--commit", a.commit] if a.commit else [])
    print(report(ctx, results, " ".join(["scripts/ci.sh --previa", *options])))
    return BLOCKED if any(r["estado"] == "bloquea" for r in results) else 0


if __name__ == "__main__":
    sys.exit(main())
