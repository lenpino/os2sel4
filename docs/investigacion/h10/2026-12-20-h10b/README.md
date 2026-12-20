# H10b: directories and paths

Summary: every OS/2 API with a path now goes through one resolver of `os2`,
over subdirectories that `files` walks component by component. The probes
of R1 run in B with their R1 binaries, and every difference from ArcaOS is
classified. The integrated test and the native client pass, and
`scripts/ci.sh --run` is green. One COM1 change of the image `h7` was
approved by the promoter (sections 4.2 and 6).

- Spec H10, section H10b; D-344 with its precisions of 18 December 2026
  (`17af599`).
- Date: 20 December 2026. Code: `98f77f5` (step 1), `d689eac` (steps 2
  and 3), `13e8a07` (step 4), `df278df` and `360714d` (step 5), `05fbacb`
  (step 6), `133fc81` (step 7), `d37f286` (step 8), `7f88a4d` and
  `905b319` (defects found by the tests), `eebf6e4` (the contrast image),
  `80d2802` (the native client and the integrated test), and the commit of
  this report.
- Baseline: `out/baseline-H10-H10b/`, taken at `a4a42d8` before any code.
- Status: **closed** (`e80c033`); the COM1 change of `h7` approved on 20
  December 2026 (section 6).
- Labels: **[OBS]** is observed, with the path of the evidence; **[DOC]** is
  documentation or a decision; **[INF]** is what I infer; **[UNK]** is what
  I do not know.

## 1. Evidence

`evidencia/` keeps the text summaries. The full runs stay in `out/`, which
is not versioned.

| Path | Content |
| --- | --- |
| `evidencia/ci-run-resumen.txt` | Summary of the closing `scripts/ci.sh --run` (copy of `out/ci/` in `out/ci-H10b-cierre/`) |
| `evidencia/baseline-resumen.txt` | Every serial file against `out/baseline-H10-H10b/serial/` (`scripts/compare-baseline.py`) |
| `evidencia/h10b-resumen.txt`, `evidencia/h10b-contraste.txt` | The contrast in B, run `out/corridas/h10b/2026-12-20T133710-B` |
| `evidencia/h10bi-resumen.txt` | The integrated test on the disk of ArcaOS, run `out/corridas/h10bi/2026-12-20T121209-B` |
| `evidencia/h10bn-A-resumen.txt`, `evidencia/h10bn-B-resumen.txt` | The native client, runs `out/corridas/h10bn/2026-12-20T095253-A` and `…T095303-B` |
| `arcaos.md` | The instructions of the two ArcaOS sessions of the integrated test |
| `arcaos/salida/` | The outputs of those sessions, with `arcaos/sha256-salida.txt` and `arcaos/sha256-sesion.txt` |

## 2. Acceptance criteria

| # | Criterion (Spec H10, H10b) | Result |
| --- | --- | --- |
| 1 | `H10DIR`, `H10FIND` and `H10EXEC` contrasted in B, except recorded differences | Met (section 3.1) |
| 2 | Inheritance and independence between parent and child | Met (section 3.4) |
| 3 | Enumeration: simultaneous searches, short buffers, release of handles, a directory changed during a search | Met (section 3.4) |
| 4 | The integrated test on subdirectories prepared in ArcaOS | Met (section 3.2) |
| 5 | The native client in A and B | Met (section 3.3) |
| 6 | Existing tests keep their expectations; COM1 changes only where approved | Met; the change of `h7` approved (section 6) |
| 7 | `ci.sh --run` green, evidence versioned, baseline compared | Met (section 4) |

## 3. Results

### 3.1 Contrast with ArcaOS

[OBS] `scripts/test-h10b.sh B` boots the image `h10b`, whose `C:` and `E:`
are both the FAT volume (precision 1). `H10B.EXE` runs the probes of R1
with their R1 binaries, from `C:\H10R1`. `scripts/h10b_contrastar.py`
aligns every probe, and the lines of its child `H10KID`, with the outputs
of R1. Result in `evidencia/h10b-contraste.txt`:

- 101 cases are identical;
- 15 cases are contrasted with classified differences;
- 13 cases are not contrasted;
- no difference is left without a rule, and no rule is unused.

