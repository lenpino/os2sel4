# H9c R2: writing in fat16.c, the error path and the host checker

Summary: `lib/files/fat16.c` writes in the order of D-333 with the rules of
D-334. The server keeps the read-only mode, and no COM1 of the existing
images changed. The host checker of `test/comprobador/` agrees with
`CHKDSK` of ArcaOS on the five R1 images. The host writes give the same
SHA-256 as ArcaOS for cases a, b, d and e. `scripts/ci.sh --run` is green
on `98cbbc6`. One behaviour of lack of space is recorded for review
(section 6).

- Spec H9, section «H9c», round R2. Decisions: D-255, D-323, D-325, D-330,
  D-333 and D-334, with its precisions 12, 13 and 14 of 13 December 2026.
- Date: 14 December 2026. Code: `17f8639` and `98cbbc6`. The R1 report
  records D-334 in `3a32f9c`.
- Status: **reviewed on 14 December 2026; not approved.** The second
  round, `ronda-2/README.md`, answers the review. It corrects section 2
  (the path of D-255, 5, now answers `NO_MEMORY`) and section 6 (the
  failure table and the «`pcbActual` is 1024» of the partial transfer,
  which was the sum of the chunks in the LFS, not `pcbActual`).
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]**
  is what I infer; **[UNK]** is what I do not know.
- `knowledge/query/context.py preparar` answers «outside the pilot and
  without known coverage» for `files`, `fat16`, `H9`, `D-333` and `pfs`.
  So I worked from the spec, `docs/decisiones.md` and the sources.
- No `.lock` file was active in `.git` at the start: only the `stale-*`
  files that earlier rounds had renamed.

## 1. What was asked

| Item | Where |
| --- | --- |
| 0. D-334 in the R1 report, committed on its own | `3a32f9c` |
| 1. `pfs.h`: the writing operations return `os_status` | Section 2 |
| 2. Writing in `fat16.c` | Section 3 |
| 3. The rules of D-334, the new statuses, the map and `docs/fuentes.md` | Sections 3 and 4 |
| 4. The host consistency checker | Section 5 |
| 5. Host tests and SQ mutation | Sections 6 and 7 |
| 6. Outside R2; COM1 and COM2 of the existing images | Section 8 |

## 2. The error path of `pfs.h`

- **[OBS]** `crear`, `quitar`, `crecer`, `truncar` and `escribir` return
  `os_status`. `ram` answers `OS_OK`, or `OS_NO_MEMORY` where it answered
  «no space» before. `bootfs` has none of these operations.
- **[OBS]** `files_abrir` returns the status of `crear`, `truncar` and
  `crecer` unchanged. A failed open removes a file it has just created
  with `quitar`, and leaves no object and no reference.
- **[OBS]** `files_escribir` returns a failure of the PFS with 0 bytes and
  the position unchanged. A `NO_MEMORY` of `crecer` follows D-334 (14): the
  first chunk answers `OS_OK` with 0 bytes, and a later chunk answers
  `OS_NO_MEMORY`.
- **[OBS]** The tests of `ram` and `bootfs` did not change, and they pass:
  701, 871 and 425 checks (`test-files.txt`).
- **[INF]** The path of D-255 (5) in `files_escribir` still answers
  `IO_ERROR`. That path is a later chunk that needs more growth than the
  reservation and the free space. D-334 (14) speaks only of `crecer`, so I
  did not change it. A later chunk without space can therefore end in
  `IO_ERROR` (29) or in `NO_MEMORY` (112), depending on which check
  stops it.

## 3. Writing in `fat16.c`

- **[OBS] Modes (D-334, 12).** `files_fat16_pfs(f, modo, pfs)` is the only
  entry. In `FAT16_MODO_LECTURA` the capability says read-only, and the
  five writing operations answer `ACCESS_DENIED` without touching the
  volume. `servers/files/disco.c` mounts the disk in that mode. Any other
  value of `modo` is also read-only.
