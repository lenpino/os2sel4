# Part 2: points of tension

Based on the [survey](survey.md) of commit `2f220d2`. The marks [OBS], [DOC],
[INF] and [UNK] are those of the survey. Nothing here is a decision: each
tension ends with options and with the one I recommend, for the architect and
the promoter to review. The criterion is that of the project: simplicity today,
without mortgaging tomorrow. I-8 is not reopened.

**Cost** is relative: *low* touches one component and no contract; *medium*
touches a contract or two or three components; *high* changes the model of a
component or a decision with wide effect.

**Source for OS/2 PPC**, unless another is named: *OS/2 Warp (PowerPC Edition):
A First Look*, SG24-4630-00, December 1995 (`os2powerpc/os2ppc_first_look.pdf`
in the corpus). «p.» is the printed page, deduced from the footers: physical
page minus 22. It describes the first release in general terms and is not the
implementation.

## Summary

Ordered by how much each tension conditions the others.

| # | Tension | Hypothesis of the architect | Result |
| --- | --- | --- | --- |
| T1 | One synchronous chain from the process to the disk | 1 | Confirmed, with two corrections: the walk of the chain costs less than expected, and the search of free space costs more |
| T2 | Nobody owns the life cycle of the system | 3 | Confirmed; the interpreter, the shutdown and the servers are three separate problems |
| T3 | Memory: everything preloaded, fixed limits | New | Added |
| T4 | Isolation depends on more code than it seems | New | Added |
| T5 | The product is not described anywhere | 2 | Confirmed |
| T6 | VT-x validated on one platform | 4 | Confirmed |
| T7 | Coverage of the API | 5 | Confirmed and quantified |
| T8 | One text session without an owner | New | Added |
| T9 | The OS Native ABI is not defined | 6 | Confirmed; it is a deliberate deferral |
| T10 | `os2.c` concentrates several subjects | New | Added, minor |
| T11 | The architecture document was stale | 7 | Confirmed; corrected by part 3 |

```text
T1 (synchronous chain) ──► T3 (demand loading needs a files that can wait)
        │
        └──► T7 (time-outs, asynchronous calls), T9 (what the ABI promises)
T2 (life cycle) ──► T5 (what the product starts) ──► T8 (whose session)
        └──► T4 (a driver in its own task needs someone to restart it)
T6 (hardware) ──► T4 (DMA, IOMMU), and any measurement that decides T1
```

## T1. One synchronous chain from the process to the disk

**Description.** `files` is a single loop that contains the LFS, three PFS and
the ATA driver, and polls the disk inside each request. `objects` waits for it
in every open and close, and `os2` waits for it during a load. One slow disk
request stops work that has nothing to do with the disk.

**Evidence.**

- [OBS] Single loop, nothing deferred: `servers/files/servidor.c:5-9`,
  `lib/srvloop/srvloop.c:80-116`. Polling:
  `servers/files/arch/x86_64/ata_pio.c:66-89`.
- [OBS] `objects` calls the owner on every open and close
  (`servers/objects/objects.c:190`, `383`); `os2` reads modules in its loop
  (`lib/os2exec/registro.c:256-282`).
- [OBS] Measured, VMware Fusion, one CPU, medians: loading a 3 037-byte EXE
  takes 18 630 µs from the disk against 1 921 µs from the `bootfs`; 15 924 µs
  are 7 calls of `files.read` (H10a report, `docs/investigacion/h10/2026-12-18-h10a/README.md`,
  6.2 and 6.3).
- [OBS] Measured in A (QEMU): `files` is busy 2 859.9 µs in a median `io.read`
  of the disk and 46 598.1 µs in the longest one; `objects` waits 1 441.0 µs in a
  median open (H9b R3 report, `docs/investigacion/h9/2026-12-12-h9b-r3/README.md`,
  section 6). The values of B in that report are not reliable.

**The cost of the FAT, reviewed.**

