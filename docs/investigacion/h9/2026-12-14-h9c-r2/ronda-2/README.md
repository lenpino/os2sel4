# H9c R2, second round: release order, lack of space and the DosWrite facade

Summary: `truncar` and `quitar` of `fat16.c` now write the directory entry
before the FAT copies (D-334, 15). A failure at any of the 74 writes of
eight requests leaves no chain into a free cluster and no cluster reached
twice. Every lack of space in a later chunk is now `NO_MEMORY` (112). A new
host test runs the generated `DosWrite` over the real LFS and `fat16.c`. It
shows that `pcbActual` is not written with 26, 29 or 112. One question is
open for the architect (section 7).

- Spec H9, section «H9c», round R2, after the review of 14 December 2026.
  Decisions: D-128, D-224 (3), D-255, D-323, D-333 and D-334 with its
  precisions 14 (widened), 15 and 16 (`371fb0f`).
- Code: `c336895`. The first round is in `../README.md`. Sections 2 and 6
  of that report are corrected by sections 3 and 5 of this one.
- Status: **complete, for review.**
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]**
  is what I infer; **[UNK]** is what I do not know.
- No `.lock` file was active in `.git` at the start, so nothing was
  renamed.

## 1. What was asked

| Item of the review | Where |
| --- | --- |
| 1. Order of release (D-334, 15) | Section 2 |
| 2. Failure tests: a to d, and the failure table again | Sections 3 and 4 |
| 3. `NO_MEMORY` on every lack of space in a later chunk | Section 5 |
| 4. `pcbActual` on a partial transfer, and the facade test | Section 6 |
| 5. The slack of the last cluster (D-334, 16) and the R3 probe case | Section 8 |
| 6. Unconfirmed name choices in `docs/fuentes.md` | Section 9 |

## 2. Order of release (D-334, 15)

- **[OBS]** `truncar` checks the chain in every FAT copy first. It then
  writes the entry with first cluster 0 and size 0. After that it frees
  the chain in FAT1, then in each other FAT. `quitar` writes the free entry
  first (0 in the 32 bytes, or 0xE5 in byte 0), then frees the chain in
  the same way. `lib/files/fat16.c`, `truncar`, `quitar` and
  `liberar_todo`.
- **[OBS]** Each FAT copy is freed along its own chain. A copy left behind
  by an earlier failure is still freed correctly.
- **[OBS]** Allocation keeps the order data → FAT1 → other FATs → entry.
- **[OBS]** The test `orden` checks the region of each write:
  - a release must start at the root, then go to FAT1, then FAT2;
  - `quitar` of a file with one cluster makes exactly 3 writes.
- **[OBS]** No request of R2 makes a partial release. `truncar` always
  truncates to 0, `crecer` only grows, and the undo of `files_abrir` is
  `quitar`. The rule «mark the end of the kept chain first, then free the
  rest» therefore has no code path yet. It applies once a truncation to a
  size other than 0 is in scope.
- **[OBS]** The Linux reference is cited in `docs/fuentes.md` only as an
  engineering reference, as D-334 (15) allows. I did not read that code
  for this round.

## 3. Failures at every write (items 2a, 2b and 2c)

`test/files/test_fat16_escritura.c`, function `fallas`, runs eight
requests. For each one, the device fails at the first write, then at the
second, and so on to the last. The total is 74 failures. After each
failure, four checks run:

1. **The checker.** It must report no chain into a free or bad cluster
   (`cadena`), no cluster reached twice, no invalid entry, no invalid FAT
   value and no repeated name. For every request except the growth of a
   file that already has clusters, it must also report no chain whose
   length does not match its size (`tamano`).
2. **Coherence (2c).** For every entry that the mounted instance of
   `fat16.c` holds as an id, a fresh mount of the same disk must find the
   same entry under its name. It must give the same size, the same status
   for a read of the whole file and the same bytes.
