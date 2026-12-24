# H10d, stage d2: the signal core, Ctrl+C delivered as XCPT_SIGNAL, and the closing

Summary. Stage d2 is done and closed (`docs/specs/H10.md`, «Closing of
stage d2»). Part 1 (sections 1 to 7): the signal core lives in
`lib/os2signal/`; the host test of d1 runs on it and on the real waits of
`os2`; the image `h10dn` runs the calls of d1 in A and B. Part 2 (section
8): Ctrl+C reaches an OS/2 program as `XCPT_SIGNAL`, and the image `h10de`
proves P1 to P9 and rules 7 and 9 in B. The closing (section 9):
`scripts/ci.sh --run` green at the second attempt.

Labels: [OBS] observed in a run (with its log), [INF] inferred, [UNK] not
known. Requested in `out/borrador-h10-2026-12-15/H10d-d2-claude-code.txt`,
part 1 only, with the two precisions of 23 December 2026 registered in
`c9e7547` (two types of signal) and `586419c` (a process that is ending is
not a candidate). Part 2 followed
`H10d-d2-parte2-claude-code.txt` and `H10d-d2-expectativas-claude-code.txt`.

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

- Part 2 is done (section 8) and `scripts/ci.sh --run` ran at the closing
  (section 9). What d2 leaves for d3 is in section 8.4.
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
- [OBS] Correction of the review (step of the expectations of d2): the
  899 777 states of the review are those of the 352 scripts without event,
  661 029 of the 288 new ones and 238 748 of the 64 of X and XC, not of the
  352 scripts before this change. For the 288 new scripts, my sum is
  660 971 states, 58 fewer than the review. [UNK] I do not know where the
  58 states come from.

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

## 8. Part 2: points a to f (before the stop of point g)

Summary: Ctrl+C now reaches an OS/2 program as `XCPT_SIGNAL` in B. The image
`h10de` forces P1 to P9 with stop points and passes 46 of 46 checks in three
runs in a row. Point g, the expectations that change, waits for the promoter.

### 8.1. What changed

- **a. Root task and os2.**
  - `task.notify` (id 10, personality only): the root task copies the cap of
    the notification of the thread and signals it (`hilo_avisar`).
  - os2 links `lib/os2signal/`, subscribes to the break key after
    `task.ready` and runs the effects of the core in their order
    (`senal_efectos`). It answers the cancelled waits of `os2` itself with
    95: `DosWaitChild`, `DosWaitThread` and `DosRequestMutexSem`.
  - New operations `os2proc.signal_take` (29) and `os2proc.signal_return`
    (30). `signal_take` validates that the caller is thread 1.
    `signal_return` releases only the type it states, and only types 1 and 3
    (rule 4: releasing a type that is not held has no effect).
  - `DosSetSignalExceptionFocus` gives the real focus to the core only when
    it returns 0. `DosAcknowledgeSignalException` releases the type.
  - The process gets its session from its parent, or the default session at
    startup. The start of the termination tells the core
    (`os2signal_ending`), and the stop of thread 1 clears the marks.
- **b. Monitor.** The NOTIF branch opens the interrupt window as the gate
  does. The exit with reason 7 calls `signal_take`, validates the reply as
  the H7b frames are validated, and enters the frame through the same code
  as the exceptions (`entrar_marco`, taken out of `entregar`). The gate
  image keeps its own NOTIF and does not build `senal`.
- **c. DOSCALLS.** `DOS_SIGNAL_ENTRY` (private 0xFFEF) clears DF and goes to
  `xcpt_signal_c`. That function saves the x87 state (`FNSAVE`), dispatches,
  restores the x87 state and calls `DOS_SIGNAL_RETURN` (private 0xFFEE,
  `monitor.signal_return`). The monitor loads the context first and only
  then tells os2 (rule 5). Without a handler, or with every handler
  continuing the search, the termination of D-303 runs, and os2 gives
  `codeTerminate` 3 and `codeResult` 0 for an unresolved `XCPT_SIGNAL`
  (rule 7).
