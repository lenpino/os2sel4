# H10d, stage d2, part 1: the signal core, the host test with it and the calls of d1 in B

Summary. Part 1 of d2 is implemented and stopped for review. The signal core
lives in `lib/os2signal/`; the host test of d1 now runs on it and on the real
waits of `os2`, and finds no violation in 1223 scripts. The image `h10dn`
runs every call of d1 that only ran in the host, by the generated code, in
A and B, with 13 of 13 checks. One mutant is equivalent by construction:
see «R1».

Labels: [OBS] observed in a run (with its log), [INF] inferred, [UNK] not
known. Requested in `out/borrador-h10-2026-12-15/H10d-d2-claude-code.txt`,
part 1 only, with the two precisions of 23 December 2026 registered in
`c9e7547` (two types of signal) and `586419c` (a process that is ending is
not a candidate). Part 2 is not started.

Baseline: `out/baseline-H10-d2/`, a copy of the green closing run of d1
(`commit.txt` explains why it is not repeated).

## 1. What changed

### 1a. The signal core (`lib/os2signal/`)

- `os2signal.h` and `os2signal.c`: standalone C, without seL4, libc or OS/2
  headers, built freestanding (`lib/CMakeLists.txt`). It is not linked to
  the os2 server yet: that is part 2.
- Each entry point takes one event of `os2` (the key, `signal_take`, the
  acknowledgement or the return, the start and end of a wait, the focus, the
  start and end of a process) and writes a list of effects in order:
  `NOTIFY`, `RAISE`, `CLEAR`, `CANCEL_WAIT` and `REPLY`. The core sends
  nothing; the caller executes the list.
- The rules are those of the spec H10, H10d, sections 2 and 3, with the two
  precisions. The header lists them. In short:
  - The target is chosen when `os2` attends the key. A process that is
    ending is never a candidate. Among the other live processes with a
    counter above 0, the last one that set the focus gets INTR; with none,
    every candidate of the session gets KILLPROC.
  - The state is per type: pending, held and the order of arrival.
    Eligible means pending and not held, and it is computed.
  - The birth of the mark is `NOTIFY`, then `RAISE`, then `CANCEL_WAIT` if
    thread 1 waits inside `os2` in an interruptible wait. A synchronous
    `DosExecPgm` is never interrupted.
  - `signal_take` writes `CLEAR`, then `NOTIFY` and `RAISE` again if another
    signal is still eligible, and then the reply with the first eligible
    signal in order of arrival [PROV].
- The termination protocol does not change. The core is told when a
  process starts and ends; the stops, drains and exits stay in `os2`.

### 1b. The host test on the core and the real waits of `os2`

- The waits of `os2` got one function each to leave their module without a
  reply, for the `CANCEL_WAIT` of the core. `os2` will answer them 95 in
  part 2 (rule 6):
  - `os2hijos_interrupt`: the pending `DosWaitChild` of a token. It never
    touches `EXEC_SYNC`.
  - `os2sem_interrupt`: the wait of a thread in a mutex queue, with the
    queue rearmed.
  - `os2exec_interrupt_wait_thread`: the `DosWaitThread` of a thread.
  - Each has a unit test (`test/os2hijos/`, `test/os2sem/`, `test/os2exec/`).
  - `os2sem.h` lets a test shrink its three table sizes (`#ifndef`).
- `test/h10d/`:
  - `driver.c` (the driver of d1) is removed. `core.c` adapts the core to the
    interface of `driver.h`, which now has the two types, the focus calls and
    the start and end of a process.
  - `h10d.c` links the real `os2hijos.c`, `os2sem.c` and `os2exec`, and the
    walk drives them: thread 1 may wait in `DosWaitChild` (W), a
    synchronous `DosExecPgm` (X), `DosRequestMutexSem` (M) and
    `DosWaitThread` (J); thread 2 may release the mutex, end, and set or
    release the focus.
  - The invariants of d1 stay, with I3 and I4 as extended in `c9e7547`, plus
    the oracles of the two precisions: the target of each key, no effect on
    the other processes, the order of arrival, the release of one type only,
    and no signal kept by a process that is ending.
  - Six sweeps, 32 named cases (the 22 of d1 and the scripts required by the
    two precisions), the named cases again with ASan and UBSan, and the
    mutants.
- `mutar.py`: the four mutants of the `os2` side of d1 now apply to the real
  core, and four new ones come from the precisions.

### 1c. The calls of d1 in B (`test/h10dn/`)

- A native image, like h10cn: no guest, so no signal can reach one. The
  test personality `h10dnper` subscribes to the break key and serves with
  `srv_loop`, so the key arrives as the notification bit
  `KAL42_NOTIFY_BREAK`. Each key is one step on thread 1 of the native client
  `h10dnc`. The README has the table of steps.
