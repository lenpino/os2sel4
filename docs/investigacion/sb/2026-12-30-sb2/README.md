# SB2: transfers, interrupt, processor, errors and stop

**Decided.** The promoter approved the recommendation of section 7 on 30 December 2026 (D-357): only
the new specs are authorized, and no implementation. The round is closed (section 10). One reason of section 7 was wrong and is corrected there.

**Summary.** DMA works in QEMU and in Fusion, with correct data, interrupts and recovery. A
transfer of 65 536 bytes takes about 0.1 ms, and 170 ms by the port. The 80 % of free processor is
not reached with transfers one after another (18 to 19 %), and stopping the port does not free the
memory in QEMU 9.2.3.

- Date: 30 December 2026. Spec: `docs/specs/SB.md`, 4.3 to 4.5 and 6. Decision: D-354.
- Code: `ed5ba4e`. Three boots of A and three of B, alternated. All ended with 0 failures.
- Machine: iMac, macOS 26.7.3 (25G342). A is QEMU 9.2.3 with hvf; B is Fusion 26.0.1.
- Marks: [OBS] observed; [CALC] arithmetic; [INF] inferred; [UNK] not known.
- **Limit of the times:** a foreign process used about half of a core of the iMac in the six boots,
  and in two boots of B there was also some indexing. The probe has one virtual processor. The six
  boots agree in every conclusion, but the times are not those of a quiet computer.

## 1. Acceptance criteria

| Criterion of the spec | Result |
| --- | --- |
| 6. Content, sectors and guards | Met. All the bytes read are the expected ones; the 24 704 sectors of the range have what the probe wrote; the other 232 336 did not change; no guard byte changed |
| 7. Attribution of the interrupt (D-326) | Met. Every command with the interrupt received its notification (56 195 to 56 846 in each boot of A, 95 063 to 95 957 in B). None of the 1249 commands with the interrupt off gave one, and nothing was pending before any command |
| 8. A normal read after the error and after each reset | Met, in all the cases |
| 9. A result of the stop test for A and B | Met. Section 4 |
| 10. Records | Commit, versions and SHA-256 are in section 8. The raw logs stay on the iMac, as the promoter chose for the baseline; so they cannot be checked from the repository alone |

## 2. Times of a transfer [OBS]

Median in µs, lowest and highest of the three boots; 64 commands in each boot. The time includes
building and checking the command and clearing its cause.

| Operation, bytes | A, polling | A, interrupt | B, polling | B, interrupt |
| --- | --- | --- | --- | --- |
| Read, 512 | 116–130 | 73–75 | 32–52 | 40–42 |
| Read, 4096 | 102–118 | 73–75 | 26–54 | 39–41 |
| Read, 16 384 | 110–114 | 82–84 | 41–55 | 47–48 |
| Read, 65 536 | 109–126 | 84–98 | 36–73 | 51–65 |
| Write, 512 | 133–143 | 75–79 | 40–57 | 45–47 |
| Write, 4096 | 88–113 | 75–88 | 57–60 | 46–47 |
| Write, 16 384 | 109–118 | 82–89 | 60–61 | 48–55 |
| Write, 65 536 | 117–137 | 85–88 | 48–66 | 52–60 |
| Flush, after 65 536 | 263–311 | 196–201 | 16–17 | 22–23 |

- **The size hardly matters:** 65 536 bytes cost about the same as 512. The cost is that of a
  command, not that of the bytes. [OBS]
- **Against the port driver:** 65 536 bytes take about 170 ms by the port in A (section 2 of the
  spec). The limit was 17 ms, and DMA takes about 0.1 ms. [CALC]
- **These are disks of a virtual machine.** The data may come from the memory of macOS, so the
  figures do not predict a physical disk. The flush of B is so short that it proves nothing about
  the data reaching the medium; A declares its write cache active and B does not. [INF]
- **Copy** between a DMA buffer and normal memory: 65 536 bytes take 1.2 µs in A and in B, 1 to 2 %
  of the transfer. [OBS]

## 3. Free processor

Reads and writes of 65 536 bytes one after another, without a pause, for 2 s. The counter thread
has a lower priority than the probe.

| | A | B | Criterion |
| --- | --- | --- | --- |
| Free, by polling | 0 % | 0 % | — |
| Free, by interrupt | **18.1–18.6 %** | **18.0–19.3 %** | 80 % |
| Duration of a command, by interrupt | 71–74 µs | 41–44 µs | — |
| Processor that a command uses, by interrupt | 58–60 µs | 34–35 µs | — |

**The 80 % is not met.** The criterion is not changed here. The cause, from the parts of 64
commands (medians, read):

