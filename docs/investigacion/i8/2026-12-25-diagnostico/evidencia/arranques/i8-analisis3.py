#!/usr/bin/env python3
"""Step 3 of the diagnosis of I-8: one line per boot and a summary per test.
Usage: i8-analisis3.py out/i8-paso3"""
import os, re, statistics, sys
D = sys.argv[1]
EV = re.compile(r"time: medida tarde clase=(\S+) retraso_us=(\d+) .*edad_ms=(\d+) menores=(\d+) menores_max_us=(\d+)")
CORTE = re.compile(r"time: medida tarde")
print("| Prueba | Arranque | rc | Eventos | Clase | Retraso (ms) | edad_ms | menores | Línea anterior (punto de la prueba) |")
print("|---|---|---|---|---|---|---|---|---|")
resumen = {}
for t in ("h7", "s12n", "h10cn", "h10dc"):
    edades = []; con = 0; total = 0; clases = {}
    for b in sorted(os.listdir(os.path.join(D, t))):
        p = os.path.join(D, t, b)
        lineas = open(os.path.join(p, "com2.log"), errors="replace").read().split("\n")
        rc = open(os.path.join(p, "rc.txt")).read().strip()
        total += 1
        evs = []
        for i, l in enumerate(lineas):
            m = EV.search(l)
            if m:
                pre = l[:m.start()]
                ant = pre if pre else next((x for x in reversed(lineas[:i]) if x.strip() and not x.startswith("time:")), "")
                evs.append((m, ant[:90], bool(pre)))
            elif CORTE.search(l):
                evs.append((None, l[:90], False))
        if evs:
            con += 1
        if not evs:
            print(f"| {t} | {b[-2:]} | {rc} | 0 | - | - | - | - | - |")
        for m, ant, cortada in evs:
            if m is None:
                print(f"| {t} | {b[-2:]} | {rc} | ? | línea mal formada | | | | `{ant}` |")
                continue
            clases[m.group(1)] = clases.get(m.group(1), 0) + 1
            edades.append(int(m.group(3)))
            nota = " (línea cortada)" if cortada else ""
            print(f"| {t} | {b[-2:]} | {rc} | {len(evs)} | {m.group(1)} | {int(m.group(2))/1000:.0f} | {m.group(3)} | "
                  f"{m.group(4)} ({int(m.group(5))/1000:.0f} ms) | `{ant}`{nota} |")
    resumen[t] = (total, con, clases, edades)
print()
print("| Prueba | Arranques | Con evento | Clases | edad_ms mínima | mediana | máxima |")
print("|---|---|---|---|---|---|---|")
for t, (total, con, clases, e) in resumen.items():
    cl = ", ".join(f"{k} {v}" for k, v in sorted(clases.items()))
    if e:
        print(f"| {t} | {total} | {con} | {cl} | {min(e)} | {statistics.median(e):.0f} | {max(e)} |")
    else:
        print(f"| {t} | {total} | {con} | - | - | - | - |")
