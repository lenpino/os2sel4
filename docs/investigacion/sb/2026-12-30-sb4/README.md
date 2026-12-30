# SB4: the baseline

**Closed.** The promoter reviewed the round and accepted the baseline on 30 December 2026, with
the decisions of D-356. SB2 still waits for the close and the approval of SB1.

**Summary.** While one program writes or reads a file in a series of calls, another program
of the same priority stops until the series ends: about 21 to 23 s in A. No goal of G1 to G4
is met today under load. All the limits stay as goals, except two of the DMA column, which
the machine of A cannot measure as they are.

- Date: 29 and 30 December 2026. Spec: `docs/specs/SB.md`, sections 3, 6 and 7. D-354.
- Images: `lbm`, `h9cm`, `h9cms` and `h10am` of `5371eba`; `lbo` of `862c87d`. The SHA-256 of
  the others did not change between the two.
- Machine: iMac, i5-10600, macOS 26.7.3. A is QEMU 9.2.3 with hvf; B is Fusion 26.0.1.
- Records: kept only on the iMac, by decision of the promoter on 30 December 2026, and not in
  this repository. `resultados.tar.gz`, SHA-256
  `d522d37273eeb239f3f120183039c701257bc8b4ff783a3f2f314c522eb0c147`. So the figures of this
  report cannot be checked from the repository alone.
- Marks: [OBS] observed; [CALC] arithmetic; [INF] inferred; [UNK] not known.

## 1. The delay under load [OBS]

95th percentile in ms, counted from each scheduled start, five boots together. In B the
idle column is without the stop of I-8. Load: 64 writes of 65 536 bytes, and 512 reads of
16 384.

| Probe | A idle | A write | A read | B idle | B write | B read |
| --- | --- | --- | --- | --- | --- | --- |
| Sleep | 1.8 | 23 378 | 21 287 | 0.45 | 20 973 | 15 745 |
| Pipe | 1.8 | 23 268 | 21 280 | 0.47 | 20 668 | 12 423 |
| Read in `ram` | 1.9 | 23 362 | 21 427 | 0.47 | 20 917 | 15 304 |
| Open and close on disk | 1.8 | 23 236 | 21 279 | 0.48 | 20 458 | 16 180 |
| Empty call | 1.7 | 23 270 | 21 296 | 0.46 | 20 610 | 13 494 |

With OS/2 programs (`lbo`, B):

| Probe | Idle | Write | Read |
| --- | --- | --- | --- |
| `DosSleep` | 29.4 | 21 898 | 10 485 |
| Pipe | 29.4 | 21 807 | 10 424 |
| Read in `ram` | 29.5 | 22 188 | 7 737 |
| Open and close on disk | 29.5 | 21 697 | 9 799 |
| Empty call | 29.4 | 21 567 | 7 962 |

- **It does not matter what the other program does.** The empty call waits as long as the
  access to the disk. Even a sleep, which asks `files` for nothing, waits.
- **The length depends on the load and not on one request.** One request of 16 KB takes about
  95 ms in A. The delay is that of the whole series.
- **These figures grow with the length of the load.** They are not a property of the system
  by themselves. The finding is that the wait has no bound.
- [INF] The cause is the one of the report of SB3, section 3: `files` waits for the disk
  without yielding the processor, and seL4 returns it directly to the caller, which makes its
  next request at once.
- [UNK] In B the delay of the reads varies much between boots: from 9 289 to 17 245 ms for the
  sleep.

## 2. Other measures [OBS]

| Measure | A | B | B, OS/2 programs |
| --- | --- | --- | --- |
| Growing write of 65 536 bytes, median of each boot | 381.0 to 383.5 ms | 342.4 to 345.6 ms | 366.2 to 369.7 ms |
| Computing capacity left by the load, for priority 50 | 0.000 | 0.016 at most | 0.005 at most |

References of G3 and G5, with the closed code of SG:

| Measure | SC R4 | Now |
| --- | --- | --- |
| B, `h9cm`, write of 65 536 bytes, total | 327 ms | 320.4 ms |
| B, `h9cm`, read of 160 041 bytes, total | 316 ms | 179.1 ms |
| B, `h10am`, one load, median | 2.23 ms | 2.06 ms |

[UNK] Why the read in B is shorter now. The median of its boots goes from 0.36 to 0.67 ms for
each read, so it is a value to use with care.

## 3. Criterion 2: not met

The criterion asks that no phase be more than 2 % slower with the time stamps, in five pairs.

| Series | Phases over 2 %, of 19 |
| --- | --- |
| First one, with other work on the computer | 2 |
| **Clean one, which counts** | **6** |
| Control: `h9cm` against itself, five pairs | 3 |
| Diagnosis: `h9cm` against `h9cms`, ten pairs | 1 |

- **The same image against itself also fails**, with up to +4.31 %. So five pairs do not
  separate the cost of the stamps from the normal variation. [OBS]