3. **Another file (2b).** On the mounted instance, `OTRO.TXT` is created
   and grown by 5000 bytes of 0xA5, which takes 3 clusters by first fit.
   Then the file of the request is read back. The checker must report no
   cluster reached twice and no `cadena`. The file read back must hold its
   old bytes, or no bytes if it was truncated or removed. It must never
   hold the byte 0xA5.
4. **Fresh mount compared.** The writes of step 3 are undone from a
   journal. The disk is mounted fresh, and step 3 runs again. Both runs
   must give the same statuses and the same byte counts. They must also
   make the same writes, sector by sector and byte by byte.

- **[OBS]** All 74 failures pass the four checks: 156 207 checks with 0
  failures (`test-files.txt`).
- **[OBS]** No failure leaves a `cadena` finding, a cluster reached twice
  or an invalid entry. The only findings are `copias` and lost clusters.
  The growth of `H9A.TXT` also gives `tamano`, as allowed in check 1.
- **[OBS]** The other file grew normally after 67 of the failures. After
  the other 7, it got `CORRUPT` with 0 bytes written. Those 7 are failures
  that leave a cluster free in FAT1 but used in FAT2 where first fit
  looks (section 4).

## 4. The failure table, again

Columns: «Entry» is a failure at the directory entry; «FAT1» and «FAT2»
are failures in that copy. «Lost N» means N lost clusters. «Other file»
is the result of check 3. A failure in data, or in the FAT1 write of an
allocation, leaves no finding in every request.

| Request | Writes | Entry | FAT1 | FAT2 | Other file |
| --- | --- | --- | --- | --- | --- |
| Create and write 10 bytes | 9 | lost 1 | none | `copias`, lost 1 | grows |
| Create with `cbFile` 5000 (then `quitar`) | 16 | lost 3 | none | `copias`, lost 3 | grows |
| Replace `VARIOS.TXT`, `cbFile` 3000: release (writes 1 to 3) | 3 of 14 | none | lost 11 | `copias` | `CORRUPT` after FAT2 |
| Replace `VARIOS.TXT`, `cbFile` 3000: growth (writes 4 to 14) | 11 of 14 | lost 2 | none | `copias`, lost 2 | grows |
| Replace `VARIOS.TXT`, `cbFile` 0 | 3 | none | lost 11 | `copias` | `CORRUPT` after FAT2 |
| Replace `H9A.TXT` of 12 clusters over two FAT sectors, `cbFile` 0 | 5 | none | 1st: lost 12; 2nd: `copias`, lost 5 | 1st and 2nd: `copias` | `CORRUPT` after the 2nd FAT1 and the 1st FAT2 |
| `quitar` of `VARIOS.TXT` | 3 | none | lost 11 | `copias` | `CORRUPT` after FAT2 |
| `quitar` of `H9A.TXT` of 12 clusters | 5 | none | 1st: lost 12; 2nd: `copias`, lost 5 | 1st and 2nd: `copias` | `CORRUPT` after the 2nd FAT1 and the 1st FAT2 |
| Grow `H9A.TXT` from 40 to 4040 bytes | 19 | `tamano` | none | `copias`, `tamano` | grows |

- **[OBS]** In a release, a failure at the entry leaves the volume
  unchanged. A failure in FAT1 leaves the clusters lost, still in use in
  both copies, or partly freed in FAT1 when the chain spans two sectors. A
  failure in FAT2 leaves FAT1 freed and FAT2 behind it.
- **[OBS]** Before this round, the same release failures left the entry
  pointing at freed clusters. That was the «chain into a free cluster» of
  the first report.
- **[OBS]** The growth of `H9A.TXT` keeps `tamano` at the entry and in
  FAT2. The link from its old last cluster is written in FAT1 before the
  entry, as the allocation order requires. Its size is then shorter than
  its chain. Reading tolerates that, and writing gives `CORRUPT`.

## 4b. FAT1 and FAT2 that differ (item 2d)