- **d. APIRET.** `DosSleep` maps INTERRUPTED to 322 (`ERROR_TS_WAKEUP`, new
  in `api/errors.toml`, row «DosSleep» of `docs/fuentes.md`). The other maps
  keep 95; `KbdCharIn` gets 95 by the default rule, marked [PROV] in a
  comment. `wait_child`, `wait_thread` and `request_mutex` declare
  `ERROR_INTERRUPT`.
- **e. The image `h10de`** (B only, `test/h10de/README.md`): the servers of
  h10c built with `OS2_PRUEBA_SENAL`. The guest arms a stop point with
  `DosAcknowledgeSignalException(0x5E5E0000 | point)`; at the point, os2
  attends one key in the same turn. The monitor stops P1, P3 and P5; os2
  stops P2, P7, P8 and P9; the guest makes P4 and P6. `lib/srvloop` counts
  deferred, answered and dropped replies, and console, pipes, time and os2
  write the counters when a process ends.
- **f. Floating point.** Case `f1.x87`: thread 1 sums the square roots of 1
  to 2000 on the x87 stack (`fpu.asm`) while thread 2 asks for 100 keys. The
  handler runs `FNINIT` and leaves three values on the x87 stack.

### 8.2. Attempts in B (`scripts/test-h10de.sh B`)

| Run | Result | Cause |
| --- | --- | --- |
| `2026-12-23T205521-B` | the program ended at the first signal | the guest |
| `2026-12-23T210126-B` | P1 passed with console, pipe and sleep; `p1.child` ended the program | os2 and the IDL |
| `2026-12-23T210732-B` | 25 of 42; `p6.no_ack` never ended | the guest |
| `2026-12-23T211338-B` | 42 of 42, but the program faulted after its last line | the guest |
| `2026-12-23T211437-B` | 46 of 46 | — |
| `2026-12-23T214431-B` | 46 of 46; no `rc.txt` | `ci.sh` running at the same time |
| `2026-12-23T214455-B` | 46 of 46 | — |

- [OBS] Run 1: os2 logged `fin ... motivo=xcpt causa=2` (an invalid
  registration record). The record of the guest was a static variable;
  DOSCALLS accepts only records on the stack. The record now lives in the
  frame of `sonda` and of the child.
- [OBS] Run 2: the monitor logged `error interno ... ordinal=0x118
  estado=95`. The generated client rejects 95 because `wait_child` did not
  declare `ERROR_INTERRUPT`. The three waits of `os2` now declare it.
- [OBS] Run 3: the handler of `p6.no_ack` asked for a key at every delivery
  at depth 1. Each return released the held signal, the next one came at
  depth 1 (rule 5, as expected), and the handler asked again, without end.
  The keys of P6 now come only at the first delivery of the case.
- [OBS] Run 4: after `fin ok=1`, `monitor: marco invalido` and an access
  violation at EIP 0x53. The record stayed in the chain after `sonda`
  returned, and the notice of the end called a handler from a dead frame.
  The guest now calls `DosUnsetExceptionHandler` first. The checker now
  requires `os2: fin pid=1 motivo=exit codigo=0`, the three ends of rule 7,
  and no `marco invalido`, because run 4 passed without them.
- [INF] Run 6: the script stopped between `sha256.txt` and `rc.txt`.
  `scripts/ci.sh` was rebuilding `out/guest/` in the container at that
  moment, so `out/guest/H10SH.EXE` was probably missing for the `-f` test.
  The checks of that run were complete.

### 8.3. What run 7 shows

- [OBS] P1 and P2 with each wait: 95, and 322 for `DosSleep`; the handler ran
  before the next instruction of the program. The second wait finishes
  normally (child result 7, the thread ends, the mutex is taken).
- [OBS] P3 with each wait: rc 0 and one delivery before the next
  instruction. `p3.con` read the line typed by VNC (4 bytes).
- [OBS] P4 and P5: one delivery each. At P5 the second key merged (os2 logged
  `efectos=0` for it).
- [OBS] P6: before and after the acknowledgement, two deliveries with depth
  2; without the acknowledgement, two deliveries with depth 1.
