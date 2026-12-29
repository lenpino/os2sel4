# Spec SG, R5: close

The promoter must decide whether Spec SG closes, and accept the differences of the baselines
that criterion 8 does not name (section 3). The other seven criteria are met. The delete of a large file stops every OS/2 program while it lasts:
0.53 s for 32 MB. The recommendation is to close the spec, and to treat that stop in the disk
driver of Spec SB and not with a delete in steps (section 1).

| Test | Commit | Result |
| --- | --- | --- |
| `scripts/ci.sh --run` | `56aa02e` | `ci: OK`, whole, in one run of 64 minutes |
| `test-sg.sh B` | `9865f78` | 1864 data equal to ArcaOS; 0 without a rule, 0 rules without use; the manifest of R4, byte for byte |
| `test-sgn.sh A` and `B` | `9865f78` | pass; A = B |
| `test-h10mx.sh B` | `9865f78` | every difference classified |
| `test-sgm.sh B 5` | `56aa02e` | pass |

The runs are of the iMac of the promoter. Between `87be866`, the commit of R4 with its
corrections, and `56aa02e`, nothing changed in `servers/`, `lib/`, `guest/`, `idl/`, `api/` or
`monitor/`. **R5 found no defect in the system.** The faults were in tests (section 2).

## 1. Measurement: another process during a delete

One process deletes a file of 1, 8 or 32 MB. Another one calls one operation without stop, and
keeps the longest time between two answers. The image is `sgm` (`test/sgm/README.md`), in B: five
boots on fresh disks, commit `56aa02e`, all with `rc=0`. The host checker found nothing, and the
five images written are equal. Times in ms: median (minimum to maximum).

| The other process calls | File | `DosDelete` | Longest wait of the other process |
| --- | --- | --- | --- |
| `DosQueryCurrentDisk` (`os2`) | no delete | — | 0.4 (0.3 to 2.4) |
| | 1 MB | 16.8 (16.6 to 16.9) | 17.1 (16.9 to 17.2) |
| | 8 MB | 119.1 (114.6 to 123.2) | 119.3 (114.8 to 123.6) |
| | 32 MB | 524.8 (520.1 to 541.9) | 525.2 (520.5 to 542.3) |
| `DosSetFilePtr` (`files`) | no delete | — | 0.4 (0.3 to 1.8) |
| | 1 MB | 17.2 (16.4 to 20.5) | 17.5 (16.7 to 20.7) |
| | 8 MB | 118.8 (116.9 to 126.8) | 119.0 (117.2 to 127.1) |
| | 32 MB | 528.3 (519.5 to 548.3) | 528.7 (519.9 to 548.6) |
| nothing, it only reads the clock | no delete | — | 0.1 (0.1 to 3.0) |
| | 1 MB | 16.9 (15.9 to 17.6) | 17.1 (16.1 to 17.7) |
| | 8 MB | 114.4 (109.1 to 121.3) | 114.5 (109.3 to 121.5) |
| | 32 MB | 493.7 (477.9 to 505.2) | see the note |

**Note.** In the last row the longest wait was in the delete in 2 of 5 boots. In the first boot,
the only one whose lines were read whole, it began after the delete and lasted 498 ms. That fits
the stop of about 500 ms, once per boot in B, of I-8 [INF]. It hides the value of that row, and
does not touch the others: there, the longest wait was in the delete in every boot.

**Verified.**

- The wait is the whole delete, and it is the same for `os2`, for `files` and for a program that
  calls nobody.
- The time grows with the FAT sectors of the chain, about 8 ms for each one (512 KB of file). The
  expected writes are 1 + 2 `s`: 5, 33 and 129. This image does not count them; the host tests do.
- The driver waits for the disk in a loop, without giving up the processor
  (`servers/files/arch/x86_64/ata_pio.c`, `esperar`).

**Inferred.**

- The cause of the stop is not the queue of the server. `files` has priority 200 and a program
  has 100, and `files` does not leave the processor while the disk works. So the other program
  does not run at all.
- The longest delete possible on FAT16 is about 2.1 s. A FAT has at most 256 sectors, whatever
  the size of the volume, and 64 of them took 0.53 s.
- A delete in steps would not solve it by itself. Between two steps, `os2` (190) would ask for the
  next one before a program (100) runs. It would let in the requests that already wait, and it
  would add states of a delete half done.

**Recommendation.** No delete in steps now. The stop is a cost of every operation with many
sectors, not of `DosDelete`. The disk with interrupts and DMA of Spec SB attacks the cause.

**Limits.** One machine, B only. The counter advances in coarse steps in Fusion, so a few ms
say nothing. Another process of the user used 1 of the
12 cores of the Mac.

## 2. Two tests that R4 left behind

The first `ci.sh --run`, at `9865f78`, failed. `scripts/ci.sh` without `--run` does not execute
these tests, so R4 closed without seeing them. The 46 tests that did not run were run apart: 43
passed.