`copias_distintas` in `test_fat16_escritura.c` checks three states.

1. **Clusters 17 and 18 free in FAT1 but chained in FAT2.** A release
   stopped between the two copies leaves this state.
   - Lookup and read do not use FAT2, and they are unchanged.
   - The free space counts FAT1 only, so the two clusters count as free.
   - An allocation whose first fit is 17 gives `CORRUPT` and writes
     nothing. Both a growth by `DosWrite` and a create with `cbFile` 1 do
     this. The create is undone: its entry is removed.
   - An empty file can still be created, because it needs no cluster.
   - A file whose own chain agrees can still be released. Its clusters
     come before 17, so first fit takes them next, and allocation works
     again.
   - The checker reports `copias` until the volume is repaired.
2. **Cluster 17 used in FAT1, lost, and free in FAT2.** An allocation
   stopped after FAT1 leaves this state.
   - Allocation skips 17 and takes 18.
   - The checker reports `copias` and 1 lost cluster.
3. **The chain of a file differs.** `VARIOS.TXT` links to 17 in FAT1 only.
   - Read follows FAT1 and stops at the size.
   - Writing, replacing and `quitar` of that file give `CORRUPT` and
     write nothing.

**[INF]** So after a failed release, os2sel4 refuses allocation where
first fit meets the mismatch, until the volume is repaired. Lookup, read,
creation of empty files and other releases keep working. No automatic
repair is done (D-323).

## 5. Lack of space in a later chunk (item 3)

- **[OBS]** The path of D-255 (5) in `files_escribir` now answers
  `NO_MEMORY`. It is reached when another thread moves the shared position
  past the reservation, and the free space does not cover the rest.
  `files.h`, `lib/files/README.md` and the test `limite_documentado` of
  `test_files.c` changed with it.
- **[OBS]** Only a later chunk reaches that path, because the first chunk
  reserves the whole call. So the path cannot answer the first chunk.
- **[OBS]** Both paths are tested, in the LFS and through `DosWrite`:
  - `crecer`: `espacio` case b, and `sin_espacio_crecer` in
    `test_doswrite_fat.c`;
  - D-255 (5): the new block at the end of `espacio`, and
    `sin_espacio_d255_5`.
- **[OBS]** This corrects section 2 of the first report. A later chunk
  without space no longer ends in `IO_ERROR`.

## 6. `pcbActual` on a partial transfer (item 4)

- **[OBS]** The 1024 of the first report was **never** `pcbActual`. It was
  the sum that the test helper `escribir_p` adds up from the bytes
  `files_escribir` returns for each chunk. The monitor was not in that
  test. The first report called it `pcbActual` by mistake, and so did the
  `api/doscalls.toml` comment and the `docs/fuentes.md` row. All three are
  corrected.
- **[OBS] The rule.**
  - D-128 and D-224 (3): with a status other than `OK`, the monitor writes
    no output, even when earlier chunks completed.
  - The precision of D-128 of 12 November 2026 adds an exception. An
    output with `on_error` gets a fixed value, but only for the listed
    APIRET. For `pcbActual` that list is 5 and 109.
  - So with 26, 29 or 112, `pcbActual` keeps the value the guest had.
- **[OBS] Test of the full propagation.** `test/files/test_doswrite_fat.c`
  uses the `gen_dispatch.c` that `stubgen` generates from the real
  `DOSCALLS` map, the fakes of `test/host/`, and the LFS with `fat16.c` on
  the template behind the fake transport. Before each call the guest
  holds 0xEEEEEEEE in `pcbActual`. The call is 40 000 bytes in three chunks
  through the window. Results: 100 checks, 0 failures.

