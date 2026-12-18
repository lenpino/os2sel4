# H10a: the loader as a client of files

Summary: the loader of `os2` reads every module, the bootfs included,
through a hold of `files` and the new operation `files.read`; the direct
read of the CPIO is gone. The image `h10a` passes every check in B, and
`scripts/ci.sh --run` is green. Only s9p changes COM1 in a deterministic way
(approved, option 1). Loading from the FAT16 disk blocks the loop of `os2`
for about 19 ms per small EXE; loading from the bootfs costs the same as
before H10a.

- Spec H10, section H10a; D-343 with its precisions of 17 and 18 December
  2026 (`3dedfc0`, `08111b8`).
- Date: 18 December 2026. Code: `6e9adce` (step 1), `36d66ed` (steps 3 to
  6), `bafee7a` (step 7), `8bd2d9a` (read failure apart from memory),
  `2d6f53d` (`test-h10a.sh` in `ci.sh --run`), `5eb6148` (step 8), and the
  commit of this report.
- Baseline: `out/baseline-H10-H10a/`, taken at `3dedfc0` before any code.
- Status: **to review**.
- Labels: **[OBS]** is observed, with the path of the evidence; **[DOC]** is
  documentation or a decision; **[INF]** is what I infer; **[UNK]** is what
  I do not know.

## 1. Evidence

`evidencia/` keeps the text summaries; the full runs stay in `out/`, which
is not versioned.

| Path | Content |
| --- | --- |
| `evidencia/ci-run-resumen.txt` | Summary of the closing `scripts/ci.sh --run` (copy of `out/ci/`, kept in `out/ci-H10a-cierre/`) |
| `evidencia/h10a-resumen.txt`, `h10a-manifiesto.txt`, `h10a-disco-sha256.txt`, `h10a-fallas-com2.txt` | The run of `scripts/test-h10a.sh B` inside that `ci.sh --run` (`out/corridas/h10a/2026-12-18T094111-B/`) |
| `evidencia/h10am-resumen.txt`, `h10am-commit.txt` | Five boots of `h10am`, children loaded from E: (`out/corridas/h10am/2026-12-18T083703/`) |
| `evidencia/h10amd-resumen.txt` | Five boots of `h10amd`, the same children from the bootfs (`out/corridas/h10amd/2026-12-18T084336/`) |
| `evidencia/h7m-actual-resumen.txt`, `h7m-actual-reserva.txt` | Five boots of `h7m` with the code of H10a (`out/corridas/h7m/2026-12-18T083841/`) |
| `evidencia/h7m-base-3dedfc0-resumen.txt` | Five boots of `h7m` built at `3dedfc0`, the baseline commit, in a separate clone (`out/corridas/h7m-base3dedfc0/`) |

The measurement runs of `h10am`, `h10amd` and `h7m` ran on the working tree
that became `5eb6148`; `h10am-commit.txt` lists the files not yet committed
at that moment. No code changed between those runs and `5eb6148`.

## 2. What was built

1. **`files.read` (step 1, `6e9adce`).** Operation 3 of `files`: in `proc`,
   `hold`, `offset`; out `buf` (window field, up to 64 KiB) and `n`. It reads
   only through a live hold of the same process, never by path. A hold of
   another process or a dead hold gives `NOT_FOUND`; a hold without read
   access gives `ACCESS_DENIED`; the end of the file gives `n = 0`.
   `files.hold` also returns the file identity and its size. A negative
   test of `stubgen` refuses a call from `files` to `os2`
   (`tools/stubgen/tests/test_h10a.py`).
