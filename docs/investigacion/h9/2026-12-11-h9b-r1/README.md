# H9b R1: FAT specification, H9BOS2.EXE and the ArcaOS oracle

- Spec H9, section «H9b», round R1. Decisions: D-04 (precision), D-101,
  D-282, D-318 (precision of 11 December 2026), D-321, D-330 and D-332.
  Uncertainties it closes: B2, B3 and B4.
- Date: 11 December 2026. Code: `b0a40f6`.
- Status: **complete, for review.** The ArcaOS run of 12 December 2026 is
  in section 4. B2, B3 and B4 are closed. Three questions remain for the
  promoter (section 7).
- Labels: **[OBS]** is observed, with the path of the evidence; **[OBS-P]**
  is what the promoter reported; **[INF]** is what I infer; **[UNK]** is
  what I do not know.

## 1. What was asked

| Item | Where |
| --- | --- |
| 0. Pending from H9a R3: `fuentes.md`, IDENTIFY words 60 and 61 and the literal text of ATA/ATAPI-6, 6.2.1 | Already done in `dae9203`; nothing added in R1 |
| 1. The FAT specification in the corpus and its rules in `docs/fuentes.md` | Section 2 |
| 2. `H9BOS2.EXE` | Section 3 |
| 3. ArcaOS instructions and the oracle manifest | Section 4 and `arcaos.md` |
| 4. The APIRET of `CORRUPT` and of `IO_ERROR` in `DosRead` | Section 5 |
| 5. This report, baseline, `ci.sh --run` and evidence | Sections 6 and 8 |

## 2. FAT specification (D-332, 4)

- **[OBS]** The specification is in the corpus: `misc/fatspec.pdf`,
  *Microsoft Extensible Firmware Initiative FAT32 File System Specification.
  FAT: General Overview of On-Disk Format*, version 1.03, 6 December 2000,
  34 pages, SHA-256 `ff097c2b…364d`. The MCP `os2-library` 1.5.0 (index
  generation `sha256:68d49150…a777`) found it by title and by the value
  4085, and the original in `~/os2corpus/originals/Documents/misc/` has
  the same SHA-256.
- **[OBS]** Physical page N carries the header «FAT: General Overview of
  On-Disk Format—Page N» on every page, so the printed page equals the
  physical page.
- **[OBS]** The index gives the document origin «unknown», provenance
  «unreviewed» and text quality «unverified». Pages 2 to 6 hold a Microsoft
  licence agreement for the download, and every page carries
  «© 2000 Microsoft Corporation. All rights reserved.»
- **[INF]** Under the precision of D-04, the document is a valid source
  because the promoter curated it into the corpus. It documents the on-disk
  format of FAT, not the behaviour of OS/2, and it is not IBM
  documentation. The rows cite rules and formulas; the C fragments of the
  document are not copied.
- The E7 plan (`python3 -m context_e7 plan --task-type binary_format
  --mcp`) reached the MCP (version 1.5.0, generation `68d49150…`). Its only
  route was the generic fallback `loader.lx-ne`, with no documentary hits,
  so I queried the sources directly.

`docs/fuentes.md` gets ten rows after the FAT rows of H9a, each with the
documentation and the observation of H9 R1 and H9a R1 kept apart:

| Row | Pages | Observation of the template |
| --- | --- | --- |
| Provenance and scope | 1 to 6 | Not applicable |
| FAT type rule | 11, 13 to 15 | `CountofClusters` 64 110, so FAT16 |
| Boot sector and BPB | 9 to 11, 13 | The values of the template |
| Regions and sector of a cluster | 7, 13, 14, 22 | Root at LBA 566, data at 598 |
| FAT16 entries | 7, 15 to 18 | `FAT[0]` 0xFFF8, `FAT[1]` 0xFFFF |
| Directory entry | 23 | Word 0x14 of `NOMBRE-L.TXT` is 1 |
| Free, deleted and last entries | 23 | Entry 4 has 0 in byte 0 |
| Kind of a short entry, volume label | 24, 33 | No label entry |
| Long-name entries | 26, 27, 33 | None; the long name is in `EA DATA. SF` |
| Short names | 24, 29, 30 | `EA DATA  SF` has 0x20 in byte 2 |

