# H10c: line input with DosRead

I need you to review H10c; there is no decision left open in the work
itself, but section 6 lists the choices I made inside the limits of the
spec, for your confirmation.

Summary: the console reads lines with `io.read` and a deferred reply,
with the rules of D-347 and the provisional rules of H10c. The tests of
D-347 (9) pass in B, the native client passes in A and B, and `H10LEE`
gives the same results as ArcaOS except the expected difference of d10.
`scripts/ci.sh --run` is green (section 4).

- Spec H10, section H10c and «Provisional rules of H10c» (`b20d2f4`,
  `dec3148`); D-347 (`cafc31b`).
- Date: 21 December 2026. Code: `a9050e6` (items 1 and 2), `80278b7`
  (items 3 and 4), `f6efbe5` (item 5), `b54f154` (the images and tests),
  and the commit of this report.
- Baseline: `out/baseline-H10-H10c/`, a green `scripts/ci.sh --run
  --limpio` at `cafc31b`, before any code. HEAD was `dec3148`, which only
  adds documentation.
- Status: **stopped for review**.
- Labels: **[OBS]** is observed, with the path of the evidence; **[DOC]**
  is documentation or a decision; **[INF]** is what I infer; **[UNK]** is
  what I do not know; **[PROV]** marks a provisional rule of H10c.

## 1. Evidence

`evidencia/` keeps the text of the runs, without personal paths. The full
runs stay in `out/`, which is not versioned.

| Path | Content |
| --- | --- |
| `evidencia/h10c-B-com1.txt` | COM1 of the image `h10c` in B: the output of `H10C.EXE`, `H10LEE.EXE` and `H10SH.EXE`, with the echo of the keys, in order (run `out/corridas/h10c/2026-12-21T232828-B`) |
| `evidencia/h10c-B-comprobacion.txt` | The 243 checks of `scripts/h10c.py comprobar h10c` on that COM1 |
| `evidencia/h10c-B-teclas.txt` | Each marker that the key driver waited for, and the keys it sent |
| `evidencia/h10c-B-resumen.txt`, `evidencia/h10c-B-sha256.txt` | Summary of the run, and the SHA-256 of the image and the three EXE |
| `evidencia/h10cn-A-*`, `evidencia/h10cn-B-*` | The native client in A and B: manifest (COM2), checks, summary and SHA-256 (runs `out/corridas/h10cn/2026-12-21T232558-A` and `…T232652-B`) |
| `evidencia/*-vnc-escucha.txt` | The `netstat` line that showed the VNC of the VM listening on 127.0.0.1 only, before any key |
| `evidencia/ci-run-resumen.txt` | Summary of the closing `scripts/ci.sh --run` |
| `evidencia/baseline-resumen.txt` | Every serial file against `out/baseline-H10-H10c/serial/` (`scripts/compare-baseline.py`) |

The three runs of `evidencia/` were made at `b54f154`. Their `commit.txt`
lists changes of `README.md` and `docs/assets/` that are not part of
H10c and that the images do not contain.

## 2. Acceptance criteria

| # | Criterion (Spec H10, H10c) | Result |
| --- | --- | --- |
| 1 | Rules, limit, arbitration and ownership tested; neutral statuses | Met (sections 3.1 to 3.4) |
| 2 | D-223 kept during the wait | Met (section 3.4) |
| 3 | Generated stubs: a short chunk ends the read; 0 bytes reach `console` | Met (section 3.6) |
| 4 | D-347 (9), `H10LEE` against ArcaOS, native client in A and B, `H10SH` with `DosRead` | Met (sections 3.1 to 3.8) |
| 5 | Existing tests keep their expectations; COM1 unchanged except approved differences | Met; the COM1 of `B-h6s` is longer only because the capture went on (section 4.2) |
| 6 | `ci.sh --run` green, evidence versioned, baseline compared | Met (section 4) |

## 3. Results

### 3.1 The rules of D-347 (1) and the delivery of D-347 (5)

[OBS] `H10C.EXE` in B, cases r1 to r10 (`evidencia/h10c-B-com1.txt`):

| Case | Keys | Buffer | Bytes returned |
| --- | --- | --- | --- |
| r1 | `abc` Enter | 128 | `61 62 63 0D 0A` |
| r2 | `abcX`, Backspace, `d`, Enter | 128 | `61 62 63 64 0D 0A` |
| r3 | `abc`, Esc, `xy`, Enter | 128 | `78 79 0D 0A` |
| r4 | Ctrl+Z, Enter | 128 | none (0 bytes) |
| r5 | Enter | 128 | `0D 0A` |
| r6 | `a`, Tab, `b`, Enter | 128 | `61 09 62 0D 0A` |
| r7 | `abcdefgh` Enter | 4, then 128 | `61 62 63 64`, then `65 66 67 68 0D 0A` without keys |
| r8 | `z` Enter | 0, then 128 | 0 bytes after the line, then `7A 0D 0A` without keys |
| r9 | `abcd` Enter | 6, then 128 | `61 62 63 64 0D 0A`; the next read waits for a new line |
| r10 | `ab` Enter | 3, then 128 | `61 62 0D`, then `0A` without keys |