2. **The loader (steps 3 to 6, `36d66ed`).** `lib/os2exec` creates the
   process, takes the hold of the EXE on behalf of the child, reads the file
   whole in chunks of at most 440 bytes (`window_threshold`) into the static
   reserve `os2_module_space` of `os2` (1 MiB, `idl/servers.toml`), and only
   then parses it. Each DLL is held along `libpath` (`["D:\\"]` in
   production) before it is read. The identity of a module is (volume, file
   id). The bytes of an EXE are freed with its last instance; those of a
   DLL stay as long as its registry entry. Any failure after
   `proc.create` ends the child with `START_FAILED`, and `proclife.exit` of
   `files` frees every hold: one release point.
3. **The ten images** (`s6b`, `s9p`, `s10`, `s10w`, `s11`, `s13`, `sm`,
   `h6b`, `h6ba`, `h6bm`) gained `files` with the bootfs volume only
   (`OS2_FILES_SOLO_BOOTFS`), before `os2` in boot order and before `memory`
   in exit order.
4. **The image `h10a` (step 7, `bafee7a`)** and the measurement images
   `h10am` and `h10amd` (step 8, `5eb6148`); section 4 and section 6.

## 3. Regression

### 3.1 The closing `ci.sh --run`

[OBS] `scripts/ci.sh --run` on `5eb6148` plus the two README corrections of
this report ended with `ci: OK`: test-host, build-A, build-B, analisis,
arquitectura, run-A and run-B all ok, `test-h10a` included
(`evidencia/ci-run-resumen.txt`).

[OBS] The first `ci.sh --run`, on `36d66ed`, failed once in `test-h8t`: the
line of key n=2 did not reach COM1 within 10 s (`out/ci/run-A.log` of that
run, line 1017). I then ran `scripts/test-h8t.sh A` alone three times, and
the three runs ended with «H8T OK A» and the 39 expected keys. The second
`ci.sh --run` on `36d66ed` and the closing one were green. [UNK] The cause
of the isolated failure is not known; no cause is claimed.

### 3.2 COM1 against the baseline

[OBS] Comparison of every `*.com1.log` of `out/ci-H10a-cierre/serial/`
with `out/baseline-H10-H10a/serial/`:

- Identical byte for byte: every image of A and B except the eight below.
  Among them s10, s10w, s13, h6b and h6ba of the ten images, and s4, s10a
  and s10p.
- s9p: indices 17 (`TOTPHYSMEM`) and 19 (`TOTAVAILMEM`) of
  `DosQuerySysInfo` drop by 8 458 240 bytes (2065 pages); index 14
  (`MS_COUNT`) is a time. Approved as a legitimate consequence of adding
  `files` (option 1 of the promoter, 18 December 2026); section 6.4.
- s6b, sm, s11, s12, h5, h6s (A and B): only times, race counts, adaptive
  batch sizes and the order of threads. For s11, s12 and h5 I compared the
  same fields in the earlier runs kept in `out/` (`baseline-mant2b-H9`,
  `baseline-H10-R1`, `sel4-17-M2-ci`, `diag-I8-ci`): they already varied
  from run to run before H10a.
- `h10a` has no baseline: it is new.

### 3.3 COM2 of the ten images

[OBS] Lines of COM2 that change, with numbers masked, apart from the
measures of `time` and the boot lines of seL4 (module size, untypeds,
pool):

| Image | New line | Other differences |
| --- | --- | --- |
| s6b, s9p, s10, s11, s13, sm, h6ba | `S3 servidor files listo` | none |
| s10w | `S3 servidor files listo` | order of the `os2: esperas liberadas` lines (parallel startup) |
| h6b | `S3 servidor files listo` | the ns of `monitor: ldt cerrojo` |
| h6bm | not run in `ci.sh` (it measures) | built in build-B |

[OBS] In every image the line `memoria: presupuestos` shows `objetos` and
`capacidad` 2048 lower and `minimo` 2 higher, and the first
`os2: estadisticas vmctl=` shows 2050 fewer free frames at rest (s6b, s10,
s13, sm, h6b, h6ba, s11) or 2065 after the loads of s9p. Section 6.4
explains both.

