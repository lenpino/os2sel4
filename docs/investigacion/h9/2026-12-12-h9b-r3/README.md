# H9b R3: the disk mounted in files, E:, the images h9b and h9bn, and the contrast of the manifests

- Spec H9, section «H9b», round R3, which closes H9b (D-293). Decisions:
  D-101, D-282, D-318 (precision of 11 December 2026), D-324, D-330, D-331
  and D-332 with its precision of 12 December 2026; Spec H9, «What the
  review of H9b R2 fixes» (`286d2d7`).
- Date: 12 December 2026 (local time; the closing runs ended on 13 December
  at 01:19Z and 02:37Z). Code: `94853fc`, `1120dbe`, `fb23b5b` and, after the
  review of R3, `794de67`.
- Status: **closed.** The review of R3 (architect, approved by the promoter)
  decided both questions of section 9, and H9b closes with this round.
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]** is
  what I infer; **[UNK]** is what I do not know.

**Summary.** `files` mounts the FAT16 volume of the disk as `disk` in the
images h9b and h9bn, and `E:` reaches it in every image. The OS/2 manifest
of B equals the ArcaOS oracle except the expected difference of case 5;
the native manifests of A and B are equal to each other and, after the
map, to the OS/2 one. The disk image did not change in any run, and
`scripts/ci.sh --run` is green on `fb23b5b` and, after the review, on
`794de67` (sections 5 to 7 and 9).

## 1. What was asked

| Item | Where |
| --- | --- |
| Review of R2, 1: `errors` lists and map entries | `idl/core/objref.toml`, `objects.toml`, `files.toml`, `io.toml`; `api/doscalls.toml`; section 2 |
| Review of R2, 2: each status reaches its APIRET, none ends in `gen_internal_error` | `test/host/test_doscalls.c` (`dos_open`, `dos_read`), `test/objects/test_objects.c`; section 2 |
| Review of R2, 3: `files.exists` for `EA DATA. SF` provisional | `idl/core/files.toml` (comment), `docs/fuentes.md`; nothing extended to other OS/2 operations |
| Review of R2, 4 and 5: no extra ArcaOS session; the read tolerance kept | `lib/files/fat16.c` unchanged; the row «H9b R2: rules of `lib/files/fat16.c`» unchanged |
| Mount of `disk` in `files` | `servers/files/disco.c`, `disco.h`, `servidor.c`; section 3 |
| `E:` → `/disk/` in every image | `lib/os2name/os2name.c`, `os2name.h`; `test/os2name/test_os2name.c` |
| Images h9b (B) and h9bn (A and B) | `test/h9b/`, `test/h9bn/`; section 4 |
| Contrast of the manifests on the host | `scripts/h9b_contrastar.py`; section 5 |
| Disk image unchanged after every run | `scripts/h9b_correr.sh`; section 5 |
| Measurements of D-324 | section 6 |
| Baseline, `ci.sh --run`, COM1 and COM2 of the existing images | `out/baseline-H9b-R3/`; section 7 |

## 2. `errors` lists, map and translator tests

- **IDL.** `NAME_RANGE`, `NO_VOLUME`, `CORRUPT` and `IO_ERROR` are in the
  `errors` lists of `objref.open` and `files.hold`; the same four plus
  `BUSY` in `files.exists`; `CORRUPT` in `io.read`. The comment of
  `files.toml` says that `BUSY` of `files.exists` for `EA DATA. SF` is
  provisional and that the semantics of `DosOpen` is not extended to the
  operations of the personality that use `exists`.
- **`objects.open` too.** `DosOpen` calls `objects.open`, and `objects`
  forwards the rejection of `objref.open`. For a status of the owner to
  reach the facade, `objects.open` must list it, and `servers/objects/
  objects.c` must treat it as a rejection, not as an invalid reply. I added
  the four statuses to both. **[INF]** This follows from item 1 of the
  review; it was not named there, so I say it here.
