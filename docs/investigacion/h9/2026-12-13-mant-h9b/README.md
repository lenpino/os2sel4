# Maintenance after H9b: BUG-017 to BUG-020

- Instruction: maintenance after H9b, approved by the promoter, before R1
  of H9c. Records: `docs/revision-bugs/h9a-h9b-2026-12-13.md` and its four
  component records (the promoter's work; not modified here).
- Date: 13 December 2026. Base: `eb0edcc`. Code: `dddcdb5`, `111eac7`,
  `4d25538`, `1895f47` and `3d6865f`.
- Status: **complete, for review.** Nothing remains to decide; R1 of H9c
  does not start until this is reviewed.
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]** is
  what I infer; **[UNK]** is what I do not know.

**Summary.** The four defects are fixed, each in its own commit with a
regression test that fails on the previous code. The two directed programs
of the review (`test/review/`) now return 0. `scripts/ci.sh --run` is green
on `3d6865f` at the second attempt; the first attempt failed by incidence
I-2, in an image that none of these fixes touches.

## 1. Commits, for closing the records

| Record | Commit | Files | Regression test | Fails on the previous code |
| --- | --- | --- | --- | --- |
| BUG-017 | `dddcdb5` | `servers/files/arch/x86_64/ata_pio.c`, `docs/fuentes.md` | `test/ata/test_ata.c` | **[OBS]** 31 failed checks of 769 |
| BUG-018 | `111eac7` | `scripts/h9a.py`, `scripts/test-h9a.sh` | `test/host/test_h9_verificadores.py`, class `Bug018` | **[OBS]** its 3 tests fail |
| BUG-020 | `4d25538` | `scripts/h9b_contrastar.py` | `test/host/test_h9_verificadores.py`, class `Bug020` | **[OBS]** its 3 tests fail (5 checks, with the subtests) |
| BUG-019 | `1895f47` | `lib/files/fat16.c`, `fat16.h` | `test/files/test_fat16.c`, `montaje` | **[OBS]** 3 failed checks of 505 |

`3d6865f` adds the ATA backend to the SQ mutation tool (section 6). To
show that each test fails on the previous code, I put the previous version
of the fixed file in place, ran the suite, and copied the fix back; the
counts above come from those runs.

## 2. BUG-017: the ATA Error register only with ERR

- **Rule.** ATA/ATAPI-6, 7.9.3: the Error register is valid when BSY and DRQ
  are clear and ERR is set. The row «Error register» of `docs/fuentes.md`
  cited 7.9; it now cites 7.9.3, and it says how `ata_pio.c` applies it.
- **Fix.** `fallo_dispositivo` reads the Error register and records
  `hay_error = 1` only when the status has ERR. With DF alone, the command
  still fails with `BLQ_ERROR_DISPOSITIVO`, the register is not read, and
  the record has `error = 0` and `hay_error = 0`.
- **FLUSH CACHE without a write cache.** The abort is accepted only with ABRT
  in the register and DF clear (`ata_pio.c`, D-331, 5). **[INF]** With DF
  alone the register now reads as 0, so the acceptance is as strict as
  before.
- **Tests** (`test/ata/test_ata.c`). The simulator counts the reads of the
  Error register. DF alone in each of these places reads it zero times and
  records `hay_error = 0`:
  - IDENTIFY;
  - DATOS and FIN of READ SECTORS and WRITE SECTORS, in the first and the
    second command of a request;
  - FLUSH CACHE.

  The case of the review (FLUSH CACHE with DF and the value ABRT in the
  register) is returned, and is not accepted as an abort. ERR with DF still
  reads the register. The old test `err_y_df_en_cada_etapa` expected the
  defect (`hay_error = 1` with DF) and now expects the rule.

## 3. BUG-018: the run identifier of H9a

