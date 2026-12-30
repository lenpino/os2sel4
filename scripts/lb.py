#!/usr/bin/env python3
"""Disk and summary of the baseline images lbm and lbo (Spec SB, section 3).

Usage:
  lb.py disco SONDA REPOSO ESCRITURAS LECTURAS PLANTILLA SALIDA
  lb.py resumen A|B lbm|lbo CARPETA [--json SALIDA]
  lb.py perturba --sin RESUMEN.json... --con RESUMEN.json...

disco builds a fresh disk from the H9 template, with LB.CFG (the probe, the
idle seconds and the number of calls of each load) and R4MB.DAT (4 MB).

resumen reads serial-<k>.log (and com1-<k>.log of lbo) of each boot in CARPETA
and writes the tables of section 3.4: the delays of the probe without load,
with writes and with reads; the three times of each request of the load and
the parts of its service; the counter; and the segments of 2 s. All the boots of
one folder have the same probe. Exits with 1 if a boot is incomplete, lost
records, or its records do not join.

perturba is criterion 2: the medians of h9cm with the stamps (h9cms) against
those without them, from the summaries of scripts/h9cm.py.

The delay of a start is counted from its scheduled instant to the end of the
operation that covered it. Percentiles are of the nearest rank. Everything is
calculated in cycles of the counter and written in µs or ms.
"""

import argparse
import bisect
import hashlib
import json
import math
import re
import statistics
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

READ_FILE_BYTES = 4 << 20
CLUSTER = 2048
CHUNK = 16384            # the transfer window: files receives one request per chunk
STOP_MS = 155            # the threshold of the rule of I-8, that of time (I-8, M2)
SEGMENT_S = 2
SERVICE_IO = 9
KIND_OS2, KIND_NATIVE = 1, 2   # GEN_KIND_* of gen_transport.h
K_BITS = 10              # clock_k of LBO.EXE: the counter shifted right 10 bits
PHASES = ("reposo", "escritura", "lectura")
PROBES = {
    "s": "sleep (G1)", "t": "pipe (G1)", "r": "read of ram (G2a)", "d": "open and close on disk (G2b)",
    "q": "empty call (IPC)", "n": "none: the counter alone (G4)",
}
# The limits of the design, section 2: (with the port driver, with DMA), in ms. With DMA, the
# 4 ms of the pipe and of ram are experimental limits (D-356); 2 and 1 ms stay as goals.
LIMITS_MS = {"s": ("G1", 10.0, 2.0), "t": ("G1", 10.0, 4.0), "r": ("G2a", 5.0, 4.0), "d": ("G2b", 60.0, 5.0)}
G3_LIMIT_MS = 230.0      # one growing write of 65 536 bytes; with DMA it is set after the probe
G4_LIMIT = (0.40, 0.80)


class BadRun(Exception):
    pass


# --- Calculation ------------------------------------------------------------

def percentile(values, p):
    """Nearest rank: the smallest value with at least p % of the values at or below it."""
    if not values:
        raise ValueError("percentile of nothing")
    ordered = sorted(values)
    return ordered[max(1, math.ceil(p / 100 * len(ordered))) - 1]


def delays(records, base, period):
    """[(scheduled instant, delay)] of every start that the operations covered.

    records are (start number, before, after) in order. An operation answers to its
    own start and to the later ones whose instant had come when it ended, up to
    the start of the next operation, which has its own record.
    """
    out = []
    for k, (start, _, after) in enumerate(records):
        limit = records[k + 1][0] if k + 1 < len(records) else None
        s = start
        while s == start or (base + s * period <= after and (limit is None or s < limit)):
            out.append((base + s * period, after - (base + s * period)))
            s += 1
    return out


def stop_candidates(stamps, threshold):
    """Intervals longer than threshold between two consecutive stamps of anybody."""
    ordered = sorted(stamps)
    return [(a, b) for a, b in zip(ordered, ordered[1:]) if b - a > threshold]


