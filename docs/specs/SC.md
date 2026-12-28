# Spec SC: less disk work in the FAT16 PFS

- Status: **closed** on 28 December 2026; approved on 27 December 2026 by the
  promoter, with the recommendations of section 8. Reports, in
  `docs/investigacion/lfs-pfs/`: R1 (`2026-12-27-sc-r1/`), R2 and R3
  (`2026-12-27-sc-r2-r3/`), R4 and the six criteria (`2026-12-28-sc-r4/`).
  Criterion 5 is an accepted exception: COM1 of four images without `fat16.c`.
- Depends on: H10 closed (26 December 2026).
- Applicable decisions: D-04, D-186, D-201, D-255, D-293, D-320, D-323, D-324,
  D-332 (6), D-333 (1, 2), D-334 (12 to 17), D-339, D-344 (8).
- Recorded decision: D-351, with the text of section 9.
- Origin: tension T1, option B
  (`docs/investigacion/arquitectura/2026-12-26-levantamiento/tensions.md`).

**Summary.** A `DosWrite` that takes a new cluster reads the whole FAT1 first.
This spec keeps three things in memory: the count of free clusters, the place
where the search of a free cluster starts, and a few sectors already read. Every
write still reaches the disk before the answer, and the bytes written do not
change. Section 8 has the four questions of the review, answered.

**Marks.** [OBS] counted or measured; [INF] inferred; [UNK] not known.

## 1. Context consulted

- **Code**, at `ad39223`: `lib/files/` (`files.c`, `fat16.c`, `pfs.h`),
  `servers/files/`, `lib/bloques/bloques.h`.
- **Knowledge mechanism:** `context.py` does not cover D-323, D-324, D-332, D-333
  nor D-334; the originals were read. The E7 plan was degraded (`mcp_version`
  null), so `os2-library` was queried directly (index `ac92b637…`).
- **IBM documentation.** The text is not verified in the corpus.
  - `cp1.inf`, `toc:934`, `OPEN_FLAGS_WRITE_THROUGH`: with the flag, a write may
    go through the buffer cache of the file system, but the sectors are written
    before a synchronous call returns.
  - *OS/2 Warp (PowerPC Edition): A First Look*, SG24-4630-00, printed page 43
    (deduced; physical 65): a PFS that uses the global cache must use the
    interface of the pager, instead of its own private buffer cache.
  - `PHYFSREF.INF`, `toc:870`: the PFS reports its free blocks (`bfree`, `bavail`).
- **Secondary:** the book *Design of OS2.pdf* of the corpus, physical page 141
  (printed page not verified), says that OS/2 moved the disk cache from the
  driver to the FAT file system, which knows the layout of the data.
- **Not located**, in the queries «free space bitmap», «FAT cache free cluster»
  and «DISKCACHE»: how OS/2 keeps its free count or chooses the next cluster.
- **Clean room.** Written without the material of the OS/2 PPC investigation: not
  its repository, nor `ppc-contrast.md`, nor the draft records.

## 2. Evidence

### 2.1 Method

[OBS] `docs/investigacion/lfs-pfs/2026-12-27-conteo/` has a program that counts
the sectors that `lib/files`, unchanged, moves for each request, over the H9
template in RAM (`run.sh`, `count.c`, `output.txt`). The counts are exact and
repeatable.

[INF] The times are counts multiplied by the medians of H9 R1 (section 10 of its
report): in A, 1375.0 µs for a read and 1543.3 µs for a write with its flush; in
B, 1161.7 µs and 1235.9 µs. **They are not measurements, and they may be high:**
seven reads of a 3037-byte file move 19 sectors, 22.1 ms by this calculation,
and H10a measured 15.9 ms in B for its seven reads of a file of that size.
Round R1 measures the real times.

### 2.2 Today

| Request | Sectors read | Sectors written | A, calculated | B, calculated |
| --- | --- | --- | --- | --- |
| Write 512 bytes, takes a cluster | 256 | 8 | 364.3 ms | 307.3 ms |
| The same, first free cluster at 60 000 | 490 | 8 | 686.1 ms | 579.1 ms |
| Write 512 bytes inside the last cluster | 5 | 5 | 14.6 ms | 12.0 ms |
| 120 writes of 512 bytes, 30 take a cluster | 8130 | 600 | 12 104.7 ms | 10 186.2 ms |
| Write 65 536 bytes (4 chunks) | 271 | 268 | 786.2 ms | 646.0 ms |
| Read 160 041 bytes by 440 (`WDUMP.EXE`) | 1035 | 0 | 1423.1 ms | 1202.4 ms |
| List the root, 207 entries | 208 | 0 | 286.0 ms | 241.6 ms |

