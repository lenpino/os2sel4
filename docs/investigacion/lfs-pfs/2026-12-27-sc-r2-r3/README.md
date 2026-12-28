# Spec SC, R2 and R3: free count, start of the search and read cache

27 December 2026. Spec: `docs/specs/SC.md`. Commits: R2 `550c50d`, R3 `a97f01a`.
Decision: D-351.

**Marks.** [OBS] counted or measured; [INF] inferred; [UNK] not known.

**Summary.** The bytes written, their order and the answers are those of the PFS
before the spec. A 512-byte write that takes a cluster reads nothing, after a
single scan for each mount. The times in A and B are not measured yet: that is R4.

## 1. What each round does

- **R2.** `fat16.c` keeps the number of free clusters and a *hint*, a cluster
  below which FAT1 has none free. The first request that needs them reads FAT1
  once. A request that changes FAT1 makes them unknown before its first write
  there, and known again only if it succeeds.
- **R3.** `fat16.c` keeps copies of the last 32 sectors used of the FATs and of the
  directories, and of the last data sector read. A copy takes new bytes only
  after `BLQ_OK`; a failed write empties the cache; a failed read adds
  nothing; the scan stays out of the cache.

`pfs.h`, the IDL and the OS/2 API do not change.

## 2. Sectors read, in the host

[OBS] `test_fat16_sectors.c`; the values of each round are those of its closing run.
Totals of the four regions (the two FATs, the root and the data). The spec's
figure is that of its section 5.

**First free cluster at 17.**

| Request | Read, R1 | Read, R2 | Read, R3 | Read, spec | Written, R1 = R2 = R3 |
| --- | --- | --- | --- | --- | --- |
| Open that creates | 4 | 4 | 1 | – | 2 |
| First write that takes a cluster | 256 | 256 | 253 | 251 of the scan + 2 | 8 |
| Write of 512 bytes inside the cluster | 5 | 5 | 0 | – | 5 |
| 120 writes of 512 bytes, 30 take a cluster | 8130 | 600 | 0 | 0 | 600 |
| Write of 65 536 bytes | 271 | 20 | 0 | 0 | 268 |
| Open that finds | 1 | 1 | 0 | – | 0 |
| Read 160 041 bytes by 440 | 1035 | 1035 | 313 | 313 | 0 |
| Read 3037 bytes by 440 | 19 | 19 | 6 | – | 0 |
| List the root, 207 entries | 208 | 208 | 0 | 0 | 0 |

**First free cluster at 60 000.**

| Request | Read, R1 | Read, R2 | Read, R3 | Written, R1 = R2 = R3 |
| --- | --- | --- | --- | --- |
| Open that creates | 4 | 4 | 1 | 2 |
| First write that takes a cluster | 490 | 256 | 253 | 8 |
| Write of 512 bytes inside the cluster | 5 | 5 | 0 | 5 |
| 120 writes of 512 bytes, 30 take a cluster | 15 180 | 600 | 0 | 600 |
| Write of 65 536 bytes | 1211 | 20 | 0 | 268 |
| Open that finds | 1 | 1 | 0 | 0 |
| Read 160 041 bytes by 440 | 1035 | 1035 | 313 | 0 |
| Read 3037 bytes by 440 | 19 | 19 | 6 | 0 |
| List the root, 207 entries | 208 | 208 | 0 | 0 |

From R2 on, the place of the first free cluster does not change the count.

Criterion 1 of the spec
is met. The scan is paid once for each mount, by its first write that takes a
cluster.

## 3. Same writes, same results

- [OBS] `test_fat16_same_writes.c` runs four long sequences (volume almost empty,
  fragmented, almost full, and with failing writes; 9489, 9517, 5728 and 2354
  writes). The SHA-256 of the writes in their order, of the final image and of
  the answers were fixed with the `fat16.c` of `e546614`. R2 and R3 give the
  same twelve values. The values of `e546614` were obtained again for this report,
  with its `fat16.c` and `fat16.h` in the test.
- [OBS] `test_fat16_state.c` compares the count, the hint (R2) and every copy (R3)
  with the disk after every request, with a failure at every write.
- [OBS] Mutants (`mutants.py`): R2, 21 of 21 killed. R3, 36: 35 killed and one
  not detected, described below.