- **[OBS] Order (D-333, 1).** Every request writes data, then FAT1, then
  the other FATs, then the directory entry, one sector at a time through
  the `escribir` of the view. The test `orden` checks the sequence of
  regions of `truncar`, `crecer`, `escribir`, `crear` and `quitar`. It also
  checks that a growth by one cluster makes exactly 7 writes: 4 zero
  sectors, FAT1, FAT2 and the entry.
- **[OBS] Checks before writing (D-334, 13).** `crecer`, `escribir`,
  `truncar` and `quitar` follow the whole chain in every FAT copy before
  they write anything. A cluster out of range, an end mark too early or
  missing, or a different value in FAT2 gives `CORRUPT`. A cluster that
  is free in FAT1 but not in FAT2, where a growth would take it, also gives
  `CORRUPT`.
- **[INF] A chain longer than its size is `CORRUPT` for writing.** Reading
  keeps the tolerance of H9b R2. The spec says that the chains writing
  produces must match the size, and copy X of R1 is the case that `CHKDSK`
  reports. The row «H9c R2: rules of writing in `lib/files/fat16.c`»
  records this as an inference.
- **[OBS] Allocation.** It is first fit from cluster 2, and every needed
  cluster is found before anything is written. Without enough clusters,
  `crecer` answers `NO_MEMORY` and writes nothing (D-334, 14). The other
  FATs get the entries that changed in FAT1 one by one, not whole sectors.
- **[OBS] Zeros (D-334, 7).** `crecer` writes zeros from the old size to
  the end of the old last cluster and in every new cluster. `escribir`
  writes zero in every byte of a written sector past the size.
- **[OBS] Entries (D-333, 3; D-334, 8).** A new entry gets the name in
  ASCII upper case, attribute 0x20 and 0 in byte 0x0C. The creation and
  access fields and word 0x14 are 0. The write fields carry the date of
  D-325 (FDATE 0x0021, FTIME 0). A rewritten entry changes only the write
  fields, the first cluster and the size.
- **[OBS] Extended attributes (D-330; D-334, 6).** `EA DATA. SF` and word
  0x14 are never written. `truncar` refuses a file whose word 0x14 is not
  0 with `ACCESS_DENIED`, and writes nothing. Writing such a file without a
  replace works, and word 0x14 stays 1.
- **[OBS] Names (D-334, 2 to 5).** One final dot is dropped. Two dots, an
  empty main part, a first byte 0x20 or an illegal byte give
  `INVALID_NAME`. A part longer than 8.3 gives `NAME_RANGE`. A directory
  gives `ACCESS_DENIED`, on lookup and on creation. The rules stay in
  `fat16.c`; `lib/os2name` did not change.
- **[OBS] Correction of the R1 report.** Its table said that the order
  «illegal byte before the length» already agreed with ArcaOS for a name
  of 16 characters. That was wrong. The LFS cut every FAT name at the 12
  bytes of `nombre_max` before `fat16.c` saw it, so `NOMBRE+LARGO.TXT`
  gave `NAME_RANGE` (206). Now `nombre_max` of the FAT volume is 255, and
  `fat16.c` gives `NAME_RANGE` itself after the byte checks. The test
  `nombres` of `test_fat16.c` checks the name of 16 characters.
- **[OBS] Full root (D-334, 9).** `crear` takes the first entry with 0xE5
  or 0 in byte 0. Without one it answers `DIRECTORY_FULL`.

## 4. Statuses, map and sources

- **[OBS]** `idl/core/status.toml` gets `INVALID_NAME` (22) and
  `DIRECTORY_FULL` (23). They are in the errors of `objref.open` and
  `objects.open`. `INVALID_NAME` is also in `files.hold` and
  `files.exists`. `io.write` gets `CORRUPT` and `NO_MEMORY` (D-334, 13 and
  14).
- **[OBS]** `DosOpen` maps `INVALID_NAME` to 123 and `DIRECTORY_FULL` to 82.
  `ACCESS_DENIED` keeps its default, 5. `DosWrite` maps `CORRUPT` to 26 and
  `NO_MEMORY` to 112, both provisional. `api/errors.toml` gets
  `ERROR_CANNOT_MAKE` (82).
