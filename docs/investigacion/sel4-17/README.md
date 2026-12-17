# Migration of seL4 16.0.0 to 17.0.0 (D-342): evidence

Summary: `scripts/ci.sh --run --limpio` with seL4 17.0.0 passed every step
at the first attempt. Its logs differ from the M0 baseline only in the
version marker of `S1 OK` and in the known variations. Commit 2 changed no
binary; the ISO files differ only in the dates derived from the commit time.

- Decision: D-342 (`docs/decisiones.md`). Evidence kept according to D-293.
- Commits: `11a261c` (incidents before the migration), `90053a7`
  (submodules and `toolchain.lock`), `5a9bf75` (decision text, versions in
  documentation and comments).
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]**
  is what I infer; **[UNK]** is what I do not know.
- In the process lists of `s6b/carga-sel4-17.txt`, `m2/carga-por-prueba.txt`
  and `s6b/medir-s6b.sh`, the home directory is written as `~`. Nothing else
  was edited; the COM logs are copied byte for byte.

## 1. M0: baseline with seL4 16.0.0

- **[OBS]** Two runs of `scripts/ci.sh --run --limpio` on `ffd9d28` with
  16.0.0 failed, each in a different test:
  - `m0-intento1/`: `run-B` failed in `test-s6b`. `DosSleep(50)` of
    `TIEMPOS.EXE` gave `dif=496` ms instead of 93 (`B-s6b.com1.log`).
    One boot only: the `*.intento1` files of the run were a re-read of the
    same boot (I-9). Incident I-8.
  - `m0-intento2/`: `run-A` failed in `test-h6s` (A): five lines
    «consola: espera del transmisor agotada en text.write_cells» with
    `us=10000` to `10004`, and «H6S FALLA text.write_cells 0xd»
    (`A-h6s.com2.log`). Incident I-2.
- **[OBS]** With the approval of the user, M0 is `out/baseline-mant2b-H9/`,
  the green `scripts/ci.sh --run` of `d9f04d2`; `nota-M0.txt` gives the
  reasons, the changes between `d9f04d2` and `ffd9d28`, the exception of the
  FAT16 checker and the fields with known variation.

## 2. M2: seL4 17.0.0

- **[OBS]** `m2/ci-salida.txt`: every step green at the first attempt on
  `11a261c` with the submodules and `toolchain.lock` of commit 1, not yet
  committed (`m2/contexto.txt`). The 49 COM2 logs show
  `S1 OK … seL4=17.0.0`.
- **[OBS]** The compiler warnings are the same as with 16.0.0 in a clean
  build: 16 in A and 38 in B, all of them the RWX segment warning of `ld`.
- **[OBS]** `m2/compare-baseline-resumen.txt` (lines cut to 300
  characters): 51 of 98 files differ. `m2/compare-baseline-sin-marcador-resumen.txt`
  is the same comparison with `seL4=16.0.0` replaced by `seL4=17.0.0` in the
  baseline: 7 files differ. 44 files differ only in the marker: 49 COM2
  logs, minus the 5 that also have other differences.
  The 7 are the known variations of sections 5 and 7 of `nota-M0.txt`:
  `A-h6s.com1.log` and `B-h6s.com1.log` (redraw stream), `B-h7.com2.log`
  (`objetos=`), `A-h9a.com2.log` and `B-h9a.com2.log` (`ciclos=` and `id=`),
  `B-h6b.com2.log` (`ns=`) and `B-h6bk.com2.log` (time bytes of the
  KBDKEYINFO).
- **[OBS]** `B-h6s.com1.log` was added to the known variations on
  16 December 2026, with the approval of the user (section 7 of
  `nota-M0.txt`). Its `H6S med` lines with `redibujos=` are dropped by
  `scripts/compare-baseline.py` (line 284; D-271, 7), so `B-h6s.com2.log`
  compares equal.