- *Reading.* [OBS] Each request follows the whole chain in FAT1
  (`lib/files/fat16.c:545-546`), but reads a FAT sector again only when the
  chain changes sector (`lib/files/fat16.c:525-537`). [INF] One FAT sector
  describes 256 clusters. With the 2 KB clusters of the H9 disk (256 977 sectors
  and 64 110 clusters, so 4 sectors each) a contiguous file of up to 512 KB
  needs one or two FAT sectors for each request. The walk therefore doubles the
  cost of a small read, and grows by one sector for each 512 KB. A fragmented
  file is the bad case: each jump may load another sector.
- *The size of the request matters more.* [INF] 440 bytes cost one or two data
  sectors plus one FAT sector. Loading `WDUMP.EXE` (160 041 bytes) needs
  160 041 / 440 = 364 calls; at the 2.3 ms for each call that H10a infers, that
  is about 0.84 s in which `os2` serves nobody.
- *Writing is the largest cost, and was not in the hypothesis.* [OBS] A
  `DosWrite` that adds at least one cluster asks for the free space first
  (`lib/files/files.c:726`), and `libre` reads **the whole FAT1**
  (`lib/files/fat16.c:1243-1259`). [INF] On the H9 disk FAT1 has 251 sectors
  (from LBA 64 to 315). At 1 161.7 µs for a sector in B
  (`docs/investigacion/h9/2026-12-09-r1/README.md`, section 10), it is 251 ×
  1.1617 ms = **about 0.29 s for each write that grows the file by a cluster**,
  and 0.35 s with the 1 375.0 µs of A. The search of the free cluster from the
  start of the FAT, up to three times (`lib/files/fat16.c:949-977`), and the
  writes are added to that. No existing report measures the occupancy of
  `files` in a write: D-324 asked for reads, opens and the wait of `objects`.
- *Listing.* [OBS] Each `files.list` starts at the first entry of the directory
  (`lib/files/fat16.c:415`, `1200`). [INF] A listing of *n* entries examines a
  number of entries proportional to *n*².

**Effect today.** Short programs and a small disk: it works, and every closing
test passes. A program that writes a large file in small pieces, or a load of a
large EXE, stops the opens, closes and loads of all the processes meanwhile.
Pipes, console reads and `DosSleep` in course go on, because they do not pass
through `files`.

**What it would block.** Programs larger than the current tests; more than one
active program with disk; demand loading (T3); time-outs; any use of several
cores, because the chain serializes them.

**Related decisions.** D-201 (single loop; more threads need a decision with
measurements), D-255 (4), D-256 (5), D-320 (driver inside `files`, provisional),
D-323 (synchronous writes; a read-only cache is allowed), D-324, D-331 (1) (IRQ
14 kept for an asynchronous model), D-343 (1).

**OS/2 PPC.** [DOC] File Services is one task in user space with the LFS, a pager
and the PFS, and it uses several threads (pp. 40-43). The pager does the I/O
to the device drivers and gives the PFS a buffer interface with a cache shared
by the system (pp. 42-43). The PFS manual of IBM confirms the pager and a name
cache (*Physical File System Programming Guide and Reference*, p. 1-6). The OS/2
Server, with several threads for performance (pp. 53-54), does not take part in
reads and writes of files (p. 63). os2sel4 agrees in the last point and in the
separation of LFS and PFS; it differs in threads, cache and place of the driver.

**Open questions.** What is the occupancy of `files` in a growing write, really?
Which programs of the next stage use the disk at the same time? Is the FAT
walk on each read a protection worth its cost, or enough once for each open?

**Options.**

| Option | What it is | Cost | What it leaves |
| --- | --- | --- | --- |
| A. Nothing | Keep D-324 | None | The 0.29 s for each growing write |
| B. Work less inside the same model | Keep the free count in memory, a small read-only cache of FAT and directory sectors, a hint of the next free cluster, and commands of several sectors | Low to medium; D-323 already allows the read cache | Still one request at a time |
| C. A larger channel for the loader | A transfer window between `os2` and `files`, or a read directly into the load window | Medium; touches D-222 | Fewer calls; the loop of `os2` still waits |
| D. `files` with deferred replies | The driver uses IRQ 14; a request waits in a queue and `files` serves others | High; new model of PFS steps and of concurrency on a volume | `objects` and `os2` still wait for their own request |
| E. The driver in its own server | Block service with a queue and a shared buffer, as sDDF proposes (`l4/sddf-design.pdf`, section 5.4) | High; new contract | Needs D to give a benefit; prepares T4 |
| F. Several threads in `files` or `os2` | As PPC | High; shared state under locks | Reopens D-201 |