**B4 is closed.** The FAT type is decided by the count of clusters and by
nothing else: below 4085 it is FAT12, below 65 525 it is FAT16, and
otherwise it is FAT32 (p. 15). **[OBS]** In the template, the BPB gives 32
root-directory sectors, 256 442 data sectors and 64 110 clusters, which is
the number of allocation units of 2048 bytes that `CHKDSK` reported in H9a
R1. The volume is therefore FAT16. The string at 0x36 (`FAT     `) does not
take part, as p. 11 says.

Three findings for R2:

1. **Discrepancy with D-330, documented.** The specification calls the word
   at offset 0x14 of a directory entry `DIR_FstClusHI` and says it is
   «always 0 for a FAT12 or FAT16 volume» (p. 23). **[OBS]** In the
   template, `NOMBRE-L.TXT` has 1 there (H9a R1, report 3.3). D-330 already
   says the PFS neither interprets nor changes that word, so the first
   cluster of a FAT16 file is `DIR_FstClusLO` alone. Nothing to decide;
   recorded in the row «Directory entry of 32 bytes».
2. **Long names.** ArcaOS 5.0.8 did not write long-name entries. It kept
   the long name in `EA DATA. SF` (H9a R1). The PFS skips long-name entries
   by the rule of p. 33, which no image of H9 contains: only the host
   mutations of R2 will exercise it.
3. **What the observation does not cover.** The template has no deleted
   entry (0xE5), no 0x05 in byte 0, no volume label entry and no long-name
   entry. Those rules come from the specification alone.

## 3. H9BOS2.EXE

- **Source:** `test/h9b/h9bos2.c`, with the SHA-256 in `test/h9b/h9bsha.c`
  (FIPS PUB 180-4). Documentation of the cases and of the manifest line:
  `test/h9b/README.md`.
- **Build:** `scripts/s0-build.sh`, in the container, with the Open Watcom
  of `toolchain.lock`, like the S0 probes. It links
  `test/s0/lib/inicio.asm` and not `lib/s0.c`, whose header line calls
  `DosQuerySysInfo`.
- **[OBS]** `wdump -a out/s0/H9BOS2.EXE` lists five imports, all from
  `DOSCALLS`: 282 (`DosWrite`), 273 (`DosOpen`), 281 (`DosRead`), 257
  (`DosClose`) and 234 (`DosExit`). `DosExit` is the end of the process
  in `inicio.asm`; the instruction named the other four. The binary has
  4481 bytes and the SHA-256 `eb568b34…c079`.
- **Manifest:** one line per case, with the case id, the path, the APIRET of
  `DosOpen`, `DosRead` and `DosClose` (or `-` for a call not made),
  `ulAction`, the number of reads, the size and the SHA-256 of the bytes
  read. Spec H9 asks for «case id, name, outcome, size and a hash»; the
  three APIRETs are the outcome, so that an error in the read is not
  confused with an error in the open.
- **Cases:** the six of «Probe and manifest». Case 1 reads each known file
  in pieces of 512, 2047, 2048, 2049, 4097 and 65 536 bytes. Clusters have
  2048 bytes, so every size except 65 536 crosses cluster boundaries in
  `VARIOS.TXT` (22 400 bytes, 11 clusters). Case 5 opens with
  `OPEN_ACCESS_WRITEONLY` and closes, without writing. The command line
  selects the cases (`12346` for copy A, `5` for copy B); without arguments
  all six run, as in B in R3.
- **Host test:** `test/h9b/test_h9bsha.c`, from `scripts/test-host.sh`, with
  ASan and UBSan. **[OBS]** It checks the FIPS 180-4 examples and the three
  known files in ten piece sizes. The autonomy test finds no external symbol
  in `h9bsha.c`.