- **Map** (`api/doscalls.toml`, with its row «H9b R3: map of the error path»
  in `docs/fuentes.md`): `DosOpen` `NAME_RANGE` → 206, `NO_VOLUME` → 15,
  `CORRUPT` → 26 provisional and, since the review of R3, `IO_ERROR` → 26
  provisional (section 9); `BUSY` → 32 was already there. `DosRead`
  `CORRUPT` → 26 provisional. Both the map comment and `fuentes.md` say that
  no equivalent observation of ArcaOS exists for `CORRUPT` nor for
  `IO_ERROR` of `DosOpen`.
- **[OBS] Tests** (`scripts/test-host.sh`, 30 of 30 sets with ASan and
  UBSan, in the closing run):
  - `test_doscalls.c`, `dos_open`: each status of the list of `objects.open`
    reaches its APIRET (12, 5, 110, 110, 32, 112, 4, 3, 206, 15, 26 and,
    for `IO_ERROR`, 26 since `794de67`; it was 29 on `fb23b5b`),
    and `gen_internal_error` is never called. `E:\H9A.TXT` goes to `files`
    as `/disk/H9A.TXT`, and `NO_VOLUME` gives 15.
  - `test_doscalls.c`, `dos_read` (new): `INVALID_HANDLE` 6,
    `ACCESS_DENIED` 5, `NOT_SUPPORTED` 1, `IO_ERROR` 26 and `CORRUPT` 26,
    none through `gen_internal_error`; a status outside the list
    (`PEER_CLOSED`) still goes there.
  - `test_objects.c`: `objects.open` returns each of the four statuses as a
    rejection of the owner, without publishing a handle. Two older tests
    used `IO_ERROR` as an example of an invalid reply; they now use
    `PEER_CLOSED`.
  - `tools/stubgen/tests`: `test_contenido.py` checks the new map of
    `DosRead`. The synthetic export of `test_s12.py` on `objects.open` maps
    the three new statuses that have no default translation.
  - `files.hold` and `files.exists` are called by the personality, not by a
    facade API, so they have no APIRET. **[OBS]** In the runs of h9b and
    h9bn, `files` (with `GEN_CHECK_STATUS`) wrote no «estado no declarado»
    line (section 5).

## 3. The mount of `disk`

- `servers/files/disco.c` is compiled into `files` only in h9b and h9bn
  (`OS2_FILES_DISCO`), whose `servers.toml` declares the ports of the
  primary ATA channel. Production and the other images do not change.
- At start, after `ram` and `bootfs`: IDENTIFY, then `blq_particion_abrir`
  over the raw device (its only use), then `files_fat16_montar` over the
  view, then `files_montar(«disk»)`. A refusal leaves `files` without `disk`
  and writes `files: disco sin montar motivo=<step> valor=<n>`, with the
  record of the device when there is one.
- **[OBS]** In the three closing runs, COM2 says `files: disco identify
  sectores=257040` and `files: disco montado volumen=disk inicio=63
  sectores=256977 clusters=64110 raiz=503 datos=535`, the values of H9a R1
  and H9b R1.
- After every request that may reach `disk`, a new failure of the device is
  written with its record (`files: disco falla`). **[OBS]** No run had one.
  **[UNK]** The path of `IO_ERROR` and `CORRUPT` on the real device is
  tested only on the host (R2), not in A or B.
- **[OBS]** Without a mounted `disk`, `E:` gives `NO_VOLUME`, which the map
  translates to 15 (`test_doscalls.c`). No existing image opens a path on
  `E:` (search of `E:` in `test/`, `guest/`, `lib/` and `servers/`).

## 4. The images

| Image | Configurations | Client | Output |
| --- | --- | --- | --- |
| `h9b` | B | `H9BOS2.EXE` (R1), started once by the OS/2 personality, every case | Manifest on COM1 |
| `h9bn` | A and B | `h9bnc`, started by the test personality `h9bnper` with its space and window | Manifest and measurements on COM2 |

- Both use the servers of production with the ATA ports in `files`
  (`test/h9b/servers.toml`, `test/h9bn/servers.toml`); `idl/servers.toml`
  does not change.
- `h9bnc` runs the cases of `H9BOS2.EXE` with the same paths, read sizes and
  identifiers. It gives `files` the canonical path of `lib/os2name` and the
  open mode of `os2name_modo`, as the facade does. The path of case 6 (`F:`)
  is refused by `lib/os2name` before any call, and its line says
  `open=os2name:UNIDAD`.