- **Fix.**
  - `scripts/h9a.py serial` fails if the line `H9A arranque=` has no valid
    identifier: hexadecimal with bit 0 set, as the first boot takes it from
    the TSC.
  - `scripts/h9a.py imagen` refuses an empty or malformed `--id` with a
    `FALLA` line and code 1, not with an exception.
  - `scripts/test-h9a.sh` fails if either boot shows no identifier or if
    they differ. It always calls the image verifier with `--id`.
- **Tests** (`Bug018`):
  - The two tracked COM2 logs of H9a R3 in A pass. Each one without `id=`
    fails, as in `test/review/h9_validacion.py`.
  - `imagen` with `--id` `""`, `0x`, `36ec6128da0f` or `0xZZ` fails without
    a traceback.
- **[UNK] The wrapper on a VM.** `test-h9a.sh` needs a VM, so its rule is
  checked on the text of the script. This maintenance did not exercise it
  with an edited boot. `ci.sh --run` ran it unchanged on two real boots in A
  and B, and both passed.

## 4. BUG-020: one line per case in a manifest

- **Fix.** `leer_manifiesto` returns every case id in the order read.
  `completo`, used by `os2`, `nativo` and `todos`, writes one `FALLA` per
  repeated id. The loader of the ArcaOS oracle asserts that the oracle has
  no repeated id.
- **Tests** (`Bug020`), on the manifests of the closing run of H9b R3:
  - `os2`: a wrong line before the right one, after it, and two identical
    lines. Each fails and names the repeated case. A single wrong line
    fails, as before.
  - `nativo`: a repeated `3.falta`.
  - `todos`: a repeated case in the native manifest of B.
  - The controls pass.

## 5. BUG-019: the FAT type rule first

- **Fix.** `files_fat16_montar` applies its checks in this order:
  1. The checks that do not depend on the type: signature, jump, bytes per
     sector, sectors per cluster, reserved sectors, FATs, total, partition,
     FAT size and regions.
  2. The cluster count of `misc/fatspec.pdf`, p. 15: `FAT16_ES_FAT12` and
     `FAT16_ES_FAT32`.
  3. The checks of a FAT16 volume: `FAT16_RAIZ`, `FAT16_RAIZ_GRANDE`,
     `FAT16_FATSZ16` and `FAT16_FAT_CORTA`.

  `RootDirSectors` takes `BPB_RootEntCnt` as it is, so a count of 0 gives 0
  root sectors, as in the specification.
- **Tests** (`test/files/test_fat16.c`, `montaje`), over the template
  partition:
  - The FAT32 BPB of `test/review/h9_disco.c` (70 000 sectors, 32 reserved,
    two FATs of 600 sectors, one sector per cluster) gives `FAT16_ES_FAT32`
    with 68 768 clusters.
  - The same geometry with 512 root entries gives `FAT16_ES_FAT32` with
    68 736 clusters.
  - A FAT12 count with 0 root entries gives `FAT16_ES_FAT12`.
  - The FAT16 control mounts.
  - **[OBS]** The earlier mutations of every rule (root 0, 8, 513 and 528
    entries, the size of the FAT and the edges of the type rule) keep their
    reasons. The test of `montaje` passes them unchanged.

## 6. Mutation (policy of SQ)

- **[OBS] `lib/files`** (`mutacion-files.txt`): 293 mutants on covered
  lines, 240 killed, 41 survivors and 12 invalid; score 85.4 %, as in H9b
  R2. The 7 survivors of `fat16.c` are the same ones classified in the R2
  report (equivalent or unreachable), on lines shifted by 4 by the fix.
  None is on a line of the fix.
- **[OBS] `servers/files/ata_pio`**, a new module (`mutacion-ata.txt`): 34
  mutants, 28 killed, 2 survivors, 4 invalid and 4 without coverage; score
  93.3 %. Both survivors are on lines that the fix did not change, and both
  are equivalent:
  - `:185`, `n - hecho < ATA_MAX_SECTORES` to `<=`: with equal values both
    branches give 255.
  - `:257`, `d->sectores > ATA_LBA28_SECTORES` to `>=`: with equal values
    the cap gives the same value.
