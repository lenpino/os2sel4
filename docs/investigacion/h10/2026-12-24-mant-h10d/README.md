# Maintenance before H10e: the slack of the last cluster, and h10dn and h10de in ci.sh

Summary. Step 1 (`1c1554f`) makes the LFS reserve whole allocation units
declared by the PFS; only the expectations of the table of the spec
changed, and twelve mutants of `files.c` fail against the new tests. Step
2 (`0dd35cc`) puts `h10dn` and `h10de` in `scripts/ci.sh`. The closing is
green on the second attempt of `scripts/ci.sh --run`; the first failed on
a line of COM2 cut by a diagnostic of `time` (I-8), not on the change
(section 5.1). The work stops for review; H10e is not started.

Labels: [OBS] observed in a run or in the code (with its log or commit),
[INF] inferred, [UNK] not known. Requested in
`out/borrador-h10-2026-12-15/mant-h10e-claude-code.txt`; approved and
registered in `2bbc283` (`docs/specs/H10.md`, «Maintenance before H10e»).
Evidence in `evidencia/`.

## 1. Step 0: the baseline

[OBS] `out/baseline-H10-mant-h10d/` is a copy of the green closing run of
H10d d3 (`out/ci-d3-intento1`, code `3c560f8`), as the draft allows when
only documentation and comments changed since `3c560f8`. Its `commit.txt`
(`evidencia/baseline-commit.txt`) records why: `git diff 3c560f8 2bbc283`
without comment lines is empty for the `.c`, `.h`, `.toml` and `.py`
files; `out/gen` was identical after regenerating it; and no `__LINE__` nor
`assert` is used in `lib/consola` nor `servers/console`, so the shifted
lines reach no output.

## 2. Step 1: reservations in whole units

Commit `1c1554f`.

### 2.1. The code

- [OBS] `struct files_pfs` has a field `unit`, the bytes of the allocation
  unit: `bytes_por_cluster` in FAT16 (2048 in the template volume), 1 in
  `ram` (its limit counts bytes) and in `bootfs`. `files_montar` refuses 0
  with `OS_INVALID_ARGUMENT`. `libre` does not change.
- [OBS] One function of `lib/files/files.c`, `growth_space`, gives the
  space a growth from `antes` to `despues` bytes takes: units(`despues`)
  minus units(`antes`), both rounded up, times the unit; 0 if the file
  does not grow. It returns 0 (not representable) if the product
  overflows. A second function, `end_of`, gives the position plus a count,
  and 0 if the sum overflows.
- [OBS] The three users: the first chunk (with the total of the call),
  each later chunk (with its own count) and cbFile in `files_abrir`.
  With 0 units the free space is not asked. What cannot be represented
  does not fit (D-255, 1): the first chunk answers OK with 0 bytes, a
  later one NO_MEMORY, and cbFile NO_MEMORY.
- [OBS] `crecer` stays the authority: its NO_MEMORY handling (D-334, 14)
  is kept, and its comment now says that the PFS is the authority on the
  allocation.
- [OBS] `pfs.h` has a paragraph «Space» that separates what OS/2 PPC
  documents (the PFS reports its unit and free units, grows a file and
  answers `FS_ERONSPC`) from our policy (the reservation, in whole units,
  and its calculation), says that the rounding is provisional, for FAT16
  and `ram`, and that option B is not implemented. `files.h` says the same
  where it describes `reservado`, `files_reserva`, `files_montar`,
  `files_escribir`, `files_libre` and cbFile.

### 2.2. The expectations that changed

All are in the table of the spec; no other expectation changed.

- [OBS] `test_fat16_escritura`, `espacio` b and c: A reserves one cluster;
  B (2046 bytes) is refused with 0 bytes; A's second chunk writes its 2
  bytes; the file has 2049 bytes in clusters 2 and 17. Case c: without
  free clusters, 1 byte inside the last cluster is written, and a write of
  one cluster is refused.
- [OBS] `test_fat16_escritura`, the reservation after a first chunk: in
  the D-255 (5) case of `E.TXT`, `reservado` goes from 1 to 0. [INF] I
  also counted here `free_space_read_failure_later` a (line 1685 of the
  first run, `reservado` 2 to 0): the reservation of its first chunk is
  now a whole unit, used whole by the chunk, so the failure of the free
  space reaches the chunk through `crecer`; the comment of the test says
  so. This is my reading of the row «the reservation after a first
  chunk»; please confirm it.
