# I-8: one bounded diagnosis of the late waits (round 1)

Summary. The late wait of about 500 ms appears in B in every boot of the
four tests (40 of 40) and in all six runs of the simple test `i8`, whose two
processes, one of them independent of `time`, stop at the same age for about
505 ms, with or without load; it never appears in A. By the rules fixed
before the runs: it is a general stop of what the guest runs, not of the
interrupt alone and not a jump of the clock; during it the process of the VM
keeps using one CPU, so it is the kernel, a server or the hypervisor, which
cannot be told apart from here; and age or work is **not decided**
(section 6). The closing is green on the first attempt. The work stops for
review.

Labels: [OBS] observed in a run or in the code (with its log or commit),
[INF] inferred, [UNK] not known. Requested in
`out/borrador-h10-2026-12-15/i8-diagnostico-claude-code.txt`; approved and
registered in `abdaaad` (`docs/incidencias.md`, I-8, «Review of 25 December
2026»). Evidence in `evidencia/`. Facts are in sections 1 to 5;
conclusions, in section 6.

Commits: `6e88e1e` (step 1), `12a783c` (step 2), `8c14480` (a fix of the
mode «reposo» of step 2). No change in the kernel, `scripts/ci.sh`,
`docs/decisiones.md`, `docs/specs/` nor `docs/incidencias.md`. `time` answers
and arms the timer as before; D-189 and D-190 do not change.

## 1. Step 0: the baseline

[OBS] `out/baseline-I8-r1/` is a copy of the green closing run of the
maintenance before H10e (attempt 2, code `0dd35cc`). `git diff --stat 0dd35cc
abdaaad -- . ':!docs'` is empty: only files under `docs/` changed
(`evidencia/cierre/baseline-commit.txt`).

## 2. Step 1: the line and the threshold

Commit `6e88e1e`.

- [OBS] Two thresholds, apart. `LATE_THRESHOLD_NS`, 62 ms, still decides the
  class; the new `LATE_LINE_THRESHOLD_NS`, 155 ms (five ticks of
  `GEN_OS2_TIMER_INTERVAL`), decides only whether the line is written. The
  computation of the class is the same code as before, with the same
  threshold.
- [OBS] Three new fields end the line: `edad_ms`, the clock of `time` at the
  answer, counted from the calibration of the TSC, not from the power-on of
  the VM; `menores` and `menores_max_us`, the waits answered between 62 and
  155 ms late since the boot, and the largest. No new line nor operation.
  Known limit, written in `servers/time/README.md` and `late.h`: in a boot
  without an event line these two values are not seen.
- [OBS] Readers of the form updated, and only them:
  `scripts/time_comprobar.py`, `test/host/test_time_comprobar.py` (plus one
  test: a line without the new fields is malformed) and the example of
  `test/host/test_compare_baseline.py`. `scripts/compare-baseline.py` and
  `scripts/ci.sh` match only the prefix and did not change.
- [OBS] `servers/time/README.md` and the comment of the constant say that the
  value is provisional, that it makes the cut lines less frequent and that it
  does not correct their cause, because COM2 is still written one character
  at a time by several tasks.
- [OBS] Host tests (`test/time/test_late.c`): the tests of the classes keep
  running with the line threshold equal to the class threshold; four new
  ones: `line_threshold` (62 ms and one unit more, 155 ms and one unit more),
  `class_both_sides` (the three classes with parts of the delay at 100 ms,
  155 ms, 155 ms + 1 and 400 ms, and nothing written between 62 and 155 ms),
  `minor_waits` (the counters, their maximum and the age in two successive
  lines) and `limit_without_minor` (1000 minor waits do not count for the
  four lines, and they go on being counted after the limit). 14 tests, 2218
  checks, 0 failures.

Defects of my own, each run against the tests
(`evidencia/paso1/`, `mutar_late.py` and one file per defect):