def literal_stops(gaps, stamps):
    """Conditions 2 and 3 of the rule before its correction of 30 December 2026 (a count only): gaps of the counter
    (start, end) with no stamp of another process inside."""
    ordered = sorted(stamps)
    return [(a, b) for a, b in gaps if bisect.bisect_right(ordered, a) == bisect.bisect_left(ordered, b)]


def segments(begin, end, length):
    """[begin, end) in pieces of length; the last one may be shorter."""
    out = []
    while begin < end:
        out.append((begin, min(begin + length, end)))
        begin += length
    return out


def touches(a, b):
    return a[0] < b[1] and b[0] < a[1]


def without(interval, pieces, removed):
    """The pieces of interval that do not touch removed (None: all of them)."""
    return [p for p in pieces if removed is None or not touches(p, removed)]


def inside(t, pieces):
    return any(a <= t < b for a, b in pieces)


def counter_rate(buckets, pieces):
    """Readings per cycle of the counter in the pieces; a bucket counts in proportion to its overlap."""
    readings = length = 0.0
    for a, b in pieces:
        length += b - a
        for start, end, n in buckets:
            o = min(b, end) - max(a, start)
            if o > 0:
                readings += n * o / (end - start)
    return readings / length if length else None


def unfold(k, near):
    """The counter, in cycles, of a clock_k of 32 bits, the nearest to the instant near."""
    span = 1 << (32 + K_BITS)
    v = k << K_BITS
    return v + round((near - v) / span) * span


def join_call(call, stamps, n):
    """The three times of one call of the load and the parts of its service.

    stamps are the n requests of files made inside the call. between is what
    passes from the answer of one chunk to the arrival of the next: the return of
    one and the queue of the other, which cannot be told apart."""
    _, _, start, end = call
    if len(stamps) != n:
        raise BadRun(f"a call of the load has {len(stamps)} requests in files and not {n}")
    queue = stamps[0]["in"] - start
    service = sum(s["service"] for s in stamps)
    back = end - (stamps[-1]["in"] + stamps[-1]["service"])
    between = end - start - queue - service - back
    parts = {f: sum(s[f] for s in stamps) for f in ("wait", "copy", "flush")}
    rest = service - sum(parts.values())
    if min(queue, back, between, rest) < 0:
        raise BadRun("the times of a call do not add up")
    return {"total": end - start, "queue": queue, "service": service, "between": between, "return": back,
            **parts, "rest": rest, "read": sum(s["read"] for s in stamps),
            "written": sum(s["written"] for s in stamps)}


def verdict(limit, unloaded, by_boot, boots_needed=5):
    """The rule of section 3.4. unloaded is None where its first condition does not apply.
    by_boot has the values whose difference counts: without load for G1 and G2."""
    reasons = []
    if unloaded is not None and unloaded > limit / 2:
        reasons.append("the value without load takes more than half of the limit")
    spread = max(by_boot) - min(by_boot)
    if spread > limit * 0.10:
        reasons.append("the difference between boots is more than 10 % of the limit")
    if reasons:
        return "to correct: " + "; ".join(reasons)
    if len(by_boot) < boots_needed:
        return f"not decided: {len(by_boot)} of {boots_needed} boots"
    return "confirmed"


# --- One boot -----------------------------------------------------------------

def hexes(text, prefix, n):
    pattern = r"^" + re.escape(prefix) + r"((?: [0-9a-f]+){" + str(n) + r"})$"
    return [tuple(int(x, 16) for x in m.split()) for m in re.findall(pattern, text, re.M)]


def closing(text, prefix, rows, what):
    m = re.search(r"^" + re.escape(prefix) + r" fin n=(\d+) perdidos=(\d+)", text, re.M)
    if not m:
        raise BadRun(f"no line «{prefix} fin»")
    if int(m.group(2)):
        raise BadRun(f"{what}: {m.group(2)} records lost")
    if int(m.group(1)) != len(rows):
        raise BadRun(f"{what}: {len(rows)} lines readable of {m.group(1)}")


def field(line, name):
    m = re.search(rf"\b{name}=(\S+)", line)
    if not m:
        raise BadRun(f"no field {name}")
    return m.group(1)


def read_text(path):
    return path.read_bytes().decode("latin-1").replace("\r", "")


