# Spec SC, R4: measurements after the change, and closing

28 December 2026. Spec: `docs/specs/SC.md`, section 6. Before: R1
(`2026-12-27-sc-r1/`), of `e546614`. After: `26e6c63`, whose code and scripts are
those of `a97f01a` (R3).

**Marks.** [OBS] counted or measured; [INF] inferred; [UNK] not known.

**Summary.** In A, a 512-byte write that takes a cluster goes from 365.9 to 11.3 ms,
32 times less, and from 692.0 to 11.4 ms with the first free cluster at 60 000.
In B, a load of a program is faster by the two measures that exist: 15.6 to 2.2 ms by its
own clock readings, and 20.1 to 8.1 ms by the delay of the other process (section 4).
No measured request of A is slower. Criteria 1 to 4 and 6 are met; criterion 5 is an accepted
exception. All the boots ended and none was discarded.

## 1. Environment, and what differs from R1

Same machine, macOS 26.7.3, AC power, QEMU 9.2.3 with hvf, `vmrun`
1.17.0.25689522, the same scripts, clients and instrumentation. [OBS] The kernels of
`h9cm` in A and B, and of `h10am`, have the SHA-256 of R1; only `roottask.elf`, which
carries the servers, changes. The order was that of R1: A template, A far, B
template, B far, `h10am`; 08:26:50 to 08:31:18.

Differences [OBS]:

- The Mac was restarted on 27 December 2026 at 21:53, between R1 and R4.
- The load average was 2.8 at the start and 3.5 at the end. In R1 it was 10.8 and 2.3.
- A Java process of the user was running, with 90 to 99 % of one core in the samples taken
  before the measurement. It had started after the restart. [UNK] Whether one like it also ran
  during R1.
- About 2.2 GB of swap were in use. R1 did not record it.
- Free space: 27 824 084 KB at the start; the lowest was 27 809 372 KB.

No VM of VMware Fusion or VirtualBox was running at the start.

## 2. The first growing write

It pays the only scan of the mount, so it is reported apart. Occupancy of `files` in
ms, five boots; there is one sample for each boot, so the 95th percentile is the maximum.

| Configuration and disk | Median, R1 | R4 | Maximum, R1 | R4 |
| --- | --- | --- | --- | --- |
| A, template | 369.5 | 364.1 | 380.5 | 372.8 |
| A, far | 695.9 | 365.0 | 706.5 | 372.9 |
| B, template | 295.9 | **305.8** | 299.7 | **313.7** |
| B, far | 563.7 | 305.5 | 573.9 | 307.7 |

The spec calculates 291.6 ms in B for the 251 sectors of the scan alone.

### The one that got worse: B, template, 3.3 %

[OBS] It is the only median that got worse in the 76 comparisons of `h9cm` (19 phases in
A and B with the two disks, `evidencia/comparison.txt`), and it reads three sectors
less than before (253 and 256). The five values of R4 (303.9 to 313.7 ms) are all above
those of R1 (287.6 to 299.7 ms).

- [OBS] **It is not the stop of the guest.** In R4 no boot of B has one: `files` works 2.8 to
  2.9 s in the whole boot, no request takes more than 314 ms, and `time` writes no
  late wait. The stop of R1 came after about 12.8 s of work.
- [OBS] **The image of R1 is as slow today.** It was built again from `e546614`, with the
  same SHA-256, and alternated with that of R4 on the same day, five boots each
  time (`evidencia/control-B/`):

| Order | Image | First growing write, median | Range |
| --- | --- | --- | --- |
| 1 | R1 | 307.7 | 305.9 to 313.9 |
| 2 | R4 | 303.7 | 299.7 to 312.7 |
| 3 | R1 | 313.8 | 303.9 to 319.8 |
| 4 | R4 | 310.9 | 308.5 to 313.7 |

- [OBS] The image of R1 gives today medians 4 and 6 % above its own of 27 December, and
  the ranges of the two images overlap. The control does not show a loss that comes from
  the change.
- [UNK] **The cause is not determined.** The differences of section 1 are candidates, and
  none was isolated.

