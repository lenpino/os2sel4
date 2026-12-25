# test/i8: the simple test of long duration of the diagnosis of I-8

Bounded diagnosis of I-8 (`docs/incidencias.md`, I-8, «Review of 25 December
2026»; registered in `abdaaad`), step 2. It does none of the work of `h7`,
`s12n`, `h10cn` or `h10dc`, and it is not in `scripts/ci.sh`.

## The image

The image `i8` is native, in A and in B, as the image `st`: `time`,
`memory`, `objects`, `proc` and `console` of production, and a personality
`i8srv` that serves nothing (every image has one). `proc` launches two boot
processes:

| Process | Priority | What it does |
| --- | --- | --- |
| `i8espera` | 100 | For 120 s of clock it repeats `time.wait_for(10 ms)` and measures with `lib/clock` how late each one ends. |
| `i8gira` | 50 | Reads `lib/clock` without pause, and never calls `time`. It runs 2 s longer than `i8espera`, so that it prints after it. It is the component that does not depend on `time`. |

Each one keeps in memory every gap over 20 ms (for `i8espera`, a wait that
ended over 20 ms late; for `i8gira`, two readings of the clock over 20 ms
apart): the age at its start and its length, up to 32, and how many did not
fit. Ages are the clock of `lib/clock`, in ms from the calibration of the TSC
by `time`, as `edad_ms` of the line of `time` (`servers/time/README.md`).

Two modes, chosen when the image is built:

- `carga`: both processes;
- `reposo`: `i8gira` ends at once, before it reads the clock, so that the
  processor is idle most of the time.

## The lines (COM2)

- At the start, the only line before the end:
  `I8 inicio modo=<mode> edad_ms=<age>`.
- At the end, first `i8espera` and then `i8gira`:
  `I8 espera fin esperas=<n> tempranas=<n> media_us=<late> max_us=<largest>
  huecos=<kept> perdidos=<not kept>`, then one
  `I8 espera hueco edad_ms=<age> largo_us=<length>` per gap kept;
  `I8 gira fin lecturas=<n> max_us=… huecos=… perdidos=…` and its
  `I8 gira hueco …` lines.
- The last line of the test: `I8 FIN <mode> edad_ms=<age>` (by `i8gira` in
  `carga`, by `i8espera` in `reposo`).
- `I8 FALLA <process> <step> <value>` if a call fails.

## How to run it

```
scripts/build.sh A|B i8 [carga|reposo]     # carga by default
scripts/test-i8.sh A|B [carga|reposo]
```

The mode of the test must be the mode of the image: the script stops if the
line `I8 inicio` names another one. A run takes about 125 s. It is kept in
`out/corridas/i8/<date>-<config>-<mode>/`: the SHA-256 of the binaries,
computed before the boot, COM1, COM2 and, in B, the `vmware.log`.

## The witness of the Mac (B only)

`scripts/i8_testigo.py`, outside the VM: no debugger, and it does not attach
to the VM nor change it. Every 25 ms (at most 50 ms between samples, except a
delay of macOS that the analysis reports as the largest interval), with the
monotonic clock of the Mac, it records the CPU time used by the process
`vmware-vmx` of the VM and the size of the COM2 log. `vmware-vmx` is setuid
root: `proc_pid_rusage` fails without sudo, so the CPU time comes from
`ps -o time=`, which needs no sudo, with a resolution of 10 ms.

The analysis (`testigo-analisis.txt` of the run) gives:

- the duration from the line `I8 inicio` to the line `I8 FIN` by the guest
  (their ages) and by the Mac (when the size of COM2 reached the end of each
  line), with the uncertainty of the Mac, one interval of samples at each
  end;
- for every gap, the CPU used by `vmware-vmx` during it and in the second
  before, as a fraction of one CPU. The gap is placed on the clock of the Mac
  from the line `I8 inicio`, so a jump of the clock of the guest would place
  it wrongly.