[OBS] Test times of the ten images in run-B, baseline against `36d66ed`, in
whole seconds: s6b 18 and 18, s9p 5 and 5, s10 14 and 13, s10w 8 and 8,
s11 81 and 66, s13 4 and 4, sm 50 and 49, h6b 4 and 3, h6ba 4 and 4. No
image got slower at this resolution.

### 3.4 Expectations of existing tests that changed

Two host tests of `test/os2exec/test_arranque.c` changed, both required by
D-343 and reported before the commit:

- `busqueda_del_exe`: an EXE of C: returned `OS2EXEC_EXE_EN_RAM`; it now
  returns 0 and its path `/ram/RAM.EXE`, because the provisional error of
  D-291 (3) is removed (D-343, 4).
- `modulos_para_files`: a missing DLL now costs the hold of the EXE and one
  search call, and leaves no hold (D-343, 5).

The other changes of expectations are not functional: the signatures of
`files.hold` in `test_h7.py` and `test_h10a.py`, the window field in
`test_s11.py`, and the list of errors of `os2proc.exec_pgm` in
`test_contenido.py` (section 5.1).

### 3.5 No second loading mechanism in os2

[OBS] `grep -rn "cpio\|CPIO\|bootfs_next\|OS2EXEC_EXE_EN_RAM" servers/os2
lib/os2exec lib/CMakeLists.txt`, outside comments, finds only the name of
the ELF of the OS/2 tasks in the CPIO (`IMAGEN "monitor"`, used by
`proc.create`) and the CPIO of `files` (`kal42_files`, with
`roottask/cpio.c`). `os2sel4_os2exec_sel4` no longer links `roottask/cpio.c`.
`nm out/build-B-h10a/servers/os2/os2` shows no CPIO function. I used grep,
not an architecture rule, because a new rule needs a decision (D-232).

Two README files still described the CPIO reader of `os2`
(`servers/os2/README.md`, `lib/os2exec/README.md`); the commit of this
report corrects those sentences.

### 3.6 s4, s10a and s10p

[OBS] Their personalities (`s4test`, `s10atest`, `s10ptest`) use only
`os2exec_proc_crear`, `os2exec_iniciar_hilo`, `os2exec_terminar` and the
thread and memory helpers; none calls `os2exec_crear` or loads a module, so
they got no `files`. Their COM1 is identical to the baseline. With
`os2exec_ops_sel4` and no `files` server, `files_hold` and `files_read`
would answer `NOT_SUPPORTED`; nothing calls them there.

## 4. The image h10a (acceptance criteria 1 and 2)

[OBS] `evidencia/h10a-resumen.txt`: every check ok, and the disk keeps its
SHA-256 (`h10a-disco-sha256.txt`).

| Case | Program of E: | Result |
| --- | --- | --- |
| `uno` | `H10AUNO.EXE`, imports `H10ADLL.DLL` | 0, the DLL answers `0x010A0D11`; module name `E:\H10AUNO.EXE` |
| `dos` | `H10ADOS.EXE` | 0, its arguments arrive |
| `wtouch` | `WTOUCH.EXE` of N4, no arguments | 0, result 1 as in H7 R5; `VIOCALLS.DLL` and `KBDCALLS.DLL` from D: through LIBPATH |
| `escritor` | `H10ADOS.EXE` open for writing by `H10A.EXE` | 32; after the close, 0 |
| `malo` | `MALO.EXE`, not LX | 193, `E:\MALO.EXE` |
| `sin_dll` | `H10ANOD.EXE`, imports `H10AAUS.DLL` | 2, `H10AAUS` |
| `falla` | `FALLA.EXE`, its second sector refused by the device | 8 (section 5.2) |
| `repetido` | cases `malo`, `sin_dll`, `falla` 20 times each, then `uno` | 60 failures, then 0 |

