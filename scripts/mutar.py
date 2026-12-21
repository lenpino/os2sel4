"""Mutation testing of N2 (Spec SQ, R6; D-233): a small mutator of our own.

Usage: python3 -I scripts/mutar.py [--out FILE] [--max-por-modulo N] [--jobs N] [--solo MODULO]
  Applies simple mutations to the critical modules and runs the host tests of
  each module on every mutant. A mutant is:
    invalido         it does not build (the host tests build with -Werror)
    muerto           the tests fail or time out
    sobreviviente    the tests pass: a missing test or an equivalent mutation
    sin cobertura    gcov does not report its line as executed by any host
                     test; it is listed apart, with its line and the reason
                     («contador 0», or «sin registro de gcov» when the
                     compiler folded the line into another), and is not in
                     the score
  score = muertos / (muertos + sobrevivientes), over the mutants on lines that
  the tests execute. Only measures; no threshold fails (D-233).

Mutations (C text without comments, strings or preprocessor lines):
  REL  a comparison operator becomes its neighbour (< <=, > >=, == !=)
  LIM  the integer literal after a comparison operator grows by one
  DEL  a call to a release function is removed (free, release, unmap, ...)
  RET  a returned code changes (0 <-> 1, another number -> 0, OS_OK ->
       OS_INTERNAL, another OS_ status -> OS_OK)

The mutants run in copies of the tree (one per job) under out/mutantes/, never
in the repository. Needs the host tests built once with coverage (it runs
scripts/metricas.py's coverage step if out/cobertura is missing). Runs in the
container (scripts/mutar.sh).
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_analisis as ca  # noqa: E402

ROOT = ca.ROOT
COPIED = ("lib", "servers", "monitor", "roottask", "test", "include", "tools", "idl", "api", "guest")
BUILD_TIMEOUT = 600
RUN_TIMEOUT = 180

MODULES = [
    {"nombre": "servers/memory", "archivos": sorted(str(p.relative_to(ROOT)) for p in (ROOT / "servers/memory").glob("*.c")),
     "pruebas": "test/memory"},
    {"nombre": "monitor/paginacion", "archivos": ["monitor/paginacion.c"], "pruebas": "test/monitor"},
    {"nombre": "lib/os2mem", "archivos": sorted(str(p.relative_to(ROOT)) for p in (ROOT / "lib/os2mem").glob("*.c")),
     "pruebas": "test/os2mem"},
    {"nombre": "lib/os2sem", "archivos": ["lib/os2sem/os2sem.c"], "pruebas": "test/os2sem"},
    {"nombre": "lib/os2term", "archivos": ["lib/os2term/os2term.c"], "pruebas": "test/os2term"},
    # Spec S12, N2: the pure module of files that decides sharing, space and positions;
    # Spec H7, R1: it is the LFS (volumes, paths, holds), and ram.c (the PFS of
    # ram, the old storage of files.c) and bootfs.c (the PFS of bootfs) join it.
    # Spec H9, H9b R2: the FAT16 PFS joins it, with its tests in test/files (test_fat16).
    {"nombre": "lib/files", "archivos": ["lib/files/files.c", "lib/files/ram.c", "lib/files/bootfs.c",
                                        "lib/files/fat16.c"],
     "pruebas": "test/files"},
    # Spec H6, R4 (N2): the pure core of the text session.
    {"nombre": "lib/textses", "archivos": ["lib/textses/textses.c"], "pruebas": "test/textses"},
    # Spec H7, R2 (SQ): the new pure cores, the tree of processes and the block of DosExecPgm.
    {"nombre": "lib/os2hijos", "archivos": ["lib/os2hijos/os2hijos.c"], "pruebas": "test/os2hijos"},
    {"nombre": "lib/os2bloque", "archivos": ["lib/os2bloque/os2bloque.c"], "pruebas": "test/os2bloque"},
    # Spec H7, R4 (SQ): the core of the pipes server (D-295).
    {"nombre": "lib/pipes", "archivos": ["lib/pipes/pipes.c"], "pruebas": "test/pipes"},
    # Spec H8, R2 (SQ): the contracts and the minimal router of the console (D-306, D-307);
    # R3: the output to a device of cells (D-308); R4: the set 1 translator (D-309);
    # Spec H10, H10c: the line engine and the reads of the input (D-347).
    {"nombre": "lib/consola", "archivos": ["lib/consola/consola.c", "lib/consola/celdas.c",
                                          "lib/consola/arch/x86_64/set1.c", "lib/consola/line.c",
                                          "lib/consola/reads.c"], "pruebas": "test/consola"},
    # Spec H9, H9a R2 (SQ): the block contract and the MBR rules with the view of the partition.
    {"nombre": "lib/bloques", "archivos": ["lib/bloques/bloques.c", "lib/bloques/particion.c"],
     "pruebas": "test/bloques"},
    # Maintenance after H9b (BUG-017): the logic of the ATA PIO backend, tested
    # over the simulated device of test/ata.
    {"nombre": "servers/files/ata_pio", "archivos": ["servers/files/arch/x86_64/ata_pio.c"],
     "pruebas": "test/ata"},
    # Spec H6b, R8 (N2): the LDT of the process (D-275, D-279, 1), a new module.
    {"nombre": "monitor/ldt", "archivos": ["monitor/ldt.c"], "pruebas": "test/monitor"},
    {"nombre": "cierre de hilos (os2exec_hilo_salir)", "archivos": ["lib/os2exec/proceso.c"],
     "funciones": ["os2exec_hilo_salir"], "pruebas": "test/os2exec"},
]

TOKEN = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
REL = re.compile(r"(?<![<>=!\-])(<=|>=|==|!=|<|>)(?![<>=])")
LIM = re.compile(r"(?<![<>=!\-])(<=|>=|==|!=|<|>)(?![<>=])(\s*)(\d+)\b(?![xX.])")
RELEASE = re.compile(r"\b(\w*(?:free|liber|release|unmap|retir|destroy|destru|quitar|borrar|desmap|recuper)\w*)\s*\(")
RETURN = re.compile(r"\breturn\s+(-?\d+|OS_[A-Z_]+)\s*;")
NEIGHBOUR = {"<": "<=", "<=": "<", ">": ">=", ">=": ">", "==": "!=", "!=": "=="}
FUNCTION_HEAD = re.compile(r"^[A-Za-z_][\w \t\*]*?\b(\w+)\s*\([^;{}]*\)\s*\{", re.M)


def mask(text):
    """The text with comments, string contents and preprocessor lines blanked, same length and line breaks."""
    def blank(m):
        s = m.group(0)
        if s.startswith(("/*", "//")):
            return re.sub(r"[^\n]", " ", s)
        return s[0] + re.sub(r"[^\n]", " ", s[1:-1]) + s[-1]
    out = TOKEN.sub(blank, text)
    lines, cont = out.split("\n"), False
    for i, l in enumerate(lines):
        if cont or l.lstrip().startswith("#"):
            cont = l.rstrip().endswith("\\")
            lines[i] = " " * len(l)
    return "\n".join(lines)


def function_range(masked, name):
    """(start, end) offsets of the body of function name, or None."""
    for m in FUNCTION_HEAD.finditer(masked):
        if m.group(1) == name:
            i, depth = m.end() - 1, 0
            while i < len(masked):
                depth += (masked[i] == "{") - (masked[i] == "}")
                if depth == 0:
                    return m.start(), i + 1
                i += 1
    return None


def statement_end(masked, start):
    """Offset after the ';' that ends the statement beginning at start (parentheses balanced)."""
    depth = 0
    for i in range(start, len(masked)):
        c = masked[i]
        depth += (c == "(") - (c == ")")
        if c == ";" and depth == 0:
            return i + 1
    return None


def mutants_of(text, only_functions=None):
    """[(start, end, replacement, operator)] over the offsets of text."""
    masked = mask(text)
    span = None
    if only_functions:
        span = [r for r in (function_range(masked, f) for f in only_functions) if r]
    found = []
    for m in REL.finditer(masked):
        found.append((m.start(1), m.end(1), NEIGHBOUR[m.group(1)], "REL"))
    for m in LIM.finditer(masked):
        found.append((m.start(3), m.end(3), str(int(m.group(3)) + 1), "LIM"))
    for m in RELEASE.finditer(masked):
        before = masked[:m.start()].rstrip()
        if before and before[-1] not in ";{})":
            continue
        end = statement_end(masked, m.end() - 1)
        if end is not None and masked[m.start():end].count("\n") <= 3:
            found.append((m.start(), end, ";", "DEL"))
    for m in RETURN.finditer(masked):
        v = m.group(1)
        if v.startswith("OS_"):
            new = "OS_INTERNAL" if v == "OS_OK" else "OS_OK"
        else:
            new = "1" if v == "0" else "0"
        found.append((m.start(1), m.end(1), new, "RET"))
    if span is not None:
        found = [f for f in found if any(a <= f[0] < b for a, b in span)]
    return sorted(set(found))


def line_of(text, offset):
    return text.count("\n", 0, offset) + 1


def apply(text, mutant):
    start, end, repl, _ = mutant
    return text[:start] + repl + text[end:]


def evaluate(argv_build, argv_run, cwd, timeout_build=BUILD_TIMEOUT, timeout_run=RUN_TIMEOUT):
    """'invalido', 'muerto' or 'sobreviviente' for a mutant already written in the tree at cwd."""
    try:
        if subprocess.run(argv_build, cwd=cwd, capture_output=True, timeout=timeout_build).returncode != 0:
            return "invalido"
    except subprocess.TimeoutExpired:
        return "invalido"
    try:
        r = subprocess.run(argv_run, cwd=cwd, capture_output=True, timeout=timeout_run)
    except subprocess.TimeoutExpired:
        return "muerto"
    return "muerto" if r.returncode != 0 else "sobreviviente"


def covered_lines():
    import metricas
    if not any((ROOT / "out/cobertura").rglob("*.gcda")):
        metricas.ejecutar_pruebas_con_cobertura([])
    lines, _ = metricas.leer_gcov()
    return {k for k, c in lines.items() if c > 0}, set(lines)


def make_tree(dest):
    shutil.rmtree(dest, ignore_errors=True)
    dest.mkdir(parents=True)
    for d in COPIED:
        if (ROOT / d).exists():
            shutil.copytree(ROOT / d, dest / d, symlinks=True, ignore=shutil.ignore_patterns("__pycache__"))
    (dest / "out").mkdir()
    # Generated code and the guest DLLs that the Makefiles of the tests take from out/.
    for d in ("out/gen", "out/guest"):
        if (ROOT / d).exists():
            shutil.copytree(ROOT / d, dest / d)


def select(items, limit):
    """At most limit items, evenly spaced (deterministic)."""
    if limit is None or len(items) <= limit:
        return items
    step = len(items) / limit
    return [items[int(i * step)] for i in range(limit)]


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(ROOT / "out/calidad/mutacion.json"))
    ap.add_argument("--max-por-modulo", type=int)
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) // 2))
    ap.add_argument("--solo")
    args = ap.parse_args(argv[1:])
    covered, registered = covered_lines()
    modules = [m for m in MODULES if not args.solo or args.solo in m["nombre"]]

    plan, sin_cobertura = [], {}
    for mod in modules:
        todo = []
        for f in mod["archivos"]:
            text = (ROOT / f).read_text(encoding="utf-8")
            for mu in mutants_of(text, mod.get("funciones")):
                line = line_of(text, mu[0])
                if (f, line) in covered:
                    todo.append((mod, f, line, mu, text))
                else:
                    # gcov has no record of a line the compiler folded into
                    # another (for example a «return 0» merged with its test at
                    # -O1): that is not the same as a line that never ran.
                    motivo = "contador 0" if (f, line) in registered else "sin registro de gcov"
                    sin_cobertura.setdefault(mod["nombre"], []).append(
                        {"modulo": mod["nombre"], "archivo": f, "linea": line, "motivo": motivo, "operador": mu[3],
                         "original": text[mu[0]:mu[1]].strip(), "mutado": mu[2],
                         "contexto": text.splitlines()[line - 1].strip()})
        plan.extend(select(todo, args.max_por_modulo))
    print(f"mutar: {len(plan)} mutantes en líneas cubiertas, "
          f"{sum(len(v) for v in sin_cobertura.values())} en líneas sin cobertura, {args.jobs} trabajos", flush=True)

    base = ROOT / "out" / "mutantes"
    trees = []
    for j in range(args.jobs):
        make_tree(base / f"t{j}")
        trees.append(base / f"t{j}")
    free, lock = list(trees), threading.Lock()

    def work(item):
        mod, f, line, mu, text = item
        with lock:
            tree = free.pop()
        try:
            target = tree / f
            target.write_text(apply(text, mu), encoding="utf-8")
            out = tree / "out" / "t"
            tdir = tree / mod["pruebas"]
            state = evaluate(["make", "-C", str(tdir), "all", f"OUT={out}"], ["make", "-C", str(tdir), "run", f"OUT={out}"], tree)
            target.write_text(text, encoding="utf-8")
        finally:
            with lock:
                free.append(tree)
        return item, state

    # Control: the unmutated trees must pass, or every "muerto" would be noise.
    for mod in modules:
        tdir = trees[0] / mod["pruebas"]
        r = subprocess.run(["make", "-C", str(tdir), "run", f"OUT={trees[0] / 'out' / 't'}"], capture_output=True)
        if r.returncode != 0:
            print(f"mutar: las pruebas de {mod['pruebas']} fallan sin mutar; no se puede medir", file=sys.stderr)
            return 1

    results = []
    with ThreadPoolExecutor(args.jobs) as ex:
        for n, (item, state) in enumerate(ex.map(work, plan), 1):
            results.append((item, state))
            if n % 25 == 0:
                print(f"mutar: {n}/{len(plan)}", flush=True)

    summary, survivors = {}, []
    for (mod, f, line, mu, text), state in results:
        e = summary.setdefault(mod["nombre"], {"mutantes": 0, "muertos": 0, "sobrevivientes": 0, "invalidos": 0,
                                               "sin_cobertura": len(sin_cobertura.get(mod["nombre"], []))})
        e["mutantes"] += 1
        key = {"muerto": "muertos", "sobreviviente": "sobrevivientes", "invalido": "invalidos"}[state]
        e[key] += 1
        if state == "sobreviviente":
            survivors.append({"modulo": mod["nombre"], "archivo": f, "linea": line, "operador": mu[3],
                              "original": text[mu[0]:mu[1]].strip(), "mutado": mu[2],
                              "contexto": text.splitlines()[line - 1].strip()})
    for mod in modules:
        summary.setdefault(mod["nombre"], {"mutantes": 0, "muertos": 0, "sobrevivientes": 0, "invalidos": 0,
                                           "sin_cobertura": len(sin_cobertura.get(mod["nombre"], []))})
    tot = {k: sum(v[k] for v in summary.values()) for k in ("mutantes", "muertos", "sobrevivientes", "invalidos", "sin_cobertura")}
    for v in list(summary.values()) + [tot]:
        n = v["muertos"] + v["sobrevivientes"]
        v["puntuacion"] = round(100 * v["muertos"] / n, 1) if n else None
    # Spec H8, R3: every mutant in a line without coverage, with its line,
    # as the survivors (a count alone cannot be checked).
    uncovered = [m for mod in modules for m in sin_cobertura.get(mod["nombre"], [])]
    result = {"modulos": summary, "total": tot, "sobrevivientes": survivors, "sin_cobertura": uncovered,
              "operadores": ["REL", "LIM", "DEL", "RET"]}
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.out).write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    txt = [f"{n}: {v['muertos']} muertos, {v['sobrevivientes']} sobrevivientes, {v['invalidos']} inválidos, "
           f"{v['sin_cobertura']} sin cobertura, puntuación {v['puntuacion']} %" for n, v in summary.items()]
    txt.append("")
    txt += [f"{s['archivo']}:{s['linea']} [{s['operador']}] {s['original']} -> {s['mutado']}    {s['contexto']}" for s in survivors]
    if uncovered:
        txt += ["", "sin cobertura:"]
        txt += [f"{s['archivo']}:{s['linea']} ({s['motivo']}) [{s['operador']}] {s['original']} -> {s['mutado']}    "
                f"{s['contexto']}" for s in uncovered]
    Path(args.out).with_suffix(".txt").write_text("\n".join(txt) + "\n", encoding="utf-8")
    print(f"mutar: puntuación {tot['puntuacion']} %, {tot['muertos']} muertos, {tot['sobrevivientes']} sobrevivientes, "
          f"{tot['invalidos']} inválidos, {tot['sin_cobertura']} sin cobertura (detalle en {args.out})")
    shutil.rmtree(base, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
