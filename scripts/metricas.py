"""Metrics of N2 (Spec SQ, R5; D-233, D-238): out/calidad/metricas.json.

Usage: python3 -I scripts/metricas.py [--out FILE] [--previous FILE] [--serial DIR] [--skip-coverage]
                                      [--skip-style]
  Measures, and only measures: no threshold fails (the thresholds are set at
  the close of SM, D-233). Prints a summary and, with --previous, the
  numeric differences from that file (the metrics of the previous spec).
  --serial is the directory of the serial logs of the run it analyzes (by
  default out/ci/serial, the one of scripts/ci.sh --run).

What it measures:
  lineas       lines of code per component (without comments or blank lines;
               the Python count is approximate: docstrings count as code)
  binarios     size in bytes of the images and the task ELFs of every build
  excepciones  entries and counted findings of every exception list, and the
               suppressions in the sources (pragma diagnostic, -Wno-, cppcheck-suppress)
  estilo       cppcheck style findings of the own code (they do not block, D-238)
  cobertura    line and branch coverage (gcov) of the host tests, per component,
               and the source files no host test compiles
  costo        cost per thread and per space, measured in the serial logs of
               the run it analyzes (D-249, 10). A previous file without
               «registros» in costo (the closes of SM and S13, which took it
               from out/baseline-SQ) has those values as not measured: they
               are left out of the comparison.
  mutacion     score of scripts/mutar.py (out/calidad/mutacion.json), if it exists
  avisos       anomalies of the measurement itself (a test that fails under
               coverage, a missing input)

test/review is excluded from every measure (REVIEW_TESTS): those tests belong
to the review agent and fail on purpose until the fixes that precede H5b.

The images and the host tests must be built (scripts/ci.sh does). Runs in the
container (scripts/metricas.sh).
"""

import argparse
import json
import os
import re
import shlex
import shutil
import statistics
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_analisis as ca  # noqa: E402
import check_arquitectura as car  # noqa: E402

ROOT = ca.ROOT
# test/review holds the reproductions of the review agent (docs/revision-bugs/).
# They are not part of the suite: they express the correct behavior and fail on
# purpose until the bugs are fixed, just before H5b. They count neither as code
# nor as host tests for coverage.
REVIEW_TESTS = "test/review"
EXCLUDE = ("kernel", "out", "docs", ".git", REVIEW_TESTS)
CODE_DIRS = ("lib", "servers", "monitor", "roottask")
GEN_COMPONENT = "out/gen"


def component(path):
    parts = path.split("/")
    if parts[0] in ("lib", "servers", "test", "tools") and len(parts) > 2:
        return "/".join(parts[:2])
    return parts[0] if len(parts) > 1 else "(raíz)"


def tracked_files():
    for d, dirs, names in os.walk(ROOT):
        rel = os.path.relpath(d, ROOT)
        dirs[:] = [x for x in dirs if os.path.normpath(os.path.join(rel, x)) not in EXCLUDE and x != "__pycache__"]
        for n in names:
            yield os.path.normpath(os.path.join(rel, n))


def count_lines(path):
    text = (ROOT / path).read_text(encoding="utf-8", errors="replace")
    if path.endswith((".c", ".h", ".S")):
        text = car.strip_lexical(text)
        return sum(1 for l in text.splitlines() if l.strip())
    return sum(1 for l in text.splitlines() if l.strip() and not l.strip().startswith("#"))


def lineas(files):
    out = {}
    for f in files:
        if f.endswith((".c", ".h", ".S", ".py")):
            c = component(f)
            out[c] = out.get(c, 0) + count_lines(f)
    out["total"] = sum(out.values())
    return dict(sorted(out.items()))


def binarios(avisos):
    out = {}
    builds = sorted((ROOT / "out").glob("build-*"))
    if not builds:
        avisos.append("binarios: no hay directorios out/build-*")
    for b in builds:
        for sub in ("images",):
            for f in sorted((b / sub).glob("*")):
                out[f"{b.name[6:]}/{sub}/{f.name}"] = f.stat().st_size
        for d in ("servers", "monitor", "roottask", "test"):
            for f in sorted((b / d).rglob("*")):
                if f.is_file() and os.access(f, os.X_OK) and f.read_bytes()[:4] == b"\x7fELF":
                    out[f"{b.name[6:]}/{f.relative_to(b)}"] = f.stat().st_size
    return out