[OBS] The echo on COM1 follows the rules: Backspace writes `\b \b`, Esc
writes `\` and a new line, Ctrl+Z shows `^Z`, and Tab advances to the next
tab stop. After `a` in column 0 the Tab draws 7 spaces.

### 3.2 The provisional limit (D-347, 2)

[DOC] `LIMITE_IO_READ` is 437 data bytes, so that the line and its CR LF
(439 bytes) fit below `GEN_MAX_BYTES`, 440 (`_Static_assert` in
`servers/console/console.c`). It is a provisional value of os2sel4, not a
documented limit of OS/2. If the transfer changes, the limit must be
revised explicitly.

[OBS] Cases l1 to l5 in B, with a buffer of 440 bytes:

| Case | Keys | `pcb` | Content |
| --- | --- | --- | --- |
| l1 | 436 × `a`, Enter | 438 | 436 × `a`, CR LF |
| l2 | 437 × `a`, Enter | 439 | 437 × `a`, CR LF |
| l3 | 437 × `a`, `b`, Enter | 439 | 437 × `a`, CR LF: the `b` was ignored and not echoed |
| l4 | 437 × `a`, `b`, Backspace, `c`, Enter | 439 | 436 × `a`, `c`, CR LF: Backspace works at the limit |
| l5 | 200 × Ctrl+A, 300 × `a`, Enter | 439 | 200 × `01`, 237 × `a`, CR LF: the limit counts bytes, not cells |

[OBS] The native client gives the same at the limit, by the window: 438 ×
`a` and Enter return 437 × `a` and CR LF (case n6, A and B).

### 3.3 Ctrl+Z and other control characters [PROV]

[OBS] Ctrl+Z after the first character, the six cases of the spec:

| Keys | Buffer | Result |
| --- | --- | --- |
| Ctrl+Z, Enter | 128 | 0 bytes (r4) |
| `abc`, Ctrl+Z, Enter | 128 | `61 62 63`, without CR LF (z1) |
| `abc`, Ctrl+Z, `def`, Enter | 128 | `61 62 63` (z2) |
| `abc`, Enter | 128 | `61 62 63 0D 0A` (r1) |
| a read after Ctrl+Z | 128 | a normal line (r4, then `q` Enter gives `71 0D 0A`) |
| `abc`, Ctrl+Z, Enter | 2, 2, 2 | `61 62`, then `63` without keys, then the next read waits; no byte is lost and no CR LF is added (z3) |

[PROV] This rule fixes what a read returns. It does not demonstrate the
semantics of the end of a file: no case of R1 or of the sessions before
H10c observed what a program that reads up to 0 bytes does after
`abc`, Ctrl+Z.

[OBS] Other control characters (c1 to c3):

- `A`, Ctrl+A, Ctrl+C, Up, Left, F1, F3, Enter returns `41 01 03 0D 0A`,
  and the echo is `A^A^C`. The arrows and the function keys left no byte
  and no echo; the engine recognizes them by the flag of the key event,
  not by its byte.
- `x`, Ctrl+A, Backspace, `y`, Enter returns `78 79 0D 0A`; the echo erases
  the two cells of `^A`.
- 79 × `a`, Tab, Backspace, `b`, Enter returns 79 × `a`, `b`, CR LF. On
  COM1, the Tab at column 79 is one space and Backspace erases that one
  cell. [INF] In the session, the cursor passes from column 0 of the next
  row back to column 79 by the rule of `lib/textses` for a backspace at
  column 0; COM1 does not show the rows.

### 3.4 Arbitration and ownership (D-347, 6 and 7, provisional)

[OBS] Arbitration (a1 to a4):

- Two threads read at once: the thread that called first got the first
  line (`uno`), and the second thread the next one (`dos`).
- `DosRead` first, then `KbdCharIn` on another thread: the line went to
  `DosRead` (`ab` CR LF) and the next key, `k`, to `KbdCharIn` (chChar
  0x6B, chScan 0x25).
- `KbdCharIn` first, then `DosRead`: the first key, `q`, went to
  `KbdCharIn` without echo, and the rest of the keys to the line
  (`xy` CR LF).
- A `DosWrite` of another thread during a pending read was written at
  once, and the read then got its line.

[OBS] Ownership (o1 to o3):

- A child edits a line (`xyz`, without Enter) while its thread 2 ends the
  process with `DosExit(EXIT_PROCESS)`. The line was dropped: the next
  read of the parent got only its own keys, `ok` CR LF.
- A child waits in `DosRead` with `abc` typed, and the parent ends it with
  `DosKillProcess`. `DosKillProcess` and `DosWaitChild` returned 0, and the
  line was dropped in the same way.
- A child reads 2 bytes of `abcdef` CR LF and ends. The parent then got
  `cdef` CR LF without keys: the rest of a finished line belongs to the
  session, not to the process that read it.

[OBS] The echo of a dropped line stays on the screen: in COM1, `xyz` and
`abc` are followed directly by the next line of the probe.

[INF] D-223 holds during the wait. The monitor waits in the IPC call of
the thread, so the guest is not accessed. `xfer.drain` and
`proclife.exit` cancel the reads of the thread or process before they
answer, and memory removes the windows only after them (`exit_order`).
The host tests `reads_end_of_thread_while_editing` and
`reads_end_of_process` (`test/consola/test_line.c`) check the
cancellation. The COM2 log does not say which of the two paths each end
of o1 and o2 took.

### 3.5 Rights of the handles and redirected input

[OBS] Rights (h1 to h6):

- `DosQueryFHState` of handles 0, 1 and 2 gives 0x00080042, the word of
  ArcaOS, and `DosRead` on handles 1 and 2 reads a line of the console.
- A duplicate of handle 0 (`DosDupHandle`) has the same state, reads a
  line and writes.
- A file opened read-only reads and does not write (`DosWrite` gives 5).
  Opened write-only, it writes and does not read (`DosRead` gives 5).
- The read end of a pipe does not write (5), the write end does not read
  (5), and the read end reads what the write end wrote.

[INF] ArcaOS was not observed reading on handles 1 and 2. The rights
come from the console object and its access mode, read and write, as you
approved; not from an observation.

[OBS] With handle 0 redirected to a file and to a pipe (i1, i2), `DosRead`
returns the 12 bytes raw, Backspace, Esc, Ctrl+Z and Ctrl+A included, and
then 0 bytes. After handle 0 is restored, the console reads lines again
(i3).

### 3.6 Generated stubs (criterion 3)

[OBS] `test/host/test_console_read.c` chains `DosRead` of the generated
DOSCALLS map and `gen_io_read` of the generated native client to the
generated `io` demultiplexer of `console`, with the reply immediate and
deferred. It passed in the container (117 checks, `out/ci/test-host.log`):

- `DosRead` with `cbRead` 0 sends one `io.read` with a buffer of 0 bytes,
  which reaches the console, and returns 0 bytes.
- A line shorter than the buffer ends the read after one message, in the
  message and by the window (`cbRead` of three windows); the bytes after
  the line are untouched.
- The native client behaves the same.

### 3.7 Native client in A and B

[OBS] The image `h10cn` runs `h10cnc`, which reads with `gen_io_read`
without the facade. Its 12 checks passed in A (QEMU, keys by QMP) and in
B (Fusion, keys by VNC), and the manifests of A and B are equal
(`evidencia/h10cn-*-manifiesto.txt`): by the message (128 bytes), by the
window (2000 bytes, a line of 302 bytes), a short buffer and its rest, a
read of 0 bytes, Ctrl+Z after `abc`, and the limit.

### 3.8 `H10LEE` against ArcaOS, and `H10SH`

[OBS] `H10LEE.EXE` is the binary of R1 (SHA-256 `48850a08…`, the value of
`docs/investigacion/h10/2026-12-17-r1/arcaos.md`). With the keys of R1,
every field of `LEE.TXT` except `ms` is identical in os2sel4, d1 to d9,
`DosQueryHType` and `DosQueryFHState` included
(`evidencia/h10c-B-comprobacion.txt`, lines `H10LEE.`).

[OBS] The expected difference of d10: Ctrl+C returns `03 0D 0A` and the
program goes on to its end. In ArcaOS, Ctrl+C ended it. Ctrl+C is the key
0x03 until H10d (D-310; D-347, 8).

[OBS] `H10SH.EXE` ran in os2sel4 for the first time. It read `echo hola`,
`ver` and `exit` with `DosRead` on handle 0, printed `hola` and its
version, and ended with code 0. Its prompt was `[C:\]`.

## 4. Regression

### 4.1 The closing run

[OBS] `scripts/ci.sh --run` at `b54f154` is green
(`evidencia/ci-run-resumen.txt`; copy of `out/ci/` in
`out/ci-H10c-cierre/`): `test-host`, the sanitizers (31 of 31 sets),
`build-A`, `build-B`, the static analysis (0 new findings), the
architecture rule, `run-A` and `run-B`. `ci.sh` does not change:
`test-h10c` and `test-h10cn` run apart, and their results are those of
section 3.

[OBS] `ci.sh` printed three warnings of late timer interrupts, one in
`B-h7` (`retraso_us=411173`) and two in `B-s12n` (about 500 ms each).
They are measures of `time`, not failures. The baseline of H10b already
had the warning of `B-h7`.

### 4.2 COM1 against the baseline (criterion 5)

[OBS] `scripts/compare-baseline.py` compared every serial file with
`out/baseline-H10-H10c/serial/` (`evidencia/baseline-resumen.txt`, with
the long lines cut). 101 files are identical after the masks of the
script, and 5 differ.

[OBS] COM1 is identical in every image of A and B except `B-h6s`. In
`B-h6s`, the whole COM1 of the baseline (3347095 bytes) is a prefix of the
new one (3406743 bytes): the new run captured more of the same screen
drawing. [INF] It is the length of the capture, not a change of output.
The COM1 of `B-h6s` already differed between the baselines of H10a and
H10b, and the file of the baseline of H10b has 3317271 bytes.

### 4.3 COM2 against the baseline

[OBS] The four COM2 files that differ:

- `A-h9a` and `B-h9a`: the cycles of the reads and the run identifier,
  which comes from the TSC.
- `B-h6b`: only the boot lines, with the size of the boot module.
- `B-h6bk`: the boot lines; one page less in the memory pool of S3 and in
  the `tareas` figure of `os2: estadisticas` (2048 bytes); the frequency
  of the TSC; and the time stamps of the keys of `VIOKBD`. [INF] The boot
  image grew by one page with the code of H10c, and the pool has that
  page less.


## 5. Defects found during the work

[OBS] None in the behaviour of the console. During the work I corrected
these defects of my own work before their commits:

1. `test/consola/Makefile`: the generated headers were added before the
   fakes of `test_i8042`, so its fake `gen_cspace.h` was hidden. The test
   still passed in `test-host` only because `make` did not rebuild it;
   the static analysis, which forces the rebuild, found it.
2. `scripts/h10c.py`: the layout of KBDKEYINFO (chChar at offset 2,
   chScan at 4, `guest/h6/text32.h`), the width of the Tab after a
   character, and lines longer than the 600 characters of `lib/s0.c`,
   which `H10C.EXE` now writes in pieces of 128 bytes.

[OBS] The static analysis of `ci.sh` reads every `out/build-*` left in
`out/`, also of images that `ci.sh` does not build. After the change of
`defers`, the images `h10am`, `h10amd` and `h10bi` still had generated
code from before it, and `console.c` did not compile with it. I rebuilt
the three with `scripts/build.sh B` before the commit of items 3 and 4.
[INF] Any later change of `servers.toml` or of the IDL will meet the same
until those images are rebuilt or their build folders are removed.

## 6. Choices inside the spec, for your confirmation

[INF] The spec leaves these points open; I took the simplest option that
keeps D-347, and each one is in a test:

1. A key read (`text.key_read`) waiting at the end of its thread is also
   cancelled by `xfer.drain`, as a line read.
2. A key read without wait gets nothing while a read waits, even if keys
   are queued: the keys belong to the read that waits first.
3. `io.query` keeps the flags 0x3: bit 2 (input) is not given, because the
   map of `DosQueryHType` turns only 0x3 into 0x8083.
4. A continuation chunk of a long read (`chunk_off` other than 0) never
   waits: it returns what is left of the line, possibly 0 bytes, so the
   read ends. [INF] It does not happen with the limit of 437 bytes,
   because a first chunk shorter than asked already ends the read
   (D-224, 2).
5. 0x7F is shown as one cell, like a printable character.
6. The echo of a dropped line stays on the screen (section 3.4).
7. A full bank of reads answers `IO_ERROR`, which `DosRead` turns into 26
   (`ERROR_NOT_DOS_DISK`, `api/doscalls.toml`). The bank holds
   `max_tasks` × `max_threads` operations and a thread has at most one
   pending read, so it cannot fill.

[DOC] The tests of `stubgen` that encoded D-296 (3) for the console
(«no deferral in the other implementers») now check that the console
defers `io.read` only, and `files` nothing, as D-347 (4) asks
(`80278b7`).

## 7. Open points

- [UNK] What ArcaOS does on handles 1 and 2 with `DosRead` (section 3.5).
- [UNK] The semantics of the end of a file after Ctrl+Z (section 3.3).
- [UNK] `pcbActual` after an error: os2sel4 leaves it as it was (h5 and h6
  show the filler 0xEEEEEEEE). ArcaOS was not observed in that case.
- [DOC] Ctrl+C at the prompt of `H10SH` and the interruption of a read are
  of H10d (D-346).
- [OBS] `scripts/test-h10c.sh` and `test-h10cn.sh` are not part of
  `scripts/ci.sh`, which stays as it is.

After your review I will make the changes you ask for; I do not go on to
H10d.