[OBS] The differences, by class of `test/h10b/diferencias.toml`:

| Class | Lines | Meaning |
| --- | --- | --- |
| `entorno` | 7 | The CPUID of each VM, and `PATH` in the environment of `H10EXEC` |
| `basura` | 17 | On a failure, ArcaOS writes an unrelated value into an output, and os2sel4 leaves the output as it was |
| `defecto` | 2 | `pObjname` of `DosExecPgm` on error 32 (section 5.1) |
| `provisional` | 8 | `DosCreateDir` (270) returns 1 |
| `precondicion` | 89 | Searches by attribute, on files whose attribute os2sel4 did not keep |
| `volumen` | 38 | The listing of the root, which holds more on the contrast volume |

[OBS] The 13 cases that are not contrasted:

- the three `prep` cases, whose `DosCreateDir` is provisional (precision 2);
- nine searches of `H10FIND` (`c.todo_1`, `c.normal_100`, `c.dirs`,
  `c.ocultos`, `c.txt`, `c.interroga`, `c.estrella_punto`, `c.corto36` and
  `c.corto80`), because `DosOpen` ignores `ulAttribute`, provisional since
  S12 R4. The disk of the contrast is built without `DosOpen`, but the
  probe creates `A2.TXT`, `B1.DAT` and `S1.SYS` itself, and os2sel4 gives
  them attribute 0x20. The names and the order of the entries match;
- `c.raiz`, the root of the volume.

[OBS] The provisional entries do not keep any relevant case from running
(precision 2):

- 270 is called only in the `prep` cases. The disk of `scripts/h10b.py`
  holds the directories that those calls would create, so every later
  case runs on the same tree as in ArcaOS.
- 278 is not called by `H10DIR`, `H10FIND` or `H10EXEC`. Only `H10VOL`
  calls it, through `h10_free`, and `H10VOL` is not part of H10b.

[OBS] Precision 1 is tested by the case `letras` of `H10B.EXE`. A file
opened through `C:` with deny-write gives 32 when it is opened for
writing through `E:`, and 0 when it is opened for reading. An EXE held
open for writing through `C:` gives 32 when it is run through `E:`, and 0
after the close.

### 3.2 Integrated test

[OBS] Session 1 of ArcaOS prepared `E:\H10I\DATOS\VIEJO.TXT` and
`E:\H10I\PROG\H10KID.EXE` on a fresh copy of the H9 template, and `CHKDSK`
reported no error (`arcaos/salida/PREP.TXT`, `CHKPREP.TXT`).

[OBS] `scripts/test-h10bi.sh B` booted the image `h10bi` twice over a copy
of that disk, and its 39 checks passed (`evidencia/h10bi-resumen.txt`):

- Boot 1, from `E:\H10I\DATOS` with relative names only: it created
  `NUEVO.TXT` (3000 bytes) and `..\PROG\LOG.TXT`, appended a line to
  `VIEJO.TXT`, and ran `..\PROG\H10KID.EXE`. The child reported its module
  as `E:\H10I\PROG\H10KID.EXE` and the current directory of its parent.
- Boot 2 read the three files back with the expected content.
- The host checker found nothing, and the bytes of the three files in the
  image are those that boot 2 read.

[OBS] Session 2 of ArcaOS ran on the disk after boot 2
(`arcaos/salida/CHK2.TXT`, `DIR2.TXT`, `VIEJO2.TXT`, `LOG2.TXT`,
`NUEVO2.TXT`):

- `CHKDSK E:` without `/F` reported no error.
- The free units dropped from 64087 to 64084: two for `NUEVO.TXT` and one
  for `LOG.TXT`.
- ArcaOS read the three files with the same bytes as os2sel4.
- The files that os2sel4 wrote carry the date `1-01-80`, the fixed date of
  D-325.

[OBS] A missing file opened with `OPEN_ACTION_FAIL_IF_NEW` gives 110, as
observed in ArcaOS in S12 R4.

### 3.3 Native client