def excepciones(files):
    out = {}
    for tool in ("fanalyzer", "cppcheck"):
        ex, _ = ca.read_exceptions(ROOT / "scripts" / f"{tool}-exceptions.txt")
        out[tool] = {"entradas": len(ex), "hallazgos": sum(c for c, _ in ex.values())}
    config, _ = car.read_rules(ROOT / "docs" / "reglas-arquitectura.toml")
    out["arquitectura"] = {"entradas": sum(len(car.exceptions_of(r)) for r in config["rule"])}
    patterns = {"pragma_diagnostic": r"#\s*pragma\s+GCC\s+diagnostic", "wno": r"-Wno-[\w-]+",
                "cppcheck_suppress": r"cppcheck-suppress"}
    supp = dict.fromkeys(patterns, 0)
    for f in files:
        if f.endswith((".c", ".h", ".S", ".py", ".txt", ".sh", ".cmake")) or f.endswith("Makefile") or f == "CMakeLists.txt" \
                or f.endswith("/CMakeLists.txt"):
            if f.startswith("scripts/check_") or f.startswith("test/host/test_"):
                continue
            text = (ROOT / f).read_text(encoding="utf-8", errors="replace")
            for k, p in patterns.items():
                supp[k] += len(re.findall(p, text))
    out["supresiones"] = supp
    return out


def estilo(avisos):
    """Unique cppcheck style findings of the own code (D-238)."""
    import tempfile
    entries = ca.collect()
    db = [{"directory": d, "file": f, "command": shlex.join([cc, *flags, "-c", f])} for d, f, cc, flags in entries]
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp, "compile_commands.json")
        path.write_text(json.dumps(db))
        r = subprocess.run(["cppcheck", f"--project={path}", "--enable=style", "--check-level=exhaustive",
                            "--inline-suppr", "--quiet", f"-j{os.cpu_count() or 4}",
                            "--template={file}:{line}: [{severity}/{id}] {message}"], capture_output=True, text=True)
    found = set()
    for line in r.stderr.splitlines():
        m = ca.CPPCHECK_LINE.match(line)
        if m and m.group(3) == "style" and ca.project_file(m.group(1)):
            found.add((ca.relative(m.group(1)), int(m.group(2)), m.group(4), m.group(5)))
    por_id, por_comp = {}, {}
    for f, _, i, _ in found:
        por_id[i] = por_id.get(i, 0) + 1
        c = component(f)
        por_comp[c] = por_comp.get(c, 0) + 1
    return {"total": len(found), "por_comprobacion": dict(sorted(por_id.items())),
            "por_componente": dict(sorted(por_comp.items()))}


def makefiles_de_pruebas():
    """The Makefiles of the host tests that the coverage step runs (without REVIEW_TESTS)."""
    return [mk for mk in sorted((ROOT / "test").glob("*/Makefile"))
            if mk.parent.relative_to(ROOT).as_posix() != REVIEW_TESTS]


def ejecutar_pruebas_con_cobertura(avisos):
    """Builds and runs every host test with gcov instrumentation, in out/cobertura/<test>."""
    base = ROOT / "out" / "cobertura"
    shutil.rmtree(base, ignore_errors=True)
    # Some Makefiles also compile with -ffreestanding or link with -nostdlib (a library without
    # external symbols, an ELF without libc); --coverage would add the gcov ones, so the wrapper skips them.
    wrapper = base / "bin" / "gcc-cov"
    wrapper.parent.mkdir(parents=True)
    wrapper.write_text('#!/bin/sh\nfor a in "$@"; do case "$a" in -ffreestanding|-nostdlib) exec gcc "$@";; esac; done\n'
                       'exec gcc --coverage "$@"\n')
    wrapper.chmod(0o755)
    for mk in makefiles_de_pruebas():
        name = mk.parent.name
        out_dir = base / name
        out_dir.mkdir(parents=True)
        r = subprocess.run(["make", "-k", "-C", str(mk.parent), f"OUT={out_dir}", f"CC={wrapper}", "run"],
                           capture_output=True, text=True)
        if r.returncode != 0:
            avisos.append(f"cobertura: test/{name} terminó con código {r.returncode} con --coverage")


