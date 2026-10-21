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
      is still detected;
      the lines «proc: fin pid=<n> motivo=<m> codigo=<c>» (result of a
      process without a parent, which proc logs and drops) and «S3 eco
      memoria: proclife.exit pid=<n>» (the memory echo of S3 and S7, a
      participant of proclife) are removed from both runs, and the
      comparator prints how many it removed of each kind in each run, by
      reason and code (a base taken after S9, such as out/baseline-S9-E12,
      already has them). That they match the processes ended is checked by the tests:
      test-s3.sh (one proclife.exit per process ended) and, from R6,
      s6b_comprobar.py (one proc: fin per os2: fin).
  - ST masks (Spec ST, «Precisiones tras S9», and implementation decision of
    R2): the time server boots first in every image, so in COM2 four lines
    are dropped. Each one is compensated by scripts/time_comprobar.py, which
    every test-*.sh runs before passing (time_ok of common.sh):
      «S3 servidor time listo»: the check requires it once, after the
      other time lines;
      «time: tsc hz=<n> bootinfo_mhz=<n> invariante=<0|1>» (the values
      change between runs): required once, first, with hz > 0;
      «time: aviso: el contador no es invariante»: required if and only if
      the tsc line of the same run has invariante=0, and forbidden in B,
      whose counter must be invariant;
      «time: irq pin=<n> observada»: required once, with the pin expected
      for the configuration (2 in A and B).
    Any other line starting with «time: » fails the check.
Any other difference, including the order of the lines, counts.
"""

import argparse
import difflib
import re
import sys
from pathlib import Path

# Lines dropped from COM2: S9, the new process server; ST, the time server
# and its boot lines (compensated by scripts/time_comprobar.py).
DROPPED = (
    re.compile(r"^S3 servidor proc listo$"),
    re.compile(r"^S3 servidor time listo$"),
    re.compile(r"^time: tsc hz=\d+ bootinfo_mhz=\d+ invariante=[01]$"),
    re.compile(r"^time: aviso: el contador no es invariante$"),
    re.compile(r"^time: irq pin=\d+ observada$"),
)

# S9: new lines of the end of a process, removed and counted by kind (the
# kind keeps reason and code).
CONTADAS = (
    (re.compile(r"^proc: fin pid=\d+ (motivo=\d+ codigo=\d+)$"), "proc: fin {}"),
    (re.compile(r"^S3 eco memoria: proclife\.exit pid=\d+$"), "S3 eco memoria: proclife.exit"),
)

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


def contar(out, cuenta):
    """Removes the S9 end lines from out and adds them to cuenta by kind."""
    res = []
    for line in out:
        for patron, clave in CONTADAS:
            m = patron.match(line)
            if m:
                clave = clave.format(*m.groups())
                cuenta[clave] = cuenta.get(clave, 0) + 1
                break
        else:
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
        if com2:
            cuenta_a, cuenta_b = {}, {}
            a, b = contar(a, cuenta_a), contar(b, cuenta_b)
            for clave in sorted(set(cuenta_a) | set(cuenta_b)):
                print(f"{f.name}: quitadas «{clave}»: base {cuenta_a.get(clave, 0)}, nueva {cuenta_b.get(clave, 0)}"
                      " (máscara de S9)")
        diff = list(difflib.unified_diff(a, b, f"base/{f.name}", f"nueva/{f.name}", lineterm="", n=0))
        print(f"{f.name}: {len(a)} líneas, {'iguales' if not diff else 'DIFIEREN'}")
        if diff:
            differ += 1
            print("\n".join(diff[:40]))
    print(f"compare-baseline: {len(files)} archivos, {differ} con diferencias")
    return 1 if differ else 0


if __name__ == "__main__":
    sys.exit(main())
