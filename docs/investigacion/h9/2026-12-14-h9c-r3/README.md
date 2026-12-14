# H9c R3: writing in os2sel4, the oracle contrast and DosWrite end to end

Summary: os2sel4 now writes on the FAT16 volume in A and B. After a
reboot, the OS/2 program and the native client read back what they wrote,
and their manifests match the ArcaOS oracle except the recorded
differences. `DosWrite` returns 0, 29, 112 and 26 end to end, and with the
last three `pcbActual` keeps its sentinel. `ci.sh --run` is green on
`e227df4`. Two things are pending: the ArcaOS session (`CHKDSK` on the
images and the slack probe) and the review.

- Spec H9, section «H9c», round R3; the instruction of 14 December 2026
  (items 0 to 6). Decisions: D-128, D-224 (3), D-255, D-293, D-318
  (precision of 11 December), D-323, D-333 and D-334 with its precisions
  12 to 17.
- Code: `e227df4`. Closing run: `scripts/ci.sh --run` green on `e227df4`.
- Status: **complete for os2sel4; waiting for the ArcaOS session**
  (`CHKDSK` on the images and the slack probe, `arcaos.md`).
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]**
  is what I infer; **[UNK]** is what I do not know.
- No `.lock` file was active in `.git` at the start, so nothing was
  renamed. The baseline `out/baseline-H9c-R3/` was copied from
  `out/ci/serial` of `scripts/ci.sh --run` on `c336895` before any change
  (`HEAD` was `7f9016e`, which differs from `c336895` only in `docs/`).

## 1. What was asked

| Item of the instruction | Where |
| --- | --- |
| 0. `docs/fuentes.md`: D-334 (17), `pcbActual` with 26, 29 and 112, `DosQueryFSInfo` and `DosQueryFileInfo` | Section 2 |
| 1. Read/write mount for h9c, h9cn, h9b and h9bn | Section 3 |
| 2. Images h9c and h9cn, two boots, contrast with the R1 oracle | Section 4 |
| 3. `DosWrite` end to end in B | Section 5 |
| 4. Host checker on every image; `CHKDSK` instructions | Sections 6 and 9 |
| 5. The slack probe in the same ArcaOS session | Sections 5 and 9 |
| 6. COM1 of the existing images | Section 7 |

## 2. `docs/fuentes.md` (item 0)

- **[OBS]** The row «H9c R2: rules of writing» now records D-334 (17).
  A device failure during the growth of a file that already has clusters
  may leave its chain longer than its size. `CHKDSK` would report it, and
  a later write of that file gives 26.
- **[OBS]** The row «H9c R2: DosWrite with CORRUPT and with NO_MEMORY» no
  longer has an open question. D-334 (13) is read as the count of the LFS.
  `DosWrite` does not write `pcbActual` with 26, 29 or 112 (D-128), and
  `on_error` keeps 5 and 109.
- **[OBS]** There are two new rows, «H9c R3: DosQueryFSInfo» and «H9c R3:
  DosQueryFileInfo». They give the ordinals 278 and 279 from `os2386.lib`.
  The signatures come from `cp1.inf`, `toc:1191` and `toc:1166`. Level 1
  of each comes from `toc:1193` and `toc:1168`. The structures
  `FSALLOCATE` (`cp2.inf`, `toc:349`) and `FILESTATUS3` (`cp2.inf`,
  `toc:268`) give the offsets of the fields used: `cUnitAvail`,
  `cSectorUnit`, `cbSector`, `cbFile` and `cbFileAlloc`. Both rows were
  written before `H9CHOL.EXE` used the APIs.
- **[OBS]** A new row, «H9c R3: DosWrite end to end», describes what runs,
  what is injected and what the decisions expect.

## 3. Read/write mount (item 1)

- **[OBS]** `servers/files/disco.c` mounts `disk` with
  `FAT16_MODO_ESCRITURA`. That file is built only in h9b, h9bn, h9c and
  h9cn. `idl/servers.toml` and production did not change.
- **[OBS]** The record of a device failure now goes to COM2 right after
  `io.write` and `io.flush`, and not only after the next open or read.