def leer_gcov():
    """({(file, line): max count}, {(file, line, branch): max count}) merged over out/cobertura/**/*.gcda."""
    base = ROOT / "out" / "cobertura"
    lines, branches = {}, {}
    for gcda in sorted(base.rglob("*.gcda")):
        r = subprocess.run(["gcov", "-b", "-c", "--json-format", "--stdout", gcda.name], cwd=gcda.parent,
                           capture_output=True, text=True)
        for doc in r.stdout.splitlines():
            if not doc.startswith("{"):
                continue
            data = json.loads(doc)
            cwd = data.get("current_working_directory", str(gcda.parent))
            for fl in data["files"]:
                p = os.path.normpath(os.path.join(cwd, fl["file"]))
                if not p.startswith(str(ROOT) + "/"):
                    continue
                rel = ca.relative(p)
                if not (rel.startswith(CODE_DIRS) or rel.startswith(GEN_COMPONENT)):
                    continue
                for ln in fl["lines"]:
                    k = (rel, ln["line_number"])
                    lines[k] = max(lines.get(k, 0), ln["count"])
                    for i, b in enumerate(ln.get("branches", [])):
                        kb = (rel, ln["line_number"], i)
                        branches[kb] = max(branches.get(kb, 0), b["count"])
    return lines, branches


def cobertura(avisos):
    """Line and branch coverage of the host tests, merged over every test binary."""
    ejecutar_pruebas_con_cobertura(avisos)
    lines, branches = leer_gcov()
    per, seen = {}, {k[0] for k in lines}
    for (f, _), c in lines.items():
        e = per.setdefault(component(f) if not f.startswith(GEN_COMPONENT) else GEN_COMPONENT, [0, 0, 0, 0])
        e[0] += 1
        e[1] += c > 0
    for (f, _, _), c in branches.items():
        e = per.setdefault(component(f) if not f.startswith(GEN_COMPONENT) else GEN_COMPONENT, [0, 0, 0, 0])
        e[2] += 1
        e[3] += c > 0
    out = {}
    for c, (n, hit, nb, hitb) in sorted(per.items()):
        out[c] = {"lineas": n, "cubiertas": hit, "porcentaje": round(100 * hit / n, 1) if n else None,
                  "ramas": nb, "ramas_cubiertas": hitb, "porcentaje_ramas": round(100 * hitb / nb, 1) if nb else None}
    tot = [sum(v[k] for v in out.values()) for k in ("lineas", "cubiertas", "ramas", "ramas_cubiertas")]
    out["total"] = {"lineas": tot[0], "cubiertas": tot[1], "porcentaje": round(100 * tot[1] / tot[0], 1),
                    "ramas": tot[2], "ramas_cubiertas": tot[3], "porcentaje_ramas": round(100 * tot[3] / tot[2], 1)}
    sin = sorted(f for f in tracked_files() if f.endswith(".c") and f.startswith(CODE_DIRS) and f not in seen)
    return {"componentes": out, "archivos_sin_prueba_del_host": sin}


