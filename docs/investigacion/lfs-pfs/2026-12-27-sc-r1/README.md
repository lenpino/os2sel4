# Spec SC, R1: measurements before the change

27 December 2026. Spec: `docs/specs/SC.md`, section 6. Commits `91f5af9` and
`e546614`; every measurement and the closing run are of `e546614`. `lib/files`
is unchanged.

**Marks.** [OBS] counted or measured; [INF] inferred; [UNK] not known.

**Summary.** The sector counts are those of the spec, and the measured times
agree with its calculated ones. The closing run is green, with the same disk
images as the closings of H10. In B, the time of a read depends on whether it
comes before or after a stop of the guest at about 13 s (section 5), so R4
cannot compare all the requests of B directly.

## 1. Environment

Intel i5-10600 at 3.30 GHz, 32 GB, macOS 26.7.3, AC power. A: QEMU 9.2.3 with
hvf. B: VMware Fusion, `vmrun` 1.17.0.25689522. No VirtualBox VM was running.
The load average was 10.8 at the start, just after the static analysis, and 2.3
at the end.

## 2. Sectors, in the host

[OBS] `test/files/test_fat16_sectors.c` counts reads and writes by region for
nine requests, with the first free cluster at 17 and at 60 000. The counts of the
requests of table 2.2 of the spec are exactly those of the table.

## 3. Time, in A and B

[OBS] `scripts/test-h9cm.sh`, five boots for each configuration and disk
(`evidencia/h9cm-*/`). Occupancy of `files`, in ms: the median of the request, or
of the total of the sequence, over the five boots. In parentheses, the
calculation of the spec. «Far» is the disk with the first free cluster at 60 000.

| Request | A | B |
| --- | --- | --- |
| First growing write of 512 bytes | 369.5 | 295.9 |
| Write of 512 bytes that takes a cluster, without the first | 365.9 (364.3) | 291.8 (307.3) |
| The same, far | 692.0 (686.1) | 557.0 (579.1) |
| Write of 512 bytes inside the cluster | 14.0 (14.6) | 10.8 (12.0) |
| 120 writes of 512 bytes, total | 12 086 (12 105) | 9 567 (10 186) |
| The same, far | 21 932 (21 799) | 18 948 (18 376), with the stop |
| Write of 65 536 bytes, total | 750 (786) | 614 (646) |
| The same, far | 2 065 (2 079) | 1 782 (1 738) |
| Read 160 041 bytes by 440, total | 1 430 (1 423) | 1 650 (1 202), with the stop |
| The same, far | 1 431 (1 423) | 1 264 (1 202) |
| Read 3037 bytes by 440, total | 26.1 (26.1) | 23.0 (22.1) |
| List the root, total | 289 (286) | 254 (242) |
| 200 creations, total | 5 125 | 4 417 |

The 95th percentile and the maximum of each request are in the `resumen.txt` of
each directory. [OBS] The host checker found nothing in the 20 images written.
For each disk, the image is the same in the ten boots of A and B:
`6ec30721…` (template) and `5c276984…` (far).

## 4. Loads of programs, `h10am` in B

[OBS] Five boots, 155 loads (`evidencia/h10am/`): median of one load, 15 615 µs;
its reads, 13 768 µs. H10a had 18 630 µs and 15 924 µs. [UNK] The cause of the
difference with H10a. R4 compares with the values of today.

## 5. A stop of the guest in B

- [OBS] In the ten boots of B, about 12.8 s of accumulated work of `files` after
  the client starts, something takes much longer than usual. With the template
  it is one read, of 502 to 505 ms instead of 2 ms, and about 0.9 s more
  that the client sees outside `files`. In far they are two growing writes, with
  1.1 to 1.2 s more between them. A has nothing like it.
- [OBS] In the five boots with the template, `time` writes one line of late wait,
  with a delay of 502 to 504 ms and `edad_ms` 13 928 to 13 999. In far there is no
  such line.
- [OBS] With the template, the stop falls inside the read of 160 041 bytes. The
  reads before it take 1.92 to 1.94 ms on average; those after it, 4.39 to
  4.76 ms. In far, where the whole phase comes after the stop, they take 3.4 to
  3.6 ms. In A they take 3.9 to 4.0 ms all the time.
- [INF] It is the general stop of I-8 (`docs/incidencias.md`): same
  configuration, similar age, same delay in `time`. The difference between the
  reads before and after it fits a possibility that I-8 left open, a virtual clock
  that falls behind and then recovers. It does not show it: the reads may
  really be faster before the stop.
- [INF] It explains why seven reads of 3037 bytes take 13.8 ms in `h10am` and
  23.0 ms in `h9cm`: `h10am` makes them before the stop, and `h9cm` after it.
- [UNK] The origin of the stop. I-8 is not reopened here.

**Effect on R4.** After R2 and R3 the client will be faster, so requests that
today come after the stop will come before it, or the stop will fall inside
another phase. In B, a lower median in `h9cm` may then come from the clock and
not from the change, and a real loss may be hidden. A does not have this problem,
and the loads of `h10am` in B end before the stop.

## 6. Closing run

`scripts/ci.sh --run` on `e546614`, 14:00:24 to 14:58:25
(`evidencia/cierre/ci-salida.txt`, `ci-resumen.txt`).

- [OBS] Green: `test-host`, `build-A`, `build-B`, `analisis`, `arquitectura`,
  `run-A` and `run-B`.
- [OBS] **Disk images.** Those of `h9c`, `h9cn`, `h10b`, `h10t` and `h10` have the
  SHA-256 of the closings of H10 (`sha256-imagenes.txt`,
  `h10-sha256-disco.txt`). They do not vary between runs, so criterion 4 of
  the spec can be applied byte for byte.
- [OBS] **Serial output**, against `out/baseline-H10-e2` with
  `scripts/compare-baseline.py`: 122 files, 115 equal after the rules and 7
  differ (`baseline-veredictos.txt`). The same seven differed between the
  baselines of e1 and e2 of H10. Three are of COM1:
  - `A-h6s`: the length of the capture of the screen; one is the beginning of
    the other;
  - `B-h10c` and `B-h10de`: time stamps of keys and `ms=` values. With those
    fields masked, the files are equal.

  The other four, of COM2, differ in cycles, `ns=`, identifiers of the boot and
  time stamps. `B-h10.com1.log` has no counterpart in that baseline; it is empty,
  as in the closing of e2.
- [OBS] Four warnings of late wait: `B-h10dc`, `B-s12n` (twice) and `B-s6b`
  (`edad_ms` 12 447). In `B-s6b`, `DosSleep(50)` gave `dif=62`, which the checker
  admits. It is the third closing in a row with one in `B-s6b`.
- The baseline for R2 to R4 is `out/baseline-SC-R1` (not versioned).

**A mistake in the process.** `91f5af9` was committed although the analysis step
of `scripts/ci.sh` had failed, with one new warning of an infinite loop in
`test/h9cm/h9cmc.c`. `e546614` corrects it, without a new exception.

## 7. Not checked

- The cause of the stop in B, and whether the reads before it are faster or only
  look so.
- Any machine other than this one.
- `make -C test/files run` with the compiler of macOS. **Checked after this
  report** (27 December 2026): it already failed in `f208392`, before this spec,
  in a copy of that tree. Three causes, none of this round:
  `MAP_FIXED_NOREPLACE` does not exist in macOS (`test_doswrite_fat.c`), clang
  warns of the unused variable `suma` of the generated `gen_dispatch.c`, and it
  does not know `-fno-tree-loop-distribute-patterns` (target `autonomia`). It is
  recorded and not corrected; the project builds in the container, where it
  passes.
