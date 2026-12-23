# H10d, stage d1, step 2: the `interrupt` protocol, the break key and the host test over the real cores

Summary. Step 2 of d1 is implemented: `interrupt` (raise, clear) in console,
pipes and time with one neutral copy of the marks in `lib/marks/`, the break
key in console, and the host test of level 1 over the real cores with the
driver of d1 in the place of `os2`. The walk finds no violation in 937
scripts; the 13 mutants (9 on the real code of the servers, 4 of the `os2`
side) are detected. One finding needs a decision: see «F1». The closing is
complete: a first `scripts/ci.sh --run` stopped at `test-h9cn` because the
disk was full, and a second one passed every step (section 7).

Labels: [OBS] observed in a run (with its log), [INF] inferred, [UNK] not
known. Requested in `out/borrador-h10-2026-12-15/H10d-d1-paso2-claude-code.txt`
(the four conditions, the warning of 0x407fd6 and the closing), with the
option (A) of step 2c registered in `6723ad3` (D-348 and the spec H10, H10d,
section 5).

## 1. What changed

### 2a. The protocol `interrupt`

- `idl/core/interrupt.toml` (new): service `interrupt`, id 20 (17 is
  `sinkctl` of the S11 tests), protocol, callers `personality`; `raise` and
  `clear` with `(proc, tid)`, error `ACCESS_DENIED`. `INTERRUPTED` added to
  `io.read`, `io.write` and `text.key_read`. `interrupt` added to `implements`
  of console, pipes and time in `idl/servers.toml` and in the copies of
  `test/*/servers.toml` (in `test/s3/` only for time: its console is the echo
  server of S3).
- `lib/marks/` (new): the marks of one server, one byte per (PID index,
  thread slot), and the decision `marks_decide`: a request that can finish
  answers; one that would wait answers `INTERRUPTED` if marked, else waits.
  Neutral C, linked by the three servers (condition 1).
- The cores, each with its host test:
  - `lib/consola/reads.c`: `reads_raise` (mark, and the read of the thread
    in the queue answered `INTERRUPTED`; the line it was editing is dropped,
    D-347, 7), `reads_clear`; `reads_drain` and `reads_exit` clear the marks.
    `reads_line` and `reads_key` decide with the mark. [PROV] A marked line
    read with no rest does not start editing (it takes no key of the queue).
  - `lib/pipes/pipes.c`: `pipes_raise`, `pipes_clear`; the interrupted write
    reports the bytes it already copied, which stay in the pipe;
    `pipes_drenar` and `pipes_salir` clear the marks.
  - `servers/time/plazos.c`: `plazos_decidir` (the decision of a wait),
    `plazos_raise`, `plazos_clear`, `plazos_salir`; `plazos_descartar_hilo`
    (time.drop) clears the mark. `time.c` only calls them (condition 1).
- The servers `console.c`, `pipes.c` and `time.c`: the storage of the marks,
  the handlers `kal42_ipc_interrupt_raise` and `_clear`, the replies
  `INTERRUPTED`, and the demultiplexer 20. `time.cancel` stays for `proc`
  (section 3).

### 2b. The break key

- `text.break_subscribe` (17) and `text.break_take` (18), callers
  `personality`. The rules are in `lib/consola/consola.h`: one subscriber;
  while subscribed, the byte 0x03 of a terminal and the key event with
  character 0x03 do not enter the queue; each one is counted and the
  subscriber is notified at once, before the keys still in the queue.
  `break_take` gives the count (and starts it again from 0) and the session.
  Without a subscriber nothing changes (D-310): the key event 0x03 enters the
  queue and the translator drops the byte 0x03, as before.
- `KAL42_NOTIFY_BREAK` = 32 (bit 5) in `lib/boot/kal42_boot.h`; the region
  `NOTIFY_BREAK` (slots 592 to 607) in the CNode of console, and the field
  `break_client` of the boot table, from the callers of
  `text.break_subscribe` (only `os2`); the root task mints the notification
  of every such server in the CNode of console. Nobody subscribes in
  production in d1: Ctrl+C stays the key 0x03 in every image.

## 2. The host test (2c)

`test/h10d/` (run by `scripts/test-host.sh`):

- `driver.h`: the interface of the `os2` side. `os2` takes one message
  (break, signal_take, acknowledgement, return, the waits of `os2`, the end of
  a child, the end of the process, the end of the exit routines) and asks for
  a list of effects (notify, raise, clear, drain, exit, reply, stop, restart,
  reuse). Its state is a buffer of the test, so that the walk copies and
  hashes it. The signal core of d2 implements the same interface; the scripts
  and the invariants do not change (condition 2).