[OBS] The image `h10bn` runs the native client `h10bnc` (D-101), with
neutral paths and without the facade, over the disk of `scripts/h10b.py`.
`scripts/test-h10bn.sh` passed in A and in B, and the manifests of A and B
are equal, 59 lines (`evidencia/h10bn-*-resumen.txt`). The client covers:

- listings of six directories, checked against the image;
- `PATH_NOT_FOUND` for a file used as a directory, a missing directory and
  a missing intermediate directory;
- two interleaved cursors over one directory;
- a file of 3000 bytes written and read back in a subdirectory;
- a directory opened as a file, which gives `ACCESS_DENIED` (D-334, 5).

[OBS] A directory changed during a search (D-344, 4, result documented):
after two entries of `/disk/H10R1`, the client created `DURANTE.TXT`, and
the rest of the search saw it (`visto=1`). The cursor of `files.list` is a
position in the directory, so an entry created after the cursor is seen.

### 3.4 Host tests

[OBS] The criteria 2 and 3 are covered by host tests:

- `test/os2name/test_os2path.c`: inheritance (a child copies the drives of
  its parent, and later changes of either do not reach the other), the
  observed sequence of `H10DIR`, and the letters per image.
- `test/os2name/test_os2find.c`: patterns, attributes, short buffers (111),
  handles and their release, failures, and a directory changed during a
  search.
- `test/files/test_directories.c`: subdirectories of FAT16, `ram` and
  `bootfs`, `files_list`, and the release of identities between the LFS and
  the PFS (precision 5), with a test for every failure path.

### 3.5 Defects found and corrected

[OBS] The tests of the closing found four defects of H10b, all corrected:

1. `os2` built the records of `DosFindFirst` in the reply segment, and
   every nested `files.list` overwrote them (`7f88a4d`). They are now
   built in a buffer of the server, as the copy of D-292 (3).
2. `DosSearchPath` skipped empty entries of the path. ArcaOS treats them
   as the current directory (`f.sp_vacios`, `7f88a4d`).
3. `DosSearchPath` took the length of the current directory from
   `*pcbBuf`, which `DosQueryCurrentDir` leaves unchanged when it succeeds
   (`7f88a4d`).
4. `objects` turned `PATH_NOT_FOUND` of `objref.open` into `INTERNAL`
   (`905b319`). The native client found it. A host test of `test/objects`
   fails without the correction and passes with it.

## 4. Regression

### 4.1 The closing run

[OBS] `scripts/ci.sh --run` is green (`evidencia/ci-run-resumen.txt`).
The first attempt stopped at `test-h7` in B, for the reason of section
4.2; the second attempt, with the rule corrected, passed every step.
`ci.sh` does not change: `test-h10b`, `test-h10bi` and `test-h10bn` run
apart, and their results are those of section 3.

[OBS] `ci.sh` printed one warning, a late timer interrupt in `B-h7`
(`retraso_us=356885`). It is a measure of `time`, not a failure.

### 4.2 COM1 against the baseline

[OBS] Comparison of every `*.com1.log` with
`out/baseline-H10-H10b/serial/` (`evidencia/baseline-resumen.txt`):