After every case, `H10A.EXE` opens the file of the case for writing; the
ten opens give 0, so no hold of a child remained. COM2 shows 21 injected
read failures, 21 times 193, 21 times 2, 21 times 8 and once 32
(`h10a-fallas-com2.txt`). `H10ADLL.DLL` exists only in E:, so its value
proves the search through LIBPATH; `DosQueryModuleHandle` is not
implemented (a provisional entry of N4), so the name of the DLL is not
asked.

[DOC] The native client does not call `files.read` (D-343, precision of 18
December 2026); acceptance criterion 3 is section 5.3.

## 5. Findings and open points

### 5.1 A defect of steps 3 to 6, found by h10a

[OBS] In the first run of `h10a`, the writer case ended the parent with an
exception: `os2` answered 32, but `ERROR_SHARING_VIOLATION` was not among
the declared values of `os2proc.exec_pgm`, and the monitor reported
`error interno ... estado=32`. The host tests could not see it, because
they do not go through the stubs of the monitor. `bafee7a` declares the
value in `idl/os2/os2proc.toml`; the next runs give 32.

### 5.2 APIRET of a device failure during the load: provisional

[DOC] D-343 (precision of 18 December 2026): a device failure and a lack of
memory stay distinct; the APIRET 8 for the first is provisional.
[OBS] Since `8bd2d9a`, a failure of `files.read` is the class
`OS2EXEC_FALLO_LECTURA`, and a full reserve is `OS2EXEC_FALLO_MEMORIA`;
the host tests check both classes, and the COM2 line names the source
(`files.read` or `reserva de módulos`). Both still return 8.
[UNK] No documentation or observation found gives the APIRET of
`DosExecPgm` when the disk fails during the load. Options:

- a. Keep 8 until an observation exists. Simple; it hides the cause from
  the program, but COM2 keeps it.
- b. Observe it in ArcaOS, for example with a file on a medium that fails
  (a removed USB stick or a damaged sector), in the session before H10c.
  It gives evidence; it needs a reproducible failing medium.
- c. Use a device error such as 21 (`ERROR_NOT_READY`) or 31
  (`ERROR_GEN_FAILURE`) without evidence. Not recommended: it would be an
  invented value.

I recommend a, with b if the session before H10c can include it.

### 5.3 Coverage of files.read against io.read

[DOC] Precision of 18 December 2026, item 2.

| Path | `files.read` | `io.read` |
| --- | --- | --- |
| Host tests (short reads, end of file, transfer errors, authorization) | yes (`test/files/test_volumenes.c`, `lecturas_retenidas`; `test/os2exec`) | yes (H9) |
| OS/2 path in B, chunks in the message | yes (`h10a`, every load) | yes (`h9b`, `h9c`, through the facade) |
| Native client in A and B | no: operation of the personality only | yes (`h9bn`, `h9cn`) |
| Transfer window | **no integrated test**: only host tests of the stubs | yes (`h9bn`, `h9cn`, `s11`) |

The window path of `files.read` (more than 440 bytes per call) has no
integrated test; `os2` never uses it.

### 5.4 Debts and uncertainties

- [INF] **DLL entries are never reclaimed.** D-157 keeps registry entries
  and never reuses DLL addresses; reclaiming the bytes of a DLL without
  instances when the reserve is full would need entries that can be
  removed and addresses that can be reused, a change of D-157 and of the
  registry. Recorded as debt, as the precision of 17 December allows.
- [INF] **Stale bytes of a DLL replaced on disk.** A DLL with no instances
  keeps its bytes; if its file is replaced with the same file id, the next
  load reuses the old bytes. The PFS may reuse a file id after a delete and
  a create. [UNK] Whether ArcaOS reloads in that case is one of the open
  observations of D-343 (7).
- [OBS] `os2` keeps `bootfs = true` in `servers.toml` but no longer reads
  the bootfs. Removing it is a change of configuration that needs a
  decision; it frees the read-only mapping of the CPIO in `os2`.
