#!/usr/bin/env python3
"""Disk and summary of the measurement image h9cm (Spec SC, section 6).

Usage:
  h9cm.py disco lejos PLANTILLA SALIDA
  h9cm.py resumen COM2...
  h9cm.py comparar RESUMEN_ANTES.json RESUMEN_DESPUES.json
  h9cm.py resumen --json SALIDA COM2...

disco lejos builds, from the H9 template, a disk whose first free cluster is
60 000: RELLENO.DAT takes every free cluster below it. The other disk of the
measurement is the template as it is (scripts/h9a_plantilla.py reconstruir).

resumen reads the COM2 of each boot. The lines «H9CM <phase> …» of the client
come in the order of the requests, and the lines «files: medida …» of files,
written when the client ends, in the same order: each phase takes its own
number of samples, and their operation must match. For each phase it prints
the samples of all the boots together (median, 95th percentile and maximum of
the occupancy of files for one request), the range of the medians of the
boots, and the total of the phase, as the median and the range of the boots:
in files (the sum of its samples) and in the client (from the first call to
the last answer). The calls of the sequence of 512 bytes are split into those
that take a cluster (0, 4, 8, …) and those that do not. In B the TSC
advances in coarse steps (H9a R3, section 6): there, only the totals of a
sequence are used. Exits with 1 if a boot is incomplete or lost samples.

comparar prints the ratio of the medians of two summaries made with --json.
"""

import argparse
import hashlib
import json
import re
import statistics
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h9c  # noqa: E402
from sparse_image import write_image  # noqa: E402

FIRST_FREE_FAR = 60000
SEQUENCE = "escribe512.secuencia"
WRITES_PER_CLUSTER = 4   # clusters of 2048 bytes, writes of 512


def make_disk(template, output):
    img, expected = h9a.leer_plantilla(Path(template))
    if hashlib.sha256(img).hexdigest() != expected:
        print("h9cm: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    img = bytearray(img)
    v = h9a.Volumen(bytes(img))
    chain = [c for c in range(2, FIRST_FREE_FAR) if v.entrada(c) == 0]
    h9c.nuevo_archivo(img, b"RELLENO DAT", chain, len(chain) * h9c.TAM_CLUSTER)
    write_image(output, img)
    print(f"h9cm: {output}: RELLENO.DAT, {len(chain)} clústeres ({chain[0]} a {chain[-1]}); "
          f"sha256={hashlib.sha256(img).hexdigest()}")
    return 0


def read_boot(path):
    """{phase: (samples of files in µs, µs of the client)} of one boot, in order."""
    text = Path(path).read_bytes().decode("latin-1").replace("\r", "")
    hz = re.search(r"^time: tsc hz=(\d+)", text, re.M)
    end = re.search(r"^files: medida fin muestras=(\d+) perdidas=(\d+)", text, re.M)
    if not hz or not end or not re.search(r"^H9CM OK [AB]$", text, re.M) or "H9CM FALLA" in text:
        raise ValueError(f"{path}: la corrida no está completa")
    us = 1e6 / int(hz.group(1))
    samples = re.findall(r"^files: medida op=(\w+) ciclos=(\d+)", text, re.M)
    if int(end.group(2)) != 0 or int(end.group(1)) != len(samples):
        raise ValueError(f"{path}: muestras perdidas")
    phases, k = {}, 0
    for name, op, n, cycles in re.findall(r"^H9CM (\S+) op=(\w+) llamadas=\d+ muestras=(\d+) ciclos=(\d+)", text, re.M):
        own = samples[k:k + int(n)]
        k += int(n)
        if len(own) != int(n) or any(o != op for o, _ in own):
            raise ValueError(f"{path}: las muestras de {name} no son de {op}")
        phases[name] = ([int(c) * us for _, c in own], int(cycles) * us)
    if k != len(samples):
        raise ValueError(f"{path}: {len(samples) - k} muestras sin fase")
    sequence = phases[SEQUENCE][0]
    phases[SEQUENCE + ".toma"] = (sequence[::WRITES_PER_CLUSTER], None)
    phases[SEQUENCE + ".dentro"] = ([s for i, s in enumerate(sequence) if i % WRITES_PER_CLUSTER], None)
    return phases


def p95(v):
    v = sorted(v)
    return v[min(len(v) - 1, (len(v) * 95 + 99) // 100 - 1)]


def summary(paths):
    boots = [read_boot(p) for p in paths]
    out = {}
    for name in boots[0]:
        per_boot = [b[name][0] for b in boots]
        together = [s for b in per_boot for s in b]
        medians = [statistics.median(b) for b in per_boot]
        totals = [sum(b) for b in per_boot]
        client = [b[name][1] for b in boots]
        out[name] = {
            "n": len(per_boot[0]), "median": statistics.median(together), "p95": p95(together), "max": max(together),
            "median_min": min(medians), "median_max": max(medians),
            "total": statistics.median(totals), "total_min": min(totals), "total_max": max(totals),
            "client": None if client[0] is None else statistics.median(client),
        }
    return out


def cmd_summary(args):
    try:
        out = summary(args.com2)
    except ValueError as e:
        print(f"h9cm: FALLA: {e}")
        return 1
    print(f"h9cm: {len(args.com2)} arranques; tiempos en µs; muestras por arranque")
    print(f"{'fase':<30} {'n':>4} | {'mediana':>10} {'p95':>10} {'máximo':>10} | {'medianas por arranque':>23} | "
          f"{'total files':>12} {'(mín a máx)':>25} | {'total cliente':>13}")
    for name, s in out.items():
        client = "-" if s["client"] is None else f"{s['client']:.1f}"
        print(f"{name:<30} {s['n']:>4} | {s['median']:>10.1f} {s['p95']:>10.1f} {s['max']:>10.1f} | "
              f"{s['median_min']:>10.1f} a {s['median_max']:>10.1f} | {s['total']:>12.1f} "
              f"{s['total_min']:>11.1f} a {s['total_max']:>11.1f} | {client:>13}")
    if args.json:
        Path(args.json).write_text(json.dumps(out, indent=1) + "\n")
    return 0


def cmd_compare(args):
    before, after = (json.loads(Path(p).read_text()) for p in (args.antes, args.despues))
    print(f"{'fase':<30} | {'mediana antes':>13} {'después':>10} {'veces':>7} | {'total antes':>13} {'después':>12} {'veces':>7}")
    for name, a in before.items():
        d = after[name]
        print(f"{name:<30} | {a['median']:>13.1f} {d['median']:>10.1f} {a['median'] / d['median']:>7.2f} | "
              f"{a['total']:>13.1f} {d['total']:>12.1f} {a['total'] / d['total']:>7.2f}")
    return 0


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="orden", required=True)
    d = sub.add_parser("disco")
    d.add_argument("modo", choices=["lejos"])
    d.add_argument("plantilla")
    d.add_argument("salida")
    r = sub.add_parser("resumen")
    r.add_argument("--json")
    r.add_argument("com2", nargs="+")
    c = sub.add_parser("comparar")
    c.add_argument("antes")
    c.add_argument("despues")
    a = ap.parse_args(argv)
    if a.orden == "disco":
        return make_disk(a.plantilla, a.salida)
    return cmd_summary(a) if a.orden == "resumen" else cmd_compare(a)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
