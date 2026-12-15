# H9c R3: writing in os2sel4, the oracle contrast and DosWrite end to end

Summary: os2sel4 now writes on the FAT16 volume in A and B. After a
reboot, the OS/2 program and the native client read back what they wrote,
and their manifests match the ArcaOS oracle except the recorded
differences. `DosWrite` returns 0, 29, 112 and 26 end to end, and with the
last three `pcbActual` keeps its sentinel. `ci.sh --run` is green on
`e227df4`. In ArcaOS, `CHKDSK` finds no error on any of the four images
that os2sel4 wrote. The slack probe was not concluded, because ArcaOS
refused to fill the volume in one `cbFile`; section 10 asks whether that
question stays open.

- Spec H9, section «H9c», round R3; the instruction of 14 December 2026
  (items 0 to 6). Decisions: D-128, D-224 (3), D-255, D-293, D-318
  (precision of 11 December), D-323, D-333 and D-334 with its precisions
  12 to 17.
- Code: `e227df4`. Closing run: `scripts/ci.sh --run` green on `e227df4`.
- Status: **complete, for review.** The ArcaOS session ran on 14 December
  2026: `CHKDSK` finds no error on any image written by os2sel4. The slack
  probe did not reach a full volume (section 9); section 10 asks a
  decision.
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

## 9. The ArcaOS session (14 December 2026)

The promoter ran the five boots of `arcaos.md`, each with one copy attached
and the VM powered off before the attach. The outputs are in `arcaos/`,
copied from the shared folder. Screenshots of sessions 2 to 5 show every
command and no error message. There is none of session 1, but its outputs
reached the shared folder.

- **[OBS-P]** The first transition failed for a mistake of mine: the
  instructions had the placeholders `C` and `NEXT` inside the commands.
  `storageattach --medium none` answered that no disk was attached, and
  the other commands did not find their files. Nothing changed: the VM was
  powered off with no disk in `IDE-0-1`, and copy 1 kept its SHA-256.
  `arcaos.md` now gives every transition in full.
- **[OBS-P]** After the session, the SHA-256 of copies 1 to 4 are the ones
  of before (`53eab8fa…d50f4aa5` three times, `1c89551e…b5f376a2`). So
  `CHKDSK` without `/F` changed none of them. Copy 5 changed, as expected,
  to `bcc9bd18…25b49bc1`.
- **[OBS]** The five `LVM /QUERY:ALL` outputs are byte-identical.

### CHKDSK on the images written by os2sel4 (criterion 1 of H9c)

| Session | Copy | «Errors found» | User files | Bytes in user files | Available units |
| --- | --- | --- | --- | --- | --- |
| 1 | h9c in B (OS/2) | no | 8 | 26 624 | 64 095 of 64 110 |
| 2 | h9cn in A (native) | no | 8 | 26 624 | 64 095 |
| 3 | h9cn in B (native) | no | 8 | 26 624 | 64 095 |
| 4 | disk W, h9c in B | no | 12 | 131 293 184 | 0 |

- **[OBS]** None of the four outputs has «Errors found» or any message
  other than the summary (`arcaos/CHKDSK-1.TXT` to `CHKDSK-4.TXT`).
  Criterion 1 of H9c holds for every image that os2sel4 wrote, together
  with the host checker (section 6).
- **[OBS]** The counts agree with the images. The 8 files of copies 1 to 3
  are the three files of the template, `H9CA.TXT`, `H9CB.TXT` and
  `H9CD.TXT`, and two empty files, `VACIA` and `H9CDIR` (case f; in os2sel4
  `H9CDIR` is a file, because R3 runs without `MD`). The 64 095 free units
  are the ones of the host checker. The 12 files of disk W are the three of
  the template, `LLENO.DAT`, `W1.TXT` to `W3.TXT`, `TARDE.TXT`,
  `HOLGURA.TXT` and `L00.DAT` to `L02.DAT`, and the volume is full.

### The slack probe (session 5): not concluded

`arcaos/H9C-HOL.TXT`:

```
H9CHOL 1.crear asked=100 write=0 pcb=0x00000064 seek=0 pos=100 fileinfo=0 cbfile=100 cbfilealloc=2048 fsinfo=0 unidades=64110 libres=64094 bytes_unidad=2048
H9CHOL 2.antes fsinfo=0 unidades=64110 libres=64094 bytes_unidad=2048
H9CHOL 2.lleno cbfile=131264512 open=112 fsinfo=0 unidades=64110 libres=64093 bytes_unidad=2048 lleno=0
```

- **[OBS]** Step 1 agrees with os2sel4. `HOLGURA.TXT` got 100 bytes with
  `pcbActual` 100 and one unit of 2048 bytes. Its content in the image has
  the SHA-256 that os2sel4 wrote in `w.holgura_crear`
  (`9d074d2a…67dc5e0`).
- **[OBS]** Step 2 failed. With 64 094 free units, `DosOpen` of
  `E:\LLENO.DAT` with `cbFile` = 64 094 × 2048 bytes gave 112
  (`ERROR_DISK_FULL`). After that, `DosQueryFSInfo` gave 64 093 free
  units, so the volume was not full. As designed, the probe recorded
  `lleno=0` and did not run steps 3 and 4.
- **[OBS]** The image after the session is consistent. The host checker
  finds nothing and counts 64 094 free clusters
  (`arcaos/comprobador-holgura.txt`). `LLENO.DAT` is not in the root: its
  entry is free (0xE5). Only 4 sectors differ from the template: one of
  each FAT, the root and the data of `HOLGURA.TXT`
  (`arcaos/analisis-holgura.txt`).
- **[OBS]** `CHKDSK E:` in the same boot, after the probe, gave no error.
  It reported 64 093 available units, one less than the FAT on disk.
- **[INF]** ArcaOS does not grant a `cbFile` that takes every free unit,
  and after that refusal it counts one unit less than the disk shows,
  until the volume is mounted again. Both are inferences from one run.
- **[UNK]** Whether ArcaOS accepts a growth inside the slack of the last
  cluster on a full volume (D-334, 16). The probe never reached a full
  volume. A second attempt needs another way to fill the volume (for
  example, files of decreasing `cbFile` until `DosOpen` fails), a new
  binary and another boot of ArcaOS. That is the decision of section 10.

## 10. Decision: the slack question

- **(a) Close H9c and H9 with the slack question open.** The technical
  debt of D-334 (16) stays recorded, with this observation. Recommended:
  os2sel4 is conservative there (it never promises space that does not
  exist), and the answer does not change any criterion of H9c.
- **(b) Run a second slack probe before closing.** This needs a new probe
  binary that fills the volume with files of decreasing `cbFile`, and one
  more ArcaOS boot. The instruction of R3 excluded an extra session.

## 11. Evidence in this directory

| Path | Content |
| --- | --- |
| `arcaos.md` | The instructions of the ArcaOS session |
| `h9c-B-plantilla/`, `h9c-B-w/`, `h9c-B-x/` | The runs of h9c in the closing run: COM1 and COM2 of each boot, the checks, the contrast, the SHA-256 of the images |
| `h9cn-A-plantilla/`, `h9cn-B-plantilla/` | The runs of h9cn; `contraste-os2sel4.txt` in B |
| `h9b-B/`, `h9bn-A/`, `h9bn-B/` | The runs of h9b and h9bn |
| `intento-hilos/` | The first version of `w.tarde`, with two threads (not of the closing commit) |
| `antes-de-objects/` | h9cn in A before the fix of `objects` |
| `arcaos/` | The ArcaOS session: `CHKDSK-1.TXT` to `CHKDSK-5.TXT`, `LVM-1.TXT` to `LVM-5.TXT`, `H9C-HOL.TXT`, and the host analysis and checker of copy 5 |
| `ci-antes-del-commit.txt`, `ci-run-cierre.txt`, `compare-baseline-resumen.txt` | `scripts/ci.sh`, `scripts/ci.sh --run` and the comparison with the baseline |

The disk images stay in `out/discos-h9c/` and are not versioned.