- **[UNK]** The program has not run anywhere yet. Its first run is the
  ArcaOS session of section 4.

## 4. Run in ArcaOS (the oracle)

Instructions: `arcaos.md`. Copy A (cases 1 to 4 and 6) and copy B (case 5)
are in `out/discos-h9b/r1/`, both reconstructed from the template with the
SHA-256 `003e0f25…e4b91b`.

The promoter ran both sessions on 12 December 2026 in ArcaOS (VirtualBox,
the VM of H9a), one copy per session, and returned the outputs through the
shared folder. They are copied here unchanged, with their CRLF line ends.

### 4.1 Integrity of the copies

- **[OBS-P]** Before session 1, `shasum -a 256` gave `003e0f25…e4b91b` for
  both copies (step A of `arcaos.md`).
- **[OBS]** After both sessions, with no VirtualBox process running (`ps`),
  `shasum -a 256` gave `003e0f25…e4b91b` for copy A, copy B and the
  reconstruction. **Neither copy changed.** Case 5 opened `H9A.TXT` for
  writing on copy B and closed it, and ArcaOS wrote nothing to the image:
  not the date of last access, not the archive bit, not the FAT.
- **[OBS]** `LVM-A.TXT` and `LVM-B.TXT` are identical (SHA-256
  `1e69bfa6…17ab`). Both list `E:` as the volume `H9A`, FAT16, 125 MB, on
  disk `D2`, and no volume with the letter `F:`. **[OBS-P]** In session 1,
  `F:` at the prompt gave `SYS0015: The system cannot find the specified
  drive.` after the run.
- **[OBS-P]** No hard-error window appeared in either session, according to
  the screenshots.
- **[OBS-P] Deviation.** The screenshot of session 1 starts with the prompt
  `[E:\]`: the `CMD.EXE` window had `E:` as its current drive before the
  promoter typed `c:`. `arcaos.md` asked that nothing touch `E:`.
  **[INF]** Making a drive current does not open a file on it, and copy A
  did not change, so the manifest is not affected. **[UNK]** Whether
  anything else (for example a `DIR`) ran on `E:` before the visible part of
  the window.
- **Recorded at the review of R1 (12 December 2026).** It is not
  established which commands preceded the capture of session 1 (the prompt
  `[E:\]`). The integrity of both copies is verified by their SHA-256
  before and after the sessions (4.1).

### 4.2 Manifest of copy A (`H9B-A.TXT`, cases 1, 2, 3, 4 and 6)

**[OBS]** The output has 25 lines, from `H9B inicio casos=12346` to
`H9B fin lineas=25`, so no line is missing.

**Case 1.** All 18 lines have `open=0`, `action=0x00000001`, `read=0` and
`close=0`. The size and the SHA-256 are those of the known files in every
read size:

| File | Size (bytes) | SHA-256 | Reads with 512 / 2047 / 2048 / 2049 / 4097 / 65 536 bytes |
| --- | --- | --- | --- |
| `H9A.TXT` | 40 | `3642b2a9…2c95` | 2 / 2 / 2 / 2 / 2 / 2 |
| `VARIOS.TXT` | 22 400 | `71f275d6…f521` | 45 / 12 / 12 / 12 / 7 / 2 |
| `NOMBRE-L.TXT` | 42 | `d3745c29…a9af` | 2 / 2 / 2 / 2 / 2 / 2 |

- **[OBS]** The three SHA-256 equal those of `test/fixtures/h9/conocidos`,
  which the host test of `test/h9b` checks.
- **[INF]** Each count is the number of full or short reads plus one final
  read that returned 0 bytes with APIRET 0. For example, 22 400 bytes in
  pieces of 512 bytes are 44 reads with data and a 45th with none. So a
  read that crosses a cluster boundary returns the whole piece asked for,
  and the end of the file is a read of 0 bytes with APIRET 0, as `cp1.inf`
  says.