- The generated clients called: `text.break_subscribe` (1 and 0),
  `text.break_take`, and `interrupt.raise` and `interrupt.clear` of console,
  pipes and time.
- Registered in `CMakeLists.txt`, `roottask/CMakeLists.txt` and
  `scripts/build.sh`. `scripts/test-h10dn.sh A|B` runs it through
  `scripts/h10c_correr.sh`, and `scripts/h10c.py` has its keys and checks.
  `scripts/ci.sh` is unchanged and does not run it.

### 1d. The comment of `proclife.exit`

The comment that had ended up above the `interrupt` block of
`servers/console/console.c` is now above `kal42_ipc_proclife_exit`.

## 2. Results

### Host

- [OBS] The walk: 1223 scripts, 72 245 058 states, no violation
  (`evidencia/h10d-run.txt`, the part of H10d of the `test-host` step of
  `scripts/ci.sh`; the walk takes about 9 minutes in the container).
- [OBS] The 32 named cases pass, with and without ASan and UBSan, and the
  six cases of raise against `xfer.drain` pass.
- [OBS] Mutants: 9 on the servers and 7 on the core are detected. Each is
  named with the violation that found it in `evidencia/h10d-run.txt`.
  `core-regain_is_new_set` is not detected: see «R1».
- [OBS] The unit tests of the three wait modules pass: os2hijos with 198
  checks, os2sem with 36 143 369 checks, os2exec with 0 failures.

### B and A

- [OBS] B: 13 of 13 checks (`evidencia/h10dn-B-comprobacion.txt`, lines of
  COM2 in `evidencia/h10dn-B-com2.txt`). The VNC listened on 127.0.0.1:5972
  only.
- [OBS] A: the same 13 of 13 (`evidencia/h10dn-A-*`).
- [OBS] In both, the three servers answered `INTERRUPTED` after their raise,
  each `text.break_take` gave count 1 and session 0, and after the clears a
  console read and a time wait finished normally. After
  `break_subscribe(0)`, Ctrl+C was the key 0x03 again. COM1 has exactly one
  echo `^C`, that of p6.
- [INF] p5.pipes does not prove by itself that the mark of pipes died; the
  README of `test/h10dn/` says why. The clear of pipes answered OK, and the
  host tests prove its effect.

### `scripts/ci.sh`

[OBS] Green: see section 5.

## 3. Points for review

### R1. The mutant «getting the place back counts as a new set» is equivalent

For information; I recommend keeping it as it is.

- [INF] The order of the focus only compares candidates. A holder that is
  ending never becomes a candidate again, and a reused PID inherits no
  place. A new `SIG_SETFOCUS` always takes a greater order. So moving the
  winner after the holders that are ending never changes a target, in any
  state.
- `mutar.py` declares it equivalent. The run expects it not to be detected
  and fails if it is, because then the argument is wrong.
- The alternative is a white-box check of the order inside the core. It
  would test a representation, not a behavior.

### R2. Limits of the walk

- [OBS] Sweep 6 («foco y terminación») with process 1 also reading ran out
  of the 7 GB of the container: one script passed 26 million states and the
  process was killed. Process 1 now only holds the focus, and with both
  processes ending the sweep uses one key. The named focus cases use
  processes without reads.
- [INF] The reads already have their own sweeps with the focus fixed; what
  sweep 6 adds is the choice of target and the drop at the end, which do not
  depend on the reads of process 1.

### R3. Defects found in the test while it was built

Two, both in the glue of the test, not in the core or the modules:

- Thread 1 kept the token of an `os2` wait already answered, and a later
  signal tried to cancel it. Found by the named case «el manejador espera
  un mutex y otra señal la interrumpe».
- A message of thread 2 stayed in the queue of `os2` after the process was
  killed. Found by the sweep «esperas de os2». Thread 2 stops with the
  process, so its messages leave the queue.

### R4. Choices of the test that part 2 must match

- [INF] The interrupted waits of `os2` are answered 95 by the glue of the
  test. Part 2, item d, decides the APIRET in the server.
- The core does not keep the termination protocol. The glue of the test
  emits the stop, the drains, the restart, the exits and the reuse in the
  order of d1.

## 4. What was not done

- Part 2: `task.notify`, the monitor, DOSCALLS, APIRET, the image with P1 to
  P9, and the rest.
- `scripts/ci.sh --run`: it belongs to the closing of d2.
- No decision is registered. `docs/conocimiento/`, `docs/revision-bugs/`,
  `test/review/`, `kernel/` and `scripts/ci.sh` are unchanged.

## 5. `scripts/ci.sh`