| Case | APIRET | `pcbActual` | Chunks sent | Position after the call |
| --- | --- | --- | --- | --- |
| Complete | 0 | 40 000 | 3 | 40 000 |
| Does not fit, D-255 (1) | 0 | 0 | 1 | 0 |
| Later chunk, `crecer` without clusters | 112 | 0xEEEEEEEE | 3 | 32 768 |
| Later chunk, D-255 (5) | 112 | 0xEEEEEEEE | 2 | 200 000 |
| Device failure in the 3rd chunk | 29 | 0xEEEEEEEE | 3 | 32 768 |
| Corrupt chain in the 1st chunk | 26 | 0xEEEEEEEE | 1 | 0 |
| Corrupt chain in the 2nd chunk | 26 | 0xEEEEEEEE | 2 | 16 384 |

- In the D-255 (5) case, another thread moved the position to 200 000.
- **[INF]** The responder of the test does what the generated demultiplexer
  of the files server does for `io.write`: it reads the window or the
  message, then calls `files_escribir`. The demultiplexer itself is not
  linked. Its code is the one that `test/host/` and the S11 and S12
  runs already exercise.

## 7. Open question: `pcbActual` with `CORRUPT`

D-334 (13) says that on `CORRUPT` «`pcbActual` is 0». In the LFS the chunk
reports 0 bytes, so that holds there. Through the generated `DosWrite`, it
does not hold. `pcbActual` keeps the value the guest had, because 26 is
not in its `on_error` list. The same is true of 112 and 29.

- **(a) Read D-334 (13) as the byte count of the LFS, and leave
  `pcbActual` unwritten.** I recommend this, because it follows D-224 (3)
  and the D-128 rule that `on_error` lists only observed codes.
- **(b) Add 26, and 112 if wanted, to the `on_error` list of `pcbActual`.**
  The guest would get 0. This needs a new precision of D-128, because no
  ArcaOS observation exists for these codes.

I changed nothing in the map. The tests check the current behaviour, (a).

## 8. The slack of the last cluster (item 5; D-334, 16)

- **[OBS]** The reservations of D-255 (3) are unchanged. The free space is
  still the free clusters times 2048 bytes. With no free cluster, a growth
  that fits in the slack of the last cluster is refused as D-255 (1), with
  0 bytes. The tests `espacio` case c and `bordes` keep that behaviour.
  The row «H9c R2: rules of writing» of `docs/fuentes.md` records it as
  technical debt and as a possible, unconfirmed compatibility difference.
- **[UNK]** Whether ArcaOS accepts that growth.

### Probe case for R3 (design only; it runs in the ArcaOS session of R3)

The case needs no extra session. It is one more step of the R3 probe
program, run on its own copy of the H9 template, after the other cases.

1. Create `HOLGURA.TXT` and write 100 bytes. The file then has one cluster
   with 1948 bytes of slack.
2. Read the free units with `DosQueryFSInfo`, level 1. Create `LLENO.DAT`
   with `cbFile` equal to all free units times the bytes per unit. Check
   with `DosQueryFSInfo` that 0 units are free. If 0 units are not free,
   the case is recorded as «volume not full», and nothing more is
   concluded.
3. On `HOLGURA.TXT`, move to 100 and call `DosWrite` with 1000 bytes. This
   growth stays inside the last cluster. Record the APIRET, `pcbActual`,
   the size from `DosQueryFileInfo` and the free units.
4. Move to the end and call `DosWrite` with 2000 bytes. This growth crosses
   into a new cluster. Record the same values. This is the 112 case of
   D-334 (14) against ArcaOS.
5. Write the results to the system drive, not to `E:`, because `E:` is
   full. Then run `CHKDSK E:` and extract the image, as in R1.

The expected os2sel4 result is that step 3 gives APIRET 0 with
`pcbActual` 0, and the file does not change. If ArcaOS gives
`pcbActual` 1000, the difference is confirmed, and the decision is the
architect's. Step 4 is already decided for os2sel4: D-255 (1) gives 0 and
`pcbActual` 0, because the whole write does not fit.

## 9. Unconfirmed name choices (item 6)