| Part | A | B |
| --- | --- | --- |
| Build and check the addresses | 0.4 µs | 0.3–0.4 µs |
| Issue: one write to a register | 13 µs | 10–11 µs |
| Wait for the interrupt | 29–45 µs | 22–25 µs |
| Clear the cause | 27–28 µs | 10–11 µs |
| Of the wait, what the counter received | 45–55 % | 53–57 % |

- **The device answers almost at once** [OBS], so there is little time to give to others. The more
  the device waits, the larger the free part; here it waits tens of µs.
- **The rest is mostly the cost of the virtual machine** [INF]: a write to a register leaves the
  virtual machine and returns. In A, only reading a register costs 6.3 µs.
- **Why the counter receives only half of the wait** [UNK]. Probably the delivery of the interrupt
  and the changes of thread, which this probe does not separate.

**The real gain.** The processor used for 65 536 bytes goes from about 170 ms, by the port, to
about 0.06 ms in A: some 2800 times less [CALC]. The percentage does not show it, because in the
same 2 s the probe moves some 27 000 blocks and the port could move about 12. At the pace of the
port, a block each 170 ms, the disk would leave more than 99.9 % free [CALC]. It is like measuring
a faster lorry by the hours its driver rests when it is always loaded again at once.

**What this does not say.** The real load of G4 is a growing write in FAT16, with many small
commands and flushes. Its free processor with DMA was not measured: it needs a driver. [UNK]

## 4. Stop with a command in progress

A read of 8 MB over the same buffer of 65 536 bytes. 100 attempts of each procedure in each boot,
all valid. The control, without any stop, saw the writes in 30 of 30 attempts in A and 29 of 30 in B.

| | A, QEMU 9.2.3 | B, Fusion 26.0.1 |
| --- | --- | --- |
| **(a) Stop the port:** attempts with late writes | **300 of 300** | 0 of 300 |
| (a) Median duration | 20 µs | 1434–1554 µs |
| (a) The read had ended when the procedure ended | 0 of 300 | 300 of 300 |
| **(b) Reset the controller:** attempts with late writes | 0 of 300 | 0 of 300 |
| (b) Median duration | 624–645 µs | 1511–1712 µs |
| (b) The longest | 1.1 ms | 19.4 ms |
| (b) The read had ended when the procedure ended | 300 of 300 | 300 of 300 |

- **In QEMU 9.2.3 the port says that it stopped and the memory keeps changing** [OBS]: the data and
  also the control memory. A buffer released at that moment would be overwritten.
- **By the rule of 4.5, buffers are released only after a reset of the controller.**
- **The zeros are experimental evidence, not a guarantee of a safe stop.** They hold for these
  versions and these attempts. In all of them the read had already ended, so what was seen is that
  the procedure waited for the command. A command that never ends was not tested. [INF]
- The result also depends on the version: QEMU 10.0.13, without acceleration, waits in (a) and had
  no late writes [OBS, only functional].
- The reset of a single port was used to recover, but its late writes were not measured.

## 5. Standard and implementation

What a driver may assume is in the second column. The others are particular to each program, and
no driver should depend on them.

| Matter | AHCI 1.3.1 | QEMU 9.2.3 | Fusion 26.0.1 |
| --- | --- | --- | --- |
| Port stopped (CR at 0) | It clears CR on entry to the state and checks the DMA engines afterwards (5.3.2.10, p. 50). Not a clear promise that no data will arrive [INF] | CR falls at once; the copy goes on | CR falls when the read ends |
| Controller reset | All the state machines of transfer return to idle (3.1.2, p. 18). If it is not over in 1 s, the controller is hung (10.4.3, p. 107) | Waits for the read | Waits for the read |
| Descriptors in a command | Up to 65 535 | 1024 worked. In 10.0.13, 4096 failed | 1024 rejected («command table too large 16512»); 128 worked. Its limit is [UNK] |
| Error of a read past the end | PxIS bit 30, and ERR in the status | Error byte 04h | Error byte 02h |
| Ports | Only those marked in PI | 6 | 30 |

[INF] For the driver: few descriptors, which is easy with contiguous buffers; to look at the
failure and not at the value of the error byte; and never to take CR at 0 as permission to reuse
memory.

## 6. Error

A read past the end of the disk fails with the task file error, by polling and by interrupt. The
buffer does not change, the port recovers without a port reset, and the next read is correct [OBS].

## 7. Recommendation

By the table of section 6 of the spec, the result is the second row: it works, but frees less
processor than was asked. The gain is reported and the promoter decides.

**Decision 1. Stage 2b.** Recommended: **write the spec of stage 2b with AHCI**, without
implementing it yet. The two machines work with one driver, the time is 170 times better than the
limit, and the processor for each block falls some 2800 times. The alternative is to keep the port
driver, which leaves the processor copying each word.

**Decision 2. The load of G4.** Recommended: **keep the 80 % and measure it with the same work in
the same time as the baseline**, not with a disk that never rests; and report beside it the
processor used for each block. With the present form, a faster device gives a worse figure. The
alternative is to keep the measure without a pause, and then G4 will not be met in these virtual
machines with any driver that issues each command separately [INF].