- Identical: every image of A and B except the seven below.
- **h7 (approved, section 6).** `ABREEXE` now gets 0 from `DosQueryCurrentDisk`
  and `DosQueryCurrentDir`, the APIRET of ArcaOS
  (`test/fixtures/s0/ABREEXE.txt`), and the drive 3 instead of the marker
  0xEEEEEEEE. Before H10b, both were provisional and returned 1, and
  `test/s0/abreexe/reglas.txt` accepted that 1 as a deviation of D-23. The
  commit of this report removes those two rules, so both APIRETs are now
  compared exactly. The rules of D-254 for the drive and the directory
  stay: os2sel4 runs in `C:\` and ArcaOS ran in `Y:\S0`.
- **s6b, s10, h7b and h6b.** Only addresses inside `DOSCALLS.DLL` change
  (return addresses, the dispatcher of exceptions, the limit of a
  selector), and `HILOSB.usados` grows by one page in s10. Most addresses
  move by 0x3C bytes. [INF] `DOSCALLS.DLL` grew with `dirs.c` and
  `searchp.c`, so the code after them moved. The `eip` of the monitor
  lines in COM2 is in the same range, 0x1FFE….
- **h6s (A and B).** The screen output, which already differed between the
  baselines of H10a and H10b, before any code of H10b.

### 4.3 COM2 against the baseline

[OBS] Apart from the sizes of the boot module, which change with any code
change:

- `B-h7`: the two lines `monitor: VMCALL desconocido` of `DOSCALLS.274`
  and `.275` are gone, because both entries are implemented. The other
  lines only change their `eip`.
- `B-h7b`: the `eip` of one exception.
- `A-h9bn`, `B-h9bn`, `A-h9cn` and `B-h9cn`: the `ip` of the fault that ends
  the native client. [INF] `lib/os2name` grew with `os2path.c` and
  `os2find.c`.
- `A-h9a` and `B-h9a`: the run identifier, which comes from the TSC.
- `B-h6bk`: the time stamp of the keys of `VIOKBD`.
- `B-s9p`, `B-s10w`, `B-h6b`, `B-h10a`: only the boot lines.

### 4.4 Times

[OBS] `DosOpen` and `DosClose` of S12, run-B: the median went from
78.62 µs in the baseline to 82.37 µs, and the 95th percentile stayed at
84.5 µs. [INF] The difference is the IPC of resolution that every
`DosOpen` now makes (D-344, 1). The native open of S12N does not go
through `os2`, and its median went from 11.08 µs to 10.14 µs, which is
within the variation between runs.

[OBS] The writes of S12 (`m1` to `m1m`) and `DosCreateThread` with
`DosWaitThread` stay within 2 % of the baseline.

## 5. Open points

### 5.1 `pObjname` on error 32: a defect of fidelity

[DOC] The promoter chose on 20 December 2026 to leave it out of H10b and
to classify it as a defect of fidelity, not only as pending.

[OBS] With the EXE open for writing by its caller, `DosExecPgm` returns 32
in ArcaOS and in os2sel4. ArcaOS puts the full path of the EXE in
`pObjname`, and os2sel4 leaves it empty (cases `f.ex_abierto_rw` and
`f.ex_abierto_dw` of `H10EXEC`).

[DOC] It is a defect because os2sel4 already fills `pObjname` for errors 2
and 193 (D-203). The empty expectation of the test of H10a, case
`escritor`, was never contrasted with ArcaOS.

Proposed destination: maintenance after H10b, at the latest before H10e.
The correction changes the expectation of `test-h10a`.

### 5.2 For the ArcaOS session before H10c

[DOC] The list of that session is in the report of R1 (section 10, items 1
and 3) and in Spec H10 (closing of H10a and «Open (D-343, 6 and 7)»). The
promoter added this item on 20 December 2026:

- `pObjname` of `DosExecPgm` on the other errors of a load: a missing
  EXE, an invalid LX, a missing DLL, a missing import, and a device
  failure during the read. Error 32 is observed (section 5.1); errors 2
  and 193 are covered by D-203.

[UNK] Whether ArcaOS fills `pObjname` on those other errors is not known.

### 5.3 Other open points

- [DOC] `DosLoadModule` and `.` of `LIBPATH` for a dynamic load stay out of
  H10b (precision 6). `H10DLL` was not run.
- [OBS] `ulAttribute` of `DosOpen` is still ignored, a provisional
  behaviour since S12 R4. It keeps nine searches of `H10FIND` out of the
  contrast (section 3.1).
- [DOC] `DosCreateDir` (270) and `DosQueryFSInfo` (278) stay provisional.
- [OBS] `scripts/test-h10b.sh`, `test-h10bi.sh` and `test-h10bn.sh` are not
  part of `scripts/ci.sh`, which stays as it is.
- [UNK] The behaviour of a directory changed during a search in ArcaOS was
  not observed; os2sel4 documents its own (section 3.3).

## 6. Decision of the review

[DOC] The promoter approved the COM1 change of `h7` on 20 December 2026
(section 4.2). The two rules of D-23 in `test/s0/abreexe/reglas.txt` stay
removed, as in `4b23a4b`, and both APIRETs are compared exactly with
ArcaOS.
