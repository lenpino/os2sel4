#!/usr/bin/env python3
"""Summary of the latency of the load of a child in the loop of the OS/2
server (D-201, D-286, D-289, 5; Spec H7, R2), from the COM2 log of the h7m
image (OS2_MEDIDAS and OS2_MEDIDAS_DIFERIDAS, guest CARGALAT;
test/h7m/README.md).

Usage: scripts/latencia_h7.py <serial.log>...
Every log is one boot (its instants start again): each one is analyzed
alone and the measures of all of them are added together. The sends of the
monitor and the records of os2 pair by (pid, seq), so a line lost on COM2
loses one sample and does not shift the others. Prints, for every measure,
how many there are and their minimum, quartiles, median and maximum, in µs,
with no threshold:
  carga_os2      fin − inicio of «os2: medida execpgm»: the handler of
                 os2proc.exec_pgm until thread 1 of the child is started;
  log_execpgm    tras_log − fin: the line «os2: execpgm» of production that
                 the handler writes after the load, before its reply;
  cola_exec      inicio − envio of its DosExecPgm: the wait in the queue;
  carga_completa arranque − envio: from DosExecPgm in the guest to the first
                 thread_start of the child;
  retraso_carga  recepcion − envio of a DosQuerySysInfo sent while a load was
                 in course (inicio ≤ envio < fin): the delay of another process;
  retraso_log    the same, sent during the line of production
                 (fin ≤ envio < tras_log);
  retraso_fuera  the same, sent outside both;
  atencion       the handler of DosQuerySysInfo;
  hueco_carga    envio(seq + 1) − envio(seq) of the same querying process when
                 a load (inicio to tras_log) overlaps that interval: with one
                 CPU and os2 above the guests, the other process does not run
                 during a load, so its delay shows here and not in the queue;
  hueco_sin      the same gap with no load in it;
  retraso_hueco  hueco_carga − the median of hueco_sin of the same log: the
                 estimated delay of the other process for every load it met;
  parte_<name>   the ns of every part of the load, in µs, and «resto», the
                 load minus its parts (the work of os2 itself);
  impresion      the time os2 takes to write one «medida execpgm» line;
and the count of files.hold calls of every load (D-289, 5) and of the
samples lost (records beyond the buffers, or without their pair). Exits
with 0, or 1 if the logs have no loads.
"""

import re
import sys
from statistics import median, quantiles

EXECPGM = re.compile(r"^os2: medida execpgm (\S+) pid=(\d+) padre=(\d+) seq=(\d+) inicio_ns=(\d+) fin_ns=(\d+) "
                     r"tras_log_ns=(\d+) arranque_ns=(\d+) retenciones=(\d+)((?: \w+=\d+/\d+)*)$")
PARTE = re.compile(r" (\w+)=(\d+)/(\d+)")
QUERY = re.compile(r"^os2: medida query_sysinfo pid=(\d+) seq=(\d+) recepcion_ns=(\d+) atencion_ns=(\d+)$")
PERDIDAS_OS2 = re.compile(r"^os2: medida perdidas=(\d+) impresion_ns=(\d+)$")
ENVIO = re.compile(r"^monitor: medida (exec_pgm|query_sysinfo) pid=(\d+) seq=(\d+) envio_ns=(\d+)$")
PERDIDAS_MON = re.compile(r"^monitor: medida perdidas=(\d+)$")


def leer(texto):
    """The raw records of one log."""
    r = {"cargas": [], "consultas": [], "envios": {}, "perdidas": 0, "impresion": []}
    for linea in texto.replace("\r", "").split("\n"):
        if (m := EXECPGM.match(linea)):
            g = [int(x) for x in m.groups()[1:9]]
            partes = {p: (int(n), int(ns)) for p, n, ns in PARTE.findall(m.group(10))}
            r["cargas"].append({"nombre": m.group(1), "pid": g[0], "padre": g[1], "seq": g[2], "inicio": g[3],
                                "fin": g[4], "tras_log": g[5], "arranque": g[6], "retenciones": g[7],
                                "partes": partes})
        elif (m := QUERY.match(linea)):
            r["consultas"].append(tuple(int(x) for x in m.groups()))
        elif (m := ENVIO.match(linea)):
            r["envios"][(m.group(1), int(m.group(2)), int(m.group(3)))] = int(m.group(4))
        elif (m := PERDIDAS_OS2.match(linea)):
            r["perdidas"] += int(m.group(1))
            r["impresion"].append(int(m.group(2)))
        elif (m := PERDIDAS_MON.match(linea)):
            r["perdidas"] += int(m.group(1))
    return r