| Defect | What it changes | Failing checks | Tests that detect it |
|---|---|---|---|
| `linea_inclusiva` | a delay of exactly 155 ms writes the line | 8 | `line_threshold` |
| `clase_con_linea` | the class decided by the line threshold | 4 | `class_both_sides` |
| `maximo_ultimo` | the maximum keeps the last minor delay | 3 | `minor_waits` |
| `menores_al_limite` | the minor waits count for the limit of lines | 10 | `minor_waits`, `limit_without_minor` |
| `edad_retraso` | the age is the delay, not the clock | 2 | `minor_waits` |
| `umbral_clase_62` | a delay of exactly 62 ms counts as minor | 5 | `line_threshold` |
| `menores_no_copiados` | the line does not carry the counters | 4 | `line_threshold`, `minor_waits`, `limit_without_minor` |

[OBS] `scripts/ci.sh` without `--run`: green at the first attempt
(`evidencia/paso1/ci-paso1.txt`).

## 3. Step 2: the simple test of long duration

Commits `12a783c` and `8c14480`. How it works and how to run it:
`test/i8/README.md`.

- [OBS] The native image `i8`, in A and B, has the servers of `st` (`time`,
  `memory`, `objects`, `proc`, `console`), a personality `i8srv` that serves
  nothing, and two boot processes: `i8espera` (priority 100) repeats
  `time.wait_for(10 ms)` for 120 s of clock and measures with `lib/clock` how
  late each one ends; `i8gira` (priority 50) reads `lib/clock` without pause
  and never calls `time`. Each keeps every gap over 20 ms, up to 32, and
  prints only at the end. Mode «carga»: both; mode «reposo»: `i8gira` ends at
  once. Not in `scripts/ci.sh`.
- [OBS] The witness of the Mac (`scripts/i8_testigo.py`), outside the VM:
  monotonic clock, CPU time of `vmware-vmx` and size of COM2, every 25 ms.
  `vmware-vmx` is setuid root and `proc_pid_rusage` fails with EPERM without
  sudo, so the CPU time comes from `ps -o time=` (no sudo, 10 ms of
  resolution). The interval between samples exceeded 50 ms in 0 to 5 of
  about 5 300 intervals per run, at most 106.9 ms (section 3.2): a delay of
  macOS when it starts `ps`. No debugger, and nothing attaches to the VM.

### 3.1. The runs

Every run is in `evidencia/i8/<run>/`: COM2 (`serial.log`), the SHA-256 of
its binaries (`sha256.txt`, computed before the boot), and in B the
`vmware.log`, the samples and the analysis of the witness. «Gap» is the age at
the start of the gap and its length; the line of `time` gives its own
`edad_ms`, at the answer.

| Run | Mode | Line of `time` | Gap of `i8espera` | Gap of `i8gira` | Guest − Mac (ms) | CPU of `vmware-vmx` during / before |
|---|---|---|---|---|---|---|
| B 1 | carga | `irq_tardia` 502 ms, edad 14 212 | 13 700 ms, 505 ms | 13 709 ms, 506 ms | 74 ± 51 | 1.02–1.03 / 1.01 |
| B 2 | carga | `irq_tardia` 451 ms, edad 13 948 | 13 487 ms, 503 ms | 13 491 ms, 509 ms | 100 ± 52 | 1.01 / 1.01 |
| B 3 | carga | `irq_tardia` 502 ms, edad 13 924 | 13 412 ms, 505 ms | 13 421 ms, 506 ms | 176 ± 48 | 1.01 / 1.01 |
| B 1 | reposo | `irq_tardia` 452 ms, edad 13 971 | 13 509 ms, 503 ms | — | 88 ± 53 | 0.04 / 0.04 |
| B 2 | reposo | `irq_tardia` 451 ms, edad 14 229 | 13 768 ms, 503 ms | — | 87 ± 56 | 0.04 / 0.04 |
| B 3 | reposo | `irq_tardia` 451 ms, edad 14 137 | 13 676 ms, 504 ms | — | 99 ± 45 | 0.02 / 0.04 |
| A 1 | carga | none | none | none | — | — |
| A 1 | reposo | none | none | none | — | — |

- [OBS] In each run of B, each process has exactly one gap over 20 ms; the
  mean lateness of `i8espera` is 215 to 236 µs. In A no gap is over 20 ms in
  either process (mean lateness 817 to 820 µs).