**Recommended: B first, with a measurement of the write before and after; then C
if large programs enter the next stage.** B removes the largest cost without
touching a contract or the model, and none of its parts is lost if D or E come
later. D and E should be decided together with the PPC analysis and with T6,
since AHCI and DMA change the problem.

## T2. Nobody owns the life cycle of the system

**Description.** The start has an owner (the root task, then the `startup` list
of `os2`). What comes after does not: nobody restarts the interpreter, nobody
shuts the system down and nobody reacts to the fault of a server.

**Evidence.**

- [OBS] After the last program, `os2` writes «os2: arranque terminado» and does
  nothing (`servers/os2/os2.c:3162-3168`). [DOC] It is a limitation of H10e, and
  who starts and restarts the shell is left open (D-350, 4;
  `docs/specs/H10.md:1319`).
- [OBS] A fault of a server halts the kernel in a debug build; in another build
  it suspends only the root task (`roottask/servicio.c:238-246`). [INF] In that
  second case the other servers go on, and any call to the root task or to the
  dead server waits for ever. No image uses it today.
- [OBS] A server that hangs without a fault is not detected: IPC has no time
  limit.
- [OBS] There is no shutdown: `DosShutdown` is not in `api/`, no service has a
  stop operation, and the user turns the VM off.

**Effect today.** `EXIT` leaves a screen without a prompt. Turning off the VM is
safe for the data that was already answered, because writes are synchronous
(D-323), but not in the middle of a write.

**What it would block.** A console that a person can use for a whole day; any
cache of writes, which needs an ordered shutdown; drivers in their own tasks,
whose advantage is to restart them; a kernel without debug.

**Related decisions.** D-58, D-147, D-197, D-198, D-201, D-323, D-350 (4).

**OS/2 PPC.**

- [DOC] *Start.* A bootstrap task starts the neutral servers in the order of
  `BOOT.CFG` and waits until each registers its name; it ends by starting the
  OS/2 Server (pp. 67-69). A Task Manager can run actions on those events (pp.
  24-25).
- [DOC] *Session.* The OS/2 Server is a session owner: it is told when a session
  ends, and ends its processes (p. 34).
- [DOC] *Shutdown.* A thread of the OS/2 Server sends ordered messages to the
  registered servers; File Services empties its caches in its turn (pp. 69-71).
  EWS first asks the sessions, which may cancel (p. 34).
- [DOC] *Failure.* The first release does not restart a failed system service.
  The architecture allows it: a monitor would be told of the death of the port
  (p. 72).
- [UNK] What happens when the last command shell ends. It was not located in
  the corpus, in these queries: `CMD.EXE`, `PROTSHELL`, restart of the shell.

**Open questions.** Is the restart of the interpreter a policy of the
personality or of the system? What must happen to its children? Which events
must a shutdown wait for? Is a halt the right answer to a server fault in the
product?

**Options.** They are three problems and can be decided apart.

| Option | What it is | Cost |
| --- | --- | --- |
| A. Restart entry | A `startup` entry marked as shell, which `os2` launches again when it ends, with a limit on consecutive failures | Low |
| B. Session manager | A neutral server that owns sessions, their first program and their end | High; related to T8 |
| C. Ordered shutdown | An operation of `proc` that ends the processes and asks each server to finish, in `exit_order`; then the machine stops | Medium; new operation in the neutral contract |
| D. Server fault: one defined end | The same behaviour with and without debug: record, stop all, message on the screen | Low |
| E. Restart of servers | Restore the state of the dead server and of its clients | High; `memory`, `objects` and `os2` hold state that nobody else has |

**Recommended: A and D now, C before any write cache, and B with T8.** A does
not close the way to B if the restart is declared as configuration and not coded
for `H10SH`. E is not justified: PPC did not do it in its first release either.