def medidas(texto):
    """(lists of µs by measure, files.hold counts, loads, samples lost) of one log."""
    r = leer(texto)
    nombres = ("carga_os2", "log_execpgm", "cola_exec", "carga_completa", "retraso_carga", "retraso_log",
               "retraso_fuera", "atencion", "hueco_carga", "hueco_sin", "retraso_hueco")
    m = {n: [] for n in nombres}
    m["impresion"] = [ns // 1000 for ns in r["impresion"]]
    perdidas = r["perdidas"]
    for c in r["cargas"]:
        m["carga_os2"].append((c["fin"] - c["inicio"]) // 1000)
        m["log_execpgm"].append((c["tras_log"] - c["fin"]) // 1000)
        suma = 0
        for p, (_, ns) in c["partes"].items():
            m.setdefault("parte_" + p, []).append(ns // 1000)
            suma += ns
        m.setdefault("parte_resto", []).append((c["fin"] - c["inicio"] - suma) // 1000)
        envio = r["envios"].get(("exec_pgm", c["padre"], c["seq"]))
        if envio is None:
            perdidas += 1
            continue
        m["cola_exec"].append((c["inicio"] - envio) // 1000)
        if c["arranque"] != 0:
            m["carga_completa"].append((c["arranque"] - envio) // 1000)
    for pid, seq, recepcion, atencion in r["consultas"]:
        m["atencion"].append(atencion // 1000)
        envio = r["envios"].get(("query_sysinfo", pid, seq))
        if envio is None:
            perdidas += 1
            continue
        if any(c["inicio"] <= envio < c["fin"] for c in r["cargas"]):
            nombre = "retraso_carga"
        elif any(c["fin"] <= envio < c["tras_log"] for c in r["cargas"]):
            nombre = "retraso_log"
        else:
            nombre = "retraso_fuera"
        m[nombre].append((recepcion - envio) // 1000)
    # Gaps between consecutive sends of every querying process (both sends present).
    tramos = [(c["inicio"], c["tras_log"]) for c in r["cargas"]]
    con, sin = [], []
    for pid in sorted({k[1] for k in r["envios"] if k[0] == "query_sysinfo"}):
        seqs = sorted(k[2] for k in r["envios"] if k[0] == "query_sysinfo" and k[1] == pid)
        for a, b in zip(seqs, seqs[1:]):
            if b != a + 1:
                continue
            e0, e1 = r["envios"][("query_sysinfo", pid, a)], r["envios"][("query_sysinfo", pid, b)]
            (con if any(i < e1 and f > e0 for i, f in tramos) else sin).append(e1 - e0)
    m["hueco_carga"] = [g // 1000 for g in con]
    m["hueco_sin"] = [g // 1000 for g in sin]
    if sin:
        base = median(sin)
        m["retraso_hueco"] = [int(g - base) // 1000 for g in con]
    retenciones = sorted({c["retenciones"] for c in r["cargas"]})
    return m, retenciones, len(r["cargas"]), perdidas


def resumen(v):
    """min, first quartile, median, third quartile and max of v."""
    if len(v) >= 2:
        q1, _, q3 = quantiles(v, n=4, method="inclusive")
    else:
        q1 = q3 = v[0]
    return f"n={len(v)} min={min(v)} q1={q1:g} mediana={median(v):g} q3={q3:g} max={max(v)} us"


def main(argv):
    if len(argv) < 2:
        print("uso: latencia_h7.py <serial.log>...", file=sys.stderr)
        return 2
    m, retenciones, n, perdidas = {}, set(), 0, 0
    for ruta in argv[1:]:
        with open(ruta, encoding="latin-1") as f:
            mi, ri, ni, pi = medidas(f.read())
        for nombre, v in mi.items():
            m.setdefault(nombre, []).extend(v)
        retenciones.update(ri)
        n += ni
        perdidas += pi
    if n == 0:
        print("latencia_h7: no hay cargas (¿imagen sin OS2_MEDIDAS_DIFERIDAS?)")
        return 1
    print(f"latencia_h7: arranques={len(argv) - 1} cargas={n} "
          f"files.hold por carga={','.join(map(str, sorted(retenciones)))} muestras perdidas={perdidas}")
    for nombre, v in m.items():
        print(f"latencia_h7: {nombre} {resumen(v)}" if v else f"latencia_h7: {nombre} n=0")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
