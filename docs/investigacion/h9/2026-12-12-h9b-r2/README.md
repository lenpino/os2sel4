# H9b R2: error path of the PFS and the FAT16 PFS, with host tests

- Spec H9, section «H9b», round R2. Decisions: D-04 (precision), D-282,
  D-289, D-318, D-321, D-330, D-331 and D-332 with its precision of 12
  December 2026.
- Date: 12 December 2026. Code: `704ae2f`.
- Status: **R2 complete, for review.** Two questions remain for the promoter
  (section 8).
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]** is
  what I infer; **[UNK]** is what I do not know.

**Summary.** `pfs.h` has an error path, and the LFS passes the status of the
PFS unchanged; `CORRUPT`, `NAME_RANGE` and `NO_VOLUME` are in
`idl/core/status.toml` without map entries. `lib/files/fat16.c` mounts and
reads the template read-only, and `test/files/test_fat16.c` (498 checks)
covers the six cases of R1, the mount rules and the mutations of the
directory and the FAT. SQ mutation of `lib/files` gives 85.4 %, and every
surviving mutant of `fat16.c` is equivalent or unreachable (section 6).
`scripts/ci.sh --run` is green, and no baseline changed beyond the accepted
variations (section 7).

## 1. What was asked

| Item | Where |
| --- | --- |
| 0. Note on the capture of ArcaOS session 1 | `docs/investigacion/h9/2026-12-11-h9b-r1/README.md`, 4.1, last bullet |
| 1. `CORRUPT`, `NAME_RANGE`, `NO_VOLUME` | `idl/core/status.toml` (19, 20 and 21); section 2 |
| 2. Error path of `pfs.h` and the LFS | `lib/files/pfs.h`, `files.c`, `files.h`, `ram.c`, `bootfs.c`; section 3 |
| 3. FAT16 PFS | `lib/files/fat16.h`, `fat16.c`; section 4 |
| 4. Host tests and SQ mutation | `test/files/test_fat16.c`, `Makefile`; `scripts/mutar.py`; sections 5 and 6 |
| 5. Baseline, `ci.sh --run`, report | `out/baseline-H9b-R2/`; section 7; this report |
| Not in R2 | No mount in `files`, no change to `lib/os2name`, `api/doscalls.toml` or the images. `fat16.c` is not linked into any binary yet |

## 2. New statuses

`idl/core/status.toml` gets three statuses, with a comment that keeps them
apart from the existing ones:

- `CORRUPT` (19): volume metadata that contradict themselves. The device
  answered without an error, so it is not `IO_ERROR`; the name was looked up,
  so it is not `NOT_FOUND`; the fault is on the medium, so it is not
  `INTERNAL`.
- `NAME_RANGE` (20): a name the volume cannot hold because of its length or
  its parts (8.3 on FAT). Other invalid names stay `INVALID_ARGUMENT`.
- `NO_VOLUME` (21): a volume name that is not mounted. `NOT_FOUND` stays a
  file missing from a mounted volume.

No map entry was added (`api/errors.toml` and `api/doscalls.toml` are
unchanged). `tools/stubgen/tests/test_contenido.py` lists the three new
statuses with their values.

**[OBS]** The generated translation of a facade call
(`tools/stubgen/gen_c.py`, `traducir`) has a case only for the statuses in
the `errors` list of the IDL operation; any other status goes to
`gen_internal_error`. Today `objref.open` (`idl/core/objref.toml`) and
`files.hold` (`idl/core/files.toml`) do not list `NAME_RANGE`, `NO_VOLUME`,
`CORRUPT` or `IO_ERROR`; `files.exists` does not list those four nor `BUSY`;
and `io.read` (`idl/core/io.toml`) does not list `CORRUPT`. **[INF]** In R2 no image
reaches these statuses (section 3.2), so nothing changes. R3 has to add them
to those `errors` lists together with the map entries (question 1).

## 3. Error path of `pfs.h` and the LFS

### 3.1 The change

- `buscar` returns `OS_OK` with the id, `OS_NOT_FOUND`, or the status of the
  failure. `leer` returns `OS_OK` or the status of the failure. `ram` and
  `bootfs` answer only `OS_OK` and, in `buscar`, `OS_NOT_FOUND`. Their
  behaviour does not change.