| Test | Cause | Correction |
| --- | --- | --- |
| `h10bn`, A and B | R4 took eight directories out of the disk of `h10b`, whose probes now make them. `h10bn` used the same disk, and its client does not make them | `1ba08c6`: its disk is again the one of before, byte for byte |
| `h10t`, B | It expected error 82 in a full subdirectory (D-339, 5). D-352 (9) replaced that: the directory grows, as in ArcaOS | `2b1d759`: it expects the file, one more cluster with only its entry, and the first one unchanged |
| `s6b`, B | One `DosSleep(50)` of 496 ms. It is the value of I-8, and it did not come back in three runs nor in the complete one [INF] | none |

## 3. The acceptance criteria

| Criterion | Result | Evidence |
| --- | --- | --- |
| 1. Same results as ArcaOS | Met | `test-sg.sh B`. 8 data are of `CON` and `NUL`, a gap of `DosOpen` older than SG (F7 of `docs/specs/H9.md`), with their rule |
| 2. No shared chain after a failure | Met | `test_remove.c`, `test_change.c` and `test_dirs.c`: a failure in each write and each read, and a new mount |
| 3. The host checker finds nothing | Met | `test-sg*.sh`, `test-h9c*.sh`, `test-h10*.sh`, `test-sgm.sh` |
| 4. A refused operation writes nothing | Met | The same host tests count the writes |
| 5. No long name without its file | Met | `test_remove.c` and `test_dirs.c` |
| 6. Native client in A and B | Met | `test-sgn.sh` |
| 7. Searches and read-only files | Met | `test_dirs.c`, `test_remove.c`, group j and i of the contrast |
| 8. The previous baselines | **Met with precisions** | Below |

**Buffers at the end of a page** (section 8, «Tests»). The case was missing, and `SGM.EXE` has it.
Query and set, by path and by handle, with nine sizes: from 22 bytes they give 0; below, 111 the
query and 122 the set. No call touches a byte outside the size, and the guard byte is unchanged.

**Criterion 8.** `compare-baseline.py` compares 124 serial logs with `baseline-SC-R2`, of
`550c50d`, before SG. 97 are equal and 27 differ.

| Class | Files |
| --- | --- |
| Effect of SG | `B-h10b.com1`, `B-h10b.com2`, `B-h7.com2` |
| Only moved code addresses | `h9bn`, `h9cn`, `h10bn`, `h10cn`, `h10dn` and `s12n` in A and B; `B-h10a.com2`, `B-h7b.com1` and `B-h7b.com2` |
| Only times, cycles or numbers of the boot | `h9a` in A and B; `B-h6b.com2`, `B-h6bk.com2`, `B-h10c.com1`, `B-h10de.com1` |
| Number of redraws of the screen; the rest is equal | `h6s.com1` in A and B |
| A counter, `d16`, 200 before and 202 now | `B-h10dc.com2` |

The effects of SG, one by one. The first is the one that the criterion names, and **the others are
new, for the promoter to accept**:

1. `mkdir_rc` of `h10b` goes from 1 to 0.
2. In `h10b`, `H10FIND.c.raiz` counts 8 entries and not 9, and `E0.TXT` comes before `H10C`. The
   disk no longer brings the directories, so `H10F` does not exist yet at that moment [INF]. The
   contrast with ArcaOS of `h10b` passes.
3. The lines «VMCALL desconocido» of `DOSCALLS.270` (`h10b`) and `DOSCALLS.259` (`h7`) are gone,
   because those calls now exist.
4. The transcript of `h10t` changes as section 2 says. It goes to the disk and not to the serial
   logs, so the comparison does not show it.

`d16` is not of SG: it already went from 200 to 201 between two runs of Spec SC
(`docs/investigacion/lfs-pfs/2026-12-27-sc-r2-r3/evidencia/r3/baseline-verdicts.txt`). The comment
of `compare-baseline.py` that says that it does not change in that case is wrong. The script was
not changed.

## 4. Not verified

- The measurement in A, and in other machines.
- The number of sectors that `files` wrote in the image `sgm`.
- The cases that the reports of R3 and R4 mark as not asked to ArcaOS.

R3b (move between directories) stays deferred, and `ulAttribute` for a new file stays a
documented limitation. Neither is part of this close.

## 5. Evidence

It is in the iMac of the promoter, not versioned.

| File | SHA-256 |
| --- | --- |
| `out/corridas/sgm/2026-12-29T190936-B/resumen.txt` | `ad6d33947b0b57d5b4283efec47a5ef5d3bba8ee230799c780a3926ee132c8cf` |
| `out/corridas/ci-SG-R5-2/comparacion.txt` | `50042d5f1c0269291abeee935b434b30f27921cf9f15da90b44925b5f54a63e4` |
| `manifiesto.txt` of `sg` | `042e35533e109c5b6546bb1996ac4113206d6004f9c4954f11c01c1bf1c8e3c4` |

`out/baseline-SG-R5/` is the new baseline.

**A trap of that machine.** Each build calls `docker build`, which starts
`docker-credential-desktop`. macOS asked for a permission each time, and the build waited about
two minutes. With a temporary `DOCKER_CONFIG` without `credsStore`, a build took 9 s and asked
nothing.
