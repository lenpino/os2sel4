#!/usr/bin/env python3
"""Judgement of G5 (D-356): is h9cm slower after a change of the servers?

Usage:
  g5.py juzgar CARPETA        reads the summaries that scripts/test-g5.sh left

A round has four boots: the pair (antes, despues) and the control
(control1, control2), which is the image of before against itself. Every value
compared is the median of the boots of one kind. The quantities of a phase are:
  mediana   the time in files for one request, the median of the boot
  total     the time in files for the whole phase
  cliente   from the first call to the last answer, seen by the client. It
            includes what the server does outside the measured part.

The rule was fixed before the first measurement:
  control   = |control2 / control1 - 1|, the noise of that quantity
  inconclusa  the noise is over 5 %: nothing can be told
  peor        the ratio despues / antes is over 1.05, and the noise is not
  bien        any other case
G5 fails with one «peor», is inconclusive with one «inconclusa» and no
«peor», and passes otherwise. For each quantity it also prints in how many
pairs the image of after was slower, as information.

Exits with 0 if G5 passes, 1 if it fails or a summary is wrong, 2 if it is
inconclusive.
"""

import json
import statistics
import sys
from pathlib import Path

LIMIT = 0.05
KINDS = ("antes", "despues", "control1", "control2")
QUANTITIES = (("mediana", "median"), ("total", "total"), ("cliente", "client"))


def judge(boots):
    """boots: {kind: [summary of each round]}. [(phase, quantity, before, after, ratio, noise, slower, verdict)]"""
    rounds = {len(v) for v in boots.values()}
    names = {tuple(b) for v in boots.values() for b in v}
    if len(rounds) != 1 or 0 in rounds or len(names) != 1:
        raise ValueError("the rounds are not complete or do not have the same phases")
    rows = []
    for name in next(iter(names)):
        for label, key in QUANTITIES:
            series = {k: [b[name][key] for b in boots[k]] for k in KINDS}
            if series["antes"][0] is None:
                continue
            m = {k: statistics.median(v) for k, v in series.items()}
            ratio = m["despues"] / m["antes"]
            noise = abs(m["control2"] / m["control1"] - 1)
            slower = sum(d > a for a, d in zip(series["antes"], series["despues"]))
            verdict = "inconclusa" if noise > LIMIT else "peor" if ratio > 1 + LIMIT else "bien"
            rows.append((name, label, m["antes"], m["despues"], ratio, noise, slower, verdict))
    return rows


def main(argv):
    if len(argv) != 2 or argv[0] != "juzgar":
        print(__doc__, file=sys.stderr)
        return 1
    folder = Path(argv[1])
    try:
        boots = {k: [json.loads(p.read_text()) for p in sorted(folder.glob(f"{k}-*.json"))] for k in KINDS}
        rows = judge(boots)
    except (ValueError, OSError, KeyError) as e:
        print(f"g5: {e}", file=sys.stderr)
        return 1
    n = len(boots["antes"])
    print(f"g5: {n} pares y {n} de control; tiempos en µs")
    print(f"{'fase':<30} {'medida':<8} {'antes':>12} {'después':>12} {'razón':>7} {'control':>8} {'más lenta':>10}")
    for name, label, a, d, ratio, noise, slower, verdict in rows:
        print(f"{name:<30} {label:<8} {a:>12.1f} {d:>12.1f} {ratio:>7.4f} {noise:>8.4f} {slower:>6}/{n}  {verdict}")
    verdicts = {r[-1] for r in rows}
    result = "NO CUMPLE" if "peor" in verdicts else "INCONCLUSO" if "inconclusa" in verdicts else "CUMPLE"
    print(f"G5 {result}")
    return {"CUMPLE": 0, "NO CUMPLE": 1, "INCONCLUSO": 2}[result]


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
