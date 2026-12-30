#!/usr/bin/env python3
"""Disk and summary of the measurement image sgm (Spec SG, R5).

Usage:
  sgm.py disco PLANTILLA SALIDA
  sgm.py resumen CARPETA ARRANQUES

disco adds to the H9 template the nine files that SGM.EXE deletes: for each
operation (n, o, f), one of 1, 8 and 32 MB, each with its clusters in order.

resumen reads com1-<k>.log and serial-<k>.log of each boot in CARPETA. For
each operation and size it prints, in ms, the time of DosDelete and the
longest wait of the other process, as the median and the range of the boots.
The wait counts as one of the delete only if it overlaps it; the summary says
in how many boots it did. Exits with 1 if a boot is incomplete, a call failed
or a case of the buffers at the end of a page did not give its result.
"""

import hashlib
import re
import statistics
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h9c  # noqa: E402
from sparse_image import write_image  # noqa: E402

OPS = {"n": "none (only the clock)", "o": "DosQueryCurrentDisk (os2)", "f": "DosSetFilePtr (files)"}
SIZES = (1, 8, 32)
CLUSTERS_PER_MB = (1 << 20) // h9c.TAM_CLUSTER


def make_disk(template, output):
    img, expected = h9a.leer_plantilla(Path(template))
    if hashlib.sha256(img).hexdigest() != expected:
        print("sgm: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    img = bytearray(img)
    v = h9a.Volumen(bytes(img))
    free = [c for c in range(2, v.clusters + 2) if v.entrada(c) == 0]
    need = len(OPS) * sum(SIZES) * CLUSTERS_PER_MB
    if len(free) < need + 1:
        print(f"sgm: faltan clústeres: {len(free)} libres, {need} pedidos", file=sys.stderr)
        return 1
    k = 0
    for op in OPS:
        for mb in SIZES:
            n = mb * CLUSTERS_PER_MB
            chain = free[k:k + n]
            k += n
            h9c.nuevo_archivo(img, f"{op.upper()}{mb:02d}     DAT".encode(), chain, n * h9c.TAM_CLUSTER)
            print(f"sgm: {op.upper()}{mb:02d}.DAT: {n} clústeres, {chain[0]} a {chain[-1]}")
    write_image(output, img)
    print(f"sgm: {output}: quedan {len(free) - k} libres; sha256={hashlib.sha256(img).hexdigest()}")
    return 0


def read_boot(folder, k):
    """({(op, size): fields}, lines of the page case) of one boot; the windows are in the order of SGM.EXE."""
    com1 = (folder / f"com1-{k}.log").read_bytes().decode("latin-1")
    hz = re.search(r"^time: tsc hz=(\d+)", (folder / f"serial-{k}.log").read_bytes().decode("latin-1"), re.M)
    lines = re.findall(r"^S0 SGM\.(\S+) (\w+)=(\d+)", com1, re.M)
    if not hz or ("fin", "ok", "1") not in lines:
        raise ValueError(f"arranque {k}: la corrida no está completa")
    if ("page", "bad", "0") not in lines:
        raise ValueError(f"arranque {k}: los buffers al final de una página no dan lo esperado")
    ms = 1024e3 / int(hz.group(1))
    out, asked = {}, {}
    for case, field, value in lines:
        if case.startswith("ask_"):
            asked[field] = int(value)
        elif case.startswith("del_"):
            d = out.setdefault((case[4], int(case[5:])), dict(asked))
            d[field] = int(value)
            asked.clear()   # the lines of the delete come after those of the other process
    for op in OPS:
        for size in (0, *SIZES):
            d = out.get((op, size), {})
            if d.get("rc") != 0 or d.get("errors") != 0 or not all(f in d for f in ("time_k", "when_k", "longest_k")):
                raise ValueError(f"arranque {k}: {op} {size} MB: falta un dato o una llamada falló")
            start, end = d["start_k"], d["start_k"] + d["time_k"]
            d["overlaps"] = d["when_k"] <= end and d["when_k"] + d["longest_k"] >= start
            d["delete_ms"], d["wait_ms"] = d["time_k"] * ms, d["longest_k"] * ms
    return out, [x for x in lines if x[0].startswith("page")]


def spread(v):
    return f"{statistics.median(v):8.1f} ({min(v):.1f} a {max(v):.1f})"


def summary(folder, boots):
    folder = Path(folder)
    try:
        runs = [read_boot(folder, k) for k in range(1, int(boots) + 1)]
    except (ValueError, OSError) as e:
        print(f"sgm: FALLA: {e}")
        return 1
    print(f"sgm: {len(runs)} arranques; tiempos en ms: mediana (mínimo a máximo)")
    print(f"{'operación del otro proceso':<28} {'MB':>3} | {'DosDelete':>28} | {'espera más larga':>28} | "
          f"{'en el borrado':>13} | {'llamadas':>9}")
    for op, name in OPS.items():
        for size in (0, *SIZES):
            d = [r[0][op, size] for r in runs]
            during = f"{sum(x['overlaps'] for x in d)} de {len(d)}" if size else "-"
            delete = spread([x["delete_ms"] for x in d]) if size else "-"
            print(f"{name:<28} {size:>3} | {delete:>28} | {spread([x['wait_ms'] for x in d]):>28} | {during:>13} | "
                  f"{statistics.median([x['calls'] for x in d]):>9.0f}")
    print("sgm: buffers al final de una página (igual en todos los arranques: "
          f"{'sí' if all(r[1] == runs[0][1] for r in runs) else 'NO'})")
    for case, field, value in runs[0][1]:
        print(f"  {case} {field}={value}")
    return 0


def main(argv):
    if len(argv) == 3 and argv[0] == "disco":
        return make_disk(argv[1], argv[2])
    if len(argv) == 3 and argv[0] == "resumen":
        return summary(argv[1], argv[2])
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