- **Build findings, fixed:**
  - `roottask/CMakeLists.txt` lists the images that carry a CPIO; h9b and
    h9bn were missing, and the first boot of h9bn in A stopped after `S1
    OK`. Added.
  - **[OBS]** Without `OS2_ESTADISTICAS`, the link of `os2` in h9b failed:
    `objclient_forget` was undefined. In the other OS/2 images, `os2.c`
    calls `objects.stats` under `OS2_ESTADISTICAS`, so the generated client
    of `objects` is pulled in before `kal42_objclient`. Without it, the
    client is pulled only by `lib/os2exec`, after `kal42_objclient`. h9b now
    uses `OS2_ESTADISTICAS`, as 19 other OS/2 test images do. **[INF]**
    Every image that builds `os2` today defines it, so nothing else is
    affected; an image without it would fail the same way (question 2).

## 5. Contrast of the manifests and the disk image

`scripts/h9b_correr.sh` rebuilds the disk from the template for every run
and checks its SHA-256 after the run. `scripts/h9b_contrastar.py` applies
the rules of R3. In the closing run (commit `fb23b5b`), each manifest has 26
lines: start, 24 cases and end.

| Contrast | Result | Evidence |
| --- | --- | --- |
| Disk image after each run (A native, B OS/2, B native) | **[OBS]** SHA-256 `003e0f25…e4b91b`, the template, in all three | `*/resumen.txt`, `*/sha256-imagenes.txt` |
| B OS/2 = ArcaOS oracle | **[OBS]** 23 of 24 cases equal in every field; case 5 is the expected difference | `h9b-B/resumen.txt` |
| A native = B native | **[OBS]** 24 of 24 equal in every field, `action` included | `h9bn-B/contraste.txt` |
| B native, after the map, = B OS/2 | **[OBS]** 24 of 24 equal | `h9bn-B/contraste.txt` |
| A and B native, after the map, = oracle | **[OBS]** 23 of 24; case 5 is the expected difference | `h9bn-A/resumen.txt`, `h9bn-B/resumen.txt` |

- **Case 5, the expected difference.** ArcaOS: `open=0 close=0`, the volume
  being writable. os2sel4: `open=5`, because `disk` is read-only in H9b
  (`ACCESS_DENIED`, D-289, 4). The image of copy B in ArcaOS did not change
  either (R1).
- **`ulAction` of a failed open** is not compared, as the instruction says.
  **[OBS]** ArcaOS leaves an unrelated value (R1), the facade of os2sel4
  does not write it (`0xEEEEEEEE`, the value H9BOS2 sets before the call),
  and the native client receives 0 from `objects.open`.
- The other 22 cases match field by field: the three known files with their
  sizes, SHA-256 and the same number of reads as ArcaOS in every size (45,
  12, 12, 12, 7 and 2 for `VARIOS.TXT`); lower case 0; the long name 206; the
  missing file 110; `EA DATA. SF` 32; `F:` 15.

## 6. Measurements (D-324)

The cycles are those of the TSC of the guest, converted with the line
`time: tsc hz` of the same COM2. They come from the closing runs of h9bn
(`h9bn-A/serial.log`, `h9bn-B/serial.log`), measured inside `files` and
`objects`. Per run: 23 opens (case 6 never reaches `files`) and 117 reads,
including the reads of 0 bytes at the end of each file.

| Measurement, A | Median | 95th percentile | Maximum |
| --- | --- | --- | --- |
| Occupancy of `files`, `objref.open` of `/disk` | 1 437.3 µs | 1 596.6 µs | 1 678.0 µs |
| Occupancy of `files`, `io.read` of `/disk` | 2 859.9 µs | 13 667.9 µs | 46 598.1 µs |
| Wait of `objects` in `objref.open` of `/disk` | 1 441.0 µs | 1 605.3 µs | 1 682.8 µs |

- **[INF]** An open reads one sector of the root directory, and its
  occupancy (1 437 µs) is that of one sector in H9a R3 (1 474 µs for one
  sector in A). A typical read moves one data sector and one FAT sector
  (about 2 860 µs). The largest, 65 536 bytes of `VARIOS.TXT`, moves 44
  data sectors and one FAT sector (46.6 ms, about 1.04 ms per sector).