- [OBS] `test/review/exec_terminate.c`, outside CI and not touched by the
  instructions, still builds against `falso_ops`.
- [OBS] `OS2EXEC_MAX_NOMBRE` is 32: a module whose canonical name is longer
  is not a candidate of the search.

## 6. Measurements (step 8)

### 6.1 Method

- `h10am`: the servers of `h10a` with `OS2_MEDIDAS` and
  `OS2_MEDIDAS_DIFERIDAS` in `os2` and the monitor, as `h7m`. The guest
  `CARGAH10.EXE` is `CARGALAT` built with `CARGALAT_H10A`: the child of
  each of the 30 loads is `H10AX.EXE` (3037 bytes), loaded from E:. With
  `CARGALAT` the child is the EXE of the process «Q», which lives during
  the loads, so its bytes stay in the reserve and no load reads them;
  `CARGALAT.EXE` keeps its SHA-256.
- `h10amd`: the same, with the children in the bootfs.
- `h7m`: the H7 image, with the code of H10a and at `3dedfc0`.
- Five boots each, 155 loads. Times in µs, median and quartiles
  (`scripts/latencia_h7.py`, `scripts/reserva_h10a.py`). VMware Fusion,
  one CPU.

### 6.2 Times

[OBS] Medians in µs (first and third quartile in parentheses):

| Measure | h7m at 3dedfc0 | h7m now | h10amd (bootfs) | h10am (E:) |
| --- | --- | --- | --- | --- |
| Load in `os2` (`carga_os2`) | 1464 (1397, 1551) | 1431 (1375, 1535) | 1921 (1608, 2127) | 18 630 (16 564, 21 445) |
| `files.read` (`parte_lectura`) | — | 0 | 81 (80, 83) | 15 924 (13 847, 19 707) |
| `files.hold` (`parte_hold`) | 19 | 19 | 304 (52, 596) | 73 (73, 75) |
| Search of the EXE (`parte_existe`) | 19 | 19 | 21 | 235 (44, 889) |
| LX processing and own work (`parte_resto`) | 403 | 401 | 444 | 505 |
| Line `os2: execpgm` after the load (`log_execpgm`) | 221 | 172 | 319 | 739 |
| Whole load as seen by the guest (`carga_completa`) | 1673 | 1662 | 2413 | 19 438 |
| Delay of the other process per load (`retraso_hueco`) | 6089 (6064, 8063) | 8059 (6065, 8063) | 8062 (6071, 8064) | 24 063 (22 061, 26 086) |
| Wait in the queue (`cola_exec`) | 31 | 31 | 31 | 31 |

[OBS] The blocking of the loop of `os2` per load is `carga_os2` plus
`log_execpgm`: about 1.6 ms from the bootfs, about 2.2 ms from the bootfs
with a read per load, and about 19.4 ms from E:. [OBS] The other process
`Q` does not run during a load (`retraso_carga` has no sample in any
image), so the delay shows in the gap between its calls.

[INF] Loading through `files` from the bootfs costs what the direct read
of the CPIO cost (1431 against 1464 µs when no load reads). A read per load
adds about 81 µs for 3037 bytes in 7 calls. [INF] From E:, each
`files.read` of 440 bytes costs about 2.3 ms; the likely cause is the ATA
PIO backend under VMware (one port access per word) and the absence of a
cache in the FAT16 PFS. Not measured apart.
[INF] The median of `retraso_hueco` of `h7m` moves from 6089 to 8059 µs,
but both runs have the same quartiles (about 6064 and 8063): the delays
fall on a grid of about 2 ms (`hueco_sin` is 1998 µs), and the median sits
between two steps. I see no difference beyond that grid.

### 6.3 IPC calls, reserve and repeated loads