- **[OBS]** The row «H9c R2: rules of writing» of `docs/fuentes.md` now
  lists two choices under «Choices without an observation
  (unconfirmed)»:
  - a first byte 0x20 gives `INVALID_NAME` (123). `fatspec.pdf` p. 24
    forbids that byte in `DIR_Name[0]`, but the APIRET was not observed;
  - more than one final dot gives `INVALID_NAME` (123).

## 10. SQ mutation of `lib/files`

- **[OBS]** `scripts/mutar.sh --solo lib/files` ran on `c336895`, with
  fresh coverage. The coverage of the first round was moved to
  `out/cobertura-antes-h9c-r2b/` first. The result
  (`mutacion-files.txt`): 391 killed, 53 survivors, 21 invalid and 80
  without coverage, a score of 88.1 %. The first round also had 88.1 %,
  with 394 killed and 20 invalid.
- **[OBS]** The survivors of `fat16.c` are the same 18 as in the first
  round, section 7 of `../README.md`. Two of them moved with `quitar`: 870
  and 880 are now 878 and 888. No mutant of the new release order and no
  mutant of the `NO_MEMORY` of D-255 (5) survives.

## 11. Closing

- **[OBS] Baselines.** `out/baseline-H9c-R2/` is the baseline of the first
  round. Before any change of this round I also kept
  `out/baseline-H9c-R2b/`, a copy of `out/ci/serial/` from the green run on
  `98cbbc6`.
- **[OBS] `scripts/ci.sh`** was green before the commit `c336895`.
- **[OBS] `scripts/ci.sh --run`** on `c336895` gives `ci: OK`
  (`ci-run-cierre.txt`):
  - 31 of 31 host test sets passed under ASan and UBSan;
  - the analysis and the architecture check reported 0 new findings;
  - the runs in A (QEMU) and B (Fusion) passed.
  The ArcaOS VM was powered off, and `VBoxManage list runningvms` listed
  no VM.
- **[OBS] Comparison with `out/baseline-H9c-R2b/`**
  (`compare-baseline-r2b-resumen.txt`). Of 92 files, 86 are equal. h9b
  and h9bn are equal in COM1 and COM2. The other 6 are the timing
  variations of earlier rounds:
  - `A-h6s.com1` and `B-h6s.com1`: one output is an exact prefix of the
    other, and the difference is redraws only;
  - `A-h9a.com2` and `B-h9a.com2`: the TSC frequency, the cycles of
    `H9A medida` and the run identifier `id=`;
  - `B-h6b.com2`: the TSC frequency and the ns of `monitor: ldt cerrojo`;
  - `B-h6bk.com2`: the TSC frequency and the timestamps of the
    `S0 VIOKBD` lines.
- **[OBS] Comparison with `out/baseline-H9c-R2/`**
  (`compare-baseline-resumen.txt`). The same 6 files differ, plus
  `A-h9bn.com2` and `B-h9bn.com2`. Those two differ only in the `ip=` of
  the deliberate fault, as explained in section 8 of the first report.
- **[OBS]** No COM1 of the existing images changed. The server still
  mounts the disk read-only (D-334, 12).
- **Outside this round.** These were not touched:
  - the images `h9c` and `h9cn`, the ArcaOS sessions and the production
    `servers.toml`;
  - extended attributes, subdirectories, journaling, automatic recovery
    and the reservations of D-255 (3).

## 12. Evidence in this directory

| File | Content |
| --- | --- |
| `test-files.txt` | `make -C test/files run` on `c336895`: the 74 failure lines, `copias_distintas`, `espacio` and the facade test |
| `mutacion-files.txt` | `scripts/mutar.sh --solo lib/files` on `c336895` |
| `ci-run-cierre.txt` | `scripts/ci.sh --run` |
| `compare-baseline-resumen.txt` | The comparison with `out/baseline-H9c-R2/` |
| `compare-baseline-r2b-resumen.txt` | The comparison with `out/baseline-H9c-R2b/`, the outputs of `98cbbc6` |