## T3. Memory: everything preloaded, fixed limits

**Description.** The loader brings each module whole into memory, `os2` keeps a
second copy of its bytes in a fixed reserve, and several tables of the system
have a fixed size.

**Evidence.**

- [OBS] A static reserve of 1 MB for the bytes of all the loaded modules
  (`servers/os2/os2.c:3176`; `idl/servers.toml:27`). A module that does not fit
  is not loaded (`lib/os2exec/registro.c:263-264`).
- [OBS] 32 registry entries for each boot; those of the DLL are never freed
  (`lib/os2exec/os2exec.h:48`; H10a report, 5.4). [INF] A long session that uses
  more than about 30 different DLLs will stop being able to load programs.
- [OBS] 512 regions of 2 MB for the whole system
  (`servers/memory/mapeo.c:43`): [INF] 1 GB of touched ranges at most, shared by
  all the processes, whatever the memory of the machine. In practice the limit
  comes sooner, since each region counts even if it has one page.
- [OBS] About 360 MB of usable frames, because of the slots and not of the
  memory (H10a report, 6.4).
- [DOC] No pager (D-19), no high memory (D-16, which D-178 makes an explicit
  objective).

**Effect today.** None in the tested programs: the reserve reached 17 096 bytes
of 1 048 576 (H10a report, 6.3).

**What it would block.** Programs with several large DLLs, long sessions, high
memory, shared memory between processes, 64-bit applications with large spaces.

**Related decisions.** D-16, D-19, D-83, D-114, D-157, D-178, D-211, D-343.

**OS/2 PPC.** [DOC] Memory objects with external pagers: the default pager, File
Services for mapped files, and the OS/2 pager for the cases of the OS/2
semantics (p. 62). It depends on the memory objects of the IBM microkernel. seL4
has no equivalent: a pager would be a fault handler of our own, and in os2sel4
the faults of the guest are EPT violations that already reach the monitor.

**Open questions.** How large are the programs that the project wants to run
next? Must a DLL without users be unloaded, as in OS/2?

**Options.**

| Option | What it is | Cost |
| --- | --- | --- |
| A. Larger constants | Change `os2_module_space`, the registry and `cnode_bits` when a program needs it | Low; the values are not architecture |
| B. Free the registry | Reclaim the entry and bytes of a DLL without users | Medium; changes D-157 |
| C. No second copy | Read each module directly into its pages, and drop the bytes after relocating | Medium; restart of a shared module reads again |
| D. Demand loading | An EPT violation asks for the page to a pager | High; needs T1 D |

**Recommended: A when a real program asks for it, and B as the next step.** D
should wait: it needs a `files` that can answer later, and the protocol of D-19
keeps the way open.

## T4. Isolation depends on more code than it seems

**Description.** The servers are separate tasks, but some hold more authority
than their function needs, and the isolation between OS/2 processes depends on
the monitors.

**Evidence.**

- [DOC] A faulty monitor that writes its epoch slot could make `memory` give to
  another process a frame that it still uses (`servers/memory/README.md:228-232`;
  D-207). The monitor runs next to an untrusted guest. The assumption is
  accepted and recorded; this survey found no way for a guest to use it.
- [OBS] The windows of every thread of every process are mapped in `console`,
  `files`, `pipes` and `os2` (`servers/memory/mapeo.c:530`; D-222). [INF] A defect
  in the FAT16 parser, which reads a disk that others may write, gives access to
  the data that any process is sending to the console or to a pipe.
- [OBS] The parser and the ATA driver share the address space of `files`
  (D-320); the keyboard and VGA drivers, that of `console` (D-307).
- [OBS] No IOMMU, and a debug kernel (`configs/B.cmake:9-10`). The current disk
  driver has no DMA.
- [OBS] `memory` knows addresses of the OS/2 personality for its minimum budget:
  the only exception to rule A1 (`docs/reglas-arquitectura.toml:38`;
  `servers/memory/presupuesto.c`).

**Effect today.** No defect was found. The system has one user and runs its own
programs.