- **[OBS]** `docs/fuentes.md` gets four rows. «H9c R2: ERROR_CANNOT_MAKE»
  cites the R1 observation and `APIREF.INF` `toc:1569`. «H9c R2: DosWrite
  with CORRUPT and with NO_MEMORY» cites `cp1.inf` `toc:2000`. The other
  two are the rules of writing and the checker. I read both nodes with the
  MCP `os2-library` 1.5.0 (index generation `68d49150…`). I also read pages
  24 and 25 of `fatspec.pdf` again for the checker.
- **[OBS]** The fixed lists of statuses in `tools/stubgen/tests/` grew by
  the two new statuses. The first `ci.sh` failed there, and the second one
  was green.

## 5. The host consistency checker

- **[OBS]** `test/comprobador/comprobador.c` is written from the pages of
  `fatspec.pdf` listed in its row. It includes no header of `lib/` and
  links nothing of it; `make independencia` checks this in `test-host.sh`.
- **[OBS]** It checks the following:
  - the BPB and `FAT[0]`;
  - that every FAT copy equals FAT1;
  - the FAT values;
  - the entries of the root and of its subdirectories;
  - the chains, and their length against the file size;
  - that no cluster is reached twice and no cluster is lost.
- **[OBS]** Its own tests apply one mutation per rule to the template. All
  68 checks pass.
- **[OBS] Contrast with `CHKDSK` (`comprobador-r1.txt`).**
  - AF after session 1, AF after session 2, G and the reconstruction: no
    finding. AF has 64 095 free clusters, the number that `CHKDSK`
    reported for AF.
  - Copy X: one finding, `H9A.TXT` with 3 clusters for 40 bytes. `CHKDSK`
    reported SYS1342 for that file and 64 093 free units, which is also
    the free count of the checker.
- **[INF]** The two checks are independent and agree on every volume that
  ArcaOS wrote or examined. This is the condition of D-333 (6) for the
  checker; `CHKDSK` on images written by os2sel4 is R3.

## 6. Host tests

`test/files/test_fat16_escritura.c` runs 1502 checks, with 0 failures. The
checker runs after every scenario.

- **[OBS] Modes.** In the read-only mode, every create, replace, write
  access and `cbFile` is refused, and so is every direct call of the
  writing operations of the PFS. The disk stays byte-identical to the
  template, with 0 writes. In the read/write mode, an open for writing
  followed by a close leaves the disk byte-identical, with 0 writes. This
  is the case 5 of h9b in R3.
- **[OBS] The R1 cases against ArcaOS.** Case a gives the SHA-256
  `8a732e02…ca2ee0d` on clusters 17 to 22. That is the hash of
  `H9C-AF.TXT`. The ArcaOS image used clusters 18 to 23, because there
  `MD` took cluster 17 first. Case b gives `f156557f…84ec0af6`, stored as
  `H9CB    TXT`. Case d gives `7ca5bd87…a32ee8219e3`, and the clusters,
  filled with 0xAA beforehand, are zero on the disk. Case e gives
  `de6d3b4f…0f643a81`, and the first cluster stays 3, as in ArcaOS.
- **[OBS] Case g.** 508 files are created, then `DIRECTORY_FULL`; only the
  root changes. A free entry of a full root is used again, and the entry
  after it is not touched.
- **[OBS] Failures of the device.** Four requests were run with the
  device failing at their first write, then at their second, and so on
  up to their last write. Each run answers `IO_ERROR`, the record of the
  device is kept, and nothing is written after the failure except the
  undo of `crear`. The checker finds:

*Superseded by the table of `ronda-2/README.md`, section 4, after the
release order of D-334 (15).*

