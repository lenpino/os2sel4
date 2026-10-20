#!/usr/bin/env python3
"""Compares the serial outputs of two runs of scripts/ci.sh --run (Spec SP,
R8): a baseline taken before a change and the run after it.

Usage: scripts/compare-baseline.py BASE NEW [--only PATTERN]
  BASE, NEW  directories with <config>-<suite>.com1.log and .com2.log, as
             ci.sh --run leaves them in out/ci/serial/ (copy that directory
             elsewhere to keep it as a baseline, e.g. out/baseline-<spec>/).
  --only     compares only the files whose name contains PATTERN (for
             example «B-s6b»).
Exits with 0 if every file of BASE has its counterpart in NEW and both are
equal after the rules below; prints a unified diff of the first lines that
differ otherwise. Runs on macOS or in the container (Python 3 only).

Rules:
  - Carriage returns and blank lines are dropped in both ports.
  - COM1 (.com1.log) is compared whole: it is the output of the console
    server and must not change.
  - COM2 (.com2.log) is compared from the first line starting with «S1 OK»:
    before it is the kernel boot log, which depends on the machine.
  - In COM2, three fields that depend on the size and placement of the root
    task image (they change with any code change) are masked:
      «untypeds=N» of the «S1 OK» line                   -> untypeds=N
      the whole «S3 pool <n> caps <bytes> bytes (...)»   -> S3 pool (tamaño)
      addresses of the kernel warnings, «T0x<hex>» and
      «@<hex>]»                                          -> <dir>
  - S9 masks (Spec S9, «Regresión con la línea base»): the process server
    joins the boot of every image, so in COM2
      the line «S3 servidor proc listo» is dropped;
      in the «os2: estadisticas» lines, the free bytes of the root task
      Untyped («tareas=<bytes>,<n>») become the difference from the first
      «os2: estadisticas» line of the same file («tareas=Δ<diff>,<n>»; the
      number of tasks is kept). proc takes its own Untyped at boot, a fixed
      cost that this cancels, while any change of the consumption per case
      is still detected.
Any other difference, including the order of the lines, counts.
"""

import argparse
import difflib
import re
import sys
from pathlib import Path

# S9: lines dropped from COM2 (the new server of the boot).
DROPPED = (re.compile(r"^S3 servidor proc listo$"),)

# S9: free bytes of the root task in «os2: estadisticas», relative to the first one.
ESTADISTICAS = re.compile(r"^(os2: estadisticas .*tareas=)(\d+)(,.*)$")

MASKS = (
    (re.compile(r"untypeds=\d+"), "untypeds=N"),
    (re.compile(r"^S3 pool .*"), "S3 pool (tamaño)"),
    (re.compile(r"T0x[0-9a-f]+|@[0-9a-f]+\]"), "<dir>"),
)


def relativas(out):
    """«tareas=<bytes>» of «os2: estadisticas» as a difference from the first one (S9 mask)."""
    base = None
    res = []
    for line in out:
        m = ESTADISTICAS.match(line)
        if m:
            v = int(m.group(2))
            if base is None:
                base = v
            line = f"{m.group(1)}Δ{v - base}{m.group(3)}"
        res.append(line)
    return res


def lines(path, com2):
    text = path.read_bytes().decode("latin-1").replace("\r", "")
    out = [line for line in text.split("\n") if line.strip()]
    if com2:
        start = next((i for i, line in enumerate(out) if line.startswith("S1 OK")), 0)
        out = out[start:]
        for pattern, repl in MASKS:
            out = [pattern.sub(repl, line) for line in out]
        out = [line for line in out if not any(p.match(line) for p in DROPPED)]
        out = relativas(out)
    return out


def main():
    ap = argparse.ArgumentParser(description="Compara las salidas serie de dos corridas de ci.sh --run.")
    ap.add_argument("base", type=Path)
    ap.add_argument("new", type=Path)
    ap.add_argument("--only", default="")
    args = ap.parse_args()

    files = sorted(f for f in args.base.glob("*.com[12].log") if args.only in f.name)
    if not files:
        print(f"compare-baseline: no hay archivos en {args.base} que contengan «{args.only}»")
        return 1
    differ = 0
    for f in files:
        g = args.new / f.name
        if not g.exists():
            print(f"{f.name}: falta en {args.new}")
            differ += 1
            continue
        com2 = f.name.endswith(".com2.log")
        a, b = lines(f, com2), lines(g, com2)
        diff = list(difflib.unified_diff(a, b, f"base/{f.name}", f"nueva/{f.name}", lineterm="", n=0))
        print(f"{f.name}: {len(a)} líneas, {'iguales' if not diff else 'DIFIEREN'}")
        if diff:
            differ += 1
            print("\n".join(diff[:40]))
    print(f"compare-baseline: {len(files)} archivos, {differ} con diferencias")
    return 1 if differ else 0


if __name__ == "__main__":
    sys.exit(main())
