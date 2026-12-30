# Spec SB: baseline and AHCI proof of concept

- Status: **approved** by the promoter on 29 December 2026, with five precisions,
  written into sections 3.3, 3.4, 4.2, 4.5 and 5. Not authorized: the definitive driver,
  the disk server and the asynchronous block contract.
- Depends on: Spec SG closed, for the baseline. The part of SB1 in QEMU in the cloud
  goes first, in its own branch (section 5).
- Origin: the approved design [os2sel4: concurrency and performance
  design](https://claude.ai/artifact/LmgmPCR9L82wzj8PPcJ5jJ), stages 0 and 2a.
- Applicable decisions: D-04, D-143, D-185, D-186, D-189, D-201, D-255, D-293, D-319,
  D-320, D-323, D-324, D-326, D-331, D-351, D-353.
- Recorded decisions: D-354, with the text of section 9; D-356, with the result of the
  baseline; and D-357, with the result of the AHCI probe.
- Rounds closed: SB3, SB4 and SB1, on 30 December 2026. SB2, authorized that day only for
  the probe, is measured, and its recommendation approved; its close waits for `ci.sh`.
- The working document, with a summary in Spanish for the promoter: [Spec
  SB](https://claude.ai/artifact/Fnc7TmCg3ipXutjxyfxhNR).

**Marks.** [OBS] measured or read in code; [CALC] arithmetic on measured values; [INF]
inferred; [UNK] not known. A is QEMU with hvf; B is VMware Fusion. Code is that of
`main` at `6973856`.

## 1. Scope

**Included**

- Measurement images, their clients and their scripts.
- Optional time stamps in `files`, compiled only in those images.
- An AHCI probe that is its own root task, as the probe of H9 R1 was.
- The confirmed or corrected limits G1 to G5, and a recommendation for stage 2b.

**Excluded**

- Any change in how a server works, in the IDL, in an OS/2 API or in `bloques.h`.
- An AHCI driver, a disk server, suspended requests, or fewer writes. Those are stages
  1, 2b and 3, each with its own spec.
- Several cores, the physical machine C, NCQ and hot plug.

H10SH 0.2 does not depend on this spec.

## 2. What is known before starting

| Fact | Source |
| --- | --- |
| Port reads of 64 sectors take 1326 µs for each sector in A, so 65 536 bytes take about 170 ms | H9a R3, section 6 [OBS]; product [CALC] |
| A growing write of 65 536 bytes takes 381 ms in A, in four requests of about 95 ms | SC R4 [OBS] |
| In B the clock advances in coarse steps, and the guest stops once for each boot, for about half a second | H9a R3, section 6; I-8 [OBS] |
| A low-priority process that only reads the clock already exists, `i8gira`, with priority 50 | `test/i8/servers.toml` [OBS] |
| seL4 can create a handler for an MSI interrupt, and gives the physical address of a frame | `seL4_IRQControl_GetMSI`, `seL4_X86_Page_GetAddress` at `62e345c` [OBS] |
| Neither A nor B has an IOMMU: `KernelIOMMU` is OFF, and `vvtd.enable` is FALSE in Fusion | `configs/`, `scripts/fusion/os2sel4.vmx.in` [OBS] |
| QEMU accepts an AHCI controller in the machine type that A uses. It shows PCI 8086:2922, a 4 KB BAR5 at 0xFEBB1000 and interrupt line 11 | Started in the cloud with QEMU 8.2.2, without os2sel4 [OBS]. The iMac has another version |
| VMware offers virtual AHCI since hardware version 10; the project uses 22 | [Broadcom, article 305018](https://knowledge.broadcom.com/external/article/305018/advanced-host-controller-interface-in-vi.html), written for ESXi. For the installed Fusion [UNK] |

### The processor count of seL4

**It is not proposed as the main measure.** With `track_utilisation`, the kernel reads
the time at each entry and at each exit (`include/kernel/traps.h`). On x86 each reading
executes `CPUID` twice, before and after `RDTSC` (`include/arch/x86/arch/benchmark.h`).
[OBS] `CPUID` always leaves an Intel virtual machine, so each kernel entry would gain
four exits. [INF] A sector by the port makes at least 256 kernel entries, so the
instrument would change most what it measures.

The approved design named this count in its section 2. Section 3.3 below replaces it
with a counter client. The count can still be a cross-check in the AHCI probe, where
kernel entries are few.

## 3. Part one: the baseline

### 3.1 Images

| Image | Where | Content |
| --- | --- | --- |
| `lbm` | A and B | Servers of `h9cn`, a native load client, and one native probe client for each run |
| `lbo` | B | Based on `h10am`: an OS/2 program as load and another one as probe |
| `h9cm`, `h10am` | As in SC | Repeated without changes, as the reference of G3 and G5 |

They are not part of `ci.sh`, because they measure performance and depend on the
machine. Each boot uses a fresh disk.

### 3.2 Loads and probes

One load and one probe at a time.

| Load | What it does |
| --- | --- |
| None | Reference of each probe |
| Write | 64 calls of 65 536 bytes, in new files of 1 MB |
| Read | Reads a file of 4 MB from start to end, in calls of 16 384 bytes, twice |
| Delete | Not repeated: the measurement of R5 of SG is used |

Each load begins after one growing write, so that the scan of the FAT after a mount
stays apart, as in SC. By the times of SC R4, the write and the read each last more than
20 s in A. [CALC]

| Probe | Goal | What it repeats |
| --- | --- | --- |
| Sleep | G1 | A wait of the time server |
| Pipe | G1 | A round trip of one byte through a pipe of its own |
| Other volume | G2a | A read of 512 bytes in `ram` |
| Same volume | G2b | Open and close of a file whose directory is in the cache |
| Counter | G4 | Only computes, with priority 50 |
| Empty call | Cost of IPC | An existing query of `files` that touches no volume; the report names it |

### 3.3 How each value is taken

**The delay counts from the scheduled start.** A probe has a start every 20 ms. Its
delay goes from that instant to the end of the operation. If one operation ends late,
the starts that it covered count too, each with its own delay. A probe that simply
repeats would make one sample during a wait of 95 ms and hide the problem.

**A sleep is judged by its additional delay.** A sleep is late by nature: the clock of
OS/2 advances in steps of 31 ms, and the wake waits for a step. The limit of G1 for a
sleep therefore applies to the additional delay that the storage activity causes: the
value under load minus the value without load, of the same percentile, probe and boot.
The two absolute values are reported beside it. The pipe probe keeps its absolute limit.

**Three times for each request of `files`.**

| Time | Stamps |
| --- | --- |
| Queue | Client sends; `files` receives |
| Service | `files` receives; `files` answers. Inside it, the driver adds up three parts: waiting for the device, copying through the port, and flush |
| Return | `files` answers; client continues |

The stamps go to memory and are written to COM2 at the end. The host joins the records
of client and server by process and order. A call to `objects` only shows its total and
the part spent in `files`; the wait inside `objects` is their difference.

**Processor.** The counter client runs only when nobody else wants the processor. Its
count under load, divided by its count without load in the same length of time, is an
indicator of the effective computing capacity available. It is not an exact account of
processor time. It is a lower bound for G4: a normal program, with priority 100, would
obtain at least that share. [INF]

**Clock.** In A single samples count. In B only totals of a sequence and the counter are
compared; its fine latencies are informative. The stop of I-8 usually comes about 13 s
after the start, so a long load in B will meet it. Its results are therefore written in
segments of 2 s.

**The interval of I-8 is identified by a rule fixed now**, applied by the host script
and never by hand. Conditions 2 to 4 were corrected by the promoter on 30 December 2026,
before any measurement (report of SB3, section 4.1). An interval is the stop of I-8 only
if the three conditions hold:

1. The boot is of B.
2. For more than 155 ms, nobody read the clock: neither the counter client, nor `files`,
   nor its driver, nor the load, nor the probe. That is the threshold that `time` already
   uses to write a late wait. A long disk request is not taken for the stop, because the
   driver reads the clock at least twice for each sector.
3. It is the only interval of that kind in the boot. With two or more, none is removed,
   and the report says so.

Both results are always kept and published: the full one, with every segment, and the
adjusted one, without the segments that touch the interval. The start, the length and
the segments removed go with them. If the two lead to different verdicts, the goal is
not confirmed and goes to the promoter.

### 3.4 What is reported

- Median, 95th percentile and maximum, with and without load, for each boot and for the
  five boots together. Each probe needs at least 200 samples for each boot.
- Sectors read and written for each request, against the count of the host test.
- A table with each limit G1 to G5, its measured value and one verdict: confirmed, or a
  new value with its reason.

**A limit is corrected only by a rule fixed now.** It changes if the value without load
already takes more than half of it, or if the difference between boots is larger than 10
% of it. The first condition does not apply to the sleep of G1, whose value without load
is already subtracted. That the system is far from a limit is not a reason to relax it.

For G1 and G2 the difference between boots is that of the value without load, which says
how fine the machine can measure; for the sleep it is its absolute 95th percentile. The
value with load is reported with its own difference between boots, which corrects no
limit. For G3 and G4 the rule stays. Corrected by the promoter on 30 December 2026,
before any measurement (report of SB3, section 4.2).

**Limits after the baseline (D-356).**

| Goal | With the port driver | With DMA |
| --- | --- | --- |
| G1, sleep, additional delay | 10 ms | 2 ms |
| G1, pipe | 10 ms | 4 ms, experimental; the architectural goal stays at 2 ms |
| G2a, other volume | 5 ms | 4 ms, experimental; the architectural goal stays at 1 ms |
| G2b, same volume | 60 ms | 5 ms |
| G3, growing write of 65 536 bytes | 230 ms | Set after the probe |
| G4, computing capacity | 40 % | 80 % |
| G5, no median worse by more than | 5 % | 5 % |

The two architectural goals need a future validation with more precise instruments.

**Method of G5.** A comparison uses ten alternating pairs, and the control of the same
image against itself. If the variability does not allow a regression to be told apart,
the result is declared inconclusive, neither passed nor failed. The spec of each stage
fixes how that is judged, before it measures.

## 4. Part two: the AHCI probe

### 4.1 Form

The image `ahci` has one program, its root task, without servers and without `files`. It
writes its evidence on COM2 and is not a driver: stage 2b is written from its own spec.
The disk hangs from an AHCI controller, and the CD of Fusion stays on IDE:

- **A:** `-drive if=none,id=d0,format=raw,file=…`, `-device ich9-ahci,id=ahci0` and
  `-device ide-hd,drive=d0,bus=ahci0.0`, with the machine type and the cache mode of
  today.
- **B:** `sata0.present` and `sata0:0` in place of `ide0:0`, over the same kind of raw
  image. [UNK] The exact lines are confirmed in the first run.

### 4.2 Sources before code

Each offset, bit, time and alignment enters `docs/fuentes.md` before it is used, with
its page. The source is the *Serial ATA AHCI 1.3.1 Specification* of Intel, with
ATA/ATAPI for the commands and the PCI specification for the configuration space. The
parts to read are the generic and port registers, the memory structures, the start and
stop of a port, the resets, the recovery of errors, and the handoff from the BIOS.

**These references are completed before the probe is written.** They were read on 29
December 2026 and are in the rows «AHCI probe» of `docs/fuentes.md`, which also say how
each document was obtained and what could not be read in the original. The code of QEMU
and of other systems is evidence of behaviour only, and is not copied (D-04).

### 4.3 Steps

| Step | What it records |
| --- | --- |
| 1. Find | The controller by its class code, the BAR5, whether a device Untyped covers it, the interrupt line and the capabilities, MSI included |
| 2. Prepare | Handoff from the BIOS if it applies, AHCI enabled, port with a device, start of the port, IDENTIFY |
| 3. Transfer | Read and write of 512, 4096, 16 384 and 65 536 bytes, and flush apart, 64 times each, by polling |
| 4. Interrupt | The same with MSI. If there is none, with the interrupt line. The attribution uses the four checks and the negative control of D-326 |
| 5. Processor | A counter thread of lower priority during 65 536-byte reads and writes one after another, by polling and by interrupt |
| 6. Copy | Copy of 512, 4096, 16 384 and 65 536 bytes between a DMA buffer and normal memory |
| 7. Error | A read past the end of the disk, the record of the failure, and a correct read afterwards |
| 8. Stop and reset | Section 4.5 |
| 9. Close | Port and DMA disabled; the host examines the image |

Together with the empty call of section 3.2, this gives the four separate costs that the
promoter asked for: copy, IPC, transfer and processor.

### 4.4 Safety of memory and disk

Without an IOMMU, a wrong address can overwrite any memory, the kernel included. So:

- All the memory for DMA is one contiguous pool of the probe, with guard frames filled
  with a pattern on each side.
- Before each command, a single function checks that every address and length given to
  the device is inside the pool. If not, the probe stops without issuing it.
- The guard frames are checked after each step.
- The probe writes only a fixed range of sectors of a disposable image. The host checks
  that no other sector changed.

### 4.5 Can a buffer be reused after a stop?

**The probe must show when the device has really stopped writing.** In QEMU 9.2.3,
clearing the start bit of the port clears the «running» bit at once and does not cancel
the copy in progress; a reset of the port or of the controller does cancel it
(`hw/ide/ahci.c`, `hw/ide/core.c`, read as evidence of behaviour). [INF] So the
«running» bit alone would not prove that the buffer is free.

The test repeats this 100 times for each procedure:

1. Issue one large read, whose descriptors point again and again to the same small
   buffer.
2. While it is still in progress, apply the procedure: (a) stop the port and wait until
   it reports that it stopped, or (b) reset the controller.
3. Fill the buffer with a mark, wait 100 ms, and look for any changed byte.
4. Reset, start again, and read a known sector.

An attempt counts only if the command was in progress at step 2. With fewer than 20
valid attempts, the result is «not shown», not «passed».

**The absence of late writes is experimental evidence, not a universal guarantee of a
safe stop.** It holds for the device, the version and the attempts of the report. No
result of this probe may be cited as proof that a procedure is safe in another
controller, in another version or in the physical machine.

**Consequence for stage 2b.** If procedure (a) shows late writes in A or B, buffers are
released only after a reset. If procedure (b) also shows them, AHCI does not advance and
the promoter decides. If neither shows them, the spec of stage 2b still has to say what
guarantee it takes from the AHCI specification and what it does when a device does not
stop.

## 5. Rounds

Each round ends with a report and stops for review. SB1 and SB2 are independent of SB3
and SB4.

- **SB1. AHCI: sources, find and prepare.** Sections 4.2 and 4.3, steps 1 and 2, in A
  and B. It has an early part and a close, described below.
- **SB2. AHCI: transfers, processor, errors and stop.** The remaining steps, and the
  recommendation for stage 2b.
- **SB3. Instruments of the baseline.** Images, clients, stamps, host scripts, and the
  check that they do not disturb. First, the checks of section 7.
- **SB4. Baseline.** Five boots for each case, the table of limits, and the close.

**The early part of SB1 is not its close.**

|  | Early part | Close |
| --- | --- | --- |
| Where | QEMU without acceleration, in the cloud | A, with hvf in the iMac, and B, in Fusion |
| When | Now, in its own branch | When SG is closed and the iMac is free |
| What it shows | Only function: the steps work or fail | Function in the two configurations of the project |
| Times | None is reported | None is needed until SB2 |

SB1 is closed only when steps 1 and 2 ran in A and in B, `scripts/ci.sh` is green over
the code of `main` with SG, and the promoter reviewed the report. SB2 does not start
before that review.

**Tests in the host.** The calculation of delays from scheduled starts, the joining of
records, the percentiles, and the function that validates the addresses of a command,
with cases at the limits and with overflow.

## 6. Acceptance criteria

### Baseline

1. **Production does not change.** The images of `ci.sh` built before and after SB3 have
   the same SHA-256. If one differs, the cause is explained or the round stops.
2. **The instrument does not disturb.** In A, no median of `h9cm` with the new stamps is
   more than 2 % above the one without them, taken on the same day and in alternating
   order. If the difference between boots is larger than that, it is reported and the
   criterion goes to the promoter. Result: not met, and accepted with its cost written
   (D-356).
3. **The parts add up.** Device wait, copy, flush and the rest give the service time,
   and the rest is shown and not hidden. The sector counts equal those of the host test.
4. **Integrity.** The host checker finds nothing in any image written, in A and B.
5. **Every goal has a verdict** by the rule of section 3.4. A goal that could not be
   measured is reported as such.

### AHCI probe

6. Every transfer has the right content, checked by the probe and by the host. No sector
   out of the range changes, and no guard byte changes.
7. The interrupt is attributed with the checks of D-326, or the report says that it
   could not be.
8. After the error and after each reset, a normal read works.
9. The stop test gives a result for A and for B: late writes, no late writes, or not
   shown.
10. The raw logs, the commit, the versions of QEMU and Fusion and the SHA-256 are kept
    in `docs/investigacion/` (D-293).

Criteria 1 to 10 say whether the work is well done. The next table says what the result
means; a negative result can be a correct close.

| Result of the probe | Recommendation |
| --- | --- |
| In A, 65 536 bytes take at most 17 ms, a tenth of the port; free processor is at least 80 % by interrupt; B works and also frees the processor; the reset is safe | Write the spec of stage 2b with AHCI |
| It works, but frees less processor, or only by polling | Report the cause and the real gain; the promoter decides |
| It works only in A or only in B | Stop: a second driver has a cost that the design did not foresee |
| It does not work, or the reset is not safe | Keep the port driver; stages 1 and 3 remain possible |

The two figures come from the design: the 80 % is G4, and the tenth is a proposal so
that the gain justifies a new server.

**Close.** `scripts/ci.sh --run` green. The clean room rules apply to every source.

## 7. What to check again when SG closes

R4 of SG is in corrections and R5 is missing. In the branch of R4, at `cb2db6b`, SG
already changes `fat16.c`, `files.c`, `pfs.h` and `servers/files/servidor.c`. Before SB3
starts:

1. **Points of the stamps.** SG adds operations to `files`. Check where each request
   enters and leaves, and which ones reach the disk.
2. **Sector counts.** The figure of 268 writes for 65 536 bytes comes from the code of
   SC. SG adds one write in some cases, for example the first write to a file whose
   ARCHIVE attribute is clear. Count again.
3. **Reference of G3 and G5.** Run `h9cm` and `h10am` with the closed code. SC R4 stays
   as history, not as the limit.
4. **Measurement of R5.** Check that its sizes and its method allow the comparison with
   the probes of section 3. If a delete in steps is approved later, the baseline must
   say which version it measured.
5. **Table of dependencies.** Copy the order of the durable steps of rename, attributes
   and directories into the approved design.
6. **Test images.** `h9cn` and `h10am` must build with the new operations of the IDL.
7. **Versions on the iMac.** QEMU, Fusion and macOS, against those of SC R4.

The AHCI part only shares with SG two files that both edit: `scripts/build.sh` and, if
question 2 is approved, `docs/reglas-arquitectura.toml`.

## 8. Questions for the promoter, answered

The promoter answered yes to the three on 29 December 2026: the early part of SB1 is
only for QEMU in the cloud and only functional; the exceptions are exactly those of
section 9; the counter is an indicator of the effective computing capacity available.
The questions stay as they were asked.

1. **May SB1 begin before SG closes?** Recommended: yes, only in the cloud, with QEMU
   without acceleration and in its own branch. It does not use the iMac or the code of
   SG. That run shows only whether it works, not how fast it is; B and every measurement
   wait. The alternative is to wait for SG, which is simpler but gives the answer later.
2. **May the probe have the exceptions that H9 R1 had?** Recommended: yes, limited to
   its file and with the conditions of D-326. A probe that is the root task must create
   its own objects and wait for its interrupt, and rules A3 and A4 forbid it to the rest
   of the code. The alternative is to build the probe over the real servers, which would
   need a driver before knowing if it is useful.
3. **Is the counter client accepted in place of the processor count of seL4?**
   Recommended: yes, for the reason of section 2. The alternative gives the time of each
   thread, but with a cost that makes the port driver look worse than it is.

## 9. Text of the decision, approved and recorded

> **D-354.** Exceptions for the AHCI probe (Spec SB; applies D-232 and D-239, as D-314
> and D-326). The probe of the image `ahci` is a root task without servers. It creates
> its notification, its counter thread, its page tables and its frames, and attends the
> interrupt of the AHCI controller. Two exceptions are added in
> `docs/reglas-arquitectura.toml`, limited to its file: A4, `seL4_Untyped_Retype`, and
> A3, `seL4_Wait` and `seL4_Poll`. It is not a precedent for the disk server. The probe
> stays as versioned evidence; if it is removed, its exceptions leave in the same
> commit. Relation with OS/2 PPC: not applicable.

No other decision is needed to start. The driver, its server and the block contract go
to the promoter with the spec of stage 2b.

## 10. Extension and relation with OS/2 PPC

- **Other architectures.** PCI by ports, MSI and the time stamp counter stay in
  `arch/x86_64/` of the probe. The method of the baseline does not depend on x86.
- **64 bits.** Physical addresses and block numbers are 64 bits wide in the probe, and
  it records whether the controller accepts them.
- **Other devices.** The probes and loads act through `files`, so they also serve to
  compare NVMe, HPFS or JFS later.
- **OS/2 PPC.** This spec adds no architecture, so there is no new difference to
  evaluate.

**Not checked.** Nothing of this spec was executed with os2sel4. The start of QEMU in
the cloud only shows how the controller appears on the PCI bus. The behaviour of Fusion,
MSI in A and B, and every gain are open until SB2.