- **[INF]** The wait of `objects` exceeds the occupancy of `files` by about
  4 µs in the median: almost all of the wait is `files` reading the disk,
  because `files` answers synchronously (D-324). While one request reads
  the disk, `files` serves nobody else.
- **[UNK] B.** The values of B are all distinct (23 of 23 and 117 of 117),
  unlike H9a R3, where the cycles repeated across operations. Their medians
  (981.6 µs per open, 1 923.7 µs per read) are of the order of H9 R1 in B,
  but they are not established as reliable: H9a R3 showed that the TSC of
  Fusion advances in coarse steps. As the spec says, B is recorded as
  unknown. The raw values are in `h9bn-B/serial.log` and
  `h9bn-B/resumen.txt`.
- No optimisation was made.

## 7. Closing

- **[OBS] Baseline:** `out/baseline-H9b-R3/`, the 87 outputs of
  `out/ci/serial/` of the closing run of R2 (on `704ae2f`, `ci: OK`), copied
  before anything of this round ran.
- **[OBS] First attempt** on `1120dbe`: `test-host` failed on the BUG-015
  rule (`test_bug015.py`). The wait of `h9b_correr.sh` piped `tr` into
  `grep -q` under `pipefail` (`ci-run-fallida-1120dbe.txt`). `fb23b5b`
  replaces it with `log_contiene` on the log.
- **[OBS] `scripts/ci.sh --run` on `fb23b5b`** started at 00:44:28Z and
  ended in `ci: OK` at 01:19:30Z (`ci-run-cierre.txt`). `test-host` passed
  30 of 30 sets. The builds of A and B include h9bn and h9b. The analysis
  had 0 new findings for `fanalyzer` and `cppcheck`, and the architecture
  check had 0 new. The runs passed in A (QEMU) and B (Fusion).
- **[OBS] Comparison with the baseline** (`compare-baseline-resumen.txt`):
  of the 86 files of the baseline, 80 are equal. The other 6 are the same 6
  as in R1 and R2, with the same accepted variations:
  - `A-h6s.com1` and `B-h6s.com1`: the baseline is an exact prefix of the
    new output, which has 3 more redraws in A and 1 more in B, each one
    present as is in both.
  - `B-h6b.com2`: the ns of the two `monitor: ldt cerrojo` lines.
  - `B-h6bk.com2`: 104 `S0 VIOKBD.*` lines that differ only in bytes 6 and 7
    (the timestamp).
  - `A-h9a.com2` and `B-h9a.com2`: the cycles of `H9A medida` and the run
    identifier.
- **[OBS] COM1 of the existing images:** no change other than the redraws
  of `h6s`.
- **[OBS] COM2 of the existing images:** besides the lines above, the boot
  lines changed in size (module #0, the userland image, the untypeds and
  the pool, the budgets of memory). For example, the root task of `h6bk` grew
  by 0x1000 bytes. **[INF]** The cause is the binaries of `objects`
  (the new rejections of `objects.open`), of the generated code (the new
  `errors` lists) and of `os2name` (`E:`) inside the server archive.
  `compare-baseline.py` masks those lines, as in every earlier round that
  changed a server. No functional line of COM2 changed.
- **[OBS] After the review, `scripts/ci.sh --run` on `794de67`** (the map
  entry of `IO_ERROR`, which changes the generated dispatch of `DosOpen` in
  every OS/2 image) started at 02:02:16Z and ended in `ci: OK` at 02:37:57Z
  (`ci-run-cierre-794de67.txt`). Against `out/baseline-H9b-R3/`, 80 of 86
  files are equal and the other 6 are the same accepted variations
  (`compare-baseline-resumen-794de67.txt`): 2 redraws fewer in `A-h6s.com1`
  and 1 more in `B-h6s.com1`, each present as is in both; 104 `S0 VIOKBD`
  lines of `B-h6bk.com2` differing only in bytes 6 and 7; the ns of
  `B-h6b.com2`; the cycles and the run identifier of `h9a`. The runs of h9b
  and h9bn passed with the disk unchanged and the same contrasts
  (`cierre-794de67/`). The medians of A were 1 518.1 µs per open, 3 206.7 µs
  per read and 1 524.6 µs of wait of `objects`: 5.6 %, 12.1 % and 5.8 % above
  the run of `fb23b5b`.