- **[OBS]** `m2/carga-por-prueba.txt`: the 1-minute load of the host at
  the start of each test went from 3.26 (`B-sm`) to 13.70 (`A-s7`).

## 3. Ten boots of `test-s6b` (B) with each version

`s6b/medir-s6b.sh` boots `scripts/test-s6b.sh B` ten times with the same
image, checks its SHA-256 before each boot and records the state of the
host before and after.

| Version | Boots | Failures | `dif` of `sleep50` | 1-minute load |
| --- | --- | --- | --- | --- |
| 16.0.0 | 10 | 0 | 93 ms in all | 2.63 to 4.33 |
| 17.0.0 | 10 | 0 | 93 ms in all | 3.48 to 4.21 |

- **[OBS]** `s6b/resumen-sel4-16.txt` and `s6b/resumen-sel4-17.txt`: the
  results. `s6b/carga-sel4-16.txt` and `s6b/carga-sel4-17.txt`: the load,
  the processes and the VMs before and after each boot.
  `s6b/sha256-sel4-16.txt` (the image of the failed M0 run, the same as
  `m0-intento1/sha256-B-s6b.txt`) and `s6b/sha256-sel4-17.txt` (the image
  of M2): no boot found a different hash.
- **[OBS]** In every boot, ArcaOS in VirtualBox was in `poweroff` and
  `vmrun list` gave 0 VMs of Fusion.
- **[OBS]** A VM of the Apple Virtualization framework was running during
  all these runs, also during the failure of M0. Its process,
  `com.apple.Virtualization.VirtualMachine`, appears in
  `m2/carga-por-prueba.txt` and in `m0-intento2/carga-antes.txt`; on
  17 December 2026 `ps` gave its start as 15 December 2026, 18:40, before
  the failure of M0 (16 December, 00:16). Those checks looked only at
  VirtualBox and Fusion, so I-8 said that no other VM was running.
- **[INF]** That VM is the one of Docker Desktop, which runs the build
  container. It was also running during the 20 boots without failure.
- **[INF]** Twenty boots without failure do not show that the rate of I-8
  changed with 17.0.0; it is a rare event in both versions.

## 4. Images before and after commit 2

- **[OBS]** `m2/sha256-imagenes-antes-commit2.txt` (build of M2) and
  `m2/sha256-imagenes-despues-commit2.txt` (build of `scripts/ci.sh` with
  the changes of commit 2, `m2/ci-antes-commit2.txt`): 364 files. Every
  `kernel.elf`, `kernel.elf32`, `roottask.elf`, `.EXE` and `.DLL` is
  identical. 38 of the 40 ISO files differ. `B-h8` and `B-h9` are equal
  because `scripts/ci.sh` does not rebuild them.
- **[OBS]** `scripts/build.sh:343-352` takes `SOURCE_DATE_EPOCH` from the
  time of the last commit, and the dates and the UUID of the ISO derive
  from it. The ISO of `B-s6b`, rebuilt from the same binaries with the epoch
  of `11a261c`, has the hash of M2; with the epoch of `90053a7` it has the
  hash after commit 2 (`m2/iso-check-sha256.txt`).
- **[INF]** The other 37 ISO files differ for the same cause; they were not
  reproduced one by one.
- With the approval of the user, the logs of M2 are the baseline of
  17.0.0 (`nota-M3.txt`), without running `scripts/ci.sh --run` again.

## 5. Files

| File | Content |
| --- | --- |
| `nota-M0.txt`, `nota-M3.txt` | The notes of the M0 and M3 baselines (`out/`, not versioned) |
| `m0-intento1/` | Failed M0 run 1: `ci.sh` output, context, SHA-256 of `B-s6b`, its COM1 and COM2 |
| `m0-intento2/` | Failed M0 run 2: `ci.sh` output, context, load before and after, COM2 of `A-h6s` |
| `m2/` | The `ci.sh` output of M2, context, comparisons, SHA-256 of the images, load per test |
| `s6b/` | The two series of ten boots of `test-s6b` |
