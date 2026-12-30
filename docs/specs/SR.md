# Spec SR: suspended requests in `files` and `objects`

- Status: **proposed**, 30 December 2026. It waits for the review of the promoter. Nothing of
  it is authorized to be implemented.
- Origin: the approved design [os2sel4: concurrency and performance
  design](https://claude.ai/artifact/LmgmPCR9L82wzj8PPcJ5jJ), section 3 and stage 3, which goes
  before the disk server by decision of the promoter (30 December 2026, after SB2).
- Depends on: Spec SG closed. It does not depend on AHCI nor on any driver, and H10SH 0.2 does
  not depend on it.
- Applicable decisions: D-99, D-143, D-186, D-200, D-201, D-222, D-223, D-255, D-256, D-287,
  D-293, D-296, D-320, D-323, D-324, D-331, D-334, D-351, D-352, D-353, D-356.
- Proposed decision: section 10.

**Summary.** Today `files` does not attend to anybody while it waits for the disk. With this spec
a request that has to wait is set aside, and `files` goes on with the requests of other volumes.
`objects` does the same while it waits for `files`. Inside one volume nothing changes: its
requests still run one after another. No OS/2 program changes.

**The real disk does not gain by this spec alone** (section 2). It prepares the way of waiting that
the disk server will use, and proves it with a delayed disk. The promoter decides about that and
about one simplification in section 9.

**Marks.** [OBS] measured or read in code; [CALC] arithmetic; [INF] inferred; [UNK] not known. A is
QEMU with hvf; B is VMware Fusion. Code is that of `ed5ba4e`.

## 1. Scope

**Included**

- A small library that suspends and resumes a request, with its own stack.
- A turn for each volume in `files`, and one for each process in `objects`.
- The interface with which a PFS waits for a block, without saying who gives the block.
- A way for `files` to tell `objects` «not yet», so that `objects` is not blocked.
- What happens to the suspended requests of a thread or of a process that ends.

**Excluded**

- The disk server, AHCI, DMA buffers, resets, and time limits of a device. They are the next spec.
- Any change in the order, the number or the durability of the writes (D-323, D-334).
- Several requests at the same time in one volume, several threads, and several cores.
- `os2` and `proc`, which go on waiting for `files` as today (section 7).
- The atomicity of a whole `DosWrite`: D-255 stays, each chunk is atomic.

## 2. What it gives and what it does not

| Fact | Source |
| --- | --- |
| `files` has priority 200 and the programs 100, on one core | `idl/servers.toml`; `servers/os2/os2.c` [OBS] |
| While one program uses the disk, another one does not run at all, even if it only sleeps | SB4, section 1 [OBS] |
| The port driver copies each word with the processor, inside `files` | H9 R1, section 10 [OBS] |
| By DMA the device copies, and `files` can sleep until the interrupt | SB2, sections 2 and 3 [OBS] in the probe |

**With the port driver, a suspended request gives nothing back to the programs.** Even if `files`
paused after each sector, it would still be the thread of highest priority with work to do. A
program of priority 100 would not run, not even to send its request. [INF] from the first two rows.

**This corrects the report of SB2 and its decision card**, which said that this stage would attack
the wait of the other programs before there is a new driver. The order is still good, for another
reason: the disk server needs somebody who knows how to wait. The gain arrives when both exist.

So the current disk keeps its behaviour and its times (criterion 6), and the mechanism is proved
with a disk that answers late (section 6). G1, G2 and G4 are not declared met by this spec.

## 3. Model

### 3.1 Turns

**Each volume has one turn. A request runs only with the turn of its volume, and keeps it until it
answers.** The others of that volume wait in order of arrival. Requests of different volumes do not
wait for each other.

This is stricter than the approved design, where the requests that only read enter together. The
reasons are three:

1. **`fat16.c` does not change its logic.** Its sector buffers, its two FAT copies and its cache
   belong to the volume (`struct files_fat16`) [OBS]. With one request at a time they are still
   safe.
2. **The semantics inside a volume are those of today**, for reads, writes, sharing, positions and
   the free space.
3. **There is one disk.** With DMA a command takes 0.05 to 0.1 ms (SB2), so the possible gain of
   several readers is small [INF]. It is measured before it is added.

The turn is a rule of `files` and not of the contract with the PFS. Several readers can come later
without a change for the clients.

**Which turns a request needs**

| Request | Turns |
| --- | --- |
| With a path: `open`, `hold`, `exists`, `list`, `remove`, `make_dir`, `remove_dir`, `stat`, `set_stat` | The volume of the path |
| With a handle or a hold: `read`, `write`, `seek`, `flush`, `io.stat`, `io.set_stat`, `release`, `drop` | The volume of the object |
| `rename` | The volumes of the two paths |
| `drop_all`, `proclife.exit` | Every volume where the process has an object, a hold or a reservation |
| `io.query`, `objref.add` | None: they read or count in tables of the LFS and never reach a PFS |
| `xfer.drain` | None: section 5 |
| Refused before any volume is known, for example by an invalid path | None: it answers at once |

- **All or none.** A request that needs several turns takes them together, when it is the first in
  line of each one. It never holds one while it waits for another, so there is no deadlock.
- **The volume is found again on admission.** While a request waits, another thread of its process
  may close the handle and open another file with the same index. If the turns needed are others,
  the request goes to the end of the new line.
- **`ram` and `bootfs` never wait for a device**, so their turns are free almost always.

### 3.2 A suspended request

A request runs on its own stack. When the PFS asks for a block that is not ready, the request
stops there, and `files` returns to its loop. When the block is ready, it continues at the same
point. The code of the LFS and of the PFS stays sequential.

- **Only the waits for a block suspend.** Between two of them nobody else runs in `files`. The rest
  of the code does not need locks.
- **A request that never waits costs two changes of stack.** It answers as today, without saving
  its caller. The caller is saved (D-200) at the first wait.
- **The message is copied on suspension.** The IPC buffer belongs to the thread, and the next
  message overwrites it. The data of the window stays in its place: it belongs to the caller until
  the answer (D-222, D-223).

### 3.3 Rules for the common tables

The tables of open objects, holds, references and reservations are of all the volumes. A request
of `ram` may now run in the middle of an `open` of the disk. Therefore:

1. **What was found before a wait is not used after it**, unless it was marked as taken before.
2. **An unfinished entry is not visible** for any other request, and is freed if the request fails.

[OBS] One case is known today. `open_in` in `lib/files/files.c` chooses a free object, calls the PFS,
and marks the object as used only at the end. With this spec it marks it as reserved before the
first call. R2 begins with the complete list of these points, and each one has a test.

### 3.4 Stacks and limits

| Resource | Amount | If there are none left |
| --- | --- | --- |
| Stacks of `files` | One for each volume with a device; never more, because the turn admits one request | Cannot happen |
| Stacks of `objects` | 8, initial value | The request waits in line, without a stack |
| Requests in line, in each server | 1024: every slot of 64 processes of 16 threads | Cannot happen: a thread has at most one call in progress |

- **No limit is visible for a program.** No `QUOTA_EXCEEDED` is added.
- **The stacks are those of the threads that a server does not use.** The root task already maps
  stacks of 64 KB, one for each thread number, every 1 MB, with nothing below
  (`lib/boot/kal42_boot.h`) [OBS]. A new key of `servers.toml`, `request_stacks`, asks for as many as
  the server needs. An overflow faults in the 960 KB without memory and does not touch other data.
- **The real use is measured** in each operation of the PFS, with the stack filled with a pattern.
  If more than half is used, the size is reviewed before going on.
- **The copy of the messages in line takes about 1 MB in each server** [CALC]. [UNK] Whether it fits in
  the memory of each task (`task_untyped_bits`). R1 checks it; if it does not, R1 stops and asks.

### 3.5 The loop

One thread, as today. For each turn of the loop:

1. Requests whose block is ready continue, in the order in which it was ready.
2. Requests that got their turns begin.
3. If there is nothing to do, the server sleeps until a message or a notice arrives.

A notice is not lost if the server is busy: the notification of seL4 keeps it. A completion, an end
of process and a drain never need a stack or memory that others may have used up.

## 4. Interfaces

### 4.1 Waiting for a block

The PFS keeps the view of today (`leer`, `escribir`, `vaciar` of `lib/bloques/bloques.h`). Below it
there is a new neutral interface with two parts:

- **Submit** a request: read, write or flush; first block and count, the block in 64 bits; the
  buffer; and an identifier with generation.
- **Complete** it: the identifier, the result of today and its diagnostic record.

| Rule | Reason |
| --- | --- |
| Each request submitted completes exactly once, also with an error, and in a finite time | Without it a volume would stop for ever. How a time is limited is a matter of who gives the block |
| It may be complete when `submit` returns | Then the request is not suspended. It is the case of the port driver |
| The completions may arrive in any order | Two volumes may wait at the same time |
| The buffer does not change owner until the completion | «No buffer is reused while the device can reach it», of the approved design |
| An identifier of another generation is ignored and counted | A late completion never matches a newer request |
| The interface names neither ports, nor AHCI, nor DMA, nor a process | Independence from the driver, asked by the promoter |

**Two implementations here:** the present port driver, complete on return; and the delayed disk of
section 6. The disk server is the third one, in its spec, which also decides whether the interface
needs more, for example for resets.

### 4.2 `objects` does not wait for `files`

Today `objects` waits inside `objref.open`, `drop` and `drop_all`. If `files` only suspended the
request, `objects` would still be stopped, and with it every open and close of the system, also
those of pipes. The proposal, without cycles between servers (D-201):

1. `files` answers at once if it can. It is the common case.
2. If not, it answers «in progress» with a ticket, and `objects` suspends the request of its client.
3. At the end, `files` signals the notification of `objects`, which asks for the result with the
   ticket (`objref.collect`, new).

- **Only the servers that ask for it receive «in progress».** `console` and `pipes` never give it.
  `os2` and `proc` do not call these operations.
- **The result is kept in a place reserved when the ticket is given**, at most one for each stack of
  `objects`.
- **`objects` has a turn for each process.** Its requests run one after another, as today.
  `inherit` takes those of the parent and the child. A reserved or closing entry is not visible
  (`tabla.c` already has the reserved state [OBS]).
- **Nothing changes in the identity of a handle** nor in D-256: a failed open publishes no handle.

## 5. When the caller ends

| Case | What `files` does |
| --- | --- |
| The request is in line | It is removed and never runs. Today it would not have been received either [INF] |
| The request is running | It goes on to its end: to stop in the middle would break the order of the writes. The answer is dropped |
| `xfer.drain` of a slot | It answers when nothing of that slot is in line or running |
| `proclife.exit`, `drop_all` | The requests in line of the process are removed. Then it goes first in the line of its volumes |

- **The end of a process waits at most for one request in each volume**, the one that is running.
- **The window is not touched after the drain or the exit answers** (D-223). The memory of the
  process is freed later, because `memory` is the last one in the order of exit [OBS].
- **The reservation of space** is freed by the three ways of today (D-255, 3). The notice of an
  abandoned call, of the design, is not needed: a turn is never kept between two chunks. It stays
  as a possible improvement.
- **`objects`** applies the same table, with the turn of the process. An open that ends after its
  thread was stopped leaves a handle of the process, which its end closes, as today.

## 6. Tests

**In the host.** The stacks and the turns are plain C over the same interface, so the host runs them.

1. **Every point of interleaving.** For each operation on the disk, and at each block for which it
   waits, a second request enters: on `ram`, on another disk, on the same volume, a close, an end of
   process and a drain. The answers and the volumes must be those of some serial order. In the same
   volume, those of the order of arrival.
2. **Orders and failures of the disk.** Completions in any order, an error at each block, and late or
   repeated completions.
3. **Same writes.** For each operation, the sequence of writes and flushes is that of before this
   spec. The present tests of FAT16 (`test/files/`) run without change over the new interface.
4. **Saturation.** Every line and every stack full; then completions, ends and drains. All the
   resources return, and no request is lost.

**In A and B: the delayed disk.** The image `sr` has the servers and the disk of `h9cn`. Its block
interface uses the port driver, but gives the completion some ms later, with the alarm of the
time server. In that time `files` sleeps, as it will do with an interrupt. The loads and the probes
are those of the baseline. Another image, `sro`, does it with OS/2 programs in B.

- The alarm of `time` is only for the personality today (`idl/core/time.toml`) [OBS]. A key of
  `servers.toml`, only in the test images, gives it to `files`. Production does not get it.
- It is not a model of a real disk. It shows that the others progress, and not how much a disk
  gains.

## 7. Known limits after this spec

1. **`os2` still waits for `files`** in the search of files, the metadata, the rename, the
   directories and the load of programs. While it waits, its services stop for all the OS/2
   processes, as today. It can use the same ticket later, in its own spec (stage 4 of the design).
2. **`proc` waits** in the end of a process, at most what section 5 says.
3. **A long request keeps its volume.** The delete of a very fragmented file may take tens of
   seconds (I-19). Now it stops only its volume, when the device works alone.
4. **A device that never answers** would stop its volume and the end of the processes that use it.
   The next spec must limit that time.

## 8. Rounds and acceptance

| Round | What it does |
| --- | --- |
| R1 | Library of stacks, turns and lines, with `arch/x86_64/` for the change of stack; `request_stacks`; memory check; host tests 4 |
| R2 | List of points of section 3.3; `files` over the library and the block interface, with the port driver; host tests 1 to 3; comparison of times |
| R3 | `objects`, the ticket and the notice |
| R4 | Images `sr` and `sro`, end of threads and processes, measurements and close |

Each round ends with a report and waits for the review of the promoter.

**Criteria**

1. The host tests of section 6 pass, with the sanitizers.
2. **Same writes and same images.** The disks written in A and B by the tests of H9, H10 and SG are
   identical to those of before, and the host checker finds nothing.
3. **Nothing visible changes.** The integration tests pass with their present baselines.
4. **Others progress, with the delayed disk, in A.** With the loads of the baseline, the 95th
   percentile is at most 10 ms for the sleep and the pipe, and 5 ms for a read in `ram` and for an
   open and close in `ram`. They are the limits of D-356 for the port driver, because the delayed
   disk also copies by the port. In B it is informative.
5. **End of a process** in the middle of a write and with requests in line: it ends, the resources
   return, and the volume passes the checker.
6. **No regression (G5)** with the present disk: ten alternating pairs of `h9cm` and the control of
   the same image against itself (D-356). No median more than 5 % worse. If the variability does not
   allow to tell, the result is inconclusive and goes to the promoter.
7. **G4 is not evaluated as met.** The report gives the free processor and the processor for each
   64 KB with the delayed disk, as information. G4 needs the definitive driver, by decision of the
   promoter.
8. `scripts/ci.sh` in each round, and `scripts/ci.sh --run` at the close.

**It stops and asks** if a point of section 3.3 cannot be solved without changing what a program
sees, if the memory of section 3.4 does not fit, or if a PFS needs another wait than a block.

## 9. Questions for the promoter

1. **Is it accepted that the real disk gains only with the disk server?** Recommended: yes. No
   production image mounts the disk today, and the delayed disk proves the mechanism. The
   alternative is a provisional thread in `files`, with the priority of the programs, that runs the
   port driver. The others would progress earlier, but it is a small disk server before its spec,
   and it would be thrown away.
2. **Is it accepted to begin with one request at a time in each volume, also for reads?**
   Recommended: yes, for the reasons of section 3.1. The alternative, readers together, is that of
   the approved design. It asks to move the buffers of `fat16.c` to each request, with more risk and
   a gain not measured.

## 10. Text of the proposed decision

> **D-xxx.** Suspended requests in `files` and `objects` (Spec SR; replaces the synchrony of `files` of
> D-255 (4), D-256 (3) and D-324, and D-296 (3) in what it says of `files`; applies D-200, D-201 and
> D-223). (1) Each server keeps one thread. A request that waits for a block, in `files`, or for the
> owner, in `objects`, is suspended with its own stack, and the server goes on. It is the initial
> strategy and not a permanent restriction. (2) `files` runs one request at a time in each volume, in
> order of arrival; different volumes do not wait for each other. `objects` does so for each process.
> (3) The guarantees of D-255 for each chunk stay. (4) A PFS waits only through a neutral block
> interface, which does not name the driver; each request completes once and in a finite time. (5) The
> owner may answer «in progress» to `objects`, which collects the result after a notice. There are no
> calls upwards. (6) A request in line of a thread or process that ends does not run; one that is
> running goes on to its end. (7) No limit of these resources is visible for a program. (8) The order
> and the durability of the writes do not change (D-323, D-334). Relation with OS/2 PPC: File Services
> of PPC serves several requests with several threads (*A First Look*, SG24-4630-00, printed p. 43,
> deduced); this uses one thread with suspended requests. It is an architectural difference, already in
> the approved design, that no program can observe by itself.

## 11. Extension and OS/2 PPC

- **Other processors.** Only the change of stack depends on the processor. It has one file for each
  architecture (D-143): AMD64 now, ARM and RISC-V later. Turns, lines and tickets are portable C.
- **64 bits.** Blocks, sizes and positions are of 64 bits in every new interface. The limits of the
  32-bit API stay in its border.
- **HPFS, JFS and other devices.** The turn belongs to `files`, and each PFS keeps its order of
  writes. A PFS that admits several requests could declare it later. The size of a block belongs to
  the device.
- **OS/2 PPC.** The separation between the common part, the file systems and the driver is kept. The
  only difference is that of section 10. There is no other new one.

**Not checked.** Nothing of this spec was executed. The cost of the change of stack, the use of the
stacks, the memory of the lines and the delays with the delayed disk are open until their rounds.