- **[OBS] A defect of R2, found by the native client.**
  `servers/objects/objects.c` did not pass `INVALID_NAME` and
  `DIRECTORY_FULL` from `objref.open` to the caller. It answered
  `INTERNAL` and logged «objref.open sin respuesta válida del dueño 9 22»
  (`antes-de-objects/serial-1.log`, 8 lines). R2 had added both statuses
  to `idl/core/objects.toml` but not to this switch. The host tests of
  `lib/files` did not cover `objects`. The fix adds both cases.
  `test/objects/test_objects.c` now checks them: without the fix it gives
  4 failures; with it, 1359 checks and 0 failures. [INF] Before the fix,
  `DosOpen` of an invalid 8.3 name on `E:` would not have given 123.

## 4. Images h9c and h9cn, two boots (item 2)

- **[OBS]** `H9CR3.EXE`, the program of startup of h9c, runs
  `H9COS2.EXE` as a child. It runs it with no argument when `E:\H9CA.TXT`
  does not exist (boot 1), and with `v` when it does (boot 2).
  `H9COS2.EXE` is the binary of the oracle, SHA-256 `4274248c…daf461b`
  (`out/s0/H9COS2.EXE`). The native client `h9cnc` runs the same cases
  through `objects.open` and `io.*`, with the map of `DosOpen`.
- **[OBS] Contrast with the oracle** (`h9c-B-plantilla/contraste.txt`,
  `h9cn-A-plantilla/contraste.txt`, `h9cn-B-plantilla/contraste.txt`).
  Every case of boot 1 and boot 2 is equal to `H9C-AF.TXT` and
  `H9C-V.TXT` of R1, field by field. The exceptions are only these:
  - `e.reemplazo_nombre_l`, `e.lectura_nombre_l` and `v.nombre_l`: the
    replacement is refused with 5 and the file keeps its 42 bytes
    (D-334, 6). `scripts/h9c.py` checks that refusal as a rule, not only as
    a note.
  - `f.subdir.*` and `v.subdir`: R3 runs without `MD E:\H9CDIR`, so case f
    is not contrasted. The other ten lines of case f are equal to the
    oracle anyway (123 and the dropped final dot).
  - `action` of a failed open is not compared, as in H9b.
- **[OBS] Read back after the reboot.** `v.h9ca`, `v.h9cb_*`, `v.h9cd`
  and `v.varios` have the size and the SHA-256 that boot 1 wrote, in all
  three runs.
- **[OBS] The three manifests of os2sel4.** Native A equals native B in
  both boots. Native B after the map equals OS/2 B in every field, case f
  included (`h9cn-B-plantilla/contraste-os2sel4.txt`). The three images
  after boot 2 are byte-identical, SHA-256 `53eab8fa…d50f4aa5`. In every
  run, the image after boot 2 equals the image after boot 1.
- **[OBS] Allocation, an expected difference.** os2sel4 put `H9CA.TXT` at
  clusters 17 to 22, `H9CB.TXT` at 23 and `H9CD.TXT` at 24 to 26. ArcaOS
  used 18 to 23, 24 and 25 to 27, because its `H9CDIR` took cluster 17.
  Both are first fit. `NOMBRE-L.TXT` and `EA DATA. SF` differ by D-334 (6).
  These values come from reading the image `h9c-b.img` and the R1 image of
  session 1. The manifests do not carry clusters.

## 5. `DosWrite` end to end (items 3 and 5, os2sel4 side)

What runs: `H9CR3.EXE` in B, through the monitor, the generated `DosWrite`
stub and the generated `io.write` demultiplexer of `files`, over the real
LFS and `fat16.c`. `pcbActual` holds `0xEEEEEEEE` before each call. The
disk is disk W: the template plus `LLENO.DAT`, which leaves 60 free
clusters (`scripts/h9c.py disco w`). Results (`h9c-B-w/com1-1.log`,
`h9c-B-w/resumen-1.txt`):