[OBS] Per load of `H10AX.EXE`: 3 calls of `files.hold` (the EXE and its
DLLs, `DOSCALLS.DLL` through LIBPATH) and 7 calls of `files.read` for
3037 bytes, in both `h10am` and `h10amd`. The first load of a boot, the
process «Q» (`CARGALAT.EXE Q`), reads 34 times, 14 041 bytes: its EXE and
the DLLs that no earlier process had loaded. In `h7m` there are
2 holds and no read per load.

[OBS] Reserve of 1 048 576 bytes: after every one of the 30 loads of each
boot the use is 14 056 or 17 096 bytes, its peak 17 096 bytes, and the
registry has 3 or 4 entries; the values of the last load equal those of
the second. In `h10a`, 60 failed creations and the run after them leave
`retenido_rc = 0`. The host test of 300 failed creations
(`test/os2exec`, `carga_por_files`) keeps the use of the reserve, the
holds, the processes and the regions unchanged. [INF] No leak of the
reserve or of holds with repeated loads and failures.

### 6.4 Memory of the images

[OBS] The 2065 pages of s9p (indices 17 and 19 of `DosQuerySysInfo`) split
as follows. Index 19 is `libres × 4096`; `libres` of `vmctl.stats` is
the free list plus `min(pool pages left, object slots left)`
(`servers/memory/objetos.c`, `obj_frames_libres`); the pool has 130 528
pages and the object slots allow 92 159, so the slots bind.

| Part | Pages | Kind |
| --- | --- | --- |
| Slots of the CNode of `memory` reserved for the copies of the transfer windows of one more server with window (`XFER_RANURAS`, `servers/memory/objetos.h`): 64 tasks × 16 threads × 4 pages = 4096 slots, 2048 objects | 2048 | reserved slots, not memory |
| Objects at rest: the two tables of the window of `files` (`pres_minimo`, `minimo` 105 → 107) | 2 | used |
| Objects created during the loads of s9p | 15 | used; [UNK] which objects (section 6.5) |

[OBS] Memory outside the pool, which indices 17 and 19 do not show:

| Part | Size | Kind |
| --- | --- | --- |
| Reserve of modules of `os2` (`.bss`) | 1 048 576 bytes, 256 pages | reserved: only the bytes of loaded modules are used (17 096 bytes at most in section 6.3) |
| ELF of `files` (bootfs only) | 97 635 bytes, 24 pages (`build-B-s9p`) | used |
| Image of the root task with the CPIO | 0xcb000 → 0xda000 bytes, 15 pages more | used |
| Pool of `memory` | 7.5 pages less in s9p (30 720 bytes); 6 to 12 pages in the other images | the pool is half of the Untyped left after the root task |

[UNK] The stack, the IPC buffer, the TCB and the CNode of `files` are taken
by the root task from Untyped outside the pool; their sizes are not
printed, so I did not count them.

### 6.5 What I did not measure

- [UNK] Which 15 objects the loads of s9p create beyond those at rest.
  [INF] Probably the tables of the mappings of the transfer windows of
  each process in `files`, the second window server; counting them needs a
  counter by object type in COM2.
- [UNK] The cost of `files.read` through the window path (section 5.3).
- Timings of the ten images below one second: `run-B` prints whole
  seconds.

## 7. Relation with OS/2 PPC

[DOC] D-343 records that the destination matches D-280 (3): in OS/2 PPC the
loader is one more client of File Services. I found no discrepancy in the
implementation. The reserve of `os2` is a static allocation; OS/2 PPC pages
modules on demand, which D-343 leaves out of H10a (D-19).

## 8. What the review decides

1. The APIRET of a device failure during the load (section 5.2): options a,
   b or c.
2. Whether `bootfs = true` is removed from `os2` (section 5.4).
3. Whether the debt of DLL entries and the stale bytes of a replaced DLL go
   to H10b, to the session before H10c, or stay recorded (section 5.4).
4. Whether a counter by object type is added to measure the 15 objects of
   section 6.5, or it stays unknown.