### 2.3 The figures of T1, checked

- **The 0.29 s are right as a count, and are not the whole cost.** [OBS] `libre`
  reads the 251 sectors of FAT1 (`lib/files/fat16.c`, `libre`). With the rest of
  the request, the calculation gives 0.31 s in B and 0.36 s in A.
- **They are paid once for each `DosWrite` that takes a cluster**, not for each
  chunk. [OBS] Only the first chunk asks for the free space, unless a later one
  exceeds the reservation (`lib/files/files.c`, `files_escribir`).
- **The search does not start three times from the beginning.** [OBS] `crecer`
  walks the new clusters three times, but only the first walk starts at cluster
  2; the others start at the first new cluster. On an almost empty volume it
  costs little. With the first free cluster at 60 000 it reads about 235
  sectors more, **in every chunk**.
- **A listing is linear in disk reads.** [OBS] The root needs about one sector
  read for each entry. The *n*² of T1 is the walk over the entries, which in the
  root reads nothing.

## 3. Objective and scope

A request does not read again what `files` already knows about the volume.

**Included:** the free count; the start of the search; a read cache of FAT and
directory sectors, and of the last data sector (question 2); the measurements
before and after.

**Excluded, by the approved scope:** threads, delayed writes, deferred replies and
a disk server. Also excluded: commands of several sectors, a larger transfer
window, read-ahead, any change in `pfs.h`, the IDL or an OS/2 API, and the zeros
that `crecer` writes (question 4).

## 4. Design

All of it is private to `lib/files/fat16.c` and its state, `struct files_fat16`. The
LFS, the block contract and the driver do not change (D-320).

### 4.1 Free count

1. The PFS keeps the number of free entries of FAT1, and whether it is known.
2. It starts unknown. The first request that needs it scans FAT1 once, as `libre`
   does today. A failed read in the scan is returned as today (BUG-022), and the
   count stays unknown.
3. Before its first write to FAT1, a request marks the count as unknown. If the
   whole request succeeds, the count becomes known again, with the clusters taken
   or freed. If anything fails, it stays unknown and the next need scans again.
   No partial result is ever counted.
4. `libre` answers the count by the cluster size. In read-only mode it still
   answers 0 (D-334, 12). The reservations of the LFS do not change (D-255, 3).

### 4.2 Start of the search

1. The PFS keeps a cluster number, the *hint*, with one invariant: **FAT1 has no
   free cluster below it.** The scan of 4.1 finds it too.
2. The first search of `crecer` starts at the hint instead of cluster 2. When a
   growth succeeds, the hint is the cluster after the last one taken. When a
   release succeeds, it is the lowest of the hint and the freed clusters.
3. The hint is known or unknown together with the count. If it is unknown
   and the growth needs a cluster, `crecer` runs the scan first.

**The allocation does not change.** With the invariant, the search finds the
same cluster as today, the first free one from the start (D-333, 2). A search that
continued after the last allocation without going back would leave holes and
change where files are stored; it is not proposed. The check that a free cluster
is free in every FAT copy stays.

### 4.3 Read cache

1. **Content.** 32 sectors of the FATs and of directories, subdirectories
   included, replaced by least recent use, plus the last data sector read by
   `leer`, in its own buffer. The capacity is one constant. It takes about 16 KB
   of `files`, only in the images that build `fat16.c`.
2. **Reads.** A sector in the cache is not read from the disk. A failed read adds
   nothing.
3. **Writes.** Every write goes to the disk through the durable `escribir` first
   (D-323). Only after `BLQ_OK` does the copy in memory take the new bytes. The
   cache never holds a byte that is not on the disk.
4. **A failed write** empties the whole cache, because the sector on the disk is
   in doubt.
5. **One path.** All the reads and writes of the PFS go through the two functions
   that exist today, `leer_sector` and `escribir_sector`, so that no write can
   leave an old copy. The caller of a read says whether the sector is metadata.
6. **The scan of 4.1** does not fill the cache: its 251 sectors would expel the
   useful ones.
7. `fat_a` and `fat_b` stay as the buffers of one request.

**Why 32.** [OBS] Writing checks the whole chain in the two FATs, which takes two
sectors for each 512 KB of the file. A chain that does not fit in the cache makes
it useless: each sector is expelled before its next use. In the modelled
sizes, a small write needs no read up to these sizes:

| Sectors in the cache | Memory | Largest file, of 1, 2, 4, 6, 8, 12 and 16 MB |
| --- | --- | --- |
| 8 | 4 KB | 1 MB |
| 16 | 8 KB | 2 MB |
| 32 | 16 KB | 6 MB |
| 64 | 32 KB | 12 MB |