**Cases 2 to 6:**

| Case | Path | `DosOpen` APIRET | Name in `bseerr.h` | `ulAction` |
| --- | --- | --- | --- | --- |
| 2 | `E:\h9a.txt` | 0 | `NO_ERROR` | 0x00000001 |
| 3 | `E:\NOMBRE-LARGO-H9A.TXT` | 206 | `ERROR_FILENAME_EXCED_RANGE` (line 255) | 0x00000000 |
| 3 | `E:\FALTA.TXT` | 110 | `ERROR_OPEN_FAILED` (line 162) | 0x0000FFFF |
| 4 | `E:\EA DATA. SF` | 32 | `ERROR_SHARING_VIOLATION` (line 90) | 0x0000588D |
| 6 | `F:\H9A.TXT` | 15 | `ERROR_INVALID_DRIVE` (line 73) | 0x00000007 |

- **Case 2, [OBS]:** the lower-case name opens the known file. It reads 40
  bytes with the SHA-256 of `H9A.TXT`. **[INF]** Name comparison on this
  FAT16 volume ignores case (D-282, capabilities of the volume).
- **Case 3, [OBS]:** a name whose base is longer than 8 characters gives
  206 on this volume, although its long name is recorded in
  `EA DATA. SF`. **[INF]** ArcaOS does not resolve a long name through
  `EA DATA. SF`, and the 8.3 limit of the volume is reported with the same
  APIRET as the path limit of 260 characters (row «Errores de `DosOpen`»
  of `fuentes.md`). A missing file with `OPEN_ACTION_FAIL_IF_NEW` gives
  110, not 2. This agrees with the S12 observation of 10 November 2026
  (row «Observado en ArcaOS 20.45», item 4) on JFS.
- **Case 4, [OBS]:** `EA DATA. SF` cannot be opened. ArcaOS answers 32, as
  if another open held it without sharing. **B2 is closed:** a program
  cannot open `EA DATA. SF` in ArcaOS.
- **Case 6, [OBS]:** a letter without a volume gives 15. **B3 is closed.**
  15 is not in the documented return list of `DosOpen` (`toc:764`), but it
  is the value already observed for «another drive» in S12 (row «Errores de
  `DosOpen`»).
- **[OBS]** On every failed open, `ulAction` holds a value without a clear
  meaning (0, 0xFFFF, 0x588D and 7). This agrees with the S12 row «Salidas
  con un valor fijo en un error»: `pulAction` is not written on a failure.
  The manifest of os2sel4 will therefore differ in this field on failed
  opens; **[INF]** the contrast of R3 has to ignore `action` when `open` is
  not 0.

### 4.3 Manifest of copy B (`H9B-B.TXT`, case 5)

- **[OBS]** 3 lines. `5.escritura` has `open=0`, `action=0x00000001`
  (`FILE_EXISTED`) and `close=0`. As planned, it did not read or write.
- **[OBS]** Copy B did not change (4.1).
- By Spec H9 («Probe and manifest», 5), this outcome is an expected
  difference: os2sel4 is read-only in H9b, so it is recorded and not
  contrasted.

### 4.4 What the oracle leaves for R2 and R3

These are consequences of the observations. None is decided here.

- **Names (D-282).** On the FAT16 volume, comparison ignores case
  (case 2), and a component outside 8.3 gives 206 (case 3). The PFS and
  `lib/os2name` must reach those APIRETs for `E:`.
- **`EA DATA. SF`.** The expected outcome in os2sel4 is 32. **[UNK]** Which
  neutral status of `idl/core/status.toml` carries it through the map of
  `api/doscalls.toml` for `DosOpen`; today 32 is the sharing conflict of
  the `files` server (S12).
- **Missing file.** 110 with `OPEN_ACTION_FAIL_IF_NEW`, as on JFS.
- **`E:` without a mounted `disk`** (Spec H9, «Model», 4): 15, the same as
  any other letter without a volume.