- [OBS] In carga, the two gaps start within 4 to 9 ms of each other.
- [OBS] By the guest, the test from `I8 inicio` to `I8 FIN` lasts 74 to 176 ms
  more than by the Mac, in 120 to 122 s, with an uncertainty of the Mac of
  45 to 56 ms.
- [OBS] The CPU of `vmware-vmx` over the whole run is 0.93 to 0.94 of one CPU
  in carga and 0.06 in reposo.
- [OBS] In all eight `vmware.log` of B, the run of the guest lies in one
  silence of 124.0 to 126.4 s, from just after the power-on to the
  power-off: nothing is logged at the moment of the gap
  (`evidencia/silencio.txt`).

### 3.2. Every attempt of step 2

1. [OBS] Build of A, first: refused by stubgen, the personality had no
   `root` in `calls` (D-201). Second: refused, no `memory`. Third, with the
   calls and rights of `stsrv` of `st`: built (`evidencia/paso2/`).
2. [OBS] First run in A: nothing after `S1 OK`; the root task starts the
   servers only for the images in a list of `roottask/CMakeLists.txt`, where
   `i8` was missing. Added; second run in A: complete, with 0 gaps
   (development run, `evidencia/i8/2026-12-25T102609-A-carga/`).
3. [OBS] First run in B: complete, the witness could not read the CPU time
   (EPERM). With `ps`, second run in B: complete. Both are development runs,
   kept in `evidencia/i8/` (`…102839-B-carga`, `…103132-B-carga`); their
   results agree with the official ones (gaps at 13 395 and 13 563 ms, about
   505 ms).
4. [OBS] `scripts/ci.sh` without `--run`, first: red, the rule of names
   kal42 (D-214) refused the CMake variable `OS2SEL4_I8_MODO`. Renamed
   `I8_MODO`; second: green.
5. [OBS] The mode is passed as the third argument of `scripts/build.sh`,
   because `container_exec` does not pass the environment to the container.
6. [OBS] Official runs, after `12a783c`: the three of carga in B were
   complete; the build of the mode «reposo» failed (`i8gira.c`, an array
   defined but not used under `-Werror`). A defect of my test, fixed in
   `8c14480`; the three runs of reposo in B and the two of A were run after
   it. The binaries of carga are the same before and after the fix, except
   the ISO, whose dates come from the last commit (`sha256.txt` of each run).

## 4. Step 3: ten boots of each of the four tests, in B

[OBS] Each image was built once on `8c14480` (with step 1), its SHA-256
checked before each boot (`evidencia/arranques/<test>-sha256.txt` and
`sha256-control.txt` of each boot): equal in all 40. Each boot keeps COM2,
the `vmware.log` and its `rc`. All 40 tests passed (`rc=0`). The images are
byte for byte those of the closing run (section 5). The runner and the
analysis are `evidencia/arranques/i8-paso3.sh` and `i8-analisis3.py`; the
table of every boot is `evidencia/arranques/analisis.md`.

| Test | Boots | With an event | Class | Delay (ms) | Point of the test (line before) | edad_ms min / median / max |
|---|---|---|---|---|---|---|
| `h7` | 10 | 10 | `irq_tardia` 10 | 195 to 451 | `os2: exec PIPES.EXE pid=26` in 10 | 13 586 / 13 765 / 13 882 |
| `s12n` | 10 | 10 | `irq_tardia` 18 (two waits answered together in 8 boots) | 450 to 501 | `S12N nativo a_niega_todo_tras_cierre OK` in 8; `S12N med solo lote=4096 …` in 2 | 11 375 / 11 539 / 12 426 |
| `h10cn` | 10 | 10 | `irq_tardia` 10 | 450 to 501 | `H10CN n2.window cb=2000` in 10 | 13 282 / 13 472 / 13 577 |
| `h10dc` | 10 | 10 | `irq_tardia` 9, `a_tiempo` 1 | 500 | `monitor: compuerta progreso notif=40000 …` in 10 | 12 745 / 12 767 / 12 798 |

- [OBS] Every boot has its event; none has more than one stop. `menores` is 0
  in all 48 lines: no wait was answered between 62 and 155 ms late before
  the event.