class Boot:
    def __init__(self, com2, com1, image, config):
        own = com1 if image == "lbo" else com2
        failure = re.search(r"^LB FALLA .*$", com2 + "\n" + com1, re.M)
        if failure:
            raise BadRun(failure.group(0))
        if not re.search(rf"^LB OK {config}$", own, re.M):
            raise BadRun("no line «LB OK»")
        if "files: disco falla" in com2 or "estado no declarado" in com2:
            raise BadRun("a failure of the disk or an undeclared status on COM2")
        m = re.search(r"^time: tsc hz=(\d+)", com2, re.M)
        if not m:
            raise BadRun("no calibration line of time")
        self.config, self.hz = config, int(m.group(1))

        m = re.search(r"^LB C inicio (.*)$", com2, re.M)
        if not m:
            raise BadRun("no line «LB C inicio»")
        self.counter_base = int(field(m.group(1), "base"))
        rows = hexes(com2, "LB C", 2)
        closing(com2, "LB C", rows, "counter")
        ends = [self.counter_base] + [e for e, _ in rows]
        self.buckets = [(a, e, n) for a, (e, n) in zip(ends, rows)]
        self.gaps = [(a, a + n) for a, n in hexes(com2, "LB G", 2)]
        m = re.search(r"^LB C fin .* huecos=(\d+) huecos_perdidos=(\d+)", com2, re.M)
        if not m or int(m.group(2)) or int(m.group(1)) != len(self.gaps):
            raise BadRun("counter: gaps lost")

        rows = hexes(com2, "files: sello", 11)
        m = re.search(r"^files: sellos fin n=(\d+) perdidos=(\d+)", com2, re.M)
        if not m or int(m.group(2)) or int(m.group(1)) != len(rows):
            raise BadRun(f"files: stamps lost ({len(rows)} lines, {m.group(0) if m else 'no end'})")
        names = ("label", "who", "in", "service", "wait", "copy", "flush", "read", "written", "gap_at", "gap")
        self.stamps = [dict(zip(names, r)) for r in rows]
        self.stamp_in = [s["in"] for s in self.stamps]

        m = re.search(r"^LB P inicio (.*)$", own, re.M)
        if not m:
            raise BadRun("no line «LB P inicio»")
        self.probe = field(m.group(1), "sonda")
        self.records = hexes(own, "LB P", 3)
        closing(own, "LB P", self.records, "probe")
        self.load = hexes(own, "LB L", 4)
        closing(own, "LB L", self.load, "load")
        if image == "lbo":
            near = self.counter_base
            self.base = unfold(int(field(m.group(1), "base_k")), near)
            self.period = int(field(m.group(1), "periodo_k")) << K_BITS
            self.records = [(i, unfold(b, near), unfold(a, near)) for i, b, a in self.records]
            self.load = [(o, n, unfold(a, near), unfold(b, near)) for o, n, a, b in self.load]
        else:
            self.base = int(field(m.group(1), "base"))
            self.period = self.hz * int(field(m.group(1), "periodo_us")) / 1e6
        self.load = [(chr(o), n, a, b) for o, n, a, b in self.load]
        self.find_phases()
        self.find_stop()

    def ms(self, cycles):
        return cycles * 1e3 / self.hz

    def calls(self, op):
        return [c for c in self.load if c[0] == op]

    def find_phases(self):
        idle = self.calls("i")
        self.phases = {"reposo": (idle[0][2], idle[0][3])}
        for name, op in (("escritura", "w"), ("lectura", "r")):
            calls = self.calls(op)
            if calls:
                self.phases[name] = (calls[0][2], calls[-1][3])

    def find_stop(self):
        """The stop of I-8, by the two readings of the rule. Only in B (condition 1) and
        only if there is exactly one candidate (condition 4)."""
        threshold = self.hz * STOP_MS / 1000
        others = [t for s in self.stamps for t in (s["in"], s["in"] + s["service"])]
        others += [t for c in self.load for t in c[2:]] + [t for r in self.records for t in r[1:]]
        self.literal = literal_stops([g for g in self.gaps if g[1] - g[0] > threshold], others)
        # Every reading of anybody: the counter leaves its buckets and the ends of its gaps; the driver, the ends of
        # the longest interval of each request.
        everybody = others + [e for _, e, _ in self.buckets] + [t for g in self.gaps for t in g]
        for s in self.stamps:
            everybody += [s["in"] + s["gap_at"], s["in"] + s["gap_at"] + s["gap"]]
        first, last = self.counter_base, self.buckets[-1][1]
        silent = stop_candidates([t for t in everybody if first <= t <= last], threshold)
        # Inside a request, the driver went on reading the counter unless the silence is its longest interval.
        self.silent = [c for c in silent if self.real_silence(c)]
        self.stop = self.silent[0] if self.config == "B" and len(self.silent) == 1 else None

    def real_silence(self, c):
        for s in self.stamps:
            a, b = s["in"], s["in"] + s["service"]
            if a < c[1] and c[0] < b:
                g = s["in"] + s["gap_at"]
                if not (g == c[0] and g + s["gap"] == c[1]):
                    return False
        # Outside the requests, the counter must have been silent too.
        return any(g[0] <= c[0] and c[1] <= g[1] for g in self.gaps)

    def pieces(self, phase, removed):
        return without(phase, segments(*phase, SEGMENT_S * self.hz), removed)

    def requests(self, a, b, service, kinds):
        """The stamps received in [a, b] of a service, from callers of some kinds."""
        lo, hi = bisect.bisect_left(self.stamp_in, a), bisect.bisect_right(self.stamp_in, b)
        return [s for s in self.stamps[lo:hi] if s["label"] >> 8 == service and s["who"] >> 24 in kinds]

    def load_who(self):
        """The caller of the load: the one that reads or writes files inside its first write."""
        first = self.calls("p")[0]
        who = {s["who"] for s in self.requests(first[2], first[3], SERVICE_IO, (KIND_NATIVE, KIND_OS2))
               if s["written"]}
        if len(who) != 1:
            raise BadRun(f"the load is not identified in the stamps: {sorted(who)}")
        return who.pop()

    def join(self, op, pieces):
        who, out = self.load_who(), []
        for c in self.calls(op):
            if not inside(c[2], pieces):
                continue
            mine = [s for s in self.requests(c[2], c[3], SERVICE_IO, (KIND_NATIVE, KIND_OS2)) if s["who"] == who]
            out.append(join_call(c, mine, max(1, (c[1] + CHUNK - 1) // CHUNK)))
        return out

    def summary(self, adjusted):
        """The numbers of one boot: with every segment, or without those of the stop."""
        removed = self.stop if adjusted else None
        out = {"phases": {}}
        late = delays(self.records, self.base, self.period)
        early = sum(d < 0 for _, d in late)
        idle_rate = None
        for name, phase in self.phases.items():
            pieces = self.pieces(phase, removed)
            row = {"segments": len(pieces), "seconds": sum(b - a for a, b in pieces) / self.hz}
            mine = [self.ms(d) for t, d in late if inside(t, pieces)]
            if mine:
                row["delay_ms"] = spread(mine)
                own = [self.ms(a - b) for _, b, a in self.records if inside(b, pieces)]
                if own:
                    row["operation_ms"] = spread(own)
            rate = counter_rate(self.buckets, pieces)
            if name == "reposo":
                idle_rate = rate
            row["counter"] = rate / idle_rate if idle_rate and rate is not None else None
            out["phases"][name] = row
        out["early"] = early
        out["calls"] = {}
        for name, op in (("escritura", "w"), ("lectura", "r")):
            if name not in self.phases:
                continue
            calls = self.join(op, self.pieces(self.phases[name], removed))
            if calls:
                keys = [k for k in calls[0] if k not in ("read", "written")]
                out["calls"][name] = {
                    "n": len(calls), "ms": {k: spread([self.ms(c[k]) for c in calls]) for k in keys},
                    "sectors": count((c["read"], c["written"]) for c in calls)}
        return out

    def raw(self, adjusted):
        """{phase: delays in ms}, to put the boots together."""
        removed = self.stop if adjusted else None
        late = delays(self.records, self.base, self.period)
        return {name: [self.ms(d) for t, d in late if inside(t, self.pieces(phase, removed))]
                for name, phase in self.phases.items()}

    def table_of_segments(self):
        rows = []
        late = delays(self.records, self.base, self.period)
        for name, phase in self.phases.items():
            idle = counter_rate(self.buckets, [self.phases["reposo"]])
            for s in segments(*phase, SEGMENT_S * self.hz):
                mine = [self.ms(d) for t, d in late if s[0] <= t < s[1]]
                rate = counter_rate(self.buckets, [s])
                rows.append({"phase": name, "at_s": (s[0] - self.counter_base) / self.hz,
                             "seconds": (s[1] - s[0]) / self.hz,
                             "p95_ms": percentile(mine, 95) if mine else None,
                             "counter": rate / idle if idle and rate is not None else None,
                             "removed": self.stop is not None and touches(s, self.stop)})
        return rows


def spread(values):
    return {"n": len(values), "median": statistics.median(values), "p95": percentile(values, 95), "max": max(values)}


def count(items):
    out = {}
    for i in items:
        out[i] = out.get(i, 0) + 1
    return [[r, w, n] for (r, w), n in sorted(out.items())]


# --- The summary of a folder ------------------------------------------------------

def three(s):
    return f"{s['median']:9.3f} {s['p95']:9.3f} {s['max']:9.3f}"


def write_boot(label, r, out):
    out.append(f"  {label}")
    out.append("    phase       segments   delay ms: n    median       p95       max   counter")
    for name, row in r["phases"].items():
        d = row.get("delay_ms")
        c = f"{row['counter']:.3f}" if row["counter"] is not None else "-"
        out.append(f"    {name:10} {row['segments']:9} {d['n'] if d else 0:13} {three(d) if d else '':29}   {c}")
        if "operation_ms" in row:
            out.append(f"      the operation alone: {row['operation_ms']['n']:4} {three(row['operation_ms'])}")
    for name, c in r["calls"].items():
        out.append(f"    {name}: {c['n']} calls, ms: median, p95, max")
        for k, v in c["ms"].items():
            out.append(f"      {k:8} {three(v)}")
        out.append("      sectors read/written: " + ", ".join(f"{a}/{b} in {n}" for a, b, n in c["sectors"]))


def loaded_values(probe, summaries, phase):
    """For each boot, (absolute value without load, value with load) of the limit, in ms: p95.
    For the sleep the loaded value is its additional delay."""
    out = []
    for s in summaries:
        a, b = s["phases"]["reposo"].get("delay_ms"), s["phases"].get(phase, {}).get("delay_ms")
        if a and b:
            out.append((a["p95"], b["p95"] - a["p95"] if probe == "s" else b["p95"]))
    return out


def goals(probe, summaries):
    """[(goal, load, what, limit, by boot without load, by boot, verdict)] of this probe. The
    first condition does not apply to the sleep, whose value without load is subtracted."""
    rows = []
    for phase in PHASES[1:]:
        if probe in LIMITS_MS:
            goal, port, dma = LIMITS_MS[probe]
            v = loaded_values(probe, summaries, phase)
            if v:
                un = [x[0] for x in v]
                first = None if probe == "s" else max(un)
                for what, limit in (("port", port), ("DMA", dma)):
                    rows.append((goal, phase, what, limit, un, [x[1] for x in v], verdict(limit, first, un)))
        if probe == "n":
            v = [s["phases"][phase]["counter"] for s in summaries if phase in s["phases"]]
            if v:
                for what, limit in zip(("port", "DMA"), G4_LIMIT):
                    rows.append(("G4", phase, what, limit, None, v, verdict(limit, None, v)))
        if probe == "n" and phase == "escritura":
            v = [s["calls"][phase]["ms"]["total"]["median"] for s in summaries if phase in s["calls"]]
            if v:
                rows.append(("G3", phase, "port", G3_LIMIT_MS, None, v, verdict(G3_LIMIT_MS, None, v)))
    return rows


def write_goals(title, rows, out):
    out.append(title)
    for goal, phase, what, limit, un, v, text in rows:
        u = "-" if un is None else "/".join(f"{x:.3f}" for x in un)
        out.append(f"  {goal} {phase} limit({what})={limit:g} without_load={u} by_boot="
                   + "/".join(f"{x:.3f}" for x in v) + f" -> {text}")


def summarize(config, image, folder):
    boots, out, rc = [], [], 0
    logs = sorted(folder.glob("serial-*.log"), key=lambda p: int(re.search(r"(\d+)\.log$", p.name).group(1)))
    if not logs:
        raise BadRun(f"{folder}: no serial-<k>.log")
    for p in logs:
        com1 = folder / p.name.replace("serial-", "com1-")
        try:
            boots.append((p.name, Boot(read_text(p), read_text(com1) if com1.exists() else "", image, config)))
        except BadRun as e:
            out.append(f"{p.name}: INVALID: {e}")
            rc = 1
    if not boots:
        return {"config": config, "image": image, "boots": []}, out, 1
    probes = {b.probe for _, b in boots}
    if len(probes) != 1:
        raise BadRun(f"more than one probe in the folder: {sorted(probes)}")
    probe = probes.pop()
    out.insert(0, f"{config} {image}, probe {probe}: {PROBES[probe]}; {len(boots)} boots")
    data = {"config": config, "image": image, "probe": probe, "boots": []}
    full, adjusted, raw = [], [], ([], [])
    for name, b in boots:
        try:
            f, a = b.summary(False), b.summary(True)
        except BadRun as e:
            out.append(f"{name}: INVALID: {e}")
            rc = 1
            continue
        full.append(f)
        adjusted.append(a)
        raw[0].append(b.raw(False))
        raw[1].append(b.raw(True))
        seg = b.table_of_segments()
        out.append(f"{name}: tsc hz={b.hz} stamps={len(b.stamps)} early={f['early']}")
        n = f["phases"]["reposo"].get("delay_ms", {}).get("n", 0)
        if probe != "n" and n < 200:
            out.append(f"  note: {n} samples without load, fewer than the 200 of section 3.4")
        write_boot("every segment", f, out)
        out.append(f"  I-8: gaps of the counter with no stamp inside (the rule before its correction): {len(b.literal)}; "
                   f"intervals without any stamp: {len(b.silent)}")
        if b.stop:
            out.append(f"  I-8: stop at {(b.stop[0] - b.counter_base) / b.hz:.3f} s of the counter, "
                       f"{b.ms(b.stop[1] - b.stop[0]):.3f} ms; segments removed: "
                       + (", ".join(f"{s['phase']} {s['at_s']:.1f} s" for s in seg if s["removed"]) or "none"))
            write_boot("without the segments of the stop", a, out)
        else:
            out.append("  I-8: no interval removed; the adjusted result is the full one")
        data["boots"].append({"log": name, "hz": b.hz, "full": f, "adjusted": a, "segments": seg,
                              "literal": len(b.literal), "silent": len(b.silent),
                              "stop_ms": [b.ms(b.stop[0] - b.counter_base), b.ms(b.stop[1] - b.stop[0])]
                              if b.stop else None})
    if full:
        data["together"], data["together_adjusted"] = (together(r) for r in raw)
        for title, rows in (("every segment", data["together"]),
                            ("without the segments of the stops", data["together_adjusted"])):
            out.append(f"All the boots together, {title}, delay ms: n, median, p95, max")
            out += [f"    {k:10} {v['n']:6} {three(v)}" for k, v in rows.items()]
        g_full, g_adj = goals(probe, full), goals(probe, adjusted)
        write_goals("Limits, every segment:", g_full, out)
        if any(b["stop_ms"] for b in data["boots"]):
            write_goals("Limits, without the segments of the stop:", g_adj, out)
            for x, y in zip(g_full, g_adj):
                if x[-1] != y[-1]:
                    out.append(f"  {x[0]} {x[1]} limit({x[2]}): the two results differ; it is not confirmed and goes to "
                               "the promoter")
        data["goals"], data["goals_adjusted"] = g_full, g_adj
    return data, out, rc


def together(boots):
    out = {}
    for b in boots:
        for k, v in b.items():
            out.setdefault(k, []).extend(v)
    return {k: spread(v) for k, v in out.items() if v}


# --- Criterion 2 --------------------------------------------------------------------

def disturbance(plain, stamped):
    """[(phase, median without, median with, ratio, spread between the boots without)]"""
    def medians(files):
        out = {}
        for f in files:
            for name, p in json.loads(Path(f).read_text()).items():
                out.setdefault(name, []).append(p["median"])
        return out
    a, b = medians(plain), medians(stamped)
    if not a or set(a) != set(b):
        raise BadRun("the summaries do not have the same phases")
    return [(k, statistics.median(a[k]), statistics.median(b[k]), statistics.median(b[k]) / statistics.median(a[k]),
             (max(a[k]) - min(a[k])) / statistics.median(a[k])) for k in a]


# --- The disk -----------------------------------------------------------------------------

def pattern(n):
    return bytes((i * 7 + (i >> 9)) & 0xFF for i in range(n))


def make_disk(probe, idle, writes, reads, template, output):
    import h9a_plantilla as h9a
    import h9c
    if probe not in PROBES:
        raise BadRun(f"unknown probe {probe}")
    if writes > 1600 or reads > 1600:
        raise BadRun("too many calls for the records of the load")
    img, expected = h9a.leer_plantilla(Path(template))
    if hashlib.sha256(img).hexdigest() != expected:
        raise BadRun("the template does not have the SHA-256 on record")
    img = bytearray(img)
    v = h9a.Volumen(bytes(img))
    config = f"{probe} {idle} {writes} {reads}\r\n".encode()
    need = 1 + READ_FILE_BYTES // CLUSTER
    free = [c for c in range(2, 60000) if v.entrada(c) == 0][:need]
    for name, chain, content in ((b"LB      CFG", free[:1], config),
                                 (b"R4MB    DAT", free[1:], pattern(READ_FILE_BYTES))):
        h9c.nuevo_archivo(img, name, chain, len(content))
        content += bytes(-len(content) % CLUSTER)
        for k, c in enumerate(chain):
            at = v.lba_cluster(c) * 512
            img[at:at + CLUSTER] = content[k * CLUSTER:(k + 1) * CLUSTER]
    Path(output).write_bytes(img)
    print(f"lb: {output}: «{config.decode().strip()}», clusters {free[0]} to {free[-1]}; "
          f"sha256={hashlib.sha256(img).hexdigest()}")


def main():
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("disco")
    p.add_argument("sonda")
    for n in ("reposo", "escrituras", "lecturas"):
        p.add_argument(n, type=int)
    p.add_argument("plantilla")
    p.add_argument("salida")
    p = sub.add_parser("resumen")
    p.add_argument("config", choices=("A", "B"))
    p.add_argument("imagen", choices=("lbm", "lbo"))
    p.add_argument("carpeta", type=Path)
    p.add_argument("--json", type=Path)
    p = sub.add_parser("perturba")
    p.add_argument("--sin", nargs="+", required=True)
    p.add_argument("--con", nargs="+", required=True)
    args = parser.parse_args()
    try:
        if args.command == "disco":
            make_disk(args.sonda, args.reposo, args.escrituras, args.lecturas, args.plantilla, args.salida)
            return 0
        if args.command == "perturba":
            rc = 0
            for name, a, b, ratio, boots in disturbance(args.sin, args.con):
                bad = ratio > 1.02
                rc |= bad
                print(f"{name:28} {a:12.1f} {b:12.1f} µs  ratio {ratio:.4f}  between boots {boots:.4f}"
                      + ("  OVER 2 %" if bad else "") + ("  boots differ by more than 2 %" if boots > 0.02 else ""))
            return rc
        data, lines, rc = summarize(args.config, args.imagen, args.carpeta)
        print("\n".join(lines))
        if args.json:
            args.json.write_text(json.dumps(data, indent=1) + "\n")
        return rc
    except BadRun as e:
        print(f"lb: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