The observation has its row in `docs/fuentes.md`, «Observed in ArcaOS
(VirtualBox, the VM of H9a), 12 December 2026, `H9BOS2.EXE`», after the
FAT rows.

## 5. Errors and the map (D-332, 3)

Nothing is changed in `idl/core/status.toml` or `api/doscalls.toml` in R1.

### 5.1 An APIRET for `CORRUPT`

- **[OBS]** The return lists of `cp1.inf` hold no code for inconsistent
  volume metadata:
  - `DosRead`, node `toc:1419` (read whole, 323 characters): 0, 1, 5, 6,
    26, 33, 232 and 234.
  - `DosOpen`, node `toc:764` (read whole, 558 characters): 0, 2, 3, 4, 5,
    12, 26, 32, 36, 82, 87, 99, 108, 110, 112, 206 and 231.
  - `DosClose`, node `toc:135`: 0, 2, 5 and 6.
- **[OBS]** In `bseerr.h` of the Toolkit 4.5 (SHA-256 `7269d751…ac74`),
  only four names contain «CORRUPT», and none is about volume metadata:
  `ERROR_EA_FILE_CORRUPT` 276 (line 308; the extended-attribute file),
  `ERROR_LF_BUFFER_CORRUPTED` 521 (line 645), `ERROR_DOSSUB_CORRUPTED` 532
  (line 659; `cp1.inf` `toc:1867` lists it for `DosSubUnsetMem`, a
  suballocation function) and `ERROR_MODULE_CORRUPTED` 731 (line 804). The
  MCP substring search of «CORRUPT» in the 19 passages of `bseerr.h` was
  complete.
- **[OBS]** A word search of «file system corrupted volume structure
  damaged error» in the whole corpus gave no result. A word search of
  «corrupted» in the INF documents found only `wps3.inf` (`toc:184`, a
  Workplace Shell DLL).
- **[OBS]** The device-level codes of `bseerr.h` (lines 77 to 89) are
  `ERROR_WRITE_PROTECT` 19, `ERROR_BAD_UNIT` 20, `ERROR_NOT_READY` 21,
  `ERROR_CRC` 23, `ERROR_BAD_LENGTH` 24, `ERROR_SEEK` 25,
  `ERROR_NOT_DOS_DISK` 26 (message `UNKNOWN_MEDIA`),
  `ERROR_SECTOR_NOT_FOUND` 27, `ERROR_READ_FAULT` 30 and
  `ERROR_GEN_FAILURE` 31. Of these, only 26 is in the lists of `DosRead`
  and `DosOpen`.
- **[INF]** No document of the corpus gives an APIRET for `CORRUPT`. By
  Spec H9 («Errors and the map»), the map entry of R3 waits for the
  promoter's decision (section 7, question 1).

### 5.2 The APIRET of `IO_ERROR` in `DosRead`

- **[OBS]** `api/doscalls.toml` maps `IO_ERROR` of `DosRead` to
  `ERROR_NOT_DOS_DISK` (26) as provisional (S12 R4). 26 is in the documented
  list of `DosRead` (`toc:1419`); `ERROR_READ_FAULT` (30),
  `ERROR_GEN_FAILURE` (31), `ERROR_CRC` (23) and
  `ERROR_SECTOR_NOT_FOUND` (27) are not.
- **[INF]** The corpus gives no evidence for a change: no other documented
  return of `DosRead` describes a physical read error. Unless the promoter
  decides otherwise, 26 stays.
- **[OBS]** The current index puts the return list of `DosRead` in
  `toc:1419` and its parameter `pcbActual` in `toc:1418`. The rows
  «DosRead, ordinal 281» of `fuentes.md` and the `source` of `DosRead` in
  `api/doscalls.toml` cite `toc:1420` for the returns and `toc:1421` for
  the remarks, read under an earlier index generation. **[INF]** The node
  numbers moved by one between generations; the text is the same list. The
  rows are not changed in R1.

