# Second maintenance after H9: BUG-021 to BUG-024

Summary: four commits, one per bug, each with a regression test of its own
that fails without its fix and passes with it. The fixed checker and the
fixed validator give, on the images of R1 and R3 and on the archived
manifests of R3, the same results as before: the evidence of the closing
of H9c does not change. `scripts/ci.sh` passed before each commit, and
`scripts/ci.sh --run` passed on `d9f04d2` at the first attempt. No COM1
changed except the known redraw variance of h6s in B.

- Instruction of 15 December 2026, after the review of H9c
  (`docs/revision-bugs/h9c-2026-12-15.md` and its cards, read only; not
  modified, not committed). H10 stays paused.
- Code: `6974f68` (BUG-021), `e3453bb` (BUG-022), `7b68837` (BUG-023),
  `d9f04d2` (BUG-024). After the review of `822f91e`: `c6c5832` (BUG-023)
  and `9e99960` (tests of BUG-022); see section 9.
- Status: **correction after the review complete, for review** (section 9).
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]**
  is what I infer; **[UNK]** is what I do not know.
- No `.lock` file was active in `.git`, so nothing was renamed. The
  baseline `out/baseline-mant2-H9/` is a copy of `out/ci/serial` of the
  green `scripts/ci.sh --run` on `ad211d2` (the closing of the first
  maintenance), made before any change. Between `ad211d2` and `72a0de8`,
  the `HEAD` at the start, nothing changed outside `docs/` and
  `test/review/`.
- `docs/conocimiento/`, `docs/revision-bugs/` and `test/review/` were
  neither modified nor included. `test/review/h9c_fat16.c` and
  `h9c_manifiesto.py` were read as reference only. The tests below are my
  own.

## 1. BUG-021: a create at the end of the root (`6974f68`)

- **[OBS] Fix.** In `lib/files/fat16.c`, when `crear` takes the entry
  with `0x00` that ends the root and it is not the last entry of the root
  (511), it first writes `0x00` into byte 0 of the next entry, with the
  new function `write_end_mark`. That entry may be in the same sector or in
  the next one. Then it reads the sector of the new entry again and writes
  the entry. A failure of the first write leaves the disk unchanged. A
  failure of the second leaves the old end where it was, so the directory
  that a reader sees is the same as before.
- **[OBS] Test.** `end_mark_after_create` in
  `test/files/test_fat16_escritura.c`:
  - a residual entry `RESIDUO.TXT` after the end, in the same sector
    (entry 5) and in the next sector (entry 16, after 11 creates): it is
    `NOT_FOUND` before the create, after it and after a remount; the
    create takes two writes; the checker finds nothing;
  - a failure at write 1 and at write 2: `IO_ERROR`, the end still in
    entry 4, the FATs equal to the template, the checker clean, and after a
    remount neither name is found;
  - the last entry of the root: one write, as before.

  Without the fix: 14 failures (`bug021-antes.txt`). The residue is found
  after the create and after the remount, a create takes one write, and a
  failure at write 2 does not happen, because there is no write 2. With the
  fix: 157 109 checks and 0 failures (`bug021-despues.txt`).
- **[OBS] Two existing checks changed with the behaviour.** `orden` now
  expects two root writes for a create instead of one. `deshacer` now
  fails write 14 instead of 13, the same write as before, one later. Its
  old comment called that write «the first FAT1 write»; the count of
  `fallas` (`crear con cbFile 5000: 17 escrituras`, now 2 root writes, 12
  zero sectors, FAT1, FAT2 and the entry) shows it is the last zero
  sector, and the comment now says so.
- **[INF]** Every create at the end of the root now writes one more
  sector. On the template the next entry is already zero, so the bytes of
  the disk after a create are the same as before. The images h9c and h9cn
  record the SHA-256 of their disks after each boot; section 6 shows they
  did not change.

## 2. BUG-022: a failed read of FAT1 while counting the free space (`e3453bb`)