- The LFS (`lib/files/files.c`) returns any status of `buscar` other than
  `OS_OK` and `OS_NOT_FOUND` unchanged from `files_abrir`, `files_retener`
  and `files_existe`. `files_leer` returns the status of `leer` unchanged,
  with 0 bytes and the position where it was.
- Resolution of a path (`resolver`): a volume that is not mounted gives
  `NO_VOLUME` (it was `NOT_FOUND`). A name longer than the `nombre_max` of
  the volume gives `NAME_RANGE` (it was `INVALID_ARGUMENT`). An empty name or
  one with «/» or a zero byte stays `INVALID_ARGUMENT`, and is checked before
  the length. A path longer than `FILES_RUTA_MAX` (264 bytes) stays
  `INVALID_ARGUMENT`, because the LFS checks it before resolving. A volume
  name longer than 15 bytes in a path also stays `INVALID_ARGUMENT`.

### 3.2 Tests and baselines that depended on the old statuses

I searched every host test set and every client of the LFS.

- **[OBS]** Only `test/files` calls the LFS. Five checks changed:
  - `test_volumenes.c`, `rutas`: `/nada/X` and `/RAM/X` now expect
    `NO_VOLUME` (they expected `NOT_FOUND`).
  - `test_volumenes.c`, `retenciones`: `files_retener` of `/nada/HELLO.EXE`
    now expects `NO_VOLUME`.
  - `test_volumenes.c`, `existencia`: `/fat/hello.exe` now expects
    `NO_VOLUME`.
  - `test_files.c`, line 608: a name of 256 bytes in `ram` now expects
    `NAME_RANGE` (it expected `INVALID_ARGUMENT`).
- **[OBS]** New checks in `test_volumenes.c`, `bordes`: a name of 256 bytes
  gives `NAME_RANGE` in open, hold and exists; 255 bytes is accepted; a zero
  byte inside a long name gives `INVALID_ARGUMENT` first.
- **[OBS]** The other clients of these statuses:
  - `servers/files/servidor.c` returns the status of the LFS as it is.
  - `lib/os2exec/busqueda.c` treats any status other than `OS_OK` of
    `files.exists` as «not found», so `NO_VOLUME` behaves like `NOT_FOUND`
    there.
  - `lib/os2name` maps only `C:` to `/ram/` and `D:` to `/bootfs/`, and
    refuses a component of more than 255 bytes itself (`OS2NAME_LARGO`)
    before calling `files`.
  - No native client in `test/` or `servers/` uses a volume other than
    `/ram/` or `/bootfs/` (search of the paths in their sources).
- **[INF]** No image can reach `NO_VOLUME` or `NAME_RANGE` today, so no
  baseline should change. The comparison with `out/baseline-H9b-R2/` in
  section 7 checks this.

## 4. FAT16 PFS (`lib/files/fat16.c`)

Standalone C, read-only and without a cache, over the block contract. It
receives only the view of the partition. Every rule cites its row in
`docs/fuentes.md`. The rows of the specification were added in R1, and one
new row, «H9b R2: rules of `lib/files/fat16.c`», records which rules are
derived or chosen.

### 4.1 Mount

`files_fat16_montar` reads sector 0 of the view and gives one reason per rule
(`enum fat16_montaje`):

| Rule | Reason | Source |
| --- | --- | --- |
| Device error reading the boot sector | `FAT16_ERROR_DISPOSITIVO`, record kept | D-332, 3 |
| Bytes 510 and 511 are 0x55 and 0xAA | `FAT16_FIRMA` | p. 13 |
| `BS_jmpBoot` is `EB ?? 90` or `E9 ?? ??` | `FAT16_SALTO` | p. 9 |
| `BPB_BytsPerSec` is 512 | `FAT16_BYTES_SECTOR` | p. 9; D-321 |
| `BPB_SecPerClus` is a power of 2 | `FAT16_SEC_POR_CLUSTER` | p. 9 |
| `BPB_RsvdSecCnt` is not 0 | `FAT16_RESERVADOS` | p. 9 |
| `BPB_NumFATs` is not 0 | `FAT16_NUM_FATS` | p. 10 |
| `BPB_RootEntCnt` is not 0, and times 32 is a multiple of 512 | `FAT16_RAIZ` | p. 10 |
| `BPB_RootEntCnt` is at most 512 | `FAT16_RAIZ_GRANDE` | limit of the PFS |
| One of the total counts is not 0 | `FAT16_TOTAL` | p. 10 |
| The total is not larger than the partition | `FAT16_TOTAL_FUERA` | p. 13 |
| `FATSz` is not 0 | `FAT16_TAM_FAT` | p. 14 |
| The regions leave data sectors | `FAT16_REGIONES` | p. 14 |
| `CountofClusters` is at least 4085 | `FAT16_ES_FAT12` | p. 15; D-321 |
| `CountofClusters` is below 65 525 | `FAT16_ES_FAT32` | p. 15; D-321 |
| `BPB_FATSz16` is not 0 on FAT16 | `FAT16_FATSZ16` | p. 10 and 14 |
| The FAT has an entry for every cluster | `FAT16_FAT_CORTA` | derived from p. 15 |