**What it would block.** Drivers with DMA (AHCI, network, USB), programs of
unknown origin, and any claim that os2sel4 inherits the guarantees of seL4.

**Related decisions.** D-55, D-77, D-138, D-207, D-222, D-307, D-320.

**OS/2 PPC.** [DOC] Drivers are tasks in user space, although several of the first
release ran in the kernel for performance (p. 31). [UNK] Its protection between
the clients of one server was not located.

**Open questions.** Which threat does the product want to stop: a program with
errors, or one that attacks? Must the monitor be inside or outside the trusted
base?

**Options.**

| Option | What it is | Cost |
| --- | --- | --- |
| A. Write the threat model | One page: what is trusted, and which failure is contained | Low |
| B. Windows for each server | Map the window of a process only in the servers whose handles it holds, or a separate window for each server | Medium; more mappings or copies; changes D-222 |
| C. Epoch slots controlled by `memory` | Recover a frame only with the threads stopped, or after removing the host mapping and invalidating | Medium to high; costs time on each release |
| D. Drivers apart, with an IOMMU | A server for each DMA device, with VT-d in C | High; needs T2 and T6 |

**Recommended: A now, and D as a condition for the first driver with DMA.** B and
C should be measured only if A says that the program is an attacker.

## T5. The product is not described anywhere

**Description.** `idl/servers.toml` is the production configuration by name, but
it has no disk, no local screen or keyboard and no first program. The only
image with a prompt lives in `test/`.

**Evidence.**

- [OBS] `idl/servers.toml:102-161`: COM1, `files` without ports, `os2` without
  `startup`. The complete console is `test/h10/imagen/servers.toml`.
- [OBS] 55 image configurations under `test/`, each one with the complete list
  of servers: 22 have the eight of production, 16 lack `pipes`, 15 lack `files`
  and `pipes`, 2 add a test server. The root `CMakeLists.txt` has a branch for
  each image (`CMakeLists.txt:86-660`, 58 names).
- [OBS] Hardware is chosen in two places that must agree: ports and IRQ in the
  TOML, and flags in the `CMakeLists.txt` of the image
  (`test/h10/imagen/CMakeLists.txt:9-12`).

**Effect today.** A change of the graph of servers is copied by hand in dozens of
files: H10a had to add `files` to ten images. Nobody can answer «which image is
os2sel4» with a file of the repository.

**What it would block.** A distributable image (D-336), configuration C with its
own ports (D-136), and the measurement of «the product».

**Related decisions.** D-136, D-243, D-245 (8), D-288, D-333 (8), D-336.

**OS/2 PPC.** [DOC] `BOOT.CFG` lists the neutral servers and `CONFIG.SYS` keeps for
the personality only `SET`, `RUN` and `RUNSERVER` (pp. 55-56, 67). It separates
the configuration of the system from that of the personality.

**Open questions.** Is the product the image for a person (VGA, PS/2, disk) or
also the one for the serial port? Should the configuration be read at boot?

**Options.**

| Option | What it is | Cost |
| --- | --- | --- |
| A. Name it | Move the image `h10` out of `test/` as the product image, without its test programs | Low |
| B. Composition | A base TOML and small differences for each image (platform, devices, test servers), resolved by `stubgen` | Medium; the generated output of each image can be compared, and must not change |
| C. Configuration at boot | The root task reads a file | High; loses the static check of the graph |

**Recommended: A, then B by groups of images.** C contradicts what makes the
system simple to check today.

## T6. VT-x validated on one platform

**Description.** Everything that runs OS/2 code has run only on VMware Fusion:
nested VT-x, one CPU, one machine.

**Evidence.**

- [OBS] A has no VT-x (`configs/A.cmake:7`), so the OS/2 images run only in B.
- [DOC] C has a plan and no machine (D-135 to D-138, D-257), and the criterion of
  milestone 5 in C is pending.
- [DOC] I-14 attributes the RF flag at an exit to nested virtualization by
  inference, and C has to confirm it (D-349). I-8 stays open with a bounded
  diagnosis: it appeared in B and not in A. Neither is reopened here.
- [OBS] Times of B are those of a nested hypervisor: 1 161.7 µs for a disk sector.