- **[OBS] Fix.**
  - `libre` of `lib/files/pfs.h` returns an `os_status` and gives the
    free bytes through an out parameter.
  - `fat16.c` returns the status of `fat_leer`, `IO_ERROR`, if a read of
    FAT1 fails. ram, bootfs and the read-only mode of `fat16.c` answer
    `OK`.
  - `files_libre` (`lib/files/files.h`) has the same shape and passes the
    status on.
  - `files_abrir` returns that status, instead of `NO_MEMORY`, when it
    checks `cbFile` against the space. `files_escribir` returns it,
    instead of `OK` with 0 bytes, in the first chunk; in a later chunk it
    returns it instead of `NO_MEMORY`, after it releases the reservation.
  - Both functions count the space only when the file grows, as before,
    when `files_libre` was called only then or its result did not matter.
    So an overwrite does not read FAT1 now either.
- **[OBS] Test.** `free_space_read_failure` in
  `test/files/test_fat16_escritura.c`. A device fails every read of the
  first sector of FAT1. With it:
  - the first chunk of a write of 1 byte to a new file gives `IO_ERROR`,
    0 bytes, no write to the disk, no reservation and the position at 0;
    the PFS counts the failure;
  - a create with `cbFile` 1 gives `IO_ERROR`, no write and no entry.

  The same scenario with no free cluster and a working device keeps
  D-255 (1) and D-334 (14): the write gives `OK` with 0 bytes and the
  create gives `NO_MEMORY`. The existing test `espacio` still covers the
  later chunks.
- **[OBS] Without the fix.** The test does not compile against the old
  signatures. So I compiled it against the code of `6974f68` (BUG-021, before BUG-022) with the
  three calls of the old interface adapted, in a copy outside the
  repository (`bug022-adaptacion.diff`). It gives 2 failures
  (`bug022-antes.txt`): the write gives `OK` instead of `IO_ERROR`, and
  the create gives `NO_MEMORY` (1) instead of `IO_ERROR` (13), as the card
  says. With the fix: 157 150 checks and 0 failures
  (`bug022-despues.txt`).
- **[OBS]** The host tests of `test/files` read `files_libre` through a
  helper, `free_bytes`, that checks `OK`. The fake PFS of
  `primer_trozo_sin_clusteres` has the new signature.

## 3. BUG-023: a subdirectory without «.» and «..» (`7b68837`)

- **[OBS] Fix.** In `entradas` of `test/comprobador/comprobador.c`, the
  first two entries of a subdirectory are checked first, before an end
  of directory, a free entry (`0xE5`) or a long-name entry is accepted.
  An entry that is not «.» (or «..») with the directory bit and the right
  cluster is a finding of type `COMP_ENTRADA`. So a subdirectory whose
  first entry is `0x00` gives two findings, one for each missing entry.
  The check of the reserved attribute bits, which ran before for these two
  entries, stays for them.
- **[OBS] Test.** `subdirectory_without_dots` in
  `test/comprobador/test_comprobador.c`, on a subdirectory at cluster 17:
  - the control, with «.» and «..»: 0 findings;
  - the cluster all zero, the second case of the card: 2 findings;
  - «.» alone: 1 finding; «.» deleted (`0xE5`) with «..»: 1 finding.

  Without the fix: 6 failures, 0 findings in the three wrong cases
  (`bug023-antes.txt`). With the fix: 77 checks and 0 failures
  (`bug023-despues.txt`).
- **[OBS]** The checker still includes and links nothing of `lib/` (the
  check `independencia` of its Makefile).

## 4. BUG-024: «inicio» first and «fin» last in the H9c validator (`d9f04d2`)

- **[OBS] Fix.** In `scripts/h9c.py`, `completo` now requires that the
  first line with the prefix is «inicio» and the last one is «fin». Then,
  as before, the count of «fin» must equal the lines and no case may
  repeat. The filter of the lines moved to `manifest_lines`, which `leer`
  and `completo` share. `leer` returns what it returned before, so the
  reading of the oracle does not change.
- **[OBS] Test.** The class `Framing` in
  `test/host/test_h9c_contraste.py`, on a manifest of disk X: the control
  passes; without «inicio» (count adjusted) and with the case after «fin»
  (count unchanged) the command fails with `FALLA`. Without the fix both
  wrong cases exit with 0 (`bug024-antes.txt`); with it the 5 tests of
  the file pass (`bug024-despues.txt`).
- **[INF]** `scripts/h9b_contrastar.py` has its own `completo` with the
  same gap. It also requires exactly 24 cases, which limits the gap. The
  instruction covers only `h9c.py`, so I did not change it.