### 4.4 What changes in the guarantees

| Subject | Effect |
| --- | --- |
| Durability (D-323) | None. Same writes, same order, same flush |
| Order of writes (D-333, 1; D-334, 15) | None |
| Check of the whole chain before writing (D-334, 13) | Still done on every request, but over the copy in memory when there is one |
| Damage that appears on the disk while it is mounted | Seen when the sector is read again, not on the next request. Today `files` is the only writer of the volume |
| A read failure of a sector in the cache | Not seen, because the disk is not asked |
| Turning the VM off | As today: nothing waits in memory |

## 5. Expected result

[INF] The same program with a model of sections 4.1 to 4.3: 32 sectors, hint and
count. It is an approximation, not an implementation.

| Request | Sectors read, before and after | Sectors written, before and after | B, calculated, before and after |
| --- | --- | --- | --- |
| Write 512 bytes, takes a cluster | 256 → 2 | 8 → 8 | 307.3 → 12.2 ms |
| The same, first free cluster at 60 000 | 490 → 2 | 8 → 8 | 579.1 → 12.2 ms |
| 120 writes of 512 bytes, 30 take a cluster | 8130 → 0 | 600 → 600 | 10 186.2 → 741.5 ms |
| Write 65 536 bytes | 271 → 0 | 268 → 268 | 646.0 → 331.2 ms |
| Read 160 041 bytes by 440 | 1035 → 313 | 0 → 0 | 1202.4 → 363.6 ms |
| List the root, 207 entries | 208 → 0 | 0 → 0 | 241.6 → 0.0 ms |

The scan remains, once for each mount that writes: 251 sectors, 291.6 ms in B by
the same calculation. The listing gives 0 because the test had just created the
files; the first listing after a mount reads each directory sector once.

**What it does not solve.** `files` still attends one request at a time, and a
write of 65 536 bytes still keeps it busy for about a third of a second, in four
requests.

## 6. Measurement, before and after

1. **Sectors, in the host.** A test counts the reads and writes of the requests of
   section 2.2, by region. Its first version records today's numbers; the round
   that changes one changes it in the same commit, with the reason.
2. **Time, in the images.** `OS2_FILES_MEDIDA` also records `io.write` and
   `files.list`. A measurement image, `h9cm` (servers of `h9cn` and a native
   client), runs the requests of section 2.2 on a fresh disk, in A and B, five
   boots each. Like `h10am`, it is not part of `ci.sh`.
3. **Loads.** `h10am` in B, five boots, before and after. The value of H10a is
   18 630 µs for each load from `E:`.
4. **What is reported:** median, 95th percentile and maximum of the occupancy of
   `files` for each request, and the first growing write apart, because it pays the
   scan. The clock of B advances in coarse steps (H9a R3, section 6): in B, only
   the total of a sequence is used.
5. The measurement of «before» is made with the instrumentation and without any
   other change, and is committed before the improvement.

## 7. Requirements, tests and rounds

### Requirements

- **R1. Baseline.** Section 6, before any change of behaviour.
- **R2. Free count and hint** (4.1 and 4.2).
- **R3. Read cache** (4.3).
- **R4. Measurement after, and closing.**

The IBM rows of section 1 enter `docs/fuentes.md` with R2. The READMEs of
`lib/files` and `servers/files` change with the code.

R2 and R3 are separate commits, so that the effect of each one is known.

### New host tests

- **Count and hint.** After every request of a long sequence of creations,
  growths, truncations and removals, the count and the hint equal those of a
  full scan of FAT1 made by the test.
- **Same bytes.** The same sequence with the previous `fat16.c` and with the new
  one leaves the same disk image, byte for byte, and the same order of writes.
- **Failure at every write** of a growth, a truncation and a removal: the next
  request sees the state of the disk, and the count is right after its new scan.
- **Failure at a read** of the scan: the status is that of BUG-022, and the next
  request scans again.
- **Cache.** The copy equals the disk after every request; capacity exceeded; a
  chain longer than the cache; a sector written while it is in the cache.
- **Full volume:** the last free cluster, none, and one freed afterwards below
  the hint.
- **Mutation** (Spec SQ) on the update of the count, the hint and the cache.

### Expectations that change

Any other one stops the work.

| Test | Change |
| --- | --- |
| `test_fat16`, «No cache (D-332, 6)» | It counts 2 and 4 reads for repeated requests. It becomes the test of the cache |
| `test_fat16_escritura`, `free_space_read_failure_later`, case a | The sector of FAT1 that fails is already in the cache, so the failure is not seen. The case empties the cache first, and keeps its result |
| Tests that change the disk behind a mounted PFS | They change it before the mount, or empty the cache. Their results do not change. The report of R2 and R3 lists them, in section 4 |