These 20 boots are only a control. They are not in any other figure.

## 3. The other requests

Occupancy of `files` for one request, in ms, five boots together.

### A, template

| Request | Median, R1 | R4 | P95, R1 | R4 | Maximum, R1 | R4 |
| --- | --- | --- | --- | --- | --- | --- |
| 512 bytes, takes a cluster, without the first | 365.9 | 11.34 | 371.1 | 12.28 | 435.6 | 12.95 |
| 512 bytes, inside the cluster | 12.58 | 5.69 | 14.49 | 7.38 | 15.19 | 8.30 |
| 65 536 bytes, each of its 4 requests | 102.9 | 95.25 | 453.9 | 97.22 | 454.0 | 97.36 |
| Open that creates | 9.01 | 4.86 | 9.11 | 4.94 | 9.11 | 4.94 |
| Open that finds | 1.36 | 0.007 | 1.43 | 0.008 | 1.43 | 0.008 |
| Read 160 041 bytes, each read of 440 | 4.12 | 1.37 | 4.31 | 1.51 | 5.45 | 1.97 |
| Read 3037 bytes, each read of 440 | 4.04 | 1.38 | 4.29 | 1.56 | 5.07 | 1.70 |
| 200 creations, each one | 25.25 | 2.88 | 41.51 | 4.11 | 94.79 | 10.32 |
| List the root, each entry | 1.38 | 0.001 | 1.47 | 0.001 | 2.12 | 0.002 |

### A, far

| Request | Median, R1 | R4 | P95, R1 | R4 | Maximum, R1 | R4 |
| --- | --- | --- | --- | --- | --- | --- |
| 512 bytes, takes a cluster, without the first | 692.0 | 11.37 | 701.9 | 11.99 | 705.9 | 54.44 |
| 512 bytes, inside the cluster | 12.67 | 5.73 | 14.68 | 7.40 | 64.62 | 7.98 |
| 65 536 bytes, each of its 4 requests | 432.7 | 95.11 | 779.7 | 98.12 | 784.7 | 108.6 |
| Open that creates | 8.99 | 4.63 | 9.13 | 4.72 | 9.13 | 4.72 |
| Open that finds | 1.34 | 0.006 | 1.43 | 0.008 | 1.43 | 0.008 |
| Read 160 041 bytes, each read of 440 | 4.13 | 1.35 | 4.32 | 1.50 | 5.74 | 2.14 |
| Read 3037 bytes, each read of 440 | 4.06 | 1.35 | 4.36 | 1.45 | 4.39 | 1.72 |
| 200 creations, each one | 25.40 | 2.88 | 41.74 | 4.17 | 68.76 | 4.89 |
| List the root, each entry | 1.39 | 0.001 | 1.55 | 0.001 | 2.08 | 0.002 |

### B, template

The clock of B advances in coarse steps (H9a R3, section 6), so these values are only
informative; the totals below are the figures for B.

| Request | Median, R1 | R4 | P95, R1 | R4 | Maximum, R1 | R4 |
| --- | --- | --- | --- | --- | --- | --- |
| 512 bytes, takes a cluster, without the first | 291.8 | 7.96 | 299.6 | 9.95 | 335.8 | 9.97 |
| 512 bytes, inside the cluster | 8.00 | 3.95 | 9.96 | 5.96 | 11.93 | 6.03 |
| 65 536 bytes, each of its 4 requests | 83.89 | 81.89 | 364.4 | 84.81 | 374.8 | 87.89 |
| Open that creates | 5.92 | 3.96 | 5.97 | 3.97 | 5.97 | 3.97 |
| Open that finds | 0.96 | 0.012 | 0.98 | 0.012 | 0.98 | 0.012 |
| Read 160 041 bytes, each read of 440 | 1.96 | 1.01 | 6.24 | 1.06 | 504.7 | 1.32 |
| Read 3037 bytes, each read of 440 | 3.55 | 1.01 | 3.71 | 1.06 | 3.96 | 1.12 |
| 200 creations, each one | 21.98 | 1.92 | 35.56 | 1.96 | 37.42 | 3.96 |
| List the root, each entry | 1.22 | 0.005 | 1.44 | 0.005 | 2.38 | 0.032 |