## 5. Re-check on the host (item 5)

No VM was started. Evidence in `recheck/`.

- **[OBS] Checker.** I built the checker of `7b68837` and the one of
  `e3453bb` (before BUG-023) with the `cc` of macOS, as
  `scripts/h9c_correr.sh` does, and ran both on every image of R1 and R3
  still in `out/discos-h9c/` (`recheck-comprobador.txt`):
  - R1: `copia-af` (two images, the one of session 1 and the final one),
    `copia-g`, `copia-x` and `h9c-reconstruida`;
  - R3: `h9c-b`, `h9cn-a`, `h9cn-b`, `h9c-b-w` and `holgura`.

  Both give the same line on every image: 0 findings, except `copia-x`
  with 1, the prepared chain of copy X (`tamano=1`). `copia-af` has the
  subdirectory `H9CDIR`, and the fixed checker still finds nothing there.
  The SHA-256 of the R3 copies are those of `arcaos.md` of R3, except
  `holgura`, which ArcaOS wrote in session 5 (`bcc9bd18…`, as recorded)
  (`sha256-r1-r3.txt`).
- **[OBS]** The same holds for the 24 images of `out/discos-h9c/` written
  by the closing run of the first maintenance (`ad211d2`), checked before
  the closing run of this one (`recheck-comprobador-ultima-corrida.txt`).
  They include disk X, of which R3 kept no copy in `r3/`.
- **[OBS] Validator.** I ran `scripts/h9c.py` of `d9f04d2` and the one of
  `7b68837` on the archived manifests of R3
  (`docs/investigacion/h9/2026-12-14-h9c-r3/`): `w` on W, `x` on X, `os2`
  on OS/2 B, `nativo` on native A and on native B, `nativo` with
  `--os2-1/--os2-2` (native B against OS/2 B) and `iguales` for each boot.
  Every command exits with 0 with both versions, and the two outputs are
  identical (`validador-old.txt`, `validador-fixed.txt`): 269 lines
  `ok`, 24 `nota` and no `FALLA`. The outputs of `os2` and of `nativo` in A
  and B are also identical to the archived `contraste.txt` of R3.
- **[OBS]** Every archived manifest starts with «inicio» and ends with
  «fin». So **no result of the closing of H9c changes**.

## 6. Closing run

- **[OBS]** `scripts/ci.sh` passed before each commit (`ci-bug021.txt` to
  `ci-bug024.txt`).
- **[OBS]** `scripts/ci.sh --run` on `d9f04d2` passed every step at the
  first attempt: run-A in 145 s and run-B in 931 s (`ci-run.txt`). The
  VirtualBox VMs, ArcaOS included, were powered off.
- **[OBS]** In this run, h9c (template, W and X) and h9cn (A and B) left
  on their disks, before and after each boot, the same SHA-256 as in R3
  (`sha256-imagenes.txt` of each run in `out/corridas/`, against the files
  of the same name in `docs/investigacion/h9/2026-12-14-h9c-r3/`). So the
  extra write of BUG-021 leaves the same bytes.

## 7. Comparison with the baseline

`scripts/compare-baseline.py out/baseline-mant2-H9 out/ci/serial`
(`compare-baseline-resumen.txt`, lines cut at 300 characters) found 98
files and 6 differences.

| File | What differs | Reason |
| --- | --- | --- |
| `B-h6s.com1.log` | The new file is 29 824 bytes shorter, and it is a byte-for-byte prefix of the old one | Fewer redraws at the end; the known variance of h6s (R2 of H9c; the first maintenance saw the same 29 824 bytes the other way) |
| `B-h7.com2.log` | One line `os2: estadisticas`, after `WTOUCH.EXE` (pid 31) ends: `objetos=4,1` became `objetos=5,1` | See below |
| `A-h9a`, `B-h9a`, `B-h6b`, `B-h6bk` (COM2) | Measurements, the random run id of h9a, the ns of the LDT lock of h6b, the time bytes of `KBDKEYINFO` in h6bk | Variations seen in every comparison |

- **[OBS]** No other COM1 changed. h7 is not a new COM2 difference of the
  code: run alone three times right after the closing run, `scripts/test-h7.sh B`
  passed and gave `objetos=4,1` each time, as the baseline
  (`h7-sola.txt`). The value had been `4,1` in every baseline since H8 R2.
  The load average of the Mac was 12.0 when the closing run started.
