"""Checker of the kal42 naming rule (Spec SK, R4; D-214).
scripts/check-kal42.sh runs it in the container.

Usage:
  python3 -I scripts/check_kal42.py names EXCEPTIONS
      Reads on its standard input the NUL-separated list of files to check,
      relative to the current directory (the repository root). Exits with 1 if
      a file outside docs/, out/ and kernel/ uses a name with the project
      prefix that is not in EXCEPTIONS, if such a prefix appears in a path,
      if an exception is malformed or has no appearances.
  python3 -I scripts/check_kal42.py impl GEN API IDL [IDL ...] [--servers FILE]
      Checks the code stubgen generated in GEN from the IDL directories and
      API: the function a server implements for an operation of a core/
      service is kal42_ipc_<service>_<op>, and the one of an os2/ service is
      <service>_<op> (P1, P5). Exits with 1 otherwise, or if GEN has no
      demultiplexer of a core/ service.

Names: a name starts at the prefix and runs to the end of the identifier, so
-D<prefix>X and lib<prefix>x are checked as <prefix>X and <prefix>x. The
prefix is checked in code, comments and text alike. os_*, gen_/GEN_ and the
unprefixed internal names (clock_*, sel4arch_* and the like) are not checked.

EXCEPTIONS: one name per line, «name  # build» or «name  # personalidad», the
class of the inventory of SK. Lines starting with # are comments.
"""

import argparse
import re
import sys
from pathlib import Path

# The prefix is split so that this file does not contain it.
OLD = "os2" + "sel4"
NAME = re.compile(f"(?:{OLD}|{OLD.upper()})_\\w*")
SKIP_ROOTS = ("docs", "out", "kernel")
EXCEPTION_LINE = re.compile(r'^(\w+)\s+#\s*(build|personalidad)\s*$')

# Implementation declared in a gen_<service>_demux.h, and called in its .c.
IMPL_DECL = re.compile(r'^\S.*?\b(\w+)\(const struct gen_caller \*caller', re.M)
IMPL_CALL = re.compile(r'\b(\w+)\(caller, ')
DEMUX = re.compile(r'gen_(\w+)_demux\.[ch]')


def read_exceptions(path):
    """Returns (exceptions, errors): the listed names and the malformed lines."""
    exceptions, errors = [], []
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            m = EXCEPTION_LINE.match(line)
            if m is None or not NAME.fullmatch(m.group(1)):
                errors.append(f"kal42: línea {n} de la lista de excepciones mal formada («nombre  # build|personalidad»): {line}")
            else:
                exceptions.append(m.group(1))
    return exceptions, errors


def check_names(exceptions_path, stdin):
    paths = [p for p in stdin.read().split("\0") if p and p.split("/")[0] not in SKIP_ROOTS]
    exceptions, errors = read_exceptions(exceptions_path)
    status = 1 if errors else 0
    for e in errors:
        print(e)

    seen = set()
    for path in sorted(paths):
        if NAME.search(path):
            print(f"kal42: {path}: nombre de archivo con el prefijo del proyecto")
            status = 1
        try:
            text = Path(path).read_text(encoding="utf-8", errors="replace")
        except (FileNotFoundError, IsADirectoryError):
            continue  # deleted from the work tree, or a submodule
        if "\0" in text:
            continue
        bad = set()
        for name in NAME.findall(text):
            if name in exceptions:
                seen.add(name)
            else:
                bad.add(name)
        if bad:
            print(f"kal42: {path} usa {' '.join(sorted(bad))}")
            status = 1
    for exc in exceptions:
        if exc not in seen:
            print(f"kal42: la excepción {exc} no aparece en ningún archivo")
            status = 1
    if status == 0:
        print(f"kal42: sin el prefijo del proyecto fuera de las excepciones ({len(exceptions)} excepciones, "
              f"{len(paths)} archivos)")
    return status


def check_impl(gen, api, idl, servers):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "stubgen"))
    import modelo

    capa = {s.nombre: s.capa for s in modelo.cargar(idl, api, servers).servicios}
    status, checked = 0, {"core": 0, "os2": 0}
    for f in sorted(Path(gen).glob("servers/*/gen_*_demux.[ch]")):
        service = DEMUX.fullmatch(f.name).group(1)
        pattern = IMPL_DECL if f.suffix == ".h" else IMPL_CALL
        names = [n for n in pattern.findall(f.read_text()) if not n.startswith("gen_")]
        if not names:
            print(f"kal42: {f.relative_to(gen)} sin implementaciones")
            status = 1
            continue
        core = capa[service] == "core"
        expected = f"kal42_ipc_{service}_" if core else f"{service}_"
        bad = sorted({n for n in names if not n.startswith(expected) or (not core and n.startswith("kal42_"))})
        if bad:
            print(f"kal42: {f.relative_to(gen)} ({capa[service]}/) implementa {' '.join(bad)}; se espera {expected}<op>")
            status = 1
        checked[capa[service]] += 1
    if checked["core"] == 0:
        print(f"kal42: {gen} sin demultiplexores de servicios core/")
        status = 1
    if status == 0:
        print(f"kal42: implementaciones con kal42_ipc_ en core/ ({checked['core']} archivos) y sin él en os2/ "
              f"({checked['os2']} archivos)")
    return status


def main(argv, stdin):
    if len(argv) == 3 and argv[1] == "names":
        return check_names(argv[2], stdin)
    ap = argparse.ArgumentParser(prog="check_kal42.py impl")
    ap.add_argument("gen")
    ap.add_argument("api")
    ap.add_argument("idl", nargs="+")
    ap.add_argument("--servers")
    if len(argv) < 2 or argv[1] != "impl":
        ap.error("uso: check_kal42.py names EXCEPTIONS | impl GEN API IDL [IDL ...] [--servers FILE]")
    args = ap.parse_args(argv[2:])
    return check_impl(args.gen, args.api, args.idl, args.servers)


if __name__ == "__main__":
    sys.exit(main(sys.argv, sys.stdin))
