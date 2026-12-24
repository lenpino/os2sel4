# H10d, stage d3: the contrast with ArcaOS (stopped at a second difference)

Summary. The first stop (`pcbActual` of `DosRead` with 95) was decided as
option A with an adjustment (`0a71492`), and that change is done: h10de
gives 52 of 52 and the b1 and r2 cases of h10ds now match (section 7). A
repetition of h10ds found a second, intermittent difference in one case of
three runs: `sleeps_interrupted` of H10SIG3 f5. The stage stops again, for
a decision (section 8). The closing of d3 did not run.

Labels: [OBS] observed in a run (with its log), [INF] inferred, [UNK] not
known. Requested in `out/borrador-h10-2026-12-15/H10d-d3-claude-code.txt`;
authorized in `571d0ba` (`docs/specs/H10.md`, «Closing of stage d2»).

Baseline: `out/baseline-H10-d3/`, a copy of the green closing run of d2
(`commit.txt` explains why it is not repeated).

## 1. Step 0: the corrections of d2

Commit `9a84225`, documentation and one comment only: the cause of the
difference of `B-h7b` (report of d2, 9.3); the appearance of I-2 of 23
December 2026 as the second in B (the first is the one of 15 December, on
`ad211d2`); the comment of `FPU_BYTES` in `guest/doscalls/xcpt.c`, which now
cites `alpref.inf` `toc:2075` and the row of `docs/fuentes.md`; the title,
summary, section 4 and section 8.4 of the report of d2.

## 2. Step 1: `DosWrite` blocked in a pipe, in h10de

Commit `59d3051`. Two cases in `test/h10de/h10de.c`, on a pipe of 64 bytes.
Neither is observed in ArcaOS: rule 6 cites no observation for `DosWrite`.

- `p1.write`: the pipe is full; the write of 8 bytes at P1 would wait.
- `p3.write`: thread 2 takes 8 bytes one by one while thread 1 writes 72.
  The server handles a write in one turn and at most one read of one byte
  waits then, so the write waits in any order of the two threads. P3 comes
  after its reply.
- After each case a byte `z` written to the pipe must come back alone.

| Run | Result |
| --- | --- |
| `out/corridas/h10de/2026-12-24T072600-B` | 51 of 52: `p1.write` gave `n=0xEEEEEEEE` |
| `out/corridas/h10de/2026-12-24T072645-B` | 52 of 52 |

- [OBS] Run 1: `p1.write` gave rc 95, one delivery before the next
  instruction, and the pipe held only the 64 bytes `f` afterwards. The
  variable of the written bytes kept the sentinel `0xEEEEEEEE`: with 95,
  DOSCALLS does not write `pcbActual` (D-128: no output with an error;
  `DosWrite` has `on_error` only for 5 and 109). The case now sets the
  variable to 0 before the call, as `p1.pipe` does, and the run 2 passed.
  [UNK] What ArcaOS writes in `pcbActual` of a `DosWrite` that returns 95.
- [OBS] Run 2 (`evidencia/h10de-2-comprobacion.txt`): `p1.write` rc 95,
  `d=1`, `antes=1`, 64 bytes `f` drained, then `z` alone. `p3.write` rc 0,
  72 bytes, the 72 bytes read back equal and once, then `z` alone.
- [INF] The pipes server deferred 7 replies in run 2 and 6 in the closing
  run of d2. The one more is the write of `p3.write`: a deferred read of
  thread 2 would make the write wait too, which would give two more.

## 3. Step 2: the contrast with H10SIG2 and H10SIG3

### 3.1 The image h10ds

New image, B only (`test/h10ds/README.md`). The launcher H10DS.EXE starts
each case with `EXEC_SYNC` and never takes the focus; around each program it
continues only `XCPT_SIGNAL` of type 3. The keys come by VNC on 127.0.0.1
after each instruction of the probes, one press per instruction
(`scripts/h10ds.py teclas`). `scripts/h10ds.py comprobar` contrasts the
records with `SIG2.TXT` and `SIG3.TXT`.