- **[INF]** The line counts the used entries of the table of `objects`
  when the parent sees the end of the child. The extra entry is one that
  the end of pid 31 had not released yet; with the parent's end the count
  goes to 0 in both runs. No change of this maintenance reaches
  `objects` or the files of bootfs that `WTOUCH.EXE` opens. **[UNK]** Which
  entry it was: COM2 does not say.

## 8. Evidence in this directory

| File | Content |
| --- | --- |
| `bug021-antes.txt`, `bug021-despues.txt` | `test_fat16_escritura` without and with the fix of BUG-021 |
| `bug022-antes.txt`, `bug022-despues.txt`, `bug022-adaptacion.diff` | The same for BUG-022, and the adaptation of the test to the old interface |
| `bug023-antes.txt`, `bug023-despues.txt` | `test/comprobador` without and with the fix |
| `bug024-antes.txt`, `bug024-despues.txt` | `test_h9c_contraste.py` without and with the fix |
| `ci-bug021.txt` to `ci-bug024.txt` | `scripts/ci.sh` before each commit |
| `ci-run.txt`, `compare-baseline-resumen.txt` | The closing `scripts/ci.sh --run` and the comparison with the baseline |
| `h7-sola.txt` | h7 alone three times, the line that differed, and the load average around the closing run |
| `recheck/` | Item 5: the checker and the validator, old and fixed, on R1 and R3 |
| `revision/` | Section 9: the correction after the review |

## 9. Correction after the review

The review of `822f91e` (15 December 2026) accepted BUG-021, BUG-022 and
BUG-024. It found a regression in the fix of BUG-023 and asked for more
tests of BUG-023 and BUG-022. Evidence in `revision/`.

- **[OBS] Baseline.** `out/baseline-mant2b-H9/` is a copy of
  `out/ci/serial` of the green `scripts/ci.sh --run` on `d9f04d2`
  (section 6), made before any change. Between `d9f04d2` and `f0ebad0`,
  the `HEAD` at the start, only `docs/` changed. No `.lock` file was
  active in `.git`.

### 9.1 BUG-023: the volume label bit in «.» and «..» (`c6c5832`)

- **[OBS] Regression.** The block of `7b68837` required the directory bit
  (0x10) and checked the reserved bits (0xC0). A correct «.» or «..» with
  attribute 0x18 gave no finding. The checker of `e3453bb` gave one,
  through the branch of the volume label.
- **[OBS] Fix.** In `entradas` of `test/comprobador/comprobador.c`, the bit
  0x08 in one of the first two entries of a subdirectory is now a finding.
  It is the same finding as a wrong name, bit or cluster, so each entry
  gives at most one.
- **[OBS] Test.** `dot_entry_kinds` in
  `test/comprobador/test_comprobador.c`. In entry 0 and in entry 1 of the
  subdirectory, four cases give one finding each: a free entry (0xE5), a
  long-name entry (0x0F), a volume label (0x08), and «.» or «..» with 0x18.
  Two controls give no finding: 0xE5 and a long name after «..», and 0xE5,
  a long name and a valid label in the root. Long names are not
  implemented; the checker still skips them outside the first two entries.
  - With the checker of `7b68837`: 4 failures, the 0x18 case in both
    entries (`bug023b-antes.txt`).
  - With the fix: 98 checks and 0 failures (`bug023b-despues.txt`).
  - With the checker of `e3453bb`: 14 failures. The 0xE5 and long-name
    cases of both entries fail, and so do the cases of
    `subdirectory_without_dots`, which is the original BUG-023. The label
    and 0x18 cases pass, as the review says (`bug023b-e3453bb.txt`).

### 9.2 BUG-022: two more tests (`9e99960`)

No change to `lib/files`. `free_space_read_failure_later` in
`test/files/test_fat16_escritura.c` uses a device that fails every read of
one sector.

- **[OBS] a. A later chunk.** A call of 3 bytes to a new file, in chunks of
  1 and 2 bytes. The first chunk reserves 3 bytes and writes 1. The
  position then moves to 100, past the reservation, and the read of the
  first sector of FAT1 fails. The second chunk gives `IO_ERROR`, 0 bytes,
  0 bytes reserved on the volume, the position still at 100, and no write
  to the disk. The PFS counts the failure.