| Request | Writes | Failure in data or in FAT1 | Failure in FAT2 | Failure at the entry |
| --- | --- | --- | --- | --- |
| Create a file and write 10 bytes | 9 | no finding | `copias` and 1 lost cluster | 1 lost cluster |
| Create with `cbFile` 5000 (then `quitar`) | 16 | no finding | `copias` and 3 lost clusters | 3 lost clusters |
| Replace `VARIOS.TXT` with `cbFile` 3000: the truncation | 3 of 14 | no finding | `copias` and a chain into a free cluster | a chain into a free cluster |
| Replace `VARIOS.TXT`: the growth after it | 11 of 14 | no finding | `copias` and 2 lost clusters | 2 lost clusters |
| Grow `H9A.TXT` from 40 to 4040 bytes | 19 | no finding | `copias` and `tamano` | `tamano` |

  No failure leaves a cluster reached twice, a value outside the FAT
  rules or an invalid entry. A failure in the data write that follows a
  growth leaves a consistent volume. In that state the file has the new
  size, and the region that was not written holds zeros. `test-files.txt`
  has the 58 lines.
- **[OBS] CORRUPT (D-334, 13).** The test uses six corruptions of the chain
  of `VARIOS.TXT`: short, long, a loop, a free cluster inside, a cluster
  past the volume, and FAT2 different. An overwrite, a growth and a
  replace all give `CORRUPT`, with 0 bytes and the position unchanged.
  Every sector of the disk stays identical (`memcmp` of the whole image),
  and the checker reports the corruption that was there.
- **[OBS] Lack of space (D-334, 14).**
  - a. One writer: a growth equal to the free space succeeds, and one byte
    more gives 0 bytes. The last cluster of the volume (64 111) is used,
    and a growth across a cluster boundary takes the last free cluster.
  - b. Two writers: A, a call of 3 bytes in two chunks, has 2 bytes still
    reserved. B fits in the free bytes and takes the only free cluster.
    A's second chunk ends in `NO_MEMORY`, and its first byte stays in the
    file at the position that reflects it.
  - c. No reservation is left after the partial write, nor after a failure
    of the device; a later write that fits succeeds.
- **[OBS] Recorded for review: free space in bytes against slack in
  clusters.** With no free cluster, a growth that fits in the last
  cluster of the file is refused as D-255 (1), with 0 bytes. The reason is
  that the free space of the PFS is the free clusters times 2048 bytes,
  and it does not count the room left in the last cluster of a file. In
  test b, A's one byte at 2047 is refused until a cluster is freed. [INF]
  ArcaOS would most likely accept that write; this was not observed. I did
  not change the reservation of the LFS, as D-334 (14) asks.
- **[OBS] The first chunk of D-334 (14)** cannot be reached through
  `fat16.c`, because its free space never overstates its clusters. A test
  with a PFS whose `libre` lies shows the behaviour. A first chunk that
  needs 3 clusters with 1 free gives 0 bytes and 0 writes, and the
  reservation of the rest of the call is released.
- **[OBS] Partial transfer.** When the device fails in the third chunk of
  a call, the call ends with `IO_ERROR`. The chunks wrote 1024 bytes, and
  the position is 1024. *Corrected in the second round:* this was the sum
  of the bytes of the chunks in the LFS, not `pcbActual`; through
  `DosWrite`, `pcbActual` is not written with 29 (`ronda-2/README.md`,
  section 6).

## 7. SQ mutation

- **[OBS]** The first run used the coverage of 13 December, which was
  older than the changes, so its line numbers did not match
  (`mutacion-files-cobertura-vieja.txt`). I moved that coverage to
  `out/cobertura-antes-h9c-r2/` and measured again.
- **[OBS]** The final run (`mutacion-files.txt`) has 394 killed, 53
  survivors, 20 invalid and 80 without coverage: a score of 88.1 %. H9b R2
  had 85.4 %. The runs in between (`mutacion-files-1.txt`,
  `mutacion-files-2.txt`) pointed at ten missing tests. Those tests are in
  `98cbbc6`, in the function `bordes` and in other checks.