- `driver.c`: the driver of d1. It follows sections 2 and 3: target by
  focus or by session; one signal held per process; first notify, then raise
  in the three servers; signal_take clears in the three, then replies; the
  stop is followed by the drain in the three servers and the restart; the end
  of the process by `proclife.exit` in the three before the reuse of the PID
  index. The waits of `os2` (DosWaitChild, a synchronous DosExecPgm) are
  played abstractly by the driver, as in the model; the real waits of `os2`
  go to d2 (condition 4). It does not write the signal core.
- `h10d.c`: the walk. The world (keys through the real router of
  `consola.c`, lines, keys, bytes and room in the pipe, expiries, children,
  the end of a process), thread 1 of each process (scripts of requests, the
  handler, the exit routines, the reused process) and the three servers over
  their real cores. Every enabled step of every actor is a choice; a
  depth-first search over the whole state (6000 bytes, hashed with 128 bits)
  walks each state once. Two reductions keep every reachable result; they are
  justified in the header of `h10d.c`: a call of `os2` is one step, and a
  call of `os2` to a server that the process never uses runs at once.
- `mutar.py`: the server-side mutants as named substitutions on copies of
  the real cores (no switch in the product code).

## 3. Results

[OBS] `make -C test/h10d run`, log `evidencia/h10d.txt` (the same output is
in `out/ci/test-host.log` of the closing run):

| Sweep | Scripts | States | Transitions | Final states | Orders |
| --- | ---: | ---: | ---: | ---: | ---: |
| One server (C, K, P, Q, S) | 750 | 14 203 750 | 22 576 962 | 259 067 | 1.014e13 |
| Waits of `os2` (W, X), driver | 160 | 2 975 014 | 4 567 556 | 79 879 | 7.45e9 |
| Three servers (C, P, S in one thread) | 18 | 7 377 679 | 14 423 561 | 189 654 | 1.225e14 |
| Two processes (sessions, focus, PID reuse) | 9 | 31 522 313 | 57 421 302 | 317 462 | 1.101e18 |
| Total | 937 | 56 078 756 | 98 989 381 | 846 062 | 1.101e18 |

«Orders» is the number of maximal paths of the graph of states (the
interleavings, merging those that reach the same state). A second run gave
the same counts for the first three sweeps (reproducible).

[OBS] Named cases, all ok, also built with ASan and UBSan:

- G1 (a request on its way does not stay blocked after the clear), and
  G2 for console, pipes and time (an old mark does not interrupt a read of
  the handler: with one key no request of the handler gets `INTERRUPTED`).
- G3a (thread 1 restarted with the same PID and TID: no mark at the restart,
  the drain met a mark, a key during the end is ignored, no request of the
  exit routines is interrupted) and G3b (the PID index reused by a new
  process: no mark of the index at the reuse; the new process makes
  requests).
- G4 for console, pipes and time (data and a signal at once give one reply:
  data first, then the handler; or `INTERRUPTED` and the data stays, I7).
- G5a and G5b (two and three keys: merged before the delivery, held during
  the handler, delivered nested at the acknowledgement, a third merged with
  the held one, a new signal after the return).
- Two sessions (without focus, the process of the other session gets no
  signal) and the focus (the process without the focus gets none).
- raise against `xfer.drain` in the protocol, with C, P and S, and on the
  cores alone in both orders for each server: raise then drain answers
  `INTERRUPTED` once and the drain leaves no mark; drain then raise drops the
  call once and leaves a mark, which the protocol never produces (`os2` sends
  no raise to a thread it stopped; the walk checks it).

[OBS] Mutants, each detected (the first script that violates, cheapest
first):

| Mutant | Side | Detected by |
| --- | --- | --- |
| no_mark (console, pipes, time) | real code | I3 |
| no_dequeue (console, pipes, time) | real code | I1 (answered twice) |
| drain_keeps_mark (console, pipes, time) | real code | I4 (mark at the restart) |
| raise_first | driver | I6 |
| no_clear | driver | I4 (mark at the delivery) |
| held_raises | driver | I6 |
| exec_interrupted | driver | the check of D-346, 3 (in I6) |

## 4. What is proved where (condition 3)

**On the real code** (cores of console, pipes and time, `lib/marks/`, the
router of the break key): I1 and I2 for every reply and drop of the three
servers; I4 in the servers (no mark of a thread after the clear of the
delivery, after the drain of its stop, after `proclife.exit`); I7 (lines,
keys and bytes given to nobody stay in the server, in the scripts without
the end of a process, see F1); the three server-side mutants in each
server.

**Only for the protocol, with the driver:** I3, I5, I6, the filter by
session and by focus, and the four mutants of the `os2` side. They depend on
decisions of `os2` that d1 plays with the driver; d2 repeats them with the
real signal core.

## 5. Limits of the walk