| Case | Bytes | APIRET | `pcbActual` | Position | Size after | Content |
| --- | --- | --- | --- | --- | --- | --- |
| `w.completa` | 40 000 | 0 | 40 000 | 40 000 | 40 000 | as written |
| `w.falla` (device failure, third chunk) | 40 000 | 29 | sentinel | 32 768 | 40 000 | the first 32 768 bytes, then zeros |
| `w.no_cabe` (D-255, 1) | 50 000 | 0 | 0 | 0 | 0 | empty |
| `w.tarde` (no space, third chunk) | 40 000 | 112 | sentinel | 32 768 | 32 768 | the first 32 768 bytes |
| `x.corrupta` (disk X, a chain of 3 clusters for 40 bytes) | 100 | 26 | sentinel | 0 | 40 | unchanged |

- **[OBS]** Each value is the one that D-255 (1 and 4), D-334 (13 and 14)
  and D-128 give. `scripts/h9c.py w` and `x` check them field by field.
  The host also reads each file from the image and compares its content.
  Disk X is byte-identical after the run.
- **[OBS]** In `w.falla`, the size is 40 000, not 32 768. `crecer` of the
  third chunk had rewritten the entry before the data write failed. The
  region it covers is zeros (D-334, 7). The host checker finds nothing, so
  this failure did not leave the chain of D-334 (17).
- **[OBS] Two injections, compiled only in h9c** (`OS2_FILES_FALLA_MARCA`,
  `servers/files/disco.c`). The device failure refuses the write of a
  sector that starts with a 16-byte mark, below `fat16.c`. The lack of
  space answers `NO_MEMORY` to the growth of `TARDE.TXT` beyond 32 768
  bytes, at the boundary of the PFS, without changing the volume. COM2
  shows each one once (`files: disco falla inyectada`, `files: disco sin
  espacio inyectado`).
- **[OBS] Why the lack of space is injected.** The first version of
  `w.tarde` used a second OS/2 thread that wrote 1 byte to another file
  between the chunks. In B, the three chunks of the first thread ran before
  the second thread: 0 and `pcbActual` 40 000
  (`intento-hilos/com1-1.log`). [INF] When `files` replies, seL4 returns
  the CPU to the caller, and a guest thread of the same priority runs only
  when the caller's time slice ends. The caller spends almost no time of
  its own between chunks. So a real concurrent writer cannot be placed
  between two chunks in a deterministic way. The injection stands for
  that writer. The path from the LFS up is the real one. The lack of
  clusters itself is covered by the host tests of R2.
- **[OBS] Slack, os2sel4 side** (the steps of `H9CHOL.EXE`, on disk W
  after the cases above). `HOLGURA.TXT` got 100 bytes. Three files of one
  cluster filled the volume, and the next one gave 112. Then a write of
  1000 bytes at 100, inside the last cluster, gave 0 with `pcbActual` 0.
  So did 2000 bytes at the end. The file kept its 100 bytes. This is
  D-255 (1), and the technical debt of D-334 (16).
- **[OBS]** At the end of disk W the volume has 0 free clusters, and the
  host checker finds nothing.

## 6. Host checker on every image (item 4)

- **[OBS]** `scripts/h9c_correr.sh` builds the checker of
  `test/comprobador/` with the `cc` of macOS. It runs it after every boot
  of every run: h9c over the template (two boots), W and X, and h9cn in A
  and B (two boots each). It found 0 findings on every image that
  os2sel4 wrote. On disk X it found only the prepared chain of
  `CORRUPTO.TXT`, as expected.
- **[OBS]** FAT1 equals FAT2 on every image (`scripts/h9c.py imagen`).

## 7. COM1 of the existing images (item 6)

- **[OBS]** `scripts/compare-baseline.py out/baseline-H9c-R3 out/ci/serial`
  (`compare-baseline-resumen.txt`) found 92 files and 7 differences.
  - `B-h9b.com1.log`: case 5 changed from `open=5` to `open=0
    action=0x00000001 close=0`. That is the line of the ArcaOS oracle
    (`H9B-B.TXT`), so the expected difference of H9b disappears.
    `scripts/h9b_contrastar.py` now requires the match; `--solo-lectura`
    keeps the old rule for the H9b runs that the host tests use.
  - `A-h9bn.com2.log` and `B-h9bn.com2.log`: the same case in the native
    manifest, `open=OK`.
  - `A-h9a`, `B-h9a`, `B-h6b` and `B-h6bk` (COM2): measurements, the
    random run identifier of h9a and the timing of h6bk. These are the same
    variations as in the R2 comparison.
  No other COM1 changed.