- **[OBS] b. An overwrite.** 10 bytes at 0 of `H9A.TXT`, a file of 40
  bytes whose chain is cluster 2, in the first sector of FAT1. The second
  sector of FAT1 fails. The test first shows that a count of the space
  reaches it: `files_libre` gives `IO_ERROR`. The overwrite gives `OK`, 10
  bytes, the position at 10, the size still 40, the data in cluster 2, and
  no failure counted by the PFS.
- **[OBS]** Both pass: 157 178 checks and 0 failures (`bug022b.txt`).

### 9.3 Re-check of the checker on R1 and R3

- **[OBS]** I built three checkers with the `cc` of macOS, as
  `scripts/h9c_correr.sh` does: the one of `e3453bb` (before BUG-023), the
  one of `7b68837`, and the fixed one. I ran them on the 28 images in
  `out/discos-h9c/`: the 10 of R1 and R3 listed in section 5 and the 18 of
  the last runs (`recheck-comprobador-mant2b.txt`).
- **[OBS]** The three checkers give the same line on every image. 24
  images have 0 findings. The other 4 are copies of disk X, which have 1
  finding each: the prepared chain (`tamano=1`).
- **[OBS]** The SHA-256 of the 10 images of R1 and R3 are the same as in
  section 5 (`sha256-r1-r3.txt`). **No result of the closing of H9c
  changes.**

### 9.4 Closing run and comparison

- **[OBS]** `scripts/ci.sh` passed before each commit (`ci-bug023b.txt`,
  `ci-bug022b.txt`). Before the run, the ArcaOS VM of VirtualBox was
  powered off and no VM of Fusion was running. The load average of the Mac
  was 11.9 at the start (`uptime-antes-run.txt`).
- **[OBS]** `scripts/ci.sh --run` on `9e99960` passed every step at the
  first attempt: run-A in 149 s and run-B in 914 s (`ci-run.txt`).
- **[OBS]** `scripts/compare-baseline.py out/baseline-mant2b-H9
  out/ci/serial` (`compare-baseline-resumen.txt`, lines cut at 300
  characters) found 6 files that differ:
  - `A-h6s.com1.log`: the new file is 178 944 bytes shorter, and it is a
    byte-for-byte prefix of the old one. It is the known redraw variance of
    h6s (R2 of H9c), this time in A. The COM1 of h6s in B is identical.
  - `B-h7.com2.log`: the line `os2: estadisticas` printed after the end of
    `WTOUCH.EXE` has `objetos=4,1`; the baseline has `objetos=5,1`. So the
    value of the earlier run (section 7) did not appear this time; this run
    gives the value that h7 gave when run alone.
  - `A-h9a`, `B-h9a`, `B-h6b` and `B-h6bk` (COM2): cycle and time
    measurements, the random run id of h9a, and the time bytes of
    KBDKEYINFO in h6bk. These differ in every comparison.
- **[OBS]** No other COM1 changed.
- **[OBS]** h7 has now run five times on code with the changes of this
  maintenance: the closing run of section 6, three runs alone (section 7)
  and this run. Only the first gave `objetos=5,1`.
- **[INF]** That supports the reading of section 7: the `5,1` was a
  snapshot taken before the end of the child released an object. It was
  not corrected, as the review asked.
- **[UNK]** Which object it was in the run with `5,1`.

### 9.5 Evidence in `revision/`

| File | Content |
| --- | --- |
| `bug023b-antes.txt`, `bug023b-despues.txt`, `bug023b-e3453bb.txt` | `test/comprobador` with the checker of `7b68837`, the fixed one and the one of `e3453bb` |
| `bug022b.txt` | `test_fat16_escritura` with the two new tests |
| `recheck-comprobador-mant2b.txt`, `sha256-r1-r3.txt` | The three checkers on the 28 images, and the SHA-256 of R1 and R3 |
| `ci-bug023b.txt`, `ci-bug022b.txt` | `scripts/ci.sh` before each commit |
| `ci-run.txt`, `uptime-antes-run.txt`, `compare-baseline-resumen.txt` | The closing `scripts/ci.sh --run`, the load before it, and the comparison with `out/baseline-mant2b-H9/` |