- **[INF] The new condition of BUG-017** (`estado & ATA_ERR`) is a bit test,
  and the mutator has no operator for it (REL, LIM, DEL, RET). The check
  that covers it is the regression test: undoing the fix gives 31 failures
  (section 1).

## 7. The directed programs of the review

**[OBS]** `test/review/h9_disco.c` and `test/review/h9_validacion.py`,
unchanged, run on `3d6865f` with the commands of the record
(`pruebas-dirigidas.txt`), both return 0:

- DF alone reads the register zero times with `hay_error=0`, and the ERR
  control reads it once.
- FAT32 mounts as reason 15.
- The H9a logs without an identifier fail.
- The duplicated H9b case fails.

On the reviewed code both returned 1 (the record).

## 8. Closing

- **[OBS] Baseline:** `out/baseline-mant-H9b/`, the 93 outputs of
  `out/ci/serial/` of the closing run of H9b R3 after its review (on
  `794de67`, `ci: OK`), copied before anything of this maintenance ran.
- **[OBS] First attempt** of `scripts/ci.sh --run` on `3d6865f` (13:42:49Z
  to 13:59:50Z). `test-host`, the builds, the analysis and the architecture
  check passed. `run-A` failed in `test-h6s` with 15 lines `consola: espera
  del transmisor agotada en text.write_cells` (`us=` from 10 000 to 10 010)
  and `H6S FALLA text.write_cells 0xd` (`ci-intento1.txt`,
  `ci-intento1-A-h6s.com2.log`).
  - This is incidence I-2 of `docs/incidencias.md`. I added this appearance
    there.
  - **[OBS]** The Mac had a high load: system processes at 60 to 70 % of
    CPU, 467 % in total.
  - **[INF]** The image `h6s` links none of the code of this maintenance.
- **[OBS] Second attempt** on the same commit (14:00:21Z to 14:32:08Z):
  `ci: OK` (`ci-run-cierre.txt`). `test-host` passed 30 of 30 sets. The
  analysis and the architecture check had 0 new findings. `run-A` and
  `run-B` passed.
- **[OBS] Comparison with the baseline** (`compare-baseline-resumen.txt`):
  of 92 files, 86 are equal, among them the outputs of h9b and h9bn, which
  now have a baseline. The other 6 are the accepted variations of the H9b
  rounds:
  - `A-h6s.com1` and `B-h6s.com1`: 2 and 3 redraws fewer, each one present
    as is in both outputs;
  - `B-h6bk.com2`: 104 `S0 VIOKBD` lines that differ only in bytes 6 and 7;
  - `B-h6b.com2`: the ns of `ldt cerrojo`;
  - `A-h9a.com2` and `B-h9a.com2`: the cycles and the run identifier of
    `h9a`.

  No other line differs.
- **[OBS]** The H9b contrast of the second attempt (`h9bn-B-contraste.txt`)
  has no `FALLA`. The disk image did not change in the runs of h9b and h9bn
  (their summaries in `out/corridas/`).

## 9. Evidence

| File | Content |
| --- | --- |
| `ci-run-cierre.txt` | Second attempt of `scripts/ci.sh --run` on `3d6865f`, `ci: OK` |
| `ci-intento1.txt`, `ci-intento1-A-h6s.com2.log` | First attempt: the summary, the end of `run-A.log` and COM2 of `test-h6s` in A (incidence I-2) |
| `compare-baseline-resumen.txt` | One line per file of the comparison with `out/baseline-mant-H9b/` |
| `mutacion-ata.txt`, `mutacion-files.txt` | `scripts/mutar.sh --solo servers/files/ata_pio` and `--solo lib/files` |
| `pruebas-dirigidas.txt` | The directed programs of `test/review/` on `3d6865f` |
| `h9bn-B-contraste.txt` | The contrast of the three H9b manifests in the second attempt |

The next step is R1 of H9c, after the review of this maintenance.