[OBS] `scripts/ci.sh` (container) passed every step on the uncommitted tree
of part 1 (`evidencia/ci-salida.txt`): the host tests with 33 of 33 sets
also under ASan and UBSan, the builds of A and B, the analysis with no new
finding, and the architecture rules with no new finding. No `api/` or
`idl/` file changed, so the mitigation of I-13 needed no rebuild; the new
build trees of `h10dn` were fresh.

## 6. Corrections of the review of part 1

### 6.1. Counts that differ from d1

The named cases of d1 run again on the core
(`../2026-12-23-h10d-d1/evidencia/h10d.txt` against the run of d2):

| Case of d1 | States d1 | States d2 | Orders d1 | Orders d2 |
| --- | --- | --- | --- | --- |
| G3a | 31 843 | 35 425 | 1.443e+08 | 1.443e+08 |
| G3b | 35 913 | 36 894 | 3.016e+08 | 3.016e+08 |
| G5a | 38 205 | 35 073 | 6.406e+08 | 6.241e+08 |
| sessions, without focus | 81 273 | 72 988 | 4.262e+09 | 3.959e+09 |
| sessions, with focus on process 1 | 81 273 | 72 988 | 4.262e+09 | 3.959e+09 |
| raise against `xfer.drain` | 1 070 885 | 1 083 683 | 3.867e+12 | 3.867e+12 |

In the other 8 named cases of d1, the states and the orders are the same.

- [OBS] The orders differ in G5a and in the two cases of sessions. The
  driver of d1 repeated the notification and `raise` at the return of a
  handler when the signal was already eligible. The core only does it when
  the process goes from no eligible signal to one (section 3). The review
  put that repetition back on the core and got the orders of d1 in the 14
  named cases (Spec H10, «Closing of part 1 of stage d2»).
- [INF] In G3a, G3b and raise against `xfer.drain` only the states differ,
  with the same orders. The state of d2 carries more than that of d1: the
  modules of the waits of `os2`, the start of the termination, the order of
  the focus and the order of arrival. The same histories therefore pass
  through other states. This was not measured one by one.

### 6.2. The two runs of `h10dn` with 1 of 13

- `out/corridas/h10dn/2026-12-23T190419-B` and
  `out/corridas/h10dn/2026-12-23T190844-A` each gave 1 of 13: only «ninguna
  línea H10DN FALLA» passed, because nothing of the image ran.
- [OBS] COM2 ends at `S1 OK` and, in B, `VTX unrestricted=1`. That is the
  image S1: the root task prints its line and suspends itself.
- [OBS] Cause: `h10dn` was not in the list of `roottask/CMakeLists.txt` of
  the images that boot like S3. Without `OS2SEL4_IMAGE_S3`, the root task
  starts no server. Once added (in `317f763`), A and B gave 13 of 13
  (`2026-12-23T191528-A` and `2026-12-23T191549-B`).

## 7. Before part 2 (closing of part 1, items 1 to 3)

### 7.1. Waits of `os2` whose event never comes

- [OBS] The sweep «esperas de os2» repeats its scripts with the event absent:
  the child does not end (W), the mutex is not released (M), thread 2 does
  not end (J). X and XC keep their child: those 64 scripts would be the same
  and are not repeated. There are 288 new scripts, 640 in the sweep, and no
  violation (`7844255`).
- [OBS] The 288 new scripts add up to 660 971 states, and the whole sweep to
  8 384 240 states in about 25 s (the sum of the states of each script).
- [UNK] The review gives 899 777 states and about 3 s for the 352 scripts
  before this change. This run gives 7 723 269 states for those 352 scripts
  in the same container. I do not know what the review counted; I did not
  find the cause.

### 7.2. Two mutants of `CANCEL_WAIT`

[OBS] `core-birth_no_cancel` (the birth of the mark does not cancel the wait)
and `core-wait_no_cancel` (a wait that starts with an eligible signal is not
cancelled at once) are detected by I3 in the scripts without event
(`cc70a0c`).

### 7.3. Directed tests

[OBS] Eleven tests, one fixed sequence each, outside the walk (`h10d.c`,
`run_directed`; in `--named` and in the full run). They are a, b with
console, pipes and time, and c to g. All pass on the real core.

- The first run failed in b (three servers), d and f, because of the
  expectations of the tests, not of the core. The walk represents the end
  of a process by the reuse of its slot by a new process, so «P1 is not
  live» was wrong. The tests now check that the slot holds a new process.
  Test f needs the slots of P0 and P1 really empty: otherwise the new
  processes would be live processes of the session and would receive
  KILLPROC too. A directed test can now ask for that (`config.gone`), and the
  walk does not use it.
- [OBS] As a check that the tests can fail, the mutants
  `core-ending_candidate` and `core-raise_first`, run with the directed
  tests, make them fail (not recorded as evidence; run by hand).