- [OBS] In `s12n`, the two boots at the other point (8 and 9) have the two
  largest ages, 12 316 and 12 426 ms; the eight others are between 11 375
  and 11 667 ms.
- [OBS] In the 40 `vmware.log`, the run of the guest lies in one silence of
  20.3 to 74.2 s, from just after the power-on to the power-off
  (`evidencia/silencio.txt`).

## 5. Step 4: the closing

- [OBS] `scripts/ci.sh --run` on `8c14480`: green at the first attempt
  (`evidencia/cierre/ci-salida.txt`, `ci-resumen.txt`). Five warnings of
  late waits, in `B-h10cn`, `B-h10dc`, `B-h7` and twice `B-s12n`, all of
  class `irq_tardia`, with `edad_ms` 13 299, 12 744, 13 637 and 11 437: in
  the ranges of section 4.
- [OBS] `scripts/compare-baseline.py out/baseline-I8-r1/serial
  out/ci/serial`: 120 files, 112 equal after the rules and 8 differ
  (`evidencia/cierre/baseline-veredictos.txt`, one verdict per file). The
  SHA-256 of the whole output (`out/i8-cierre-baseline.txt`, not versioned)
  is `0d3913a9a214e8f0b5b262b48bf8cebf2431351d9929f004db3dfa1d50e5dad5`.
  - Seven are the categories known from d3 and the maintenance before H10e,
    with the same number of differing lines: `A-h6s.com1.log` (8),
    `B-h6s.com1.log` (5), `A-h9a.com2.log` (19), `B-h9a.com2.log` (20),
    `B-h6b.com2.log` (14), `B-h6bk.com2.log` (12 319) and `B-h10c.com1.log`
    (`baseline-dif-h10c.txt`: the last bytes of `info` of `a2.key` and
    `a3.key` and the `ms=` values of `H10LEE`).
  - `B-h10de.com1.log` differs in one line (`baseline-dif-h10de.txt`): the
    last bytes of `info` of the key `k3b`, `4A 18` in the baseline and
    `56 18` now. [INF] The time stamp of the key, the category of
    `B-h10c`; `h10de` has been in the run only since the maintenance before
    H10e, so the baseline is its first run in `ci.sh`.
  - Every file of the baseline has its counterpart and there is no new one.
- [OBS] The SHA-256 of each binary of the closing run are in
  `evidencia/cierre-sha256.txt`: 162 values
  (`kernel.elf32` and `roottask.elf` of the 18 images of A; those and
  `os2sel4.iso` of the 42 of B), all modified between 12:58:47 and 13:06:43
  of 25 December 2026, within the run, which started at 12:44:48
  (`cierre-sha256-tiempos.txt`). Those of the runs of `i8` are in their
  `sha256.txt`, and those of step 3 in `evidencia/arranques/`.
- [OBS] Before the closing: ArcaOS in `poweroff`; 13 orphan copies of Chrome
  (19 GB) deleted with Chrome closed; free disk 14 GB before the deletion and
  16 GB after, under the 30 GB of the rule. The user decided to run.

## 6. Conclusions, by the rules fixed before the runs

### 6.1. Age or work

The rule: «Age: the ranges of `edad_ms` of the four tests and those of the two
modes of `i8` overlap. Work: each test keeps its point, but the ages differ
between tests, or `i8` never shows it. Neither: say it is not decided.»

- [OBS] The ranges do not overlap: `s12n` 11 375 to 12 426, `h10dc` 12 745 to
  12 798, `h10cn` 13 282 to 13 577, `h7` 13 586 to 13 882, `i8` carga 13 924
  to 14 212, `i8` reposo 13 971 to 14 229. So it is not «Age».
- [OBS] `h7`, `h10cn` and `h10dc` keep their point in 10 of 10 boots; `s12n`
  in 8 of 10. `i8`, which does none of the work of the four tests, shows the
  stop in 6 of 6 runs of B. «Work» needs each test to keep its point, and
  `s12n` did not in two boots; and «`i8` never shows it» is false.
- **Conclusion: not decided.**
- [INF] Two facts that the rule does not weigh, for the review only: the age
  counts from the calibration by `time`, not from the power-on, so a part of
  the boot that differs between images is not in it; and in `s12n` the two
  boots at the other point are the two latest. Both are compatible with a
  stop at a similar age of the VM; neither shows it.