**[OBS]** On the template, the mount gives 64 110 clusters, the root at
volume sector 503 and the data at 535 (`test_fat16.c`, `montaje`). These are
the values of R1.

### 4.2 Lookup

- Only the root directory is read, one sector at a time (D-318). Entries
  with 0 in byte 0 end the root. Free entries (0xE5), long-name entries
  (checked first, p. 33), volume labels, directories and invalid entries are
  skipped.
- **Names.** The name is converted to the 11 bytes of `DIR_Name` (p. 24).
  A main part over 8 bytes or an extension over 3 gives `NAME_RANGE`
  (observed: 206 in R1, case 3). An illegal byte (p. 24), more than one dot,
  an empty main part or extension, or a first byte 0x20 gives
  `INVALID_ARGUMENT`. The comparison ignores ASCII case (observed: R1,
  case 2). A first byte 0xE5 is compared as 0x05 (p. 23). The volume
  declares `nombre_max` 12, so the LFS answers `NAME_RANGE` for longer names
  before asking the PFS.
- **`EA DATA. SF`.** It is answered `BUSY` as soon as its entry is found,
  without reading its clusters (D-330; precision of D-332). Word 0x14 is
  never read: the first cluster is `DIR_FstClusLO` alone.
- **Entry checks.** A file with data whose first cluster is not between 2
  and `CountofClusters` + 1, or whose size exceeds the clusters of the
  volume, gives `CORRUPT`. A file of size 0 needs no cluster (p. 17).
- **What it keeps.** For each entry it finds, the first cluster and the
  size, so that `tam` needs no read. No sector of the volume is kept between
  requests (D-332, 6).

### 4.3 Read

- Each read follows the whole chain in FAT1, from the first cluster to the
  end mark, and copies the bytes asked for from the clusters it passes.
- Every cluster number must be between 2 and `CountofClusters` + 1. Free (0),
  reserved (1), bad (0xFFF7) and out-of-volume numbers give `CORRUPT`
  (p. 15 to 18).
- A chain longer than `CountofClusters` is a loop and gives `CORRUPT`. A
  chain that ends before the size of the file gives `CORRUPT`. Following the
  whole chain makes the result independent of the position.
- Any result of the view other than `BLQ_OK` gives `IO_ERROR`. The record of
  the device is kept in `diag` for COM2, and `fallas` counts the failures.
- Within one read, the FAT sector last read is reused for the next entry
  if it is the same sector. Nothing carries over to the next request.

## 5. Host tests (`test/files/test_fat16.c`)

The disk is the template in RAM, opened with `blq_particion_abrir` as
`files` will open it in R3. It counts the reads, refuses every write, and
can inject `BLQ_ERROR_DISPOSITIVO` or `BLQ_LIMITE` on the reads of one LBA.
**[OBS]** All 498 checks pass under ASan and UBSan, and the autonomy test
finds no external symbol in `fat16.c` other than `files_nombres_iguales`.

- **The six cases of R1**, through the LFS with the volume mounted as `/disk`:

  | Case | Path | Status | ArcaOS (R1) |
  | --- | --- | --- | --- |
  | 1 | `H9A.TXT`, `VARIOS.TXT`, `NOMBRE-L.TXT` | `OK`, contents equal to `test/fixtures/h9/conocidos` | 0 |
  | 2 | `h9a.txt` | `OK` | 0 |
  | 3 | `NOMBRE-LARGO-H9A.TXT` | `NAME_RANGE` | 206 |
  | 3 | `FALTA.TXT` | `NOT_FOUND` | 110 |
  | 4 | `EA DATA. SF` | `BUSY` | 32 |
  | 5 | `H9A.TXT`, write access | `ACCESS_DENIED` | 0 (expected difference) |
  | 6 | `/otro/H9A.TXT` | `NO_VOLUME` | 15 |

  Case 1 reads each file in the six sizes of `H9BOS2.EXE`. **[OBS]** The
  number of reads equals the ArcaOS manifest: 45, 12, 12, 12, 7 and 2 for
  `VARIOS.TXT`, and 2 for the other two files. The end of a file is a read
  of 0 bytes with `OK`. A read across two cluster boundaries and a read
  past the end are also checked.