- The six phases that failed in the clean series are under 2 % with ten pairs. One of them
  goes from +6.24 % to +0.07 %. [OBS]
- **The stamps do have a small cost.** In the sequence of writes of 512 bytes they were slower
  in 10 of 10 pairs, by 1.28 % and 1.17 %. The write of 65 536 bytes is 0.85 % slower. [OBS]
- The control and the ten pairs were run after the result was known. They explain it and do not
  replace it.

**Decided (D-356):** the baseline is accepted, the criterion stays as not met, and a cost of about
1 % is written beside the times. No general correction is applied to them. The delays of
section 1 are thousands of times larger than their limits, so this cost changes no verdict.

## 4. The other criteria

| Criterion | Result |
| --- | --- |
| 1. Production does not change | Met in SB3: 67 images identical. The later changes are only in `test/lbo/`, `scripts/lb.py` and documents |
| 3. The parts add up | Met: the script checks it in every call of the 90 boots |
| 4. Integrity | Met: 0 findings in the 90 disks; the five of each case are identical |
| 5. A verdict for each goal | Section 5 |
| `scripts/ci.sh` | «ci: OK» over `13c406d`, on the iMac, on 30 December 2026 |

- **I-8:** exactly one stop in each of the 60 boots of B, always in the idle phase, between
  11.4 and 11.7 s, of 459 to 514 ms. The corrected rule removed it in all of them. The full
  results are in each `resumen.txt`.
- **Other work on the computer:** the first series of criterion 2 and of the references had it;
  they were repeated complete, and both are kept. In the baseline, only the pipe probe in B:
  a process used 21 to 64 % of a core during boot 4 and the start of boot 5. It was not repeated.

## 5. The limits

«Confirmed» means that the value stays as a goal. It does not mean that it is met today. The
verdicts of G1 and G2 are read in A, because the fine latencies of B are only informative
(Spec SB, 3.3). Those that the script writes for `lbo` are not used: `DosSleep` moves in
steps of 31 ms.

| Goal | Limit with the port driver | Limit with DMA |
| --- | --- | --- |
| G1, sleep, additional delay | 10 ms, confirmed | 2 ms, confirmed |
| G1, pipe | 10 ms, confirmed | 2 ms, **corrected to 4 ms** |
| G2a, other volume | 5 ms, confirmed | 1 ms, **corrected to 4 ms** |
| G2b, same volume | 60 ms, confirmed | 5 ms, confirmed |
| G3, write of 65 536 bytes | 230 ms, confirmed | None |
| G4, computing capacity | 40 %, confirmed | 80 %, confirmed |
| G5, no median more than 5 % worse | Confirmed, with a condition | The same |

**The two corrected.** Without any load, A already takes up to 1.92 ms in the pipe and up to
1.99 ms in `ram`, more than half of the limit. Most of it is the wake of the probe, whose
clock moves in steps of 2 ms, and not the operation [INF]. In B, G2a with DMA differs between
the full result and the adjusted one; that is informative.

**Decided (D-356):** 4 ms for both, as an experimental limit. The original 2 and 1 ms stay as
architectural goals, subject to a future validation with more precise instruments. 4 ms is the
smallest whole number of ms whose half is above the value without load of every boot of A, by
the approved rule [CALC]. The difference between boots, up to 0.23 ms, is then under 10 %.

**The condition of G5.** The control shows that five pairs can move a phase by more than 4 %
without any change. **Decided (D-356):** a comparison for G5
uses ten alternating pairs and the control of the same image against itself. If the variability
does not allow a regression to be told apart, the result is inconclusive.

## 6. What this means for the next stages

- **[INF] The order of the design holds.** Suspending requests, stage 1, attacks the wait of
  section 1 even before a new driver, because the caller would stay blocked while the disk
  works. How much it gives with the port driver is not known: the copy of each word uses the
  processor.
- **[INF] A better driver alone is not enough.** With the present synchronous `files`, a shorter
  request makes the series shorter, but the other program still waits for all of it.
- The recommendation for stage 2b depends on SB2 and is not given here.
- **OS/2 PPC:** no interface changed, and no new architectural difference.

## 7. Defects found in the instruments

All were in the test image `lbo`, which could not be booted before the iMac. None touches
production.

1. It used named shared memory, which os2sel4 does not have (`DOSCALLS` 300 and 301).
2. It started its child without a path.
3. Its load wrote 4 KB on COM1 at once and stopped everybody for about 325 ms after the last
   phase. The rule of I-8 then found two intervals.

`commit.txt` of each run gives the commit of the working copy, not that of the image; the
SHA-256 beside it identifies the image.

## 8. Not done

- The close of SB1 in A and B.
- [UNK] The delay with other priorities, with several programs at once, or with a delete. For
  the delete there is only R5 of SG: 17, 119 and 525 ms for 1, 8 and 32 MB in B.