- **[INF]** The 18 survivors of `fat16.c` are equivalent, or they are
  guards that the LFS never reaches:
  - Equality edges with the same result: 371, 372, 379, 777 and 790.
  - Extra reads or loop bounds that change nothing on this layout: 287,
    642, 645, 779, 870 and 880.
  - Bounds of ids that the LFS always passes in range: 325, 362 and 618
    (two mutants).
  - Loop detection one cluster later, still `CORRUPT`: 390.
  - A name of only «.», which is `INVALID_NAME` either way: 225.
  - A size of exactly 4 GB, which no volume of this size reaches: 687.
- **[INF]** The other survivors are in `files.c`, `ram.c` and `bootfs.c`.
  They are those of H9b R2, at their new line numbers.

## 8. Closing

- **[OBS] Baseline.** `out/baseline-H9c-R2/` is a copy of
  `out/baseline-H9c-R1/`: the 93 outputs of the green run of the
  maintenance after H9b on `3d6865f`. I copied it before any change. From
  `3d6865f` to `3a32f9c` only R1 changed (`H9COS2.EXE`, the test fixture
  and documents), and nothing of it enters the images.
- **[OBS] `scripts/ci.sh --run` on `98cbbc6`.** The result is `ci: OK`
  (`ci-run-cierre.txt`). `test-host` passed, with 31 of 31 host test sets
  under ASan and UBSan. The builds of A and B passed, and so did the
  analysis (0 new findings) and the architecture check (0 new). The runs
  in A (QEMU) and B (Fusion) passed. The ArcaOS VM was powered off, and no
  VM was running.
- **[OBS] Comparison with the baseline** (`compare-baseline-resumen.txt`).
  Of 92 files, 84 are equal and every COM1 of h9b and h9bn is equal. I
  checked each of the other 8:
  - `A-h6s.com1` and `B-h6s.com1`: the baseline is an exact prefix of the
    new output. The new output has 4 more redraws of 29 824 bytes, each
    starting with `ESC[1;1H`. This is the timing variation of earlier
    rounds.
  - `B-h6b.com2`: the ns of the two `monitor: ldt cerrojo` lines.
  - `B-h6bk.com2`: 12 lines `S0 VIOKBD.*` that differ only in bytes 6 and
    7 of `bytes`, the timestamp.
  - `A-h9a.com2` and `B-h9a.com2`: the run identifier `id=` and the cycles
    of `H9A medida op=leer`.
  - `A-h9bn.com2` and `B-h9bn.com2`: one line each, the address of the
    deliberate fault that ends the native client, `S3 fallo … ip=`. It
    moved from 0x401f57 to 0x401f6b, and the faulting address `dir=0x1000`
    is the same. [OBS] `addr2line` places 0x401f6b in `main`, at
    `test/h9bn/h9bnc.c:241`, the deliberate fault. Before `main` is the
    generated `os_status_name`, which has one case per status. [INF] The
    two new statuses make it 0x14 bytes longer, and everything after it
    moves. The program does the same thing.
- **[OBS]** No COM1 of the existing images changed. The disk stays
  read-only in the server, as D-334 (12) requires for R2.

## 9. Outside R2

The images `h9c` and `h9cn`, the ArcaOS sessions, the production
`servers.toml`, extended attributes, subdirectories and recovery after
failures are not touched. The server mounts the disk read-only until R3.

## 10. Evidence in this directory

| File | Content |
| --- | --- |
| `comprobador-r1.txt` | The checker on the five R1 images |
| `test-files.txt` | `make -C test/files run` and `make -C test/comprobador run` on `98cbbc6`, with the table of failures |
| `mutacion-files-cobertura-vieja.txt`, `mutacion-files-1.txt`, `mutacion-files-2.txt`, `mutacion-files.txt` | The four runs of `scripts/mutar.sh --solo lib/files` |
| `ci-run-cierre.txt` | `scripts/ci.sh --run` on `98cbbc6` |
| `compare-baseline-resumen.txt` | One line per file of the comparison with `out/baseline-H9c-R2/` |