- [OBS] The four binaries in the CPIO have the SHA-256 of the borrador:
  H10SIG2.EXE `8404d57a…`, H10SIG3.EXE `9c631e05…`, H10KID.EXE `3ff90202…`
  and H10SH.EXE `1d8a36c5…` (`evidencia/h10ds-1-comprobacion.txt`). The
  probes import only DOSCALLS; the three imports that os2sel4 lacks
  (`DosMove`, `DosError`, `DosSetFileSize`) are used by other probes only.
- [OBS] The comparison was checked on ArcaOS against itself: with
  `SIG2.TXT` and `SIG3.TXT` as the output, every case matches and every
  order rule holds in ArcaOS too (m1 counts two runs there).

### 3.2 Run 1 (`out/corridas/h10ds/2026-12-24T073638-B`)

[OBS] 100 of 102 checks pass (`evidencia/h10ds-1-comprobacion.txt`).

- Every value of 20 of the 22 cases is equal to ArcaOS, for the parent and
  for the child, and in the same order.
- Every order rule of the borrador holds with the times of the run.
- The launcher got one signal, of type 3, in f4 only. In ArcaOS `CMD.EXE`
  was in that place in f4 (report of the first session, 5.1).
- At the end, COM2 shows 47 starts and 47 ends, the end of pid 1 with 0,
  and the counters of console, pipes, time and os2 with none pending and no
  mark.

[OBS] The two checks that fail are the same field
(`evidencia/h10ds-1-contraste.txt`):

| Case | ArcaOS | os2sel4 | Cause | Proposal |
| --- | --- | --- | --- | --- |
| b1: the child, with the focus, blocked in `DosRead` of an empty pipe | `kid_read_rc=95`, `kid_read_pcb=0x00000000` | `kid_read_rc=95`, `kid_read_pcb=0xEEEEEEEE` | `pcbActual` of `DosRead` has no `on_error` in `api/doscalls.toml`; with an error status the monitor writes no output (D-128) | write 0 in `pcbActual` with 95 (section 4, option A) |
| r2: the child, with the focus, blocked in `DosRead` of the console | `kid_read_rc=95`, `kid_read_pcb=0x00000000` | `kid_read_rc=95`, `kid_read_pcb=0xEEEEEEEE` | the same | the same |

- [OBS] The probe sets the variable to `0xEEEEEEEE` before the call
  (`h10sig2.c`, `h10sig3.c`: `got = NADA`). ArcaOS wrote 0 there.
- [OBS] ArcaOS gave the same value in two more cases outside this contrast:
  R1 `e.leer.foco` (`docs/investigacion/h10/2026-12-17-r1/arcaos/salida/SIGF.TXT`,
  line 126) and m3 (`SIG2.TXT`, line 150). That makes four observations,
  three of the console and one of a pipe.
- [OBS] D-128, precision of 12 November 2026, says it: an `on_error` list
  holds only observed codes, and «`DosRead` [queda] fuera, sin
  observación».
- [INF] Rule 6 and the checks of h10c and h10de did not show it: `d10` of
  h10c ends H10LEE.EXE before its line `pcb`, and the cases of h10de set
  the variable to 0 before the call.

## 4. Decision needed (decided: option A with an adjustment, `0a71492`)

The fix touches the map of DOSCALLS (`api/doscalls.toml`) and needs a
precision of D-128 and a row in `docs/fuentes.md`, which are not mine to
make.

- **A (recommended).** `pcbActual` of `DosRead` gets
  `on_error = { value = 0, status = [95] }`, with the four observations as
  source. It is the same mechanism as `pcbActual` of `DosWrite` with 5 and
  109, and the contrast would then match. `DosWrite` with 95 stays as it is,
  because there is no observation.
- **B.** Keep os2sel4 as it is and register the difference as a documented
  deviation; the checker of h10ds would then classify it.

[UNK] Whether ArcaOS also writes 0 in `pcbActual` of a `DosWrite` that
returns 95 (`p1.write`). No probe observed it.

## 5. Step 3: H10SH (criterion 7), observed in the same run

[OBS] The session of H10SH.EXE, with the same binary
(`evidencia/h10ds-1-sesion-h10sh.txt`), matches what the borrador asks
for and what ArcaOS showed:

