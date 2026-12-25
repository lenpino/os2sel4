import gzip, re, sys, glob, os
# For each vmware.log: seconds of the VM with lines, and the longest silence between
# the last line of the start and the first line of the power-off.
for f in sorted(sys.argv[1:]):
    op = gzip.open if f.endswith(".gz") else open
    ts = []
    for l in op(f, "rt", errors="replace"):
        m = re.match(r"(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d+)Z", l)
        if m: ts.append(m.group(1))
    from datetime import datetime
    t = [datetime.fromisoformat(x) for x in ts]
    gaps = sorted(((b - a).total_seconds(), a) for a, b in zip(t, t[1:]))
    g, a = gaps[-1]
    po = [x for x in t if x >= t[0]]
    print(f"{f}: {len(t)} líneas; mayor silencio {g:.1f} s desde {a.time()} ; segundo mayor {gaps[-2][0]:.1f} s")