- [OBS] P7 with `DosWaitChild`: before the reply, 95 and a second wait gets
  `codeTerminate` 3; after it, rc 0. With `DosExecPgm`, rc 0, the child
  result 9, and one delivery after the call.
- [OBS] P8 and P9: the child with the focus. Before its end, the parent gets
  nothing; after the end starts, the parent gets the signal (rule 2).
- [OBS] Rule 7: no handler, `XCPT_CONTINUE_SEARCH`, and a handler that
  faults at `XCPT_PROCESS_TERMINATE` all give `codeTerminate` 3 and
  `codeResult` 0. os2 logged `causa=1 numero=0xc0010003` for the three.
  The nested fault of `x1.nested` is in COM2: `os2: excepcion pid=15 ...
  numero=0xc0000005`, then `fin pid=15 motivo=xcpt causa=1
  numero=0xc0010003`, in the three runs with 46 of 46. The checker requires
  it since the step of the expectations.
- [OBS] Rule 9: 100 deliveries during the x87 loop, at least one with the EIP
  inside `fpu_sum`, and no sum differed from the reference.
- [OBS] Real keys by VNC: `k1.loop` was interrupted; `k2.read` gave 95 with 0
  bytes after `abc` and Ctrl+C; the next read returned `ok\r\n`. COM1 shows
  the echo `abc` and no `^C`.
- [OBS] Level 3: the last lines give, for console, pipes, time and os2,
  deferred = answered + dropped, none pending and no mark.

### 8.4. Limits

- P2 with console, pipes and time has no stop point. A neutral server knows
  nothing of signals and has no test channel. The host walk covers these
  orders; `k2.read` is a real case for the console whose order is not forced.
- The 108 bytes of the `FNSAVE` area are a fact of the x87, not of OS/2.
  Since `0f136b1`, `docs/fuentes.md` has a row for it, with the IBM
  assembler reference as source. [UNK] It is not verified against the
  manual of the processor, which the corpus does not hold.
- A `DosWrite` blocked in a full pipe (95, rule 6) is proved only in the
  host walk. h10de has no case for it; d3 adds it.

### 8.5. Point g: the expectations that change (observed, not changed)

After the commits of part 2 (`7a73a46`, `dce23d5`), `scripts/ci.sh` is OK.
Two images of `scripts/ci.sh --run` send Ctrl+C to an OS/2 program with os2
subscribed. Neither program sets the focus, so rule 3 sends `KILLPROC` to
the session, and the program has no handler and ends (rule 7).

- [OBS] h10c (`out/corridas/h10c/2026-12-23T223051-B`, rc 1): at the
  Ctrl+C of `c1.controls`, os2 logged `senal entregar pid=1 tipo=3` and
  `fin pid=1 motivo=xcpt causa=1 numero=0xc0010003`. H10C.EXE ended, no
  marker came after `c1.controls`, and 177 of 243 checks failed. `d10` of
  H10LEE.EXE would end the same way.
- [OBS] h8i (`out/corridas/h8r5/2026-12-23T223629-B`, rc 1): the keys come
  from `TECLAS` of `scripts/h8t_qemu.py`, which includes `ctrl_c`. ECO.EXE
  ended inside `KbdCharIn` (`modulo=TEXT32 offset=0x8e`, the same `fin`
  line), so the checker found 39 of 41 keys and no end with Esc.
- [OBS] Images without a subscriber do not change: h8t (no os2), h8 and
  h10cn (native), h10dn (its own test personality).

## 9. Closing of d2

The approved expectations are in `0f136b1` (approved in `8e755a3`). This
section lists every run after that commit. No code changed between the
runs.

### 9.1. The images changed by the expectations, before `ci.sh`

- [OBS] h10de in B (`out/corridas/h10de/2026-12-23T230313-B`): 50 of 50
  checks, rc 0. The new checks are `k3.kbd` (`KbdCharIn` with the focus,
  a handler and a real Ctrl+C by VNC: 95 and one delivery of type 1 before
  the next instruction), `k3b.kbd` (the next read gets the key `k`, with
  `chChar` 0x6B and `chScan` 0x25) and the nested fault of `x1.nested` in
  COM2.