- [OBS] `test_fat16_escritura`, `bordes`: the write inside the last
  cluster («mas») is now written.
- [OBS] `test_doswrite_fat`, `sin_espacio_crecer`: the other writer is
  refused; the late lack of space is kept with NO_MEMORY injected in the
  `crecer` of the PFS (above 32768 bytes): 112, `LLENO`, 32768.
- [OBS] h9c disk W (`scripts/h9c.py`, `esperado_w`): `w.holgura_dentro`
  writes its 1000 bytes and the file has 1100; `w.holgura_fuera` is still
  refused, now at 1100. [INF] The check of the image now maps `HOLGURA.TXT`
  to `w.holgura_fuera`, its last case, and no longer to
  `w.holgura_crear`: it follows from «the file has 1100». This is an
  interpretation; please confirm it.

### 2.3. The new tests

In `test/files/test_fat16_escritura.c`, after
`free_space_read_failure_later`, with wrappers of `libre`, `crecer` and
`escribir` installed on the PFS of the volume:

- `unit_arcaos`: ArcaOS k1, k2, k3 and k6 (LIB2.TXT, section 2.5).
- `unit_limits`: unit − 1, unit and unit + 1; 0 free units, exactly the
  units needed and one less; an empty file; a position past the end;
  cbFile in a new and in a replaced file.
- `unit_two_writers`: two writers of different files.
- `unit_same_file`: one handle and two handles; overlap, a growth the
  other already made, a position moved between chunks.
- `unit_release`: after the last chunk, an abandoned call, the end of the
  thread, the end of the process, failures of `libre`, `crecer` and
  `escribir`, and NO_MEMORY after an admitted reservation; after each,
  `reservado` is 0 and another writer (`others_can_use`) takes the space.
- `unit_overflow`: the sum, the rounding and the product.
- `unit_ram`: the same rules on `ram` (unit 1), and a mount with unit 0
  refused.

[OBS] Final run, without mutant: 157 505 checks, 0 failures
(`evidencia/mutantes/sin_mutante.txt`).

### 2.4. The mutants

[OBS] Each mutant changes one place of the committed `files.c`
(`evidencia/mutantes/mutar.py`); the run of `test_fat16_escritura` is in
`evidencia/mutantes/<mutant>.txt`, and `mapa.py` assigns each failing line
to its test function. The helper `others_can_use` prints the line of its
caller when it fails, so a failure inside it names the case. Lines are
those of `1c1554f`.

| Mutant | What it changes | Failures | Tests that detect it |
|---|---|---|---|
| `bytes` | reservation in bytes, not units | 45 | `espacio`, `bordes`, `free_space_read_failure_later`, `unit_arcaos`, `unit_limits`, `unit_two_writers`, `unit_same_file` |
| `sin_redondeo_antes` | the old size not rounded | 56 | `espacio`, `bordes`, `unit_arcaos`, `unit_limits`, `unit_two_writers`, `unit_same_file` |
| `sin_redondeo_despues` | the new size not rounded | 62 | 14 functions, among them `unit_arcaos`, `unit_limits`, `unit_overflow` |
| `suma_desborda` | no check of position + count | hangs | `unit_overflow` (time-out of 120 s) |
| `producto_desborda` | no check of units × unit | 9 | `unit_overflow` (lines 2211 to 2237) |
| `libera_libre` | no release when `libre` fails | 3 | `unit_release`, line 2136 |
| `libera_sin_memoria` | no release on NO_MEMORY of `crecer` | 4 | `unit_release`, line 2178; `primer_trozo_sin_clusteres` |
| `libera_falla_pfs` | no release when `crecer` or `escribir` fails | 9 | `unit_release`, lines 2164 and 2166; `espacio` |
| `libera_ultimo` | no release after the last chunk | 2 | `unit_same_file`, lines 2030 and 2031 |
| `libera_abandonada` | no release when a new call starts | 3 | `unit_release`, line 2115 |
| `libera_drenar` | no release at the end of the thread | 3 | `unit_release`, line 2121 |
| `libera_proceso` | no release at the end of the process | 3 | `unit_release`, line 2127 |

