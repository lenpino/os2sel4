# SB3: the instruments of the baseline

**Decided.** On 30 December 2026 the promoter approved the two corrections of section 4,
before any measurement. They are in Spec SB, sections 3.3 and 3.4, and in `scripts/lb.py`.
The text of section 4 is kept as it was asked.

**Summary.** The instruments are ready and work in QEMU without acceleration. The 67
images of `ci.sh` are identical, bit by bit, before and after them. The check of their
rules found two that cannot do what they were written for. No performance was measured: the
iMac was not used.

- Date: 30 December 2026. Spec: `docs/specs/SB.md`, sections 3, 5 and 7. Decision: D-354.
- Code: `00b4422`, in the branch `claude/project-thread-q6a9r5`, over `main` at `2467b95`,
  with Spec SG closed.
- Machine: QEMU 10.0.13 of the container, TCG. **Its times mean nothing** and are given only
  where they show an order of events.
- Marks: [OBS] observed, with its record; [CALC] arithmetic; [INF] inferred; [UNK] not known.

## 1. What was built

| Part | Content |
| --- | --- |
| `servers/files/sellos.*`, `arch/x86_64/sellos_ata.*` | Time stamps of `files` and of its driver |
| `test/lbm/` | Native baseline (A and B): load, six probes and the counter |
| `test/lbo/` | OS/2 baseline (B): `LBO.EXE` is the probe, and its child is the load |
| Image `h9cms` | `h9cm` with the stamps, for criterion 2 |
| `scripts/test-lb.sh`, `scripts/test-lb-perturba.sh` | The runs and criterion 2 |
| `scripts/lb.py`, `test/host/test_lb.py` | Disk, calculation, summary and its 24 host tests |

The stamps are in files of their own. `sellos.cmake` compiles `servidor.c` and `disco.c` as
they are, with the names that they call replaced. A first version with conditional code in
those files changed no instruction, but moved line numbers in the debugging information, and
the SHA-256 differed.

The empty call of the probe is `io.query` of a file of `ram`. In `lbo` it is `DosSetFilePtr`
with a move of 0.

## 2. Acceptance criteria

| Criterion | State |
| --- | --- |
| 1. Production does not change | **Met** [OBS]. The 134 files of the 67 images have the same SHA-256 (`sha256-imagenes-ci.txt`). Both sides were built in the cloud |
| 2. The instrument does not disturb | Pending: it needs A in the iMac |
| 3. The parts add up | Met in function [OBS]: device wait, copy, flush and rest give the service in every call, and the script refuses a run where they do not. The sectors agree with the host test |
| 4. Integrity | Met in TCG [OBS]: 0 findings in each image written. Pending in A and B |
| 5. A verdict for each goal | SB4 |

**Sectors** [OBS]. In `h9cms`, the 138 writes and the 371 reads have the counts of
`test_fat16_sectors`: 268 written for each 65 536 bytes, 600 for the sequence of 512 bytes,
and 319 read for the two files. In `lbm`, each of the writes has 268.

## 3. What the runs showed

`tcg/<probe>/` keeps one boot of each probe, with a short load: 4 writes and 8 reads.

**A program with the priority of the load does not run until the load ends** [OBS in TCG].
With the sleep probe, none of its operations ended during the 4 writes nor during the 8
reads. With the other four, at most one did. Spec SB, 3.3, expected one sample for each
request of 95 ms.

The cause is in the kernel [INF, from its code]. When `files` answers, seL4 passes the
processor to the caller directly, before another ready thread of the same priority
(`possibleSwitchTo` and `schedule` in `src/kernel/thread.c`, 17.0.0). The caller makes its
next request at once. Its time slice almost never runs out, because the ticks fall inside
`files`.

- **For the iMac** [INF]: a program would wait for the whole series of calls, seconds and
  not 95 ms. SB4 will tell.
- **For the design** [INF]: this supports the model already approved. If `files` suspends the
  request, the caller is blocked while the disk works, and the others run.
- **For the measurement:** nothing changes. Each scheduled start still counts with its own
  delay. The limits of G1 and G2 are compared with a value that grows with the length of the
  load, which has to be said beside it.

## 4. Two rules that must be decided before measuring