### B, far

| Request | Median, R1 | R4 | P95, R1 | R4 | Maximum, R1 | R4 |
| --- | --- | --- | --- | --- | --- | --- |
| 512 bytes, takes a cluster, without the first | 557.0 | 7.93 | 965.3 | 9.94 | 1432.1 | 9.96 |
| 512 bytes, inside the cluster | 9.92 | 3.93 | 12.43 | 5.98 | 36.85 | 6.01 |
| 65 536 bytes, each of its 4 requests | 369.6 | 81.85 | 677.1 | 84.76 | 680.5 | 84.78 |
| Open that creates | 5.92 | 3.96 | 5.97 | 3.97 | 5.97 | 3.97 |
| Open that finds | 1.22 | 0.012 | 1.23 | 0.012 | 1.23 | 0.012 |
| Read 160 041 bytes, each read of 440 | 3.62 | 1.01 | 3.81 | 1.05 | 4.84 | 1.49 |
| Read 3037 bytes, each read of 440 | 3.64 | 1.01 | 3.91 | 1.11 | 4.13 | 1.15 |
| 200 creations, each one | 21.98 | 1.92 | 35.99 | 1.96 | 38.75 | 3.94 |
| List the root, each entry | 1.21 | 0.005 | 1.34 | 0.005 | 2.28 | 0.038 |

### Totals, with the calculation of the spec

Total of the sequence in ms, median of five boots. The calculation is that of
section 5 of the spec, which gives it only for B. For A it is the same
arithmetic, made for this report with the sectors of section 5 and the
medians of section 2.1 of the spec (1375.0 µs a read and 1543.3 µs a write).

| Request | A, R1 | A, R4 | A, calculated | B, R1 | B, R4 | B, calculated |
| --- | --- | --- | --- | --- | --- | --- |
| Write of 512 bytes that takes a cluster (median of one) | 365.9 | 11.3 | 15.1 | 291.8 | 8.0 | 12.2 |
| 120 writes of 512 bytes | 12 086 | 860 | 926 | 9 567 | 617 | 742 |
| The same, far | 21 932 | 864 | 926 | 18 948 | 606 | 742 |
| Write of 65 536 bytes | 750 | 381 | 414 | 614 | 327 | 331 |
| The same, far | 2 065 | 381 | 414 | 1 782 | 326 | 331 |
| Read 160 041 bytes by 440 | 1 430 | 436 | 430 | 1 650 | 316 | 364 |
| The same, far | 1 431 | 429 | 430 | 1 264 | 317 | 364 |
| List the root | 289 | 0.23 | 0 | 254 | 0.97 | 0 |
| Read 3037 bytes by 440 | 26.1 | 8.4 | – | 23.0 | 6.0 | – |
| 200 creations | 5 125 | 597 | – | 4 417 | 387 | – |

- The calculated write that takes a cluster includes 2 reads. [OBS] In the sequence it
  makes none (report of R2 and R3, section 2).
- In B, part of the gain of R1 against R4 may come from the stop, which R4 no longer
  reaches. The gain in A does not depend on it.
- [OBS] The first free cluster at 60 000 no longer costs more than one at 17.
- The listing is over a directory that the test had just written. The first
  one after a mount reads each sector once.

## 4. Loads of programs, `h10am` in B

[OBS] Five boots, 155 loads (`evidencia/h10am/`). In µs. The spec has no calculation for them.

| Measure | Median, R1 | R4 | P95, R1 | R4 | Maximum, R1 | R4 |
| --- | --- | --- | --- | --- | --- | --- |
| One load (`carga_os2`) | 15 615 | 2 228 | 18 946 | 3 278 | 25 740 | 4 112 |
| Its reads (`parte_lectura`) | 13 768 | 714 | 17 379 | 1 569 | 23 680 | 1 919 |

The medians of the boots are 15 540 to 16 029 µs in R1 and 2 148 to 2 811 µs in R4.