- Scripts are small: at most three requests in the main script, two or
  three in the handler, three keys, two data items, two processes. With the
  end of a process, keys plus data are at most 3 (single server), and the
  multi-server and two-process sweeps take at most two keys, or one key with
  the end of the process. The full sweep of the model sizes (three keys, two
  data and the end together) was walked once for the single-server scripts:
  900 scripts, 91 302 002 states, no violation and exit code 0, in 258 s
  (`h10d --sin-limite --sweep 0`, `evidencia/barrido-completo-un-servidor.txt`).
  It is not part of `test-host.sh`.
- One signal type per process: the walk does not mix signal 1 (focus) and
  signal 3 (no focus) in the same script.
- Lines arrive whole (the key and the CR at once): the line being edited by
  an interrupted read is walked by `test/consola` (`reads_raise_pending`),
  not here.
- The session of `break_take` is the session active when `os2` takes the
  event, not when the key came; with one session (D-301, 3) they are the
  same. [INF] With several sessions this should be revisited.
- The waits of `os2` are abstract; `os2hijos.c`, `os2sem.c` and
  DosWaitThread are not in d1 (condition 4).
- The kernel, the monitor and the transport are not in the walk: a reply is
  delivered at once, and a stopped thread loses its reply (D-200).
- A collision of the 128-bit hash would merge two states. [INF] The
  probability is negligible for 10^8 states.

## 6. Findings

### F1. Between the stop and the drain, data can be given to a stopped thread and lost

[OBS] The walk sees it: 
«línea, tecla o byte entregado a un hilo detenido, antes del drenaje: se
pierde», in the named case of raise against `xfer.drain` and in the sweeps
(count in `evidencia/h10d.txt`). The order is: `os2` stops thread 1
(`task.stop_thread`); before its `xfer.drain` reaches console or pipes, a
line or a byte comes and completes the read that was waiting; the server
answers; seL4 drops the reply to the stopped thread (D-200), and the data is
gone. It is the same window as the known limit of D-252 (4) (time answering
a suspended thread, the warning of 0x407fd6 at the gate), but here the reply
carries data. I7 does not hold in that window, so the walk checks I7 only in
the scripts without the end of a process.

[INF] It affects only a thread that is being stopped for good, whose process
ends (the exit routines may read again). Whether the lost line matters, and
whether to close the window (for example, a drain that also tells the server
the thread is stopped before `task.stop_thread`, which D-252, 4 explains is
not enough by itself), is a design question.

### F2. The warning of 0x407fd6

As the borrador says, it is D-252 (4) (time answers a suspended thread), not
an incident; corrected in the report of the gate (`73fed38`), with no mask in
`compare-baseline`.

## 7. Closing checks

The closing is complete. The first run of `scripts/ci.sh --run` (section
7.1) stopped in `run-B` because the disk of the Mac was full. The second run
(section 7.2), on the same commit of the code, passed every step.

### 7.1 First run (incomplete)

[OBS] `scripts/ci.sh --run` (output in `out/ci-d1-paso2-run.log`, copied to
`evidencia/ci-salida.txt`):

| Step | Result |
| --- | --- |
| test-host (with the walk of `test/h10d`) | ok |
| sanitizers | ok, 33 of 33 host test sets with ASan and UBSan |
| build-A, build-B | ok |
| analisis | ok: fanalyzer 0 new, 6 exceptions; cppcheck 0 new, 3 exceptions |
| arquitectura | ok, 0 new, 23 exceptions |
| run-A | ok |
| run-B | failed at `test-h9cn` |

[OBS] `run-B` passed every suite up to `test-h9c`. At `test-h9cn`, `cp`
failed with «No space left on device» while copying
`out/discos-h9c/h9cn-B-plantilla-antes.img`. The VM did not start, so
`scripts/h9c.py` found no serial log. The suites after it did not run:
`test-h10a`, `test-h10b`, `test-h10bn`, `test-h10c`, `test-h10cn` and
`test-h10dc`. The volume had 198 MB free after the run, out of 466 GB.
[INF] The failure is of the environment, not of the change. It is
not proved until those suites run.

[OBS] Before `ci.sh`, the images outside its lists were rebuilt (mitigation
of I-13): h10am, h10amd, h10bi, h10mx and h10dc in B (`out/i13-*.log`, all
with exit code 0). A first `ci.sh` without `--run` failed in the analysis:
`lib/pipes/pipes.c` was compiled without `lib/marks` in four build trees
outside the lists (`out/build-A-h8`, `out/build-A-h9`, `out/build-B-h8`,
`out/build-B-h9`), whose `build.ninja` was stale. They were rebuilt too
(exit code 0), and the analysis then passed. [INF] It is the same failure as
I-13, on images that the borrador did not list.

[OBS] Comparison with `out/baseline-H10-d1/` (`scripts/compare-baseline.py`,
summary in `evidencia/baseline-resumen.txt`):

