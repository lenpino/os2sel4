"""Static analysis of N1 (Spec SQ, R2; D-230, D-231, D-235, D-238):
gcc -fanalyzer and cppcheck over the own code. scripts/check-analisis.sh runs
it in the container.

Usage: python3 -I scripts/check_analisis.py check|list fanalyzer|cppcheck EXCEPTIONS [DETAIL]
  check  exits with 1 if a finding is not covered by EXCEPTIONS, if an
         exception allows more findings than there are (the lists can only
         shrink), if an exception is malformed, or if a file does not compile.
         Prints one line; the detail of every finding goes to DETAIL.
  list   prints every finding, ignoring EXCEPTIONS, in the format of the
         exceptions file, and exits with 0.

What is analyzed: every C file of the images (the compile commands of
out/build-*/, kernel and sel4runtime excluded; the code of stubgen included)
and of the host tests (the compile commands of «make -n» of test/*/Makefile).
The images and the host tests must be built first (scripts/ci.sh does). Paths
out/gen-*/ are normalized to out/gen/ and the findings are deduplicated by
file, line and message (D-238).

What counts: for fanalyzer, every warning of gcc; for cppcheck, the
categories error, warning, portability and performance, with
--check-level=exhaustive. The style category does not block (D-238).

EXCEPTIONS: one line per (file, check) pair, «path  check  count  # reason»,
where count is the exact number of findings of that check in that file. Lines
starting with # are comments.
"""

import json
import os
import re
import shlex
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GCC_DIAG = re.compile(r"^(/[^:]+):(\d+):\d+: (?:warning|error|fatal error): (.*)$")
GCC_TAG = re.compile(r"\[(-W[\w-]+)\]\s*$")
CPPCHECK_BLOCKING = ("error", "warning", "portability", "performance")
EXCEPTION_LINE = re.compile(r"^(\S+)\s+(\S+)\s+(\d+)\s+#\s*(\S.*)$")
GEN_DIR = re.compile(r"^out/gen[a-z0-9-]*/")
COMPILE = re.compile(r"^(?:\S*/)?(?:gcc|cc)$")


def relative(path):
    """Path relative to the repository root, with out/gen-*/ normalized."""
    p = os.path.normpath(path)
    root = str(ROOT) + "/"
    p = p[len(root):] if p.startswith(root) else p
    return GEN_DIR.sub("out/gen/", p)


def project_file(path):
    """True if path is own code: not the kernel, sel4runtime or a build directory."""
    p = os.path.normpath(path)
    if not p.startswith(str(ROOT) + "/"):
        return False
    r = p[len(str(ROOT)) + 1:]
    return not r.startswith(("kernel/", "out/build-")) and (not r.startswith("out/") or r.startswith("out/gen"))


def strip_command(argv, file):
    """Compiler arguments without the output, dependency, link and source arguments."""
    out, skip = [], 0
    for t in argv:
        if skip:
            skip -= 1
        elif t in ("-o", "-MT", "-MF"):
            skip = 1
        elif t in ("-MD", "-MMD", "-c") or t.endswith((".c", ".o", ".a")) or t.startswith("-fsanitize") \
                or t == "-fno-sanitize-recover=all":
            continue
        else:
            out.append(t)
    return out


def image_entries():
    """Compile commands of every image build (ninja -t compdb)."""
    entries = []
    for d in sorted((ROOT / "out").glob("build-*")):
        if not (d / "build.ninja").exists():
            continue
        r = subprocess.run(["ninja", "-C", str(d), "-t", "compdb"], capture_output=True, text=True, check=True)
        for e in json.loads(r.stdout):
            f = os.path.normpath(os.path.join(e["directory"], e["file"]))
            if not f.endswith(".c") or not project_file(f):
                continue
            argv = [a for a in shlex.split(e["command"]) if not a.endswith("ccache")]
            entries.append((e["directory"], f, argv[0], strip_command(argv[1:], f)))
    return entries


def test_entries():
    """Compile commands of the host tests, from «make -n -B run» of every test Makefile."""
    entries = []
    for mk in sorted((ROOT / "test").glob("*/Makefile")):
        d = mk.parent
        r = subprocess.run(["make", "-C", str(d), "-n", "-B", "run"], capture_output=True, text=True)
        for line in r.stdout.replace("\\\n", " ").splitlines():
            line = line.strip()
            try:
                argv = shlex.split(line)
            except ValueError:
                continue
            if not argv or not COMPILE.match(argv[0]):
                continue
            flags = strip_command(argv[1:], "")
            for src in (a for a in argv[1:] if a.endswith(".c")):
                f = os.path.normpath(os.path.join(d, src))
                if project_file(f):
                    entries.append((str(d), f, argv[0], flags))
    return entries


def collect():
    """Deduplicated (directory, file, compiler, flags) entries to analyze."""
    seen, entries = set(), []
    for e in image_entries() + test_entries():
        key = (e[1], tuple(e[3]))
        if key not in seen:
            seen.add(key)
            entries.append(e)
    return entries