**Two measures of the gain.** They do not agree in its size, so both are given and
neither is presented as the factor of improvement:

| Measure | R1 | R4 |
| --- | --- | --- |
| The load, from its start to its end (`carga_os2`) | 15.6 ms | 2.2 ms |
| The delay of the other process because of a load (`retraso_hueco`) | 20.1 ms | 8.1 ms |

- [OBS] The second one is the gap that a load leaves between two requests of the other
  process, without its normal 2 ms. In both rounds it is longer than the load.
- [OBS] The six sectors of the file take 6.0 ms in `h9cm`, and 0.2 to 1.9 ms by the first
  measure here.
- [INF] The clock of B may not count all the time of the reads inside a load. If so, the
  first measure is too low, and the second is nearer to the real gain. It was not
  tested.

Other medians of the same image, which are not loads nor use `fat16.c`, go up 1 to
8 µs: `atencion` from 12 to 13, `retraso_fuera` from 10 to 12, `parte_vmctl` from 468 to 476,
`parte_ventana` from 367 to 369, `parte_objetos` from 22 to 23 and `parte_resto` from 480 to
481. [UNK] The cause.

## 5. Images written

[OBS] The host checker finds nothing in the 20 images of `h9cm`. For each disk they
are identical in A and B, and to those of R1: `6ec30721…` (template) and `5c276984…`
(far). The disk of `h10am` does not change.

## 6. The six criteria

1. **Sector counts not above section 5 of the spec: met.** Host test, report of R2 and
   R3, section 2. The first growing write reads 253, the 251 of the scan and 2.
2. **In A, a write that takes a cluster at least ten times lower: met.** 365.9 to 11.34 ms
   with the template, 32.3 times; 692.0 to 11.37 ms in far, 60.9 times.
3. **No median higher than in R1: met.** In A, the 38 medians (19 phases, two disks)
   are lower; the nearest is the first growing write, 1.5 % lower. In B, the load of
   `h10am` goes from 15 615 to 2 228 µs, and the delay of the other process also goes
   down (section 4). The only median of `h9cm` in B that got worse is
   analysed in section 2; it does not decide the criterion.
4. **Disk images identical to the baseline: met.** The 15 images of the closing run of R3
   have the SHA-256 of R1; those of `h9cm` too (section 5).
5. **COM1 unchanged: accepted exception.** `A-h6s`, `B-h6s`, `B-h10c` and `B-h10de` differ
   from R1 and do not have `fat16.c`. The promoter accepted it on 28 December 2026
   (report of R2 and R3, section 5). The second part, the host checker, is met.
6. **`scripts/ci.sh --run` green, with versioned evidence: met**, with the complete run of R3
   on `a97f01a` (report of R2 and R3, section 5). The promoter accepted it on 28 December
   2026, after the commits of the next paragraph.

**Commits made by others after that run.** `e32cf62` and `08ef722` (28 December 2026, 08:35)
record a review of bugs of H10. They touch only these files:

- `e32cf62`: `docs/revision-bugs/README.md`, `docs/revision-bugs/h10-2026-12-28.md`,
  `docs/revision-bugs/componentes/interprete-h10.md`,
  `docs/revision-bugs/componentes/validacion-h10e.md`, `test/review/h10sh.c` and
  `test/review/h10_manual.py`;
- `08ef722`: `docs/revision-bugs/h10-2026-12-28.md`.

They do not invalidate the run. [OBS] No image is built from those files, and no step of
`ci.sh` builds or runs them; the only step found that reads one is the portability rule,
which reads every C source. [OBS] The images measured here were built at 08:26 and the
measurement ended at 08:31, before them. [OBS] The static analysis, the architecture rules and
the portability rule were run again on `08ef722` and are green
(`evidencia/static-analysis.txt`). BUG-025 to BUG-027, which that review opens, are not of
`fat16.c` and are not corrected here.

## 7. Not checked

- The cause of the 3.3 % of section 2, and of the difference between the two measures of a
  load in section 4.
- The zeros that `crecer` writes, which the spec leaves for another study.
- Any machine other than this one.