- [OBS] `suma_desborda` gives no failing line: the test does not end.
  Under `gdb` (stopped after 40 s), the stack was `fat_cargar` ←
  `fat_leer` ← `escribir` of `fat16.c` ← `files_escribir` ← `chunk` with
  `n=10, total=10` ← `unit_overflow`: the case of a position near
  2^64 plus 10 bytes. [INF] Without the check, the sum wraps to a small
  end, no space is asked, and the PFS is asked to write at a position near
  2^64, where it walks the chain of FAT entries for a very long time. The
  mutant is detected, but by a hang, not by a check.
- [OBS] `libera_ultimo` is not detected by the case «the last chunk» of
  `unit_release`. [INF] In a call of 2 units the last chunk takes the last
  unit of the reservation, so nothing is left to release; `unit_same_file`
  detects it because there the last chunk needs less than was reserved.
- [OBS] The first version of `unit_release` did not detect
  `libera_falla_pfs`: its failures of `crecer` and `escribir` were in the
  last chunk, where the reservation is already used up. The cases now use
  a call of 3 units and fail at the middle chunk (section 2.7).

### 2.5. The sources

[OBS] `docs/fuentes.md` has a new row: `os2powerpc/PHYFSREF.INF`
(`fs_volstat`, `toc:870` and `toc:873` to `toc:876`; `vn_grow`, `toc:279`
to `toc:287`; `vn_rdwr`, `toc:185` and `toc:186`, `FS_ERONSPC`), marked
as text not verified, and the ArcaOS observation (LIB2.TXT, lines 70 to 96
and 109 to 117 of
`docs/investigacion/h10/2026-12-21-pre-h10c-2/arcaos/salida/LIB2.TXT`).
[OBS] With the corpus `os2-library` I located `toc:280` (`vn_grow`,
«increases the size of a file by the value specified in the length
parameter») and `toc:870` (`fs_volstat`, the structure `fs_volstat_t`);
both are marked «unverified». The other nodes are cited as the spec cites
them. [UNK] Whether the LFS of PPC reserves space, and what it does in the
slack of the last unit: not found.

### 2.6. The READMEs

[OBS] `lib/files/README.md` (a paragraph after «Escritura (D-255)», and
the bullet of D-334, 14), `servers/files/README.md` (one sentence in
«Ventana») and `test/h9c/README.md` (a paragraph after `esperado_w`).
`test/h9c/h9cr3.c` does not change.

### 2.7. Every attempt of step 1

1. [OBS] First host run after the change (`evidencia/paso1-pruebas-files-1.txt`):
   17 failures in `test_fat16_escritura`, the expected ones of the table
   (`espacio` b and c, the first-chunk reservation, `bordes`).
2. [OBS] Second (`paso1-pruebas-files-2.txt`): `test_doswrite_fat` with 5
   failures, `sin_espacio_crecer` and the other writer; updated as the
   table says.
3. [OBS] Third (`paso1-pruebas-files-3.txt`): 0 failures, before the new
   tests.
4. [OBS] Fourth (`paso1-pruebas-files-4.txt`): 6 failures in my new tests,
   two mistakes of mine: `crecer_calls` counted the `crecer(0)` of the open
   of a new file (now reset after the open), and the abandoned call wrote
   at position BC and took a unit (now it seeks to 0 first).
5. [OBS] Fifth (`paso1-pruebas-files-5.txt`): every set of `test/files`
   with 0 failures.
6. [OBS] Mutants, first runs: the loop stopped twice on `suma_desborda`
   (a container ran 2 h 53 min); I stopped my two containers and added a
   time-out of 120 s. A first runner lost the failing lines (filtered
   through a pipe); `libera_proceso` did not compile twice (an unused
   variable, then a misleading indentation), fixed in `mutar.py`. A loop
   written in zsh did not split the list and ran no mutant; it was run
   again with bash. None of these touched the committed code; after each
   run `files.c` was restored and compared with `cmp`.
7. [OBS] The gap of `unit_release` for `libera_falla_pfs` (section 2.4),
   fixed in the test before the commit.