def costo(serial, avisos):
    """Cost per thread (s10a lines) and per space (vmctl of os2: estadisticas) in
    the serial logs of the analyzed run (D-249, 10)."""
    out = {"registros": rel(serial)}
    hilo = serial / "B-s10a.com2.log"
    if hilo.exists():
        rows = re.findall(r"^S10A hilo costo tid=(\d+) usuario=(\d+) interno=(\d+) tablas=(\d+)", hilo.read_text(), re.M)
        steady = [tuple(map(int, r[1:])) for r in rows if int(r[3]) == 0]
        if steady:
            out["por_hilo"] = {"frames_usuario": steady[0][0], "frames_internos": steady[0][1], "tablas": steady[0][2],
                               "fuente": "B-s10a.com2.log, S10A hilo costo (hilos sin tablas nuevas)"}
    else:
        avisos.append(f"costo: falta {rel(hilo)}")
    stats = []
    for f in sorted(serial.glob("*.com2.log")):
        for m in re.finditer(r"^os2: estadisticas vmctl=(\d+),(\d+),(\d+)", f.read_text(), re.M):
            stats.append((f.name, int(m.group(3)), int(m.group(2))))
    by_file = {}
    for (fa, ea, ua), (fb, eb, ub) in zip(stats, stats[1:]):
        if fa == fb and ea - eb == 1:
            by_file.setdefault(fa.removesuffix(".com2.log"), []).append(ua - ub)
    if by_file:
        out["por_espacio"] = {"frames_vmctl_usados": {k: int(statistics.median(v)) for k, v in sorted(by_file.items())},
                              "fuente": f"líneas «os2: estadisticas vmctl=libres,usados,espacios» de {rel(serial)}, "
                                        "mediana por imagen de la diferencia de «usados» entre corridas con un espacio más"}
    else:
        avisos.append("costo: no hay pares consecutivos de líneas «os2: estadisticas» para el costo por espacio")
    return out


def flatten(d, prefix=""):
    for k, v in d.items():
        if isinstance(v, dict):
            yield from flatten(v, f"{prefix}{k}.")
        elif isinstance(v, (int, float)) and not isinstance(v, bool):
            yield f"{prefix}{k}", v


def rel(path):
    path = Path(path).resolve()
    return str(path.relative_to(ROOT)) if path.is_relative_to(ROOT) else str(path)


def compare(now, before):
    a, b = dict(flatten(now)), dict(flatten(before))
    # D-249, 10: costs without «registros» were not measured in their run.
    if "registros" not in (before.get("costo") or {}):
        a = {k: v for k, v in a.items() if not k.startswith("costo.")}
    return [f"{k}: {b[k]} -> {a[k]}" for k in sorted(a) if k in b and a[k] != b[k]] + \
           [f"{k}: nuevo ({a[k]})" for k in sorted(a) if k not in b]


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(ROOT / "out/calidad/metricas.json"))
    ap.add_argument("--previous")
    ap.add_argument("--serial", default=str(ROOT / "out/ci/serial"))
    ap.add_argument("--skip-coverage", action="store_true")
    ap.add_argument("--skip-style", action="store_true")
    args = ap.parse_args(argv[1:])
    avisos, files = [], sorted(tracked_files())
    result = {"commit": subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True,
                                       text=True).stdout.strip() or None,
              "lineas": lineas(files), "binarios": binarios(avisos), "excepciones": excepciones(files),
              "estilo": None if args.skip_style else estilo(avisos),
              "cobertura": None if args.skip_coverage else cobertura(avisos), "costo": costo(Path(args.serial), avisos)}
    mut = ROOT / "out/calidad/mutacion.json"
    result["mutacion"] = json.loads(mut.read_text()) if mut.exists() else None
    result["avisos"] = avisos
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.out).write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    cov = (result["cobertura"] or {}).get("componentes", {}).get("total")
    print(f"metricas: {result['lineas']['total']} líneas, {len(result['binarios'])} binarios, "
          + (f"estilo {result['estilo']['total']}, " if result["estilo"] else "")
          + (f"cobertura {cov['porcentaje']} % de líneas y {cov['porcentaje_ramas']} % de ramas, " if cov else "")
          + f"{len(avisos)} avisos (detalle en {args.out})")
    for a in avisos:
        print(f"metricas: aviso: {a}")
    if args.previous:
        before = json.loads(Path(args.previous).read_text())
        diffs = compare(result, before)
        print(f"metricas: {len(diffs)} diferencias con {args.previous}")
        if "registros" not in (before.get("costo") or {}):
            print("metricas: el costo por hilo y por espacio no se midió en esa corrida; no se compara (D-249, 10)")
        for d in diffs:
            print(f"  {d}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