- Ctrl+C at the prompt gives another prompt and no message; `VER` then
  answers «H10SH 0.1 (os2sel4 H10 R1), OS/2 version 20.45». The screenshot
  of the second session shows the same (its report, 4.5).
- `H10KID sig sh.leer leer nada` with Ctrl+C at «ESPERANDO»: «H10SH: program
  ended, codeTerminate=3 codeResult=0» and the prompt comes back, as in
  ArcaOS.
- `H10KID sig sh.bucle bucle nada`, a loop that does not read the console,
  with Ctrl+C at «ESPERANDO»: the same line and the prompt. R1 observed the
  same in ArcaOS (`docs/investigacion/h10/2026-12-17-r1/README.md`, section
  4).
- A later `VER` answers, and `EXIT` ends H10SH.EXE with `codeTerminate` 0
  and `codeResult` 0.

## 6. What was not done

- No production code and no expectation changed after the difference.
- The closing of d3 (`scripts/ci.sh --run`, the comparison with the
  baseline, h10de and h10ds in B, h10dn in A and B) did not run.
- The list of what changes when D-310 ends is left for the closing report.
- No decision is registered. `docs/conocimiento/`, `docs/revision-bugs/`,
  `test/review/`, `kernel/` and `scripts/ci.sh` are unchanged.

Sections 7 and 8 were added after the decision of `0a71492`; section 6
still holds for them.

## 7. The change of `pcbActual` (option A, `0a71492`)

Requested in `out/borrador-h10-2026-12-15/H10d-d3-pcbactual-claude-code.txt`
and `docs/specs/H10.md`, «Difference found in d3».

- `tools/stubgen/modelo.py`: in an operation with a window output,
  `on_error` is admitted only on the output that carries the count of the
  window (`count` in the IDL). Any other output of that operation is still
  rejected. `tools/stubgen/tests/test_s12.py` changes in the two tests that
  the borrador names: `test_produccion` now checks the wrapper of DosRead,
  and `test_salida_por_ventana` keeps a rejection with a 4-byte output added
  to `io.read` for the test.
- A third test changed, and the borrador did not name it.
  `test_h7r4.IoRead.test_total_y_desplazamiento` read the function
  `api_doscalls_281`, which is now the wrapper, so it failed in `ci.sh`.
  It now reads `api_doscalls_281_cuerpo`, as other tests already do for
  `DosWrite` (`test_s12.py`, line 81). None of its assertions changed.
- `api/doscalls.toml`, `DosRead`: `pcbActual` has
  `on_error = { value = 0, status = [95] }`. The comment says why the 0 is
  true: a continuation chunk never answers INTERRUPTED (D-296, 2).
- Host tests: in `test/host/test_doscalls.c`, `DosRead` with INTERRUPTED
  gives 95 and `pcbActual` 0 and leaves the buffer as it was; every other
  error status leaves `pcbActual` unwritten. In `test/consola/test_line.c`
  and `test/pipes/test_pipes.c`, a continuation chunk with the mark set
  takes the data there is, or ends with 0 bytes, and never answers
  INTERRUPTED. The mark stays for the next request.
- h10de starts every count of `DosRead` and `DosWrite` at `0xEEEEEEEE`.
  `p1.write` now expects the count unwritten (4008636142).
- h10ds requires, in m0, m1, m2, f2, f6 and r1, `os2: fin pid=<child>`
  before `os2: senal entregar pid=<parent> tipo=1` in COM2.
- `docs/fuentes.md` has a row with the four observations of ArcaOS
  («H10d d3: `pcbActual` of `DosRead` with 95»).

[OBS] Runs after the change:

| Run | Result | Folder |
|---|---|---|
| h10de 3 | 52 of 52 | `out/corridas/h10de/2026-12-24T080310-B` |
| h10ds 2 | 107 of 108, f5 differs | `out/corridas/h10ds/2026-12-24T080338-B` |
| h10ds 3 | 108 of 108 | `out/corridas/h10ds/2026-12-24T081122-B` |

[OBS] In run 2 of h10de, `p1.con`, `p1.pipe` and `k2.read` give `n=0`, and
`p1.write` gives `n=4008636142` (`evidencia/h10de-3-comprobacion.txt`). In
runs 2 and 3 of h10ds, b1 and r2 match ArcaOS, and the six checks of the
order in COM2 hold (`evidencia/h10ds-2-comprobacion.txt` and
`evidencia/h10ds-3-comprobacion.txt`).