**The mutant that is not detected**, «cache: the copy changes before the write».
In `escribir_sector` it puts the new bytes in the copy before the write to the
disk, instead of after `BLQ_OK`. [INF] It is equivalent, by reading the code:

- if the write succeeds, the copy ends with the same bytes in both orders;
- if it fails, `empty_cache` forgets every copy before the function returns, so
  the early bytes are lost;
- between the two moments nothing reads the cache: `files` attends one request
  at a time, and the block device does not call the PFS.

No request can then see a difference. The code does not change: D-351 (3) requires
the write to the disk before the copy is updated, and that order does not depend on
`empty_cache` to be right. The mutants that
remove or weaken `empty_cache` after a failed write are killed.

## 4. Tests that changed in R3

No other test changed its result.

- **Expectation changed, as section 7 of the spec says.** `test_fat16`, `entradas`:
  «No cache (D-332, 6)» counted 2 and 4 reads for repeated requests; as the test
  of the cache it counts 1 and 2.
- **They empty the cache after changing the disk, or making the device fail, behind
  the mounted volume; what they expect is the same.**
  - `test_fat16`: `casos_2_a_6`, `nombres`, `entradas` (the full root), `cadenas`
    (the chain that returns to its start) and `fallas_dispositivo` (twice).
  - `test_fat16_escritura`: `raiz_llena` and `free_space_read_failure_later`,
    case a.
  - `test_directories`: `full_subdirectory` and `modified_during_search`.
  - `test_doswrite_fat`: `cortar_cadena`, used by `corrupta`.
- **`test_fat16`, `cadenas`:** a variable now has an initial value. `gcc -fanalyzer`
  gave a new warning there, about older code: if the open failed, the test printed
  a value that nobody had set. No exception was added.

[OBS] The first two runs of `scripts/ci.sh` for R3 failed, before any commit: one
at `corrupta`, which does not build in macOS and so was not in the first draft,
and one at that warning. The third one is green (`evidencia/r3/ci.txt`).

## 5. Closing runs

### R2

[OBS] `scripts/ci.sh --run` on `550c50d` is green. The 15 disk images have the
SHA-256 of R1. Of 124 serial files, 118 are equal to R1 after the rules, and 6
differ in times, cycles, time stamps of keys and identifiers of the run
(`evidencia/r2/`).

### R3, run that was interrupted

[OBS] The first run on `a97f01a` started at 20:16 on 27 December 2026 and was
stopped at 20:59, during `run-B`, because the free space fell to 9 835 028 KB,
under the limit of 10 GB. `run-A` had ended without failures. No test
failed. macOS had 13 swap files of 1 GB, with 11 623 MB in use; three of them
have times of that interval (20:16, 20:53 and 20:58). [INF] The growth of the swap
took the space. The Mac was restarted at 21:53. Nothing of that run is
used in the results below.

### R3, complete run

[OBS] `scripts/ci.sh --run` on `a97f01a`, A and B, from 22:00:13 to 23:01:27, after
the restart. Free space: 39 269 392 KB at the start and 31 595 280 KB at the
lowest. Every step is green
(`evidencia/r3/`: `ci-run.txt`, `sha256-images.txt`, `baseline-verdicts.txt` and
`earlier-runs.txt`).

- **Disk images (criterion 4).** The 15 images of `h9c`, `h9cn`, `h10b`, `h10bn`,
  `h10t` and `h10` have the SHA-256 of R1.
- **FAT16 in B.** `h9c`, `h9cn`, `h10b`, `h10bn`, `h10t` and `h10` pass without failures. The
  host checker finds nothing in the images written, except the chain
  prepared on purpose in disk X of `h9c`.
- **Serial output.** Of 124 files, 115 are equal to R1 after the rules and 9 differ.
- **COM1 (criterion 5): not met literally.** The criterion asks for no change in
  COM1 of any image, and four files differ. They are an accepted exception (below).
- **COM2.** `A-h9a`, `B-h9a`, `B-h6b` and `B-h6bk` differ in cycles, `ns=`, identifiers of
  the boot and time stamps, as in R2. `B-h10dc` has a new observation (below).
- **Late waits of `time`:** `B-h10cn`, `B-h10dc`, `B-s12n` (twice) and `B-s6b`.

### Accepted exception to criterion 5