- **[OBS]** In h9b and h9bn, in A and B, the disk image still has the
  SHA-256 of the template after the run (`h9b-B/resumen.txt`,
  `h9bn-*/resumen.txt`). Opening and closing for writing changed nothing.
- The new images h9c and h9cn have no baseline. Their outputs start in
  `out/ci/serial/` of this run.

## 8. Closing run

- **[OBS]** `scripts/ci.sh` passed before the commit
  (`ci-antes-del-commit.txt`). `scripts/ci.sh --run` passed on `e227df4`
  (`ci-run-cierre.txt`). Every step was ok: 31 of 31 host test sets with
  ASan and UBSan, run-A in 146 s and run-B in 943 s.
- **[OBS]** The runs of this directory are those of the closing run
  (`commit.txt` of each: `e227df4`).
- **[OBS]** No other probe binary changed (D-293). After the new imports
  were added to `test/s0/lib/doscalls.lnk`, every `.EXE` and `.DLL` of
  `out/s0/` other than `H9CR3.EXE` and `H9CHOL.EXE` is byte-identical.

## 9. The ArcaOS session (pending)

`arcaos.md` gives the instructions. It has five boots of the VM of H9a to
H9c R1, each with one copy attached and powered off before the attach:
- **Boots 1 to 4:** `CHKDSK E:` without `/F` on an isolated copy of each
  image that os2sel4 wrote. These are h9c in B, h9cn in A, h9cn in B and
  disk W. Copies 1 to 3 hold the same bytes, but each one gets its own
  boot, as the instruction asks.
- **Boot 5:** `H9CHOL.EXE` on a fresh copy of the template, then
  `CHKDSK E:`. Results go to `C:`, never to `E:`.

The copies are in `out/discos-h9c/r3/`, with their SHA-256 in `arcaos.md`.
`H9CHOL.EXE` is in the shared folder (`H9C-R3`, SHA-256 `cfc19748…f60ad`).

- **[INF] Reading of «no extra session».** I read it as the same ArcaOS
  visit, with the probe as one more boot. Putting the probe in the same
  boot as a `CHKDSK` copy needs two disks attached at once. [UNK] Two
  copies of the template carry the same LVM data, and how ArcaOS would
  assign their letters is not known. If the architect meant a single
  boot, the probe must change.
- **[UNK]** Whether `CHKDSK` reports «Errors found» on any of the four
  images. This is criterion 1 of H9c.
- **[UNK]** Whether ArcaOS accepts a growth inside the slack of the last
  cluster on a full volume (D-334, 16). os2sel4 refuses it (section 5).

## 10. Evidence in this directory

| Path | Content |
| --- | --- |
| `arcaos.md` | The instructions of the ArcaOS session |
| `h9c-B-plantilla/`, `h9c-B-w/`, `h9c-B-x/` | The runs of h9c in the closing run: COM1 and COM2 of each boot, the checks, the contrast, the SHA-256 of the images |
| `h9cn-A-plantilla/`, `h9cn-B-plantilla/` | The runs of h9cn; `contraste-os2sel4.txt` in B |
| `h9b-B/`, `h9bn-A/`, `h9bn-B/` | The runs of h9b and h9bn |
| `intento-hilos/` | The first version of `w.tarde`, with two threads (not of the closing commit) |
| `antes-de-objects/` | h9cn in A before the fix of `objects` |
| `ci-antes-del-commit.txt`, `ci-run-cierre.txt`, `compare-baseline-resumen.txt` | `scripts/ci.sh`, `scripts/ci.sh --run` and the comparison with the baseline |

The disk images stay in `out/discos-h9c/` and are not versioned.