## 8. Second stop: `sleeps_interrupted` of H10SIG3 f5

I need you to decide how h10ds treats this field; there is no change of
production code to make.

In f5, thread 1 of H10SIG3 loops on `DosSleep(100)` while a second thread
runs the child with `DosExecPgm`. It counts the calls that do not return 0
(`test/h10pc2/h10sig3.c`, lines 317 to 321). A Ctrl+C reaches the parent
once.

| Run | `sleeps` | `sleeps_interrupted` | Signal after `t_exec` |
|---|---|---|---|
| ArcaOS (`SIG3.TXT`) | 166 | 1 | 1947 ms |
| os2sel4, h10ds 1 | 162 | 1 | 217 ms |
| os2sel4, h10ds 2 | 162 | 0 | 248 ms |
| os2sel4, h10ds 3 | 162 | 1 | 217 ms |

[OBS] The lines of COM2 of f5 in runs 1 and 2 are identical: the key, the
delivery to the parent, the counters and the end of the child. The other
fields of f5 match ArcaOS in all three runs
(`evidencia/h10ds-2-contraste.txt`).

[INF] If the key comes when a sleep has ended, that sleep gives its result,
0, and the signal comes at its return. This is the rule of a request that
can finish (`lib/marks/marks.h`, lines 14 and 15). With a key in the middle
of a sleep the sleep returns 322. h10de forces both orders: `p1.sleep`
gives 322 and `p3.sleep` gives 0.

[OBS] The 248 ms do not prove that cause. m4, which uses the same loop, also
gave 248 ms in runs 1 and 2, with the value 1. The times of the runs
advance in steps of about 31 ms: the delays seen in m4, f5 and r3 are
186 ms, 217 ms and 248 ms, which are 6, 7 and 8 steps. [UNK] The instant
when thread 1 starts its first sleep is not recorded. [UNK] Whether ArcaOS
can give 0 here: each of m4, f5 and r3 ran once there.

Options:

- **A (recommended).** h10ds records `sleeps_interrupted` of f5 as not
  comparable, with that reason, and requires 0 or 1 together with one
  signal of the parent (`parent_signals=1`). The reason: the value depends
  on the instant of the key against the end of a sleep, in os2sel4 and
  [INF] in ArcaOS too, and no new ArcaOS session is allowed.
- **B.** Treat it as a defect of os2sel4 and make a sleep that ends with the
  key return 322. That changes production code and goes against the rule
  that a request that can finish gives its result.

Decided: option A, for m4, f5 and r3 (`b78b92a`; `docs/specs/H10.md`,
«sleeps_interrupted in the contrast of d3»). The checker of h10ds does not
compare the field there; it requires 0 or 1 and writes the value of
os2sel4 and that of ArcaOS.

[OBS] The new checker, applied to the three saved runs without repeating
them (`out/d3-recomprobacion/`; `evidencia/h10ds-<n>-recomprobacion.txt`):

| Run | Result | Failures | f5 (os2sel4, ArcaOS) |
|---|---|---|---|
| h10ds 1 | 109 of 111 | b1 and r2, child | 1, 1 |
| h10ds 2 | 111 of 111 | none | 0, 1 |
| h10ds 3 | 111 of 111 | none | 1, 1 |

Run 1 has nine checks more than before: the six of the order in COM2 and
the three of `sleeps_interrupted`. m4 and r3 gave 1 in the three runs.

## 9. All attempts after `0a71492`

- `scripts/ci.sh` without `--run`, attempt 1 (`out/d3-ci-sin-run.log`, then
  overwritten): the host tests failed in `test_h7r4` (section 7). Attempt 2,
  after the fix, ended with «ci: OK» (`out/d3-ci-sin-run.log`): host tests,
  builds of A and B, analysis and architecture rule.
- Host tests of pipes, console and `test/host`, before attempt 1: the first
  try failed in `dos_read` because `out/gen` was not regenerated; with
  `scripts/stubgen.sh` first, all passed.
- h10de 3 and h10ds 2 and 3, in the table of section 7.