The promoter accepted it on 28 December 2026. The reason is that none of
these images has `fat16.c`, the code that this spec changes. [OBS] `roottask.elf`,
which carries the servers, has no `fat16` in the four; in the controls `B-h10b` and
`A-h9cn` it has (`evidencia/r3/earlier-runs.txt`).

| File | Exact difference between R1 and R3 |
| --- | --- |
| `A-h6s` | 2 900 033 bytes in R1, 2 661 441 in R3: 8 repetitions of the screen fewer, of 29 824 bytes each. What R3 has is identical to the beginning of R1 |
| `B-h6s` | 3 406 739 bytes in R1, 3 108 499 in R3: 10 repetitions fewer, of the same size. What R3 has is identical to the beginning of R1 |
| `B-h10c` | 9 lines: the time stamp of the key in `H10C.a2.key` and `H10C.a3.key`, and `ms=` in seven lines (next table) |
| `B-h10de` | 1 line: the time stamp of the key in `H10DE.k3b.kbd`, `93 15 00 00` in R1 and `66 15 00 00` in R3 |

The time stamps of `B-h10c` are `C1 92 03 00` and `3E 97 03 00` in R1, and
`D2 89 03 00` and `65 8E 03 00` in R3. Its values of `ms=`, in milliseconds:

| Line | R1 | R3 | Five runs before the spec |
| --- | --- | --- | --- |
| `H10LEE.d1.abc` | 527 | 496 | 496 to 558 |
| `H10LEE.d2.retroceso` | 744 | 775 | 775 to 837 |
| `H10LEE.d3.esc` | 775 | 806 | 744 to 837 |
| `H10LEE.d5.vacia` | 248 | 279 | 217 to 248 |
| `H10LEE.d6.tab` | 527 | 496 | 496 to 558 |
| `H10LEE.d7.corto` | 992 | 961 | 930 to 1054 |
| `H10LEE.d8.cero` | 341 | 310 | 310 to 341 |

**Did these differences exist before the spec?** [OBS] Yes, in the runs that are kept:

- `B-h10c`: five different runs of 24 and 25 December 2026 are equal to R1 when the time
  stamps and `ms=` are masked, and differ from it, and from each other, only in fields
  of those two kinds. The 279 ms of `d5.vacia` had not appeared; it is 31 ms above the
  highest earlier value, and the values change in steps of 31 ms. Two older
  runs have another text and are not comparable.
- `B-h10de`: three different runs of the same days differ from R1, and from each other,
  only in the time stamp of `H10DE.k3b.kbd`.
- `A-h6s` and `B-h6s`: the length changed between many earlier runs. The length of R3 in A
  had appeared; the one in B had not, but it is between others that had.
- In R2, `B-h10c` and `B-h10de` also differed from R1 in those fields; `A-h6s` and
  `B-h6s` did not differ.

### New observation: `d16` in `B-h10dc`

- [OBS] In case 3, `d16` is 201. The other eight runs that are kept, R1 and R2 among
  them, have 200, and `compare-baseline.py` states that it does not change.
- [OBS] `d16` counts the captures in 16-bit code, also those outside the table of
  positions, which are not checked (`compuerta.c`, `ventana_salida`). The
  checked ones are still 200, the test only requires `d16` above 0, and the
  three cases are OK.
- [OBS] `B-h10dc` does not have `fat16.c`, by the same check as above.
- [INF] The cause is an interrupt that fell in 16-bit code outside the table. It was not
  observed directly.

The promoter accepted the difference on 28 December 2026. `compare-baseline.py` does not
change; if `d16` varies again, that is decided apart.

### Origin of this report

The draft was in a temporary folder that the restart emptied. It was recovered
from the log of the session, and its figures were checked against the
evidence before the commit.

## 6. Relation with the stop of the guest in B

[INF] The report of R1 (section 5) relates the stop of the guest in B with I-8.
With R2 and R3 the client of `h9cm` does the same work in less time, so the stop
should fall in another request than in R1. That is not measured here, and I-8 is
not reopened. R4 must show with evidence where the stop falls (criterion 3).

## 7. Not checked

- The time of the requests in A and B, and the loads of `h10am`: criteria 2 and 3.
- How often the 32 sectors are enough in real use. The limit of about 6 MB for a
  file that is written is from the model of the spec, not from a run.
- [INF] A sector that has a copy is not read, so a failure of the disk under it is not
  seen until it is read again (section 4.4 of the spec).
- Any machine other than the one of R1.
