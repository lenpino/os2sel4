# lbo: baseline of concurrency and performance, OS/2 programs

Spec SB, 3.1. Measurement image, B only (the monitor needs VT-x), built by
`scripts/build.sh B lbo` and run by `scripts/test-lb.sh B lbo PROBE [RUNS]`. It
is not part of `scripts/ci.sh`.

- **Servers:** those of `h10am`, with the time stamps of `files` and without the
  measurements of `os2` and of the monitor.
- **`LBO.EXE`:** the probe, started by the image; its child, `LBO c`, is the load.
  The schedule, the loads, the probes and the lines are those of `lbm`
  (`test/lbm/README.md`), with `Dos*` calls. The empty call is `DosSetFilePtr`
  with a move of 0, which touches no volume. os2sel4 has no shared memory yet:
  the load writes its own records after its last phase, and a second thread of
  the probe waits for its end, without calls in the schedule.
- **`lbcont`:** the counter of `lbm`, a boot task of priority 50.

`LBO.EXE` writes on COM1; the counter and `files`, on COM2. Its times are the
counter shifted right 10 bits, in 32 bits; `scripts/lb.py` puts them back on the
scale of COM2.

**How to read it.** `DosSleep` waits for a step of 31 ms, longer than the
schedule. Every probe, and not only the sleep, therefore starts late by up to
one or two steps without any load. The delays of `lbo` are compared with those
of its own idle phase, and the operation alone is reported beside them. The
absolute limits of G1 and G2 are read in `lbm`. In B the clock advances in
coarse steps, so single samples are informative (Spec SB, 3.3).