**What the results ask of the spec of 2b:**

1. **Interrupt, not polling.** Polling leaves nothing free. In A it is also slower; in B neither
   is always better.
2. **Buffers.** They return to the pool when their command ends, or after a complete reset of the
   controller; never because the port stopped. If the reset does not end, they are not used again
   and the disk is declared out of service. The spec must say what it takes from the standard.
3. **A bounded pool with copy.** The copy is 1 to 2 % of the transfer, so these measures do not
   justify zero-copy.
4. **Large requests before more parallelism.** The cost is for each command. The first gain is to
   join sectors; several commands at the same time can wait.
5. **A reset affects all the disks of the controller.** The spec must say what happens to the
   commands of the others, or measure the reset of one port.
6. **Durability.** Nothing here allows fewer flushes: D-323 stays.

**Order.** The baseline showed that another program waits for the whole series of requests, not
for one. With DMA each wait is shorter, but it remains while `files` waits without yielding. So
suspending requests is still needed and does not depend on AHCI. Recommended: write first that
spec, and that of 2b after it, over the same way of waiting. [INF]

**Correction, 30 December 2026.** The first version called this «stage 1»; in the approved design it is
stage 3, and stage 1 is to write less. The decision card also said that it would attack the wait of
the other programs before there is a new driver. That is wrong: with the port driver `files`, of
higher priority, copies with the processor, so the programs would still not run. The gain on the
real disk arrives with both, suspension and the disk server (`docs/specs/SR.md`, section 2).

**G3 with DMA**, the growing write of 65 536 bytes, had to be set after the probe. The write moves
268 sectors. Even with one command for each, they would take about 21 ms in A, without the flushes
nor the work of `files` [CALC]; today it takes about 381 ms. The value is proposed in the spec of
2b, when the number of commands and flushes is known.

**OS/2 PPC and extension.** No interface is defined, so there is no new architectural difference.
The probe uses addresses and block numbers of 64 bits; what is of x86 stays in `arch/x86_64/`.

## 8. Records

SHA-256 of the images, equal in the three boots of each configuration:

| File | SHA-256 |
| --- | --- |
| A, `kernel.elf32` | `f24fc11cff1dad78688aeec95fc13044f5ba859636f44c26f5a217d9d230a8c9` |
| A, `roottask.elf` | `9577426901246c1a5aaa220402a8849a6bff56253ec79fd12de4e121ee472e8f` |
| B, `kernel.elf32` | `96b96dfb78cab50556778da57176de9c822fe6f10693152921c2d04293b298ed` |
| B, `roottask.elf` | `25d303bd64d20dd03739bfa0db932691f060b89f1fe09f6875d83cdb9e99cc40` |
| Disk, before | `e3aaaa55de344ee1d9bb757f20700bb04d0ab4760c27420ecaeabf81a1718ad5` |
| Disk, after | `58da4405723928fddd00bceb9e739079d915c06c80559aa22311ff37f2467e06` |

The raw logs are on the iMac, in `out/corridas/sb2/` of the working copy of the baseline:
`2026-12-30T090757`, `T092029` and `T092234` for A, and `T091851`, `T092129` and `T092334` for B.

**The first runs**, of `ca45c8f`, are also kept and are not in the tables. A passed, with late
writes in 96 of 97 valid attempts of (a) and none in 97 of (b). B stopped at step 8, because Fusion
rejected the 1024 descriptors of the large read. The probe was corrected to use 128.

## 9. Not covered

- A command that never ends, a disk that disappears, a controller that does not finish its reset.
- Several commands at the same time, and several disks.
- A physical machine, and whether a flush reaches the medium.
- The integration tests of `scripts/ci.sh --run`. They run at the close of the whole Spec SB.

## 10. Local verification and close

`scripts/ci.sh --commit a990f94`, on the iMac, on 30 December 2026: **code 0, «ci: OK»** in about 38
minutes. After that commit only documents changed. [OBS]

| Step | Result | Time |
| --- | --- | --- |
| Host tests, 33 sets with ASan and UBSan | ok | 820 s |
| Build of A | ok | 172 s |
| Build of B | ok | 443 s |
| Analysis, without new findings | ok | 812 s |
| Architecture rules, with the two exceptions of D-354 | ok | 1 s |

- No condition of the previous check was accepted by hand. The first attempt was blocked, because
  seven images of the baseline came from older sources. They were copied, with their SHA-256 checked,
  and built again.
- One notice that does not block: `grub-pc-bin` and `grub-common` are `2.12-9+deb13u4`, and
  `toolchain.lock` records `2.12-9+deb13u2`.
- The logs are in `out/ci/` of the working copy of the baseline.

With this, SB2 is closed.
