#!/usr/bin/env python3
"""Inventory of the imports of the H10 interpreter (Spec H10, R1; D-328).

Usage (in the container, after scripts/guest.sh):
  h10_inventory.py EXE RUNTIME_EXE LNK OUT_DIR

EXE is H10SH.EXE, RUNTIME_EXE is H10RT.EXE (the same runtime with an empty
main) and LNK is guest/h10sh/h10sh.lnk (the imports that the interpreter
declares). Writes into OUT_DIR:
  lxdump.txt      the dump of out/tools/lxdump (lib/lx, D-74)
  wdump.txt       the dump of the same file with `wdump -q -f -p`
  inventario.md   the table: each import with its name, origin, kind in
                  api/*.toml and the stage of H10 that needs it
  sha256.txt      the SHA-256 of EXE and RUNTIME_EXE

The imports of the two dumps must be the same set; if not, it exits with 1.
The origin is «runtime start-up» for an import of RUNTIME_EXE, «interpreter»
for one that LNK declares, or both; any other import comes from a function of
the runtime library that the interpreter calls («runtime library»; the map
H10SH.map of scripts/guest.sh names the module). The stage of an import that the map does not
implement, or implements as provisional, is a proposal of R1 (column
«Stage»), to be reviewed at the stop of R1; it is not a decision.
"""

import hashlib
import re
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools/lxdump"))
import lxdump as wd  # noqa: E402

IMPDEF = ROOT / "docs/investigacion/h6/2026-11-13/lib/os2386.impdef.tsv"
RE_LX_IMPORT = re.compile(r"^import (\w+)\.(\d+)$")
RE_LNK_IMPORT = re.compile(r"^import (\w+) (\w+)\.(\d+)$")

# Stage of H10 (Spec H10, «Stages») that needs each import whose semantics
# H10 adds or extends. A proposal of R1, not a decision.
STAGE = {
    ("DOSCALLS", 220): ("H10b", "current drive per process (D-339, 2)"),
    ("DOSCALLS", 255): ("H10b", "current directory per drive and process (D-339, 2)"),
    ("DOSCALLS", 274): ("H10b", "current directory per drive and process (D-339, 2)"),
    ("DOSCALLS", 275): ("H10b", "current drive per process (D-339, 2)"),
    ("DOSCALLS", 263): ("H10b", "enumeration (D-339, 1)"),
    ("DOSCALLS", 264): ("H10b", "enumeration (D-339, 1)"),
    ("DOSCALLS", 265): ("H10b", "enumeration (D-339, 1)"),
    ("DOSCALLS", 228): ("H10b", "search of a program along PATH (D-337, 3); it needs relative paths and enumeration"),
    ("DOSCALLS", 273): ("H10b", "relative paths, «X:name», «..» (D-339, 2)"),
    ("DOSCALLS", 281): ("H10c", "line mode on the console (D-341, 1)"),
    ("DOSCALLS", 283): ("H10a", "EXE from any volume (Spec H10, H10a)"),
    ("DOSCALLS", 280): ("H10d", "codeResult in a guest parent after BUG-014 (D-336, 7)"),
    ("DOSCALLS", 354): ("H10d", "XCPT_SIGNAL delivered to the handler (D-327)"),
    ("DOSCALLS", 378): ("H10d", "signal focus (D-327, 2)"),
    ("DOSCALLS", 418): ("H10d", "signal focus (D-327, 2)"),
    ("DOSCALLS", 235): ("H10d", "end of the foreground program on Ctrl+C (D-327)"),
}


def kinds() -> dict:
    """(module, ordinal) -> (name, kind) of every export in api/*.toml."""
    out = {}
    for f in sorted((ROOT / "api").glob("*.toml")):
        d = tomllib.loads(f.read_text())
        mod = d.get("dll", {}).get("name")
        for e in d.get("export", []):
            out[(mod, e["ordinal"])] = (e["name"], e["kind"])
    return out


def impdef_names() -> dict:
    """(module, ordinal) -> name, from the IMPDEF records of os2386.lib."""
    out = {}
    for line in IMPDEF.read_text().splitlines():
        f = line.split("\t")
        if len(f) >= 3 and f[2].startswith("@"):
            key = (f[0], int(f[2][1:]))
            # Several aliases per ordinal (DOS32X, Dos32X, DosX): DosX first.
            rank = (not f[1].startswith("Dos"), f[1].startswith("Dos32"))
            if key not in out or rank < out[key][0]:
                out[key] = (rank, f[1])
    out = {k: v[1] for k, v in out.items()}
    return out


def lx_imports(text: str) -> set:
    return {(m.group(1), int(m.group(2))) for m in map(RE_LX_IMPORT.match, text.splitlines()) if m}


def wdump_imports(text: str) -> set:
    modules = wd.section(text, "Import Module Name Table")
    out = set()
    for line in text.splitlines():
        m = wd.RE_IMPORT_ORD.search(line)
        if m:
            out.add((modules[int(m.group(1), 16) - 1], int(m.group(2), 16)))
    return out


def lnk_imports(path: Path) -> set:
    return {(m.group(2), int(m.group(3))) for m in map(RE_LNK_IMPORT.match, path.read_text().splitlines()) if m}


def table(imports, runtime, declared, kind, names) -> list:
    rows = ["| Import | Name | Origin | Kind in api/ | Stage | Why |",
            "| --- | --- | --- | --- | --- | --- |"]
    for key in sorted(imports):
        name, k = kind.get(key, (names.get(key, "?"), "absent"))
        origin = " and ".join(o for o, s in (("interpreter", declared), ("runtime start-up", runtime)) if key in s)
        # Neither declared nor in the start-up: a function of the runtime
        # library that the interpreter calls (H10SH.map names the module).
        origin = origin or "runtime library"
        stage, why = STAGE.get(key, ("exists" if k in ("remote", "local") else "?", ""))
        rows.append(f"| {key[0]}.{key[1]} | `{name}` | {origin} | {k} | {stage} | {why} |")
    return rows


def main(argv) -> int:
    if len(argv) != 5:
        print(__doc__, file=sys.stderr)
        return 2
    exe, rt, lnk, out = (Path(a) for a in argv[1:])
    out.mkdir(parents=True, exist_ok=True)
    lx = subprocess.run([str(ROOT / "out/tools/lxdump"), str(exe)], check=True, capture_output=True,
                        text=True).stdout
    wdt = wd.run_wdump(exe)
    rt_lx = subprocess.run([str(ROOT / "out/tools/lxdump"), str(rt)], check=True, capture_output=True,
                           text=True).stdout
    (out / "lxdump.txt").write_text(lx)
    (out / "wdump.txt").write_text(wdt)
    (out / "lxdump-runtime.txt").write_text(rt_lx)
    a, b = lx_imports(lx), wdump_imports(wdt)
    if a != b:
        print(f"h10_inventory: lxdump and wdump differ: {sorted(a ^ b)}", file=sys.stderr)
        return 1
    runtime, declared = lx_imports(rt_lx), lnk_imports(lnk)
    rows = table(a, runtime, declared, kinds(), impdef_names())
    (out / "inventario.md").write_text("\n".join(rows) + "\n")
    sums = [f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}" for p in (exe, rt)]
    (out / "sha256.txt").write_text("\n".join(sums) + "\n")
    print("\n".join(rows))
    print(f"h10_inventory: {len(a)} imports, lxdump = wdump; runtime start-up: "
          + ", ".join(f"{m}.{o}" for m, o in sorted(runtime)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