- Config A: 34 files. 32 are equal after the rules. The two that differ are
  the known categories of the report of the maintenance of H10c
  (`docs/investigacion/h10/2026-12-22-mant-h10c/README.md`, section about the
  baseline): in `A-h6s.com1.log`, the length of the capture of the same
  screen (the baseline, 2 840 393 bytes, is a prefix of the new capture,
  2 870 217 bytes); in `A-h9a.com2.log`, the cycles of the reads and the run
  identifier.
- Config B, for the suites that ran: four files differ.
  - `B-h6s.com1.log`: the length of the capture (the baseline, 3 317 271
    bytes, is a prefix of the new one, 3 406 743 bytes).
  - `B-h9a.com2.log`: the cycles and the run identifier.
  - `B-h6b.com2.log`: the times of the lock of the LDT (`ns=`).
  - `B-h6bk.com2.log`: only the time stamps of the keys of `VIOKBD`.
  The other files of B are equal after the rules. There are no differences
  of the size of the boot module.
- Config B, missing: the 12 files of `h9cn`, `h10a`, `h10b`, `h10bn`, `h10c`
  and `h10cn`, which did not run.

### 7.2 Second run (complete)

[OBS] The Mac was restarted, which left 45 GB free. The ArcaOS virtual
machine in VirtualBox was powered off during the run. `scripts/ci.sh --run`
ran again on `dd824b3`, whose code is the same as that of the first run
(the commit only adds this report). Output in `out/ci-d1-paso2-run2.log`,
copied to `evidencia/ci-salida-2.txt`.

| Step | Result | Seconds |
| --- | --- | ---: |
| test-host (with the walk of `test/h10d`) | ok | 373 |
| sanitizers | ok, 33 of 33 host test sets with ASan and UBSan | |
| build-A | ok | 137 |
| build-B | ok | 351 |
| analisis | ok: fanalyzer 0 new, 6 exceptions; cppcheck 0 new, 3 exceptions | 774 |
| arquitectura | ok, 0 new, 23 exceptions | 5 |
| run-A | ok | 213 |
| run-B | ok | 1416 |

[OBS] `run-B` ran the suites that the first run missed: `test-h9cn`,
`test-h10a`, `test-h10b`, `test-h10bn`, `test-h10c`, `test-h10cn` and
`test-h10dc`. Their serial files are in `out/ci/serial/`. The free space
went from 44.4 GB to 43.2 GB during the run, measured every 60 s.

[OBS] `ci.sh` printed six warnings of late timer interrupts
(`clase=irq_tardia`), in `B-h7`, `B-s12n` (two), `B-h10cn` and `B-h10dc`
(one printed twice). They are measures of `time`, not failures, as in the
report of H10c (`docs/investigacion/h10/2026-12-21-h10c/README.md`).

[OBS] Comparison with `out/baseline-H10-d1/serial` (summary in
`evidencia/baseline-resumen-2.txt`, long lines cut at 300 characters):
112 files compared, 7 with differences.

- The six files that differed in section 7.1 differ again, with the same
  number of differing lines as there: `A-h6s.com1.log` (8),
  `A-h9a.com2.log` (19), `B-h6s.com1.log` (5), `B-h9a.com2.log` (20),
  `B-h6b.com2.log` (14) and `B-h6bk.com2.log` (12 319). [INF] They are the
  same categories as in section 7.1; their lines were not compared one by
  one.
- `B-h10c.com1.log` is new in the list, because the first run did not
  reach it. It differs in eight lines, and only in values of time:
  - In `H10C.a2.key` and `H10C.a3.key`, the last four bytes of `info`
    differ (for example `2A 97 03 00` in the baseline and `B0 72 03 00`
    now). The first twelve bytes are equal. The run of the report of H10c
    gave a third value for the same bytes (`63 C8 03 00`, in
    `docs/investigacion/h10/2026-12-21-h10c/evidencia/h10c-B-com1.txt`).
    [INF] These four bytes are the time stamp of the key, the same
    category as in `B-h6bk.com2.log`. The check of H10c compares only the
    first six bytes.
  - Six `H10LEE.d*` lines differ in the `ms=` value, by 31 ms to 62 ms
    (for example `d2.retroceso ms=806` in the baseline and `ms=744` now).
    These are durations of the keys typed by the test.
- `B-h10dc` has no file in the baseline, so it was not compared. Its run
  passed in `run-B`.

## 8. Unknowns

- [UNK] Whether F1 has occurred in B. [INF] It can: at the end of a process
  with a read of the console or of a pipe waiting, if a line or a byte comes
  after `task.stop_thread` and before `proclife.exit` reaches the server. No
  OS/2 API ends one thread alone with a pending read today (limit of
  «Closing of H10c»). No run of B has looked for it.