- The new outputs `A-h9bn.*`, `B-h9b.*` and `B-h9bn.*` have no baseline. The
  lines `files: medida` and `objects: medida` are masked from now on, like
  the other measurements.

## 8. What H9b leaves

- **Acceptance criteria of H9b** (Spec H9, «Acceptance criteria of H9b»):
  1. The FAT rules cite their source: R1 and R2 rows of `fuentes.md`.
  2. Host tests of the PFS and of the error path with the mutation policy of
     SQ: R2.
  3. The manifests: B OS/2 = oracle except the recorded expected
     difference; the native runs in A and B equal B OS/2 after the map
     (section 5).
  4. The classes of error reach the client with their status, none hidden
     under `IO_ERROR`: the host tests of R2 and section 2.
  5. The disk image does not change in any run; COM1 of the existing images
     does not change; `ci.sh --run` is green (sections 5 and 7).
- **For H9c:** the four choices of `fat16.c` without an ArcaOS observation
  (row «H9b R2: rules of `lib/files/fat16.c`»), the consistency of the
  chains that writing produces, and `CHKDSK` in ArcaOS (review of H9b R2,
  4).

## 9. Decisions of the review of R3

The review (architect, approved by the promoter) decided both questions as
follows, and H9b may close:

1. `IO_ERROR` of `DosOpen` → 26 (`ERROR_NOT_DOS_DISK`), provisional, as in
   `DosRead`. Done in `794de67`: the map entry, its source, the row «H9b R3:
   map of the error path» of `docs/fuentes.md` (provisional, no ArcaOS
   observation) and the host test (`IO_ERROR` of `objects.open` reaches 26,
   not `gen_internal_error`). The generated code of the existing OS/2 images
   changed, so `scripts/ci.sh --run` was run again (section 7).
2. The link of `os2` without `OS2_ESTADISTICAS`: no code change in H9b; the
   architect records it as incidence I-7.

The questions as they were presented:

1. **`IO_ERROR` in `DosOpen`.** It keeps the default translation of
   `api/errors.toml`, 29 (`ERROR_WRITE_FAULT`), because the precision of
   D-332 gives no entry for it. 29 is not in the documented return list of
   `DosOpen` (`cp1.inf`, `toc:764`); 26 is, and `DosRead` already maps
   `IO_ERROR` to 26.
   - Option A (recommended): map it to 26, like `DosRead`, so that a failure
     of the disk while opening gives a documented APIRET. It is a
     one-line change of the map and its test.
   - Option B: keep 29 until there is an observation.
2. **The link of `os2` without `OS2_ESTADISTICAS`** (section 4). Every image
   that builds `os2` today defines it, so nothing is broken. A future image
   without it would fail to link.
   - Option A (recommended): in a maintenance, make `os2sel4_clients` depend
     on `kal42_objclient` in `lib/CMakeLists.txt`, the library whose symbol
     it uses. It moves no code, but it relinks every image.
   - Option B: leave it recorded here.

## 10. Evidence

| File | Content |
| --- | --- |
| `h9b-B/` | Run of h9b in B in the closing: `resumen.txt`, `manifiesto.txt`, `com1.log`, `serial.log`, `sha256-imagenes.txt`, `commit.txt` |
| `h9bn-A/`, `h9bn-B/` | Runs of h9bn in A and B in the closing, with the same files; `h9bn-B/contraste.txt` has the contrast of the three manifests |
| `ci-run-cierre.txt` | `scripts/ci.sh --run` on `fb23b5b` |
| `ci-run-fallida-1120dbe.txt` | The failed first attempt on `1120dbe` (the BUG-015 rule) |
| `compare-baseline-resumen.txt` | One line per file of the comparison with `out/baseline-H9b-R3/` |
| `ci-run-cierre-794de67.txt`, `compare-baseline-resumen-794de67.txt` | The run after the review, on `794de67`, and its comparison |
| `cierre-794de67/` | The summaries of the runs of h9b and h9bn on `794de67`, and the contrast of the three manifests |