- **Names:** the 8.3 edges, each illegal byte, more than one dot, an empty
  part, a first space, and 0x05 for 0xE5.
- **Entries:** free, end mark, label, directory, long-name and invalid
  entries are skipped; any value of word 0x14 is ignored; a full root of
  512 entries finds the last one and reads exactly 32 sectors for a missing
  name; each lookup and each read goes back to the device.
- **Mount:** one mutation per rule, with the edges of the type rule (4084
  and 4085 clusters; 65 524 and 65 525), of the size of the FAT (64 254 and
  64 255 clusters with 251 FAT sectors), of the root (496, 512 and 528
  entries) and of the total (the partition and one more), and a device
  failure with its record.
- **Directory entries (CORRUPT):** first cluster 0, 1, 64 112, 0xFFF7 and
  0xFFFF; the last cluster (64 111) is accepted; size 0 with cluster 0; a
  size of every cluster of the volume and one byte more.
- **Chain (CORRUPT):** a loop, from the start and from position 20 000, with
  the position unchanged after the failure; a cluster that points to itself;
  the end mark early (0xFFF8, 0xFFFC, 0xFFFF) and one cluster short; free,
  reserved, bad and out-of-volume links; the last cluster as a valid link; on
  a volume of 4085 clusters, a chain of all 4085 is read, and the same chain
  returning to its first cluster is `CORRUPT`.
- **Device:** `BLQ_ERROR_DISPOSITIVO` and `BLQ_LIMITE` on the root, a data
  sector and the FAT sector give `IO_ERROR`, with the record of the disk
  unchanged in `diag`, 0 bytes and the position unchanged. A loop behind a
  failing sector gives `IO_ERROR` while the device fails and `CORRUPT` once
  it does not.
- **Read-only:** after every test the disk had no write, and the cases
  without mutations leave it equal to the template.

## 6. SQ mutation

`fat16.c` joins the `lib/files` module of `scripts/mutar.py`, whose tests
are `test/files`.

- **[OBS] First run** (`mutacion-files-1.txt`): 293 mutants on covered
  lines, 238 killed, 43 survivors and 12 invalid; score 84.7 %. Nine
  survivors were in `fat16.c`.
- Two of them showed a missing test: `fat16.c:211` (`s <` to `s <=`) and
  `fat16.c:214` (`k <` to `k <=`) need a root without an end mark. I added
  the full-root test.
- **[OBS] Second run** (`mutacion-files.txt`): 240 killed, 41 survivors and
  12 invalid; score 85.4 %. The 34 survivors in `files.c`, `ram.c` and
  `bootfs.c` are the same in both runs. They are on lines that R2 did not
  change, except `files.c:513` (`quedan < cap` to `<=`), which was
  `*n = quedan < cap ? …` before and gives the same value when both are
  equal.
- **The 7 survivors of `fat16.c`, all equivalent or unreachable:**
  - `:214`, `e < raiz_entradas` to `<=`: the mount admits only multiples of
    16 entries, so `k < 16` always stops first.
  - `:250` and `:287`, `id < FAT16_RAIZ_MAX`: the LFS only passes ids that
    `buscar` gave, which are below 512.
  - `:296`, `:297` and `:304`, `>` to `>=` or `<` to `<=` in a minimum or a
    maximum: when both sides are equal, both choices give the same value.
  - `:315`, `k >= clusters` to `>`: a chain of `CountofClusters` + 1
    clusters must repeat one, and the mutant reports it as `CORRUPT` one
    step later.
- **[OBS] Without coverage:** 13 mutants of `fat16.c` are on lines that
  gcov does not record («sin registro de gcov»: returns that the compiler
  merged into other lines). Among them are the returns of `BUSY`,
  `NAME_RANGE` and the loop's `CORRUPT`, which the tests exercise. They are
  not counted in the score, as SQ establishes.