8. [OBS] `scripts/ci.sh` without `--run`, attempt 1
   (`paso1-ci-intento1.txt`): cppcheck, two new findings
   (`arrayIndexOutOfBounds`, `fs.ab[256]`, in `unit_overflow`): the loop
   that looks for the open file could end at 256. A check and a return
   were added. Attempt 2 (`paso1-ci-intento2.txt`): green.

## 3. Step 2: `h10dn` and `h10de` in `scripts/ci.sh`

Commit `0dd35cc`.

- [OBS] `h10dn` is in `VARIANTS_A`, `VARIANTS_B`, `TESTS_A` and `TESTS_B`;
  `h10de` in `VARIANTS_B` and `TESTS_B`. The comments of `run-A` and
  `run-B` name them and the exception (Spec H10, «Maintenance before
  H10e», section 2). Nothing else in `ci.sh` changes.
- [OBS] The texts that said `ci.sh` does not run them:
  `scripts/test-h10de.sh`, `scripts/test-h10dn.sh`,
  `test/h10de/README.md` and `test/h10dn/README.md`.
- [OBS] I-13 in `docs/incidencias.md`: the mitigation list notes that
  `h10dn` and `h10de` are in the lists of `ci.sh`.
- [OBS] `h10ds` stays out of `ci.sh`; `scripts/test-h10ds.sh` and
  `test/h10ds/README.md` still say so, and do not change.
- [OBS] `scripts/ci.sh` without `--run` (`paso2-ci.txt`): green, with the
  builds of `h10dn` in A and B and of `h10de` in B.

## 4. Before the closing

[OBS] VirtualBox: `ArcaOS 5.0.8` in `poweroff`. No orphan copy of Chrome.
Free disk: 22 GB before attempt 1, 24 GB before attempt 2, under the
30 GB of the rule; the user decided to run.

## 5. The closing

### 5.1. Attempt 1: red, h9cn in A

[OBS] `scripts/ci.sh --run` (`intento1-ci-salida.txt`,
`intento1-ci-resumen.txt`): host tests, builds, analysis and architecture
green; `run-A` failed at `test-h9cn.sh A` with «falta e.reemplazo_varios»;
`run-B` did not run.

[OBS] In COM2 of the first boot (`intento1-h9cn-A-serial-1-extracto.txt`)
the line of the probe is cut: `time` wrote
`time: medida tarde clase=irq_tardia retraso_us=72639 …` after the first
two characters «H9», and the rest of the line follows as
`CN e.reemplazo_varios … written=100 … sha256=de6d3b4f…`. The checker
looks for lines that start with `H9CN`, so the manifest had no
`e.reemplazo_varios` (`intento1-h9cn-A-resumen-1.txt`). The case itself
was right: `write=OK written=100` with the expected hash, and the host
checker found 0 findings on the image.

[INF] Two writers of COM2, the probe and `time` (the diagnostic of I-8,
«medida tarde»), interleaved inside a line. It is not related to the
change: `VARIOS.TXT` is replaced with 100 bytes, inside one unit. A line
of a probe had been cut like this before, on 18 December 2026 in
`test-h8t` in A: see I-8 in `docs/incidencias.md`, «The diagnosis can cut
a line of a probe» (`af171b0`), which records both cases.

### 5.2. Attempt 2: green

[OBS] `scripts/ci.sh --run` (`intento2-ci-salida.txt`,
`intento2-ci-resumen.txt`): `ci: OK`. `h10dn` 13 of 13 in A and in B,
`h10de` 52 of 52 in B (`cierre-h10dn-A-comprobacion.txt`,
`cierre-h10dn-B-comprobacion.txt`, `cierre-h10de-comprobacion.txt`).
Five warnings of I-8 («medida tarde», class `irq_tardia`) in `B-h10cn`,
`B-h10dc`, `B-h7` and twice `B-s12n`; warnings, not failures.

### 5.3. Comparison with the baseline

[OBS] `scripts/compare-baseline.py out/baseline-H10-mant-h10d/serial
out/ci/serial` compared 114 files: 107 are equal after the rules and 7
differ (`evidencia/cierre-baseline.txt`, the verdict of each file; the
whole output, 12 MB of time stamps of `B-h6bk`, stays in
`out/mant-cierre-baseline.txt`, not versioned). [OBS] The SHA-256 of that
whole output, checked on 25 December 2026, is
`c6a028e4b482fb0a7f79c617c340099629868c7da43455d525ce8ffcffe79c3e`.