- [OBS] h10c in B (`out/corridas/h10c/2026-12-23T230342-B`): 247 of 247
  checks, rc 0. COM1 shows `H10C.lee set_rc=0`, `d10` with only `cb=128`,
  `exec_rc=0`, `code_terminate=0x00000003`, `code_result=0x00000000`,
  `signals=1`, `signal_type=3` and `unset_rc=0`. No `H10LEE.fin` line
  appears.
- [OBS] h8i in B (`out/corridas/h8r5/2026-12-23T230845-B`): rc 0.
- [OBS] The SHA-256 of `H10LEE.EXE` (`48850a08...a033f0`) is the one of the
  evidence of H10c (`docs/investigacion/h10/2026-12-17-r1/arcaos.md`, line
  180). The program did not change.

### 9.2. `scripts/ci.sh --run`

The ArcaOS virtual machine in VirtualBox was powered off during both
attempts (`VMState="poweroff"`). No image ran while `ci.sh` ran.

| Step | Attempt 1 | s | Attempt 2 | s |
| --- | --- | ---: | --- | ---: |
| test-host | ok | 817 | ok | 899 |
| sanitizers | ok, 33 of 33 | | ok, 33 of 33 | |
| build-A | ok | 130 | ok | 161 |
| build-B | ok | 345 | ok | 363 |
| analisis | ok | 745 | ok | 799 |
| arquitectura | ok | 5 | ok | 4 |
| run-A | ok | 202 | ok | 207 |
| run-B | **fails** | 543 | ok | 1421 |

In both attempts, fanalyzer gave 0 new findings with 6 exceptions,
cppcheck 0 new with 3 exceptions, and the architecture rule 0 new with 23
exceptions.

- [OBS] Attempt 1 (`out/ci-run-d2.log`, logs in `out/ci-d2-intento1/`,
  summary in `evidencia/cierre-ci-intento1-resumen.txt`): `run-B` failed
  at `test-h6s`. COM1 shows «H6S carga linea listo», then «H6S FALLA
  text.write_cells 0xd»; COM2 shows `consola: espera del transmisor agotada
  en text.write_cells us=10001`. The suites of B after `h6s` did not run.
  This is incident I-2 (`docs/incidencias.md`), its second appearance in B;
  the first one was on 15 December 2026, on `ad211d2`. The appearance is
  recorded there. The image h6s is native and links no code
  of d2. [UNK] The cause of I-2 is still unknown.
- [OBS] Attempt 2 (`out/ci-run-d2-intento2.log`, logs in
  `out/ci-d2-intento2/`, summary in
  `evidencia/cierre-ci-intento2-resumen.txt`): `ci: OK`.
- [OBS] Attempt 2 printed five warnings of late timer interrupts
  (`clase=irq_tardia`): `B-h10cn`, `B-h10dc`, `B-h7` and `B-s12n` (two).
  Attempt 1 printed one, in `B-s12n`. They are measures of `time`, not
  failures, as in the report of d1.

### 9.3. Comparison with `out/baseline-H10-d2/`

[OBS] `scripts/compare-baseline.py out/baseline-H10-d2/serial
out/ci/serial` on attempt 2 compared 114 files: 103 are equal after the
rules and 11 differ (`evidencia/cierre-baseline-resumen.txt`). Every file
of the baseline has its counterpart, and there is no new file. The
baseline is the closing run of d1 (`b60d6b2`).

Expected differences, from the approved expectations:

- [OBS] `B-h10c.com1.log`:
  - `c1.controls`: the echo is `A^A` instead of `A^A^C`, `pcb=4` instead
    of 5, and `bytes="41 01 0D 0A"` instead of `"41 01 03 0D 0A"`.
  - The line `H10C.lee set_rc=0` is new.
  - `d10.ctrlc` keeps only `cb=128`. The echo `^C`, the lines `rc`, `pcb`,
    `ms` and `bytes` of `d10`, «H10LEE: fin» and `H10LEE.fin ok=1` are gone.
  - `H10C.lee code_terminate` is `0x00000003` instead of `0x00000000`, and
    the lines `signals=1`, `signal_type=3` and `unset_rc=0` are new.