## 7. Closing

- **[OBS] Baseline:** `out/baseline-H9b-R2/`, the 87 outputs of
  `out/ci/serial/` of the closing run of R1 (on `b0a40f6`, `ci: OK`), copied
  before anything of this round ran.
- **[OBS] `scripts/ci.sh --run` on `704ae2f`** started at 18:17:11Z and
  ended in `ci: OK` at 18:50:45Z (`ci-run-cierre.txt`). `test-host` passed
  with 30 of 30 host test sets under ASan and UBSan (`test-files.txt` has the
  part of `test/files`). The builds of A and B, the analysis (`fanalyzer`
  and `cppcheck`, 0 new findings) and the architecture check (0 new) passed,
  and so did the runs in A (QEMU) and B (Fusion). Before the run, no
  VirtualBox process was running (`ps`), so the ArcaOS VM was off.
- **[OBS] Comparison with the baseline** (`compare-baseline-resumen.txt`):
  of 86 files, 80 are equal under the rules of `scripts/compare-baseline.py`.
  The other 6 are the same 6 as in R1, and I checked each one:
  - `A-h6s.com1` and `B-h6s.com1`: the new output is an exact prefix of the
    baseline. The baseline has 4 more redraws in A and 3 more in B, each of
    29 824 bytes and starting with `ESC[1;1H`, and each appears as is in the
    new output. Only the number of redraws changed, which depends on the
    timing of the run (in R1 it went the other way).
  - `B-h6b.com2`: the `time: tsc hz` calibration and the ns of the two
    `monitor: ldt cerrojo` lines.
  - `B-h6bk.com2`: the `time: tsc hz` calibration and 104 `S0 VIOKBD.*`
    lines that differ only in bytes 6 and 7 of the `bytes` field (the
    timestamp); I checked the 14 289 lines one by one.
  - `A-h9a.com2` and `B-h9a.com2`: the cycles of the two
    `H9A medida op=leer` lines and the run identifier of the pattern (`id=`),
    which changes in every run by design.
- **[OBS]** The size of module #0 (the root task with the server archive)
  grew by 0x68 to 0x70 bytes in the images I looked at (`h9a` in A and B,
  `h6b` and `h6bk` in B). **[INF]** The growth comes from `files`, which
  links the new `files.c`.
  `compare-baseline.py` masks that line. No COM1 changed other than the
  redraws of `h6s`, and no line about `files` changed in any COM2.
- **[INF]** So the change of statuses in the LFS reaches no image, as
  section 3.2 expected.

## 8. Questions for the promoter

1. **IDL error lists in R3.** Should R3 add the statuses that the LFS can
   now return to the `errors` lists, together with the map entries? The
   lists are: `NAME_RANGE`, `NO_VOLUME`, `CORRUPT` and `IO_ERROR` in
   `objref.open` (`idl/core/objref.toml`) and in `files.hold`
   (`idl/core/files.toml`); the same four plus `BUSY` in `files.exists`;
   `CORRUPT` in `io.read` (`idl/core/io.toml`). Without that, the generated
   translation sends them to `gen_internal_error` (section 2). I recommend
   doing it in R3, because these lists and the map change together.
2. **Choices without an observation in ArcaOS** (row «H9b R2: rules of
   `lib/files/fat16.c`»). They need no decision before R3, but each could
   be checked with one more case of `H9BOS2.EXE` in ArcaOS:
   - a name with two dots or an empty extension (`INVALID_ARGUMENT` here);
   - a name that only a subdirectory has (`NOT_FOUND` here, because
     directories are skipped);
   - an illegal byte in a name over 8.3 (`INVALID_ARGUMENT` before
     `NAME_RANGE` here).

   A chain longer than the size of the file is tolerated, and the volume
   flags of `FAT[1]` are not checked.

## 9. Evidence

| File | Content |
| --- | --- |
| `mutacion-files-1.txt` | First run of `scripts/mutar.sh --solo lib/files` |
| `mutacion-files.txt` | Second run, after the full-root test |
| `test-files.txt` | Output of `test/files` in the closing run |
| `ci-run-cierre.txt` | `scripts/ci.sh --run` on `704ae2f` |
| `compare-baseline-resumen.txt` | One line per file of the comparison with `out/baseline-H9b-R2/` |