**Effect today.** No functional failure is attributed to it.

**What it would block.** Any claim about real hardware; the decisions by
measurement of T1; AHCI; several cores; the IOMMU.

**Related decisions.** D-100, D-138, D-180, D-189, D-190, D-257, D-319, D-336,
D-349.

**OS/2 PPC.** Does not apply: PPC ran its own native code.

**Open questions.** When will there be a machine for C? Would another
hypervisor with nested VT-x be useful as a second witness, although D-336 leaves
VirtualBox out?

**Options.**

| Option | What it is | Cost |
| --- | --- | --- |
| A. Wait | Keep C pending | None; the risk accumulates with each stage |
| B. Get the machine now | The PC of D-135, first with `test-s8` and `hello.exe`, as D-138 asks | A purchase and medium work (serial ports, boot) |
| C. A Linux host with KVM | B on another nested hypervisor | Medium; still nested, needs a decision |

**Recommended: B before deciding T1 D or E.** Its first run needs neither VGA nor
AHCI, and it resolves I-14.

## T7. Coverage of the API

**Description.** The API grew with the programs of each milestone. A real program
that uses something else fails at load time or receives
`ERROR_INVALID_FUNCTION`.

**Evidence.**

- [OBS] 78 entries implemented and 11 provisional (survey, 13.2).
- [OBS] An import without an entry in `api/` stops the load. Not in `api/` today,
  among others: event and muxwait semaphores, `DosAllocSharedMem`,
  `DosGetSharedMem`, `DosSetMem`, `DosSubAllocMem`, `DosLoadModule`,
  `DosFreeModule`, `DosKillThread`, `DosSuspendThread`, `DosSetPriority`,
  `DosExitList`, `DosDevIOCtl`, `DosSetFileSize`, `DosMove`, `DosCopy`,
  `DosDeleteDir`, `DosStartSession`, `DosShutdown`, named pipes, queues and the
  mouse.
- [OBS] The provisional ones include daily operations: delete, make directory,
  query a file, date and time.
- [DOC] The programs that run: those of the milestones, three real programs of
  N4 with H7 and H7b, and `H10SH`, whose 28 imports are all implemented
  (`docs/specs/H10.md`, «Closing of round e2»).

**Effect today.** The interpreter cannot delete, rename or copy files, nor show
the date.

**What it would block.** Compilers, editors and the shells of others: these are
the programs that a user would try first.

**Related decisions.** D-23, D-39, D-178, D-226, D-243 (4), D-328, D-337, D-339.

**OS/2 PPC.** [DOC] Part of the API lives in the client DLLs, and the DLL sends
the rest to the server that owns the object, without passing through the OS/2
Server when it is a file (pp. 56-58, 63). os2sel4 has the same shape: 14 local
entries of `DOSCALLS`, and the rest to the owner.

**Open questions.** Which three or five programs define the next stage?

**Options.**

| Option | What it is | Cost |
| --- | --- | --- |
| A. By program | Keep choosing programs and closing their imports | Low to start; each stage finds surprises |
| B. By family | Close whole groups: file management, event semaphores, shared memory, dynamic modules | Medium for each family |
| C. By inventory | Import tables of a set of real programs, sorted by frequency, and then families | Low for the inventory |

**Recommended: C to choose, B to implement.** File management (delete, rename,
query, directories, date) is the family with less risk: the LFS already has
part of it. Event semaphores and shared memory touch the model (T3) and deserve
their own design.

## T8. One text session without an owner

**Description.** `console` has one session, and any process with its endpoint can
read keys or write in it. Order comes from good manners.

**Evidence.**

- [OBS] One session (`servers/console/console.c:126`); the operations of `text`
  check the kind of caller, not who owns the session
  (`servers/console/console.c:647`).
- [OBS] `lib/os2signal` keeps a focus for each session, but only to decide who
  receives Ctrl+C (D-348). Two programs that read the keyboard compete for the
  same queue.
- [OBS] The keyboard and the screen are drivers inside `console` (D-307).

**Effect today.** Correct with one interpreter that waits for its child.