- [OBS] `B-h10c.com2.log`: the line `fin pid=5 motivo=exit codigo=0` of
  H10LEE.EXE is replaced by `senal tecla cuenta=1 sesion=0 efectos=4`,
  `senal entregar pid=5 tipo=3` and `fin pid=5 motivo=xcpt causa=1
  numero=0xc0010003`. A line `senal entregar pid=1 tipo=3` follows: H10C.EXE
  gets the same signal (rule 3), which its handler continues.
- [OBS] `B-h8i.com2.log`: the key line `caracter=0x3 ... scan=0x2e` of
  Ctrl+C and the two status lines after it are gone. The PS/2 byte counts
  that follow are 4 lower (for example 111 instead of 115). This is the
  exclusion of `ctrl_c` in `scripts/h8i_vnc.py`. `B-h8i.com1.log` is
  equal.

Differences outside the expectations:

- [OBS] `B-h7b.com1.log` and `B-h7b.com2.log`: two addresses inside the
  code of DOSCALLS moved. `EXCEPCIONES.pila despachador1` is `0x1FFE06C9`
  instead of `0x1FFE06B9`. `SENALES.pnulo dir` and the EIP of the access
  violation of pid 23 are `0x1FFE104D` instead of `0x1FFE0FE3`. Nothing
  else differs, and the check of h7b passed in `run-B`. The cause was
  confirmed by the review, which disassembled DOSCALLS.DLL: the stub
  `DOS_SIGNAL_RETURN` and its alignment give 0x10; adding `xcpt_signal_c`
  with its alignment (0x54) and `DOS_SIGNAL_ENTRY` (6) gives 0x6A. The
  difference was accepted (`docs/specs/H10.md`, «Closing of stage d2»).
- [OBS] The other six files are the categories already known in the
  report of d1 (section 7): `A-h6s.com1.log` (8 lines) and
  `B-h6s.com1.log` (5), the length of the capture; `A-h9a.com2.log` (19)
  and `B-h9a.com2.log` (20), the cycles and the run identifier;
  `B-h6b.com2.log` (14), the times of the lock of the LDT;
  `B-h6bk.com2.log` (12 319), the time stamps of the keys. They have the
  same number of differing lines as in d1. [INF] They are the same
  categories; their lines were not compared one by one.
- [OBS] In `B-h10c.com1.log`, the last four bytes of `info` of `a2.key`
  and `a3.key` and the `ms=` values of four `H10LEE.d*` lines differ.
  These are the time categories already described in d1.

The diff of the three files `B-h10c`, `B-h7b` and `B-h8i`, with lines cut
at 300 characters, is in `evidencia/cierre-baseline-dif-nuevas.txt`.
`compare-baseline.py` prints only the first differing lines of each file.
`B-h10c.com1.log` was also compared whole with `diff`, without carriage
returns and blank lines; it shows only the differences listed above.

### 9.4. h10de and h10dn after `ci.sh`

The images were rebuilt first (`scripts/build.sh B h10de`, `A h10dn` and
`B h10dn`, exit code 0), as the mitigation of I-13 asks after a change of
`api/` or `idl/`. They ran one after another, after `ci.sh` ended.

| Image | Config | Run | Checks | rc |
| --- | --- | --- | --- | --- |
| h10de | B | `out/corridas/h10de/2026-12-24T010301-B` | 50 of 50 | 0 |
| h10dn | A | `out/corridas/h10dn/2026-12-24T010326-A` | 13 of 13 | 0 |
| h10dn | B | `out/corridas/h10dn/2026-12-24T010332-B` | 13 of 13 | 0 |

The checks are in `evidencia/cierre-h10de-B-comprobacion.txt`,
`evidencia/cierre-h10dn-A-comprobacion.txt` and
`evidencia/cierre-h10dn-B-comprobacion.txt`.

### 9.5. What was not done

- Stage d3 was not started.
- No expectation other than the approved ones changed.
- `scripts/ci.sh`, `kernel/`, `docs/conocimiento/`, `docs/revision-bugs/`
  and `test/review/` did not change.