- [OBS] Six are the categories known from d1, d2 and d3, with the same
  number of differing lines as in d3: `A-h6s.com1.log` (8) and
  `B-h6s.com1.log` (5); `A-h9a.com2.log` (19) and `B-h9a.com2.log` (20);
  `B-h6b.com2.log` (14); `B-h6bk.com2.log` (12 319).
- [OBS] `B-h10c.com1.log` (`cierre-baseline-dif-h10c.txt`): the last bytes
  of `info` of `a2.key` and `a3.key` and the `ms=` values of `H10LEE`
  differ. [INF] The same category as in d3 (times); in d3 three `ms=`
  values differed, here more of them.
- [OBS] Every file of the baseline has its counterpart. Eight files are
  new, without a baseline: `A-h10dn` (COM1, COM2), `B-h10dn` (COM1, COM2,
  VMware) and `B-h10de` (COM1, COM2, VMware), from step 2.
- [OBS] The serial logs of `h9c` and `h9cn` are equal to the baseline:
  the disk W runs keep their own logs. In disk W
  (`cierre-h9c-w-dif.txt`, the COM1 of `out/corridas/h9c/` on `3c560f8`
  against this run) only the two lines of the table differ:
  `w.holgura_dentro` `pcb=0x00000000 pos=100 size=100` before,
  `pcb=0x000003E8 pos=1100 size=1100` now; `w.holgura_fuera` refused
  (`pcb=0x00000000`) at 100 before and at 1100 now. The checker of the
  run accepted them (`cierre-h9c-w-resumen-1.txt`).

### 5.4. The host checker on the written images

[OBS] `out/herramientas/comprobador` (built from `test/comprobador/` by
`scripts/h9c_correr.sh`) on the 32 images `.img` written by attempt 2
(`evidencia/cierre-comprobador.txt`): 29 have 0 findings. The three of
disk X (`h9c-B-x-antes`, `-tras1` and the final one) have one finding,
`CORRUPTO.TXT: 3 clusters for 40 bytes`, the chain prepared before the
boot, as the test expects. Disk W ends full (`libres=0`) with 0 findings.
[OBS] `h10dn` and `h10de` write no disk image.

### 5.5. The SHA-256 of the binaries (D-293)

[OBS] `evidencia/cierre-sha256.txt` gives the SHA-256 of every binary that
attempt 2 used, computed on 25 December 2026 from what the run left, with
nothing rebuilt:

- `kernel.elf32` and `roottask.elf` of the 18 images of `TESTS_A`, and
  `kernel.elf32`, `roottask.elf` and `os2sel4.iso` of the 42 images of
  `TESTS_B`: 162 values. The guest programs go inside `roottask.elf`.
- The 30 guest programs and other files that the runs of attempt 2
  recorded in `out/corridas/*/sha256.txt` (`h7`, `h7b` and the images of
  H10, among them `H10DE.EXE` and `H10SH.EXE`).

[OBS] Attempt 2 ran from 18:54:15 to 19:57:40 of 24 December 2026. Every
one of the 162 files has a modification time between 19:08:05 and
19:16:03 of that day, within the builds of attempt 2, so none was rebuilt
afterwards and none is missing. The 86 values that the 25 runs of attempt
2 recorded in `out/corridas/*/sha256.txt` are equal to the files today;
`h8r3` and `h8r4` record `kernel.elf32` and `roottask.elf` without their
directory, and they are those of `out/A-h8v` and `out/A-h8t`.

## 6. What needs review

1. Two interpretations of the table: `free_space_read_failure_later` a
   counted as «the reservation after a first chunk» (section 2.2), and the
   image check of `HOLGURA.TXT` against `w.holgura_fuera` (section 2.2).
2. The cut line of attempt 1 (section 5.1): a form of I-8 that can make a
   probe fail. I did not change I-8 nor the probe. Since `af171b0`, I-8
   records it with the earlier case of 18 December 2026.
3. `suma_desborda` is detected only by a hang (section 2.4): the FAT16 PFS
   walks for a very long time when asked to write near 2^64. The LFS now
   never asks it; I did not change the PFS.
4. The comparison is versioned as one verdict per file, not as the 12 MB
   output that d3 versioned (section 5.3).

H10e is not started.