## 6. Closing

- **[OBS] Baseline:** `out/baseline-H9b-R1/`, the 87 outputs of
  `out/ci/serial/` of the closing run of H9a R3 (on `92b7aea`, `ci: OK`),
  copied before anything in this round ran.
- **[OBS] `scripts/ci.sh --run` on `b0a40f6`** started at 20:05:34Z and
  ended in `ci: OK` at 20:34:58Z (`ci-run-cierre.txt`). `test-host` passed
  with 30 of 30 host test sets under ASan and UBSan; the new one is
  `test/h9b`. The builds of A and B, the analysis and the architecture
  check had no new findings, and the runs in A (QEMU) and B (Fusion)
  passed. No VirtualBox process was running (`ps`); **[INF]** the ArcaOS
  VM was therefore off. `VBoxManage` could not query it from my session
  (`E_ACCESSDENIED`).
- **[OBS] Comparison with the baseline** (`compare-baseline-resumen.txt`):
  of 86 files, 80 are equal under the rules of
  `scripts/compare-baseline.py`. I checked the other 6 file by file. They
  have only the variations of measurement and time already accepted in H8,
  H9 R1 and H9a:
  - `A-h6s.com1` and `B-h6s.com1`: the baseline is an exact prefix of the
    new output. The extra bytes are 1 redraw in A and 2 in B, each starting
    with `ESC[1;1H`, and each appears as is in the baseline.
  - `B-h6b.com2`: 3 lines, the `time: tsc hz` calibration and the ns of the
    two `monitor: ldt cerrojo` lines.
  - `B-h6bk.com2`: 105 lines, the `time: tsc hz` calibration and 104
    `S0 VIOKBD.*` lines that differ only in bytes 6 and 7 of the `bytes`
    field, which is the timestamp.
  - `A-h9a.com2` and `B-h9a.com2`: the `time: tsc hz` calibration, the
    cycles of the two `H9A medida op=leer` lines, and the run identifier of
    the pattern (`id=`), which the integrated test of H9a draws for every
    run (Spec H9, «H9a», «Prueba integrada», 1).
- **[OBS]** The COM1 of every other image did not change. No image of the
  run uses `H9BOS2.EXE` yet.

## 7. Questions for the promoter

1. **APIRET of `CORRUPT`** (section 5.1). The corpus documents none, and
   the ArcaOS run gives no evidence either, because the template is
   consistent. By Spec H9 («Errors and the map»), the promoter decides it
   before the map entry of R3.
2. **Neutral status for `EA DATA. SF`** (section 4.4). ArcaOS answers 32.
   Spec H9 says that whether a program can open it «follows the R1 probe»,
   but not which neutral status the PFS returns. This is needed in R2.
3. **Neutral status for a name outside 8.3** (section 4.4). ArcaOS answers
   206. Today `lib/os2name` produces 206 only for the path limit. This is
   needed in R2 or R3.

Neither B2 nor B3 needs a decision: the oracle closes them (4.2).

## 8. Evidence

| File | Content |
| --- | --- |
| `arcaos.md` | Instructions of the two ArcaOS sessions |
| `ci-run-cierre.txt` | `scripts/ci.sh --run` on `b0a40f6` |
| `compare-baseline-resumen.txt` | Per-file result of the comparison with `out/baseline-H9b-R1/` |
| `H9B-A.TXT` | Manifest of copy A, cases 1, 2, 3, 4 and 6 (SHA-256 `73bde158…327a`) |
| `H9B-B.TXT` | Manifest of copy B, case 5 (SHA-256 `fc2d8513…ecb3`) |
| `LVM-A.TXT`, `LVM-B.TXT` | `LVM /QUERY:ALL` of each session; identical (SHA-256 `1e69bfa6…17ab`) |

The two screenshots were shown in the conversation and are not versioned;
section 4.1 transcribes what they show.