Both rules were fixed in advance so that nobody adjusts them after seeing a result. For
that reason this report asks now, and changes nothing by itself.

### 4.1 The stop of I-8 (section 3.3)

**The problem.** Condition 3 asks that no other process leave a stamp inside the gap of the
counter. After a stop, the probe has a late wake pending and a higher priority. So it runs
before the counter and leaves its stamp inside the gap [INF; reproduced with synthetic
records in the host test, not in B]. With any periodic probe the rule would find nothing.
It would only work in the boots without a probe.

**The proposal.** An interval is the stop only if:

1. The boot is of B.
2. For more than 155 ms, nobody read the clock: neither the counter, nor `files`, nor its
   driver, nor the load, nor the probe.
3. It is the only interval of that kind in the boot. With two or more, none is removed.

It keeps the intention of the original: a long disk request is not taken for the stop,
because the driver reads the clock at least twice for each sector. It also finds a stop
inside a request, which the original cannot. The full result and the adjusted one are both
kept, as approved. The script already calculates the two readings and writes both counts;
the adjusted result uses the proposal, and changes if it is not approved.

### 4.2 When a limit is corrected (section 3.4)

**The problem.** A limit changes if the difference between boots is larger than 10 % of it.
The limits are of the future system, for example 10 ms for G1. The value under load of
today is far above, and may be of seconds (section 3). A normal variation between boots
would then be larger than 1 ms, and the rule would order to correct almost every limit
without a real reason [INF].

**The proposal.** For G1 and G2, that condition is applied to the value without load, which
says how fine the machine can measure. The value under load is reported with its
difference between boots. For G3 and G4 the rule stays.

The sleep of G1 has no such value in its limit, because it is a difference. Its absolute 95th
percentile without load is used.

Today the script applies the rule as the spec words it, to the value under load. It changes
only if the proposal is approved.

## 5. Checks of section 7

| Point | Result |
| --- | --- |
| 1. Points of the stamps | Every request enters through the five generated demultiplexers, the new operations of SG included. The stamps are there |
| 2. Sector counts | 268 writes stay. The extra write of ARCHIVE is only for a write inside the size of a file that has it clear: 1 sector, before the data. Growing writes and new files do not have it, so the loads do not |
| 3. Reference of G3 and G5 | Pending: `h9cm` and `h10am` in the iMac |
| 4. Measurement of R5 | Usable as it is: B only, 5 boots; a delete of 1, 8 and 32 MB stops everybody for 17, 119 and 525 ms. Version measured: the delete in one request of `main` at `2467b95`, with the chain in order. A fragmented file is I-19: about 33 s for 8 MB [INF], not measured |
| 5. Table of dependencies | Copied into the approved design, section 4 |
| 6. Test images | `h9cn` and `h9cm` in A, and `h9cm` and `h10am` in B, build |
| 7. Versions of the iMac | Pending. `test-lb.sh` writes them in each run |

I-20 (112 instead of 82) does not touch the baseline: no load fills the disk.

## 6. What was not checked

- **`lbo` was built and never booted**, because the monitor needs VT-x. `lbm` in B was only
  built too. Their first run in the iMac can show defects.
- The runs of `test-lb.sh` in A with hvf and in B, and `test-lb-perturba.sh`.
- `scripts/ci.sh` as one run. Its parts ran in the cloud: the host tests (all pass), the portability,
  kal42 and architecture rules, and the 67 builds, all without new findings.
- `scripts/check-analisis.sh` ends with an error in this container, as in SB1: its cppcheck
  is another version and does not know `OS2SEL4_CONFIG`, now also in `lbmper.c`.
  `-fanalyzer` has no finding in the new files.

**OS/2 PPC:** no new architectural difference; no interface changes. **Other
architectures:** the port accesses are in `arch/x86_64/`; the rest of the native programs is
neutral.

## 7. What SB4 needs

1. The decision of section 4.
2. The iMac, about 3 hours [INF]: criterion 2 (10 boots), the references (`h9cm`, `h10am`),
   and 5 boots of each of the 6 probes in A, in B and in `lbo` (90 boots of 1.5 to 2 minutes).
3. If criterion 2 or a first boot of `lbo` fails, the round stops there.