### Acceptance criteria

1. The sector counts of the host test are not higher than those of section 5.
2. In A, the median of a 512-byte write that takes a cluster, without the first
   one, is at least ten times lower than in R1.
3. No measured request has a higher median than in R1, beyond the spread between
   boots.
   In A this applies to every measured request; in B, only to `h10am`, against
   the value of R1 (see «Change of criterion 3»).
4. The disk images that `h9c`, `h9cn`, `h10b` and `h10t` write are identical, byte
   for byte, to those of the baseline. If one already varies between two runs
   of the baseline, it is reported and compared by content.
5. COM1 of every image is unchanged. The host checker passes on every image
   written.
6. `scripts/ci.sh --run` is green, with the evidence versioned (D-293).

### Change of criterion 3

Decided by the promoter on 27 December 2026, after R1. The other criteria do not
change.

- **What decides.** In A, every measured request. In B, only `h10am`, compared
  with the value measured in R1 (median of one load, 15 615 µs).
- **`h9cm` in B is still measured, kept and reported in full.** Every worsening is
  analysed with evidence, and is not attributed to I-8 by default. If a median
  gets worse by more than 10 %, the evidence must show where the stop of the
  guest fell; if it cannot, the work stops and is reported. A regression that
  comes from the implementation is evaluated before the round is accepted.
- **Reason.** In B the guest stops once per boot, about 13 s after the client
  starts, and the reads before the stop take 1.9 ms on average against 4.4 to
  4.8 ms after it (report of R1, section 5). A faster client moves its requests
  to the other side of the stop, so a median of `h9cm` in B can change without
  a change in the cost. The loads of `h10am` end before the stop, and A has
  no stop. I-8 is not reopened.

## 8. Questions of the review, answered

The promoter approved the four recommendations on 27 December 2026: 32 sectors
with the last data sector, the count at the first request that needs it, and
the zeros of `crecer` studied apart.

1. **How many sectors in the cache?** Recommended: 32. It covers files of up to
   about 6 MB for 16 KB of memory. With 64, about 12 MB for 32 KB.
2. **Does the cache include the last data sector?** Recommended: yes. T1 named
   only FAT and directory sectors. The loader reads by 440 bytes, so it asks for
   almost every data sector twice: one buffer of 512 bytes lowers the load of
   section 5 from 671 to 313 sectors.
3. **When is the free space counted?** Recommended: at the first request that
   needs it. To count at the mount would move the cost to the boot, also in the
   sessions that never write, and a read failure would need a new rule.
4. **Are the zeros of `crecer` studied later?** Recommended: yes, apart, with the
   measurement of R4. `crecer` writes zeros in each new cluster and `escribir`
   then writes the data over them. After this spec they would be almost half of
   the cost: 128 of the 268 sectors of a write of 65 536 bytes. To avoid them
   touches `pfs.h` and the rule against residual data (D-334, 7).

## 9. Decision, recorded as D-351

> **D-351.** State kept by the FAT16 PFS between requests (Spec SC;
> replaces D-332, 6; applies D-323 and D-324). (1) `fat16.c` keeps the count of
> free clusters and the lowest cluster where a free one can be. Both are unknown
> after a mount and after any failed request that had begun to write FAT1, and
> are then found by a scan. (2) The allocation stays first fit from the start of
> the FAT (D-333, 2). (3) It keeps a read cache of FAT and directory sectors, and
> of the last data sector read. A copy changes only after the durable write. A
> failed write empties the cache. (4) `files` is the only writer of a mounted
> volume; a change made behind it is not detected. (5) The cache is private to the
> PFS. A cache shared by several PFS, or delayed writes, need another decision.

**Relation with OS/2 PPC (D-186).** From the IBM documentation only:

| Subject | os2sel4, proposed | OS/2 PPC, documented | Result |
| --- | --- | --- | --- |
| Owner of the cache | Private to the PFS | The global cache through the pager, or a private one of the PFS (*A First Look*, p. 43) | Agrees with the second form |
| Free units | The PFS counts and reports them | The PFS reports them (`toc:870`) | Agrees |
| Next free cluster | First fit with a hint | Not located | Own policy |

**Cost of extension (D-186).** *Other architectures:* nothing is specific to x86.
*64-bit API:* no API nor contract changes. *One place:* the state lives in one
module, behind `pfs.h`. A future shared cache or pager would replace
`leer_sector` and `escribir_sector`, and the count and the hint would stay.