### 6.2. What stops

- [OBS] `i8gira` does not go on while `i8espera` is late: in carga both have a
  gap of about 505 ms that starts at the same age, within 9 ms. By the rule:
  the processor did not reach them; G, K or C, or a server above both. **It
  is not only the interrupt (not T).**
- [OBS] The guest measures 74 to 176 ms more than the Mac over the whole
  test, not about the 505 ms of the gap. By the rule, C is **not shown**.
  [INF] The excess, about 0.07 % of 122 s, is of the order of the error of
  the calibration of the TSC; [UNK] its cause.
- [OBS] In carga, during the gap `vmware-vmx` uses 1.01 to 1.03 of one CPU,
  as in the second before. By the rule, it is not G: **the kernel, a server
  or the hypervisor, which cannot be told apart from here.**
- [OBS] In reposo the stop happens at the same age and with the same length,
  with the VM idle: `vmware-vmx` uses 0.02 to 0.04 of one CPU during it and
  before. [INF] So the load of the processor is not needed for the stop. The
  CPU of the reposo runs does not separate the candidates.
- [OBS] In A, never: 0 gaps in 3 runs of `i8`, and no line of `time` in run-A.
- A general stop of what the guest runs is shown, with one CPU busy in the
  process of the VM; its origin is not shown. Nothing here is attributed to
  Fusion nor to macOS. [UNK] which of the kernel, a server above priority
  100 (the servers are at 200 and the root task above them) or the
  hypervisor uses that CPU.

### 6.3. No defect of os2sel4

[OBS] No defect of os2sel4 was found. The two defects found were of my test
(`i8srv` without its rights, `i8gira.c` in reposo), fixed before their runs.

## 7. Proposed text for I-8 (not applied)

For the architect, after the review, at the end of I-8 in
`docs/incidencias.md`:

> - **Bounded diagnosis, round 1** (25 December 2026,
>   `docs/investigacion/i8/2026-12-25-diagnostico/`; commits `6e88e1e`,
>   `12a783c`, `8c14480`). The line of `time` is written over 155 ms and
>   carries `edad_ms`, `menores` and `menores_max_us`; the class still uses
>   62 ms.
>   - *Observed:* the stop of about 500 ms appears in B in 40 of 40 boots of
>     `h7`, `s12n`, `h10cn` and `h10dc` and in 6 of 6 runs of the native test
>     `i8`, once per boot; never in A. In `i8`, a process that waits on `time`
>     and a process that only reads the clock stop at the same age for about
>     505 ms, also with the processor idle. Over 120 s the guest measures 74
>     to 176 ms more than the Mac, not 500. During the stop, under load, the
>     process of the VM keeps using one CPU. The `vmware.log` files have no
>     line during the runs.
>   - *Concluded by the rules fixed beforehand:* not the interrupt alone and
>     not a jump of the clock; not a VM stopped from outside; the kernel, a
>     server above both processes or the hypervisor, which cannot be told
>     apart from inside nor from the witness. Age or work: not decided (the
>     ranges of `edad_ms`, from the calibration, go from 11.4 s in `s12n` to
>     14.2 s in `i8` and do not overlap; `s12n` changed its point in two
>     boots).
>   - *Not known:* which of the three uses the CPU, and what decides the
>     moment.
>   - *Status:* open. No second experiment without approval.

## 8. Every attempt, in order

1. Step 0: the baseline, copied (section 1).
2. Step 1: host tests green at the first run; seven defects detected; `ci.sh`
   green; commit `6e88e1e` (section 2).
3. Step 2: three builds of A (two refused by stubgen), two runs of A (one
   without servers), two runs of B (one without CPU time), two `ci.sh` (one
   red by the rule of names), commit `12a783c`; three official runs of carga
   in B; the build of reposo red; fix `8c14480`; three runs of reposo in B and
   the two of A (section 3.2).
4. Step 3: 40 boots, all with `rc=0` (section 4).
5. Step 4: one `scripts/ci.sh --run`, green (section 5).

The work stops here for review.