**What it would block.** Several sessions, background programs that read,
`DosStartSession`, the mouse, a graphic interface.

**Related decisions.** D-263, D-306, D-307, D-348.

**OS/2 PPC.** [DOC] Event/Window Services owns sessions, screen groups and the input
queue of each one; the console driver only sends messages to its input port, and
a session owner answers for the processes (pp. 32-35). os2sel4 differs in the
place of the drivers, already reviewed (D-307).

**Open questions.** Will there be more than one text session before a graphic
interface? Is the owner of a session a process or the personality?

**Options.** (A) Keep one session and document it: no cost. (B) Add a session
number to `text` and `io`, with its owner and focus, still one visible: medium.
(C) A session server as EWS: high.

**Recommended: A until T2 decides who starts the shell, and then B.** The focus of
`lib/os2signal` already receives a session number, so B does not need to change
the signals.

## T9. The OS Native ABI is not defined

**Description.** The product should be a 64-bit system with an OS/2 personality
(D-96, D-97), but there is no public contract for a native program.

**Evidence.**

- [OBS] `include/kal42/` has only a README that reserves it. The native programs
  are test clients that use the generated IPC, which D-98 keeps internal.
- [OBS] The neutral services already have two clients, OS/2 and native (D-101).

**Effect today.** None for OS/2 programs. Native clients are compiled together
with the image, so a change of the IDL breaks nobody.

**What it would block.** Native programs of others, 64-bit extensions of the OS/2
API, and other architectures (D-98 plans ELF64 for x86-64 and ARM64).

**Related decisions.** D-96 to D-101, D-180, D-214.

**OS/2 PPC.** [DOC] The neutral services are meant for more than one personality,
and the OS/2 Server can be replaced (p. 31); each service has a client library, such
as LIBFS (pp. 40-41). [INF] It is the closest precedent of `kal42`: the contract
is the library, not the message.

**Open questions.** Who is the first external user of the native ABI? Must it be
stable before T1 decides whether calls can be asynchronous?

**Options.** (A) Keep the deferral: no cost, while the IPC stays internal. (B) A
minimal and explicitly unstable version (process, memory, `io`, time): medium.
(C) The complete ABI: high, and premature.

**Recommended: A, with one condition:** T1 and T2 should not be closed without
asking what they mean for a native client, because an ABI that promises blocking
calls without cancellation would be difficult to change.

## T10. `os2.c` concentrates several subjects

**Description.** [OBS] `servers/os2/os2.c` has 3 211 lines and serves loading, end
of processes, exceptions, signals, semaphores, directories, searches, system
information, measurements and test points. The logic that matters is already in
pure libraries with host tests; what is left is the glue and its state.

**Effect today.** Review costs more, and a defect stops all the OS/2 processes.
**It would block** little by itself, but it makes T1 F more expensive.
**Related decisions:** D-201 and the rules of `docs/reglas-arquitectura.toml`.
**OS/2 PPC:** [DOC] also one single task, with several threads (pp. 53-54); the
size of the task is not a deviation. **Open question:** will each new family of
API (T7) enter the same file?

**Options.** (A) Nothing. (B) Divide the file by service, without changing
behaviour: low. (C) Several personality servers: high, against PPC and D-201.
**Recommended: B, when the next family of T7 begins.**

## T11. The architecture document was stale

**Description.** [OBS] `docs/arquitectura.md` declared the state of 15 November and
decisions up to D-244, while the code follows decisions up to D-350. It
contradicted the code in the LDT, the list of servers, the path of the loader and
the delivery of exceptions. **Effect:** a new reader started from false data.
**It would block** any review that starts from it. **Related decisions:** D-186,
D-335. **OS/2 PPC:** does not apply.

**Options.** (A) Rewrite and update it at each closing: low for each stage. (B)
Generate the tables of servers, limits and API from the TOML files: medium. (C)
Leave it as a pointer to specs: low, but there is no global view.

**Recommended: A, done in part 3, and B for the tables that go stale soonest.**
Other documents have the same problem; the list is in [README.md](README.md).
**Open question:** should the closing of a stage require the update?