def run_fanalyzer(entry):
    """(findings, failure) of gcc -fanalyzer on one entry. A finding is (file, line, check, message)."""
    directory, file, cc, flags = entry
    r = subprocess.run([cc, *flags, "-fanalyzer", "-O0", "-Wno-error", "-c", file, "-o", "/dev/null"], cwd=directory,
                       capture_output=True, text=True, env={**os.environ, "CCACHE_DISABLE": "1"})
    found = []
    for line in r.stderr.splitlines():
        m = GCC_DIAG.match(line)
        if m and project_file(m.group(1)):
            tag = GCC_TAG.search(m.group(3))
            msg = re.sub(r"(\s*\[(?:-W[\w-]+|CWE-\d+)\])+\s*$", "", m.group(3))
            found.append((relative(m.group(1)), int(m.group(2)), tag.group(1) if tag else "gcc", msg))
    failure = None
    if r.returncode != 0:
        failure = f"{relative(file)}: gcc terminó con código {r.returncode}: " + \
                  " | ".join(l for l in r.stderr.splitlines() if "error" in l)[:300]
    return found, failure


def fanalyzer():
    entries = collect()
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        results = list(ex.map(run_fanalyzer, entries))
    found = {f for fs, _ in results for f in fs}
    failures = sorted({fl for _, fl in results if fl})
    return sorted(found), failures


CPPCHECK_LINE = re.compile(r"^(/[^:]+):(\d+): \[(\w+)/(\w+)\] (.*)$")


def cppcheck_run(db):
    """Findings of cppcheck on a compile database, after normalization."""
    r = subprocess.run(["cppcheck", f"--project={db}", "--enable=warning,portability,performance",
                        "--check-level=exhaustive", "--inline-suppr", "--quiet", f"-j{os.cpu_count() or 4}",
                        "--template={file}:{line}: [{severity}/{id}] {message}"], capture_output=True, text=True)
    found = set()
    for line in r.stderr.splitlines():
        m = CPPCHECK_LINE.match(line)
        if m and m.group(3) in CPPCHECK_BLOCKING and project_file(m.group(1)):
            found.add((relative(m.group(1)), int(m.group(2)), m.group(4), m.group(5)))
    return sorted(found)


def cppcheck():
    import tempfile
    entries = collect()
    # «command» keeps the quotes of values such as -DNAME='"text"'; «arguments» does not.
    db = [{"directory": d, "file": f, "command": shlex.join([cc, *flags, "-c", f])} for d, f, cc, flags in entries]
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp, "compile_commands.json")
        path.write_text(json.dumps(db))
        return cppcheck_run(path), []


def read_exceptions(path):
    """Returns (exceptions, errors): {(file, check): (count, reason)} and the malformed lines."""
    exceptions, errors = {}, []
    for n, line in enumerate(Path(path).read_text(encoding="utf-8").splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        m = EXCEPTION_LINE.match(line)
        if m is None:
            errors.append(f"línea {n} de la lista de excepciones sin justificación o mal formada "
                          f"(«ruta  comprobación  cantidad  # razón»): {line}")
        elif (m.group(1), m.group(2)) in exceptions:
            errors.append(f"línea {n} de la lista de excepciones repetida: {m.group(1)} {m.group(2)}")
        else:
            exceptions[(m.group(1), m.group(2))] = (int(m.group(3)), m.group(4))
    return exceptions, errors


def compare(findings, exceptions):
    """Returns (new, stale): findings not covered, and exceptions that allow more than there are."""
    by_key = {}
    for f in findings:
        by_key.setdefault((f[0], f[2]), []).append(f)
    new, stale = [], []
    for key, fs in sorted(by_key.items()):
        allowed = exceptions.get(key, (0, ""))[0]
        if len(fs) > allowed:
            new.extend(fs)
    for key, (count, _) in sorted(exceptions.items()):
        have = len(by_key.get(key, []))
        if have < count:
            stale.append(f"la excepción {key[0]} {key[1]} permite {count} y hay {have}: bájela o bórrela")
    return new, stale


def main(argv):
    mode, tool, exceptions_path = argv[1], argv[2], argv[3]
    detail = argv[4] if len(argv) > 4 else None
    findings, failures = fanalyzer() if tool == "fanalyzer" else cppcheck()

    if mode == "list":
        counts = {}
        for f in findings:
            counts[(f[0], f[2])] = counts.get((f[0], f[2]), 0) + 1
        for (path, check), n in sorted(counts.items()):
            print(f"{path}  {check}  {n}  # PENDIENTE")
        for fail in failures:
            print(f"# no compila: {fail}")
        return 0

    exceptions, errors = read_exceptions(exceptions_path)
    new, stale = compare(findings, exceptions) if not errors else ([], [])
    if detail:
        Path(detail).parent.mkdir(parents=True, exist_ok=True)
        covered = {(f[0], f[2]) for f in findings} - {(f[0], f[2]) for f in new}
        with open(detail, "w", encoding="utf-8") as fh:
            for f in findings:
                state = "excepción" if (f[0], f[2]) in covered else "NUEVO"
                fh.write(f"{state}: {f[0]}:{f[1]}: [{f[2]}] {f[3]}\n")
            for fail in failures:
                fh.write(f"NO COMPILA: {fail}\n")
    for line in errors + stale + failures:
        print(f"{tool}: {line}")
    for f in new:
        print(f"{tool}: nuevo {f[0]}:{f[1]}: [{f[2]}] {f[3]}")
    if errors or stale or failures or new:
        print(f"{tool}: FALLA, {len(new)} nuevos, {len(stale)} excepciones obsoletas, {len(failures)} sin compilar, "
              f"{len(exceptions)} excepciones" + (f" (detalle en {detail})" if detail else ""))
        return 1
    print(f"{tool}: ok, 0 nuevos, {len(exceptions)} excepciones")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
