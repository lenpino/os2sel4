# Part 1: survey of the real system

State of the repository at commit `2f220d2` (26 December 2026), after the
closing of H10. The code rules: when a document says something else, the
difference is in [README.md](README.md), «Discrepancies».

Marks: **[OBS]** read in the code or taken from a recorded run; **[DOC]** stated
by a decision, a spec or a report; **[INF]** deduced here, with its reasoning;
**[UNK]** not known. A claim with a `file:line` and no mark is [OBS]. No new
measurement was made: every time or size measured comes from an earlier report
and is quoted with its environment. **A** is QEMU without VT-x, **B** is VMware
Fusion with nested VT-x, **C** is a real Intel PC that the project does not have.

## 1. Overview

os2sel4 runs unmodified 32-bit OS/2 programs (LX format) on seL4 17.0.0 for
x86-64 (D-342). An OS/2 process is a seL4 task that holds a **monitor**: one
host thread and one vCPU for each OS/2 thread. The program runs inside the
vCPU. Its calls to the system DLLs become `VMCALL` instructions, which the
monitor turns into IPC to servers in other address spaces.

There are three kinds of tasks (badge kinds, D-55):

| Kind | Tasks | Priority |
| --- | --- | --- |
| Root task | One; creates every other task | Highest; the initial thread |
| Server | `time`, `memory`, `objects`, `proc`, `console`, `files`, `pipes` (neutral) and `os2` (personality) | 200; `os2` 190 (`idl/servers.toml:46-161`) |
| Process | OS/2 process (monitor and guest) or native test client | 100 for OS/2 threads (`PRIO_HILOS`, `servers/os2/os2.c`) |

## 2. Components

### 2.1 Responsibility, state and size

Sizes are lines of C of the main files, without tests or generated code.

| Component | Responsibility | State it owns | Lines |
| --- | --- | --- | --- |
| Root task (`roottask/`) | Boot, tasks, threads, capabilities, faults | Untyped outside the pool, the TCB, CNode and VSpace of every task, the queue of faults | main 336, tareas 861, servicio 391, alloc 180, elf 202, cpio 100 |
| `time` | Monotonic clock, waits, alarms | The clock page (only writer), the deadlines | 497 |
| `memory` | Address spaces, frames, transfer windows, budgets | Half of the remaining Untyped, every frame and guest table, page maps, epochs | mapeo 883, memory 593, presupuesto 285, objetos 198, reservas 131 |
| `objects` | Handle table of each process | 64 tables of 256 entries: owner, object, rights, attributes | 542 + tabla 259 |
| `proc` | Life cycle of every process | State, parent, end code, pending cleanup steps | 238 + procesos 352 |
| `console` | One text session, keyboard, screen, line input | 80 × 25 buffer, key queue, reads that wait, break key | 1213, with `lib/textses` 811 |
| `files` | Names, volumes, open files, sharing, holds | Open files, holds, volume `ram`; the disk driver in images that have a disk | servidor 473, disco 394, ata_pio 263, with `lib/files`: fat16 1333, files 856, ram 298, bootfs 141 |
| `pipes` | Anonymous pipes | Buffers and waits of the pipes | 321 + `lib/pipes` 538 |
| `os2` | OS/2 semantics: loader, processes, threads, mutexes, exceptions, signals, directories, searches | Module registry, process table, wait tokens, focus of the session | 3211, with `lib/os2exec` (registro 1260, proceso 1096), `lib/lx` 1098, `lib/os2sem` 453, `lib/os2hijos` 359, `lib/os2signal` 266 |
| Monitor (`monitor/`) | Runs the guest, dispatches its calls, delivers exceptions and signals | Registers of its threads, cache of handle routes, LDT of the process | monitor 1423, ldt 191, contexto 132, cs16 137, marco 92 |
| `stubgen` (build only) | Generates clients, demultiplexers, the dispatch table and the boot table | None at run time | gen_c.py 2615, modelo.py 2921 |

[INF] `os2` is the largest component and the only one that mixes several
independent subjects in one file: `servers/os2/os2.c` serves four services
(`os2sys`, `os2proc`, `os2mem`, `os2sem`), with 40 operations in `idl/os2/`.

### 2.2 Services

| Service (id) | Implemented by | Operations |
| --- | --- | --- |
| `task` (5) | Root task | ready, create, create_thread, start_thread, stop_thread, notify, quiesce, destroy, fault_info, stats |
| `vm` (4), `vmctl` (7) | `memory` | Native memory; guest spaces, load window, transfer windows, epochs, statistics |
| `objects` (8) | `objects` | install, query, close, open, set_attrs, dup, inherit, create_pair, stats |
| `objref` (10) | `console`, `files`, `pipes` | add, drop, drop_all, open, create_pair |
| `io` (9) | `console`, `files`, `pipes` | write, flush, seek, read, query |
| `files` (19) | `files` | hold, exists, read (personality only), list |
| `text` (18), `console` (6) | `console` | Screen, cursor, keys, break key; log output |
| `time` (14) | `time` | now, wait_until, wait_for, cancel, drop, alarm, info |
| `proc` (12) | `proc` | create, terminate, exit, wait, query, cancel |
| `proclife` (13) | `time`, `pipes`, `objects`, `console`, `files`, `memory` | exit |
| `xfer` (16) | `console`, `files`, `pipes` | drain |
| `interrupt` (20) | `time`, `console`, `pipes` | raise, clear |
| `os2sys` (2), `os2proc` (3), `os2mem` (11), `os2sem` (15) | `os2` | The OS/2 calls that are not a neutral operation |

The operations and ids come from `idl/core/*.toml` and `idl/os2/*.toml`; the
implementers from `implements` in `idl/servers.toml`.

## 3. Call graph

### 3.1 Declared

`calls` in `idl/servers.toml` declares who calls whom, and `stubgen` rejects a
cycle (`tools/stubgen/modelo.py:2619`; D-201):

| Server | Declared calls | Line |
| --- | --- | --- |
| `time`, `memory`, `console`, `files`, `pipes` | None | — |
| `objects` | `console`, `files`, `pipes` | `idl/servers.toml:81` |
| `proc` | root, `objects`, `memory`, `console`, `files`, `time`, `pipes` | `idl/servers.toml:95` |
| `os2` | root, `proc`, `objects`, `memory`, `console`, `files`, `time`, `pipes` | `idl/servers.toml:158` |

`clients` is a different axis: it says which kinds of task receive an endpoint.
It grants more than `calls` declares. For example, every server that lists
`"server"` in `clients` gives its endpoint to all the servers.

### 3.2 Used in the code

I compared the declaration with the generated clients that each server includes:

| Caller | Clients included | Agrees with `calls` |
| --- | --- | --- |
| `os2` | files, interrupt, objects, task, text, time, vmctl, console, proc, xfer | Yes |
| `objects` | objref (to `console`, `files`, `pipes`), task | Yes |
| `proc` | proclife (to six participants), task | Yes |
| `time`, `memory`, `console`, `files`, `pipes` | task, only for `ready` | `task.ready` to the root is used by every server and declared by `proc` and `os2` only |
| Monitor | objects, os2proc, and the generated dispatch | Not a server: outside `calls` |

[INF] The undeclared `task.ready` is part of the start of every server and
cannot make a cycle, because the root task calls no server. It is a gap of the
declaration, not of the behaviour.

### 3.3 Synchronous chains

```text
OS/2 thread ─► os2 ─► files                       load of a program
OS/2 thread ─► os2 ─► proc ─► root, participants  creation and end
              proc ─► objects ─► console, files, pipes   (proclife.exit)
OS/2 thread ─► objects ─► files                   DosOpen
OS/2 thread ─► owner of the handle                DosRead, DosWrite
OS/2 thread ─► time                               DosSleep
```

Upwards there are only notifications: faults to the owner of the task, the end
of a process to its owner, the alarm of `time` and the break key of `console`
(D-201, rule 1).

## 4. Concurrency

- **One node.** `KernelMaxNumNodes` is 1 in both configurations
  (`configs/A.cmake:12`, `configs/B.cmake:12`).
- **One thread per server.** `srv_loop` receives a message, runs its handler to
  the end and answers before it receives the next one
  (`lib/srvloop/srvloop.c:80-116`). The root task has its own loop with the same
  shape (`roottask/servicio.c:353-391`).
- **Deferred replies** (D-200). A handler that must wait for an event saves the
  reply capability in a bank and returns; the event answers later. Banks:
  `time`, `console` and `pipes` 1024 (one for each possible thread), `proc` 63,
  `os2` computed by `stubgen` (D-209). `files`, `objects` and `memory` defer
  nothing.
- **Rule 2 of D-201:** no handler waits for an external event. Loading a program
  is the declared exception: it stays inside the loop of `os2`.
- **IPC without a time limit.** The generated client uses `seL4_Call`. A server
  that does not answer blocks its caller for ever.
- **Monitors.** Each OS/2 thread has its own monitor loop
  (`monitor/monitor.c:663-761`), so a blocking call stops only that thread. The
  threads of a process share the route cache (`monitor/monitor.c:767`) and the
  LDT, both with a spinlock that yields.

### 4.1 Where a server blocks

| Server | Blocks on | Bounded by |
| --- | --- | --- |
| `files` | Port polling of the ATA disk, inside the request (`servers/files/arch/x86_64/ata_pio.c:66-89`) | A count of status reads for each phase (D-331, 2) |
| `objects` | `objref.*` of the owner, on every open, close, duplicate, inheritance and end (`servers/objects/objects.c:131`, `190`, `373-383`, `446`, `489`) | The time of the owner |
| `os2` | `files.hold`, `files.read`, `files.exists` and `files.list`; `proc`; `memory`; the root task | The time of those servers |
| `proc` | Root task and the six participants of the end (`servers/proc/procesos.c:132-154`) | The time of those servers |
| `console` | Transmission by COM1 (polling); not in the image `h10`, which writes in VGA memory | I-2 is open on this wait |

[INF] The chain that matters is **process → `objects` or `os2` → `files` →
disk**. While `files` moves sectors, a `DosOpen` or `DosClose` of any process,
even of a pipe, waits behind it in `objects` if `objects` is already waiting for
`files`. No deadlock was found: the graph has no cycle and no implementer of
`objref` calls `objects` (D-201).

## 5. Complete paths

### 5.1 Boot

1. GRUB loads the kernel and the root task, which carries a CPIO with the ELF
   files of the servers and the files of the `bootfs`.
2. `arranque_s3` (`roottask/main.c:273-316`) prepares the allocator, moves part
   of the Untyped to the pool of `memory` (50 %, `idl/servers.toml:66`), creates
   the clock page, the endpoints and the notifications.
3. For each server, in `boot_order`, `arrancar_servidor`
   (`roottask/main.c:213-271`) creates the task, copies its capabilities (I/O
   ports, IRQ, device memory, pool, `bootfs`), starts it and waits for
   `task.ready`. Order: `time`, `memory`, `objects`, `proc`, `console`,
   `files`, `pipes`, `os2`. An error stops the boot (`roottask/main.c:26-34`).
4. The root task signals `proc`, which starts the native `boot_task` entries
   (`servers/proc/proc.c:183`), and stays in its own loop.
5. `os2` subscribes to the break key and runs the `startup` list
   (`servers/os2/os2.c:3179-3211`, `3148-3169`): in series, the next program when
   no OS/2 process is alive. At the end it writes «os2: arranque terminado» and
   nothing else happens. Production declares **no** `startup`.

`files` mounts its volumes before `task.ready` (`servers/files/servidor.c:441-473`).
A disk that cannot be mounted leaves `files` without that volume; the boot goes on.

### 5.2 Loading a program (`DosExecPgm`)

1. The monitor packs the name, arguments, environment and `PATH` in one block
   and sends it through its transfer window to `os2proc.exec_pgm`.
2. `os2` copies the block before any other IPC (`servers/os2/os2.c:2417-2419`),
   searches the EXE with `files.exists` and calls `os2exec_crear`
   (`servers/os2/os2.c:2442`, `2469`).
3. The process is created first: `proc.create`, then the guest space in
   `memory`. The EXE is held for the child with `files.hold`.
4. The loader reads the **whole** file into a static reserve of 1 MB, in chunks
   of at most 440 bytes, because `os2` has no transfer window as a client
   (`lib/os2exec/registro.c:256-282`; `lib/os2exec/servicios.c:186-201`).
5. It does the same with each DLL that is not in the registry yet, checks the
   LX headers, reserves and commits the objects, copies the pages through the
   load window of `memory` and applies the relocations. There is no demand
   loading (D-19).
6. It builds the environment, the TIB and PIB, the LDT, the stack and the
   private regions, inherits the handles and starts thread 1 at the trampoline
   of `DOSCALLS`, which runs the DLL initialization and then the EXE.
7. `EXEC_SYNC` defers the reply until the child ends
   (`servers/os2/os2.c:2530-2539`); the asynchronous modes answer with the PID.

[OBS] Measured in H10a, VMware Fusion, one CPU, 5 boots, 155 loads, medians
(`docs/investigacion/h10/2026-12-18-h10a/README.md`, 6.2 and 6.3): 1 431 µs in
`h7m`, 1 921 µs from the `bootfs` with one read per load, and 18 630 µs from the
disk for a 3 037-byte EXE, of which 15 924 µs are `files.read`. During the load
`os2` serves nobody.

### 5.3 `DosRead` and `DosWrite`

The common part is the generated dispatch (example: `DosRead`, ordinal 281,
`api/doscalls.toml:248-261`):

1. The stub in `DOSCALLS.DLL` puts the identifier in EAX and the address of the
   arguments in EDX, and executes `VMCALL`.
2. `vmcall()` (`monitor/monitor.c:570-634`) calls `gen_dispatch`, which reads
   the arguments through the host window, checks every pointer with the page
   map, and finds the owner of the handle in the route cache. On a miss it asks
   `objects.query` (`lib/objclient/`; D-123).
3. It sends `io.read` or `io.write` **directly to the owner**; `objects` and
   `os2` are not in the path. Up to 440 bytes travel in the message; more go
   through the 16 KB transfer window of the thread, in as many calls as needed.
4. The owner checks the process of the badge, the handle and the right in its
   own reference table. The cache is a hint, never an authority (D-122).
5. The monitor writes the result in guest memory after validating it again, and
   returns the `APIRET` in EAX.

| Owner | `DosRead` | `DosWrite` |
| --- | --- | --- |
| `console` (`servers/console/console.c:546-614`) | Waits for a line with a deferred reply; at most 437 bytes, provisional (D-347) | Draws in the session buffer, then in COM1 or VGA; never waits |
| `pipes` (`servers/pipes/pipes.c:171-207`) | Answers what there is; waits if the pipe is empty and a writer lives; 0 at the end | Waits if it does not fit; `ERROR_BROKEN_PIPE` without readers |
| `files` (`lib/files/files.c:694-802`) | Synchronous; reads through the PFS of the volume | Reserves the space of the whole call, grows the file, writes; each write reaches the disk before the answer (D-323) |

For a file on the FAT16 volume:

- **Read** (`lib/files/fat16.c:548-593`): follows the whole chain from the first
  cluster to the end mark on every request, to find loops; reads one data sector
  for each command, without a cache between requests.
- **Write** (`lib/files/fat16.c:930-1054`): checks the chain in every FAT copy,
  finds the free clusters from cluster 2, fills them with zeros, updates the
  FATs and the directory entry, and writes the data.

### 5.4 Ctrl+C

1. The IRQ of the keyboard wakes `console`, which recognizes the break key in
   its router and notifies the subscriber instead of queueing the key 0x03.
2. `os2` takes the count and the session with `text.break_take`
   (`servers/os2/os2.c:1740-1771`) and asks `lib/os2signal` for the effects: the
   focus of the session decides which process receives `XCPT_SIGNAL` (D-348).
3. For the target, `os2` marks the thread with `interrupt.raise` in `time`,
   `console` and `pipes`, which end a wait of thread 1 with `INTERRUPTED`; it
   cancels its own waits, and sends `task.notify`.
4. The notification takes the monitor out of the guest. It asks for the
   interrupt window, and at the exit of reason 7 calls `os2proc.signal_take`
   and builds the exception frame (`monitor/monitor.c:684-696`, `723-726`,
   `1325-1350`).
5. The guest runs its handlers through `DOS_SIGNAL_ENTRY`. If nobody handles the
   signal, the process ends.

Limits of the stage: a routine that never returns, during the end of a process,
cannot be interrupted; Ctrl+Break, `DosSendSignalException` and Must Complete
are out (`docs/specs/H10.md:738`, `893`).

### 5.5 End of a process

`DosExit`, `DosKillProcess`, an unhandled exception or a signal reach the same
sequence in `os2`:

1. The other threads stop. Thread 1 starts again in the guest to run the
   termination of the DLLs (D-251).
2. `terminar` (`servers/os2/os2.c:688-834`) calls `proc.terminate`.
3. `proc` runs `limpiar` (`servers/proc/procesos.c:132-154`): `task.quiesce`,
   then `proclife.exit` to the participants in `exit_order` (`time`, `pipes`,
   `objects`, `console`, `files`, `memory`), then `task.destroy`. A step that
   fails leaves the process in cleanup and is retried later (D-198).
4. `os2` drops the waits of the dead process, answers the parent that waits in
   `EXEC_SYNC` or `DosWaitChild`, and starts the next `startup` entry if no
   process is alive.

## 6. Memory

- **Guest space:** 4 GB of guest-physical addresses, translated by an EPT that
  `memory` builds with 4 KB pages (D-11). The first 64 KB have no mapping. The
  tiled region ends at 512 MB; above it there is only the system region, with
  the GDT, LDT, page tables and thread blocks. There is no high memory yet.
- **Protection:** the page tables of the guest never express the protection of
  the program; the EPT does (D-205). Read and execute are always granted (D-81).
- **Host window:** each OS/2 task maps its whole guest space, for the monitor.
  The monitor checks each access with a page map that `memory` maintains.
- **Epochs** (D-207, D-213): a frame is not reused while a monitor may still
  touch it.
- **Transfer windows** (D-221, D-222): 16 KB for each thread, mapped in the
  task and in `console`, `files`, `pipes` and `os2`.
- **Pages** come from a pool that is half of the remaining Untyped; objects are
  never destroyed, they return to free lists. Frames are cleared before reuse.
- **Budgets** (D-211): 12 % critical reserve, 25 % quota for each space.
- **No pager** and no swap. `DosAllocMem` with commit takes the frames at once.

[OBS] In B the slots of the CNode of `memory` run out before the pool: 92 159
pages against 130 528 (H10a report, 6.4), about 360 MB.

## 7. Monitor

One loop per thread (section 4). Exits: `VMCALL` dispatches; `CPUID` passes the
host value without the hypervisor and VMX bits (D-91; the profile of D-108 is
pending); an exception or an EPT violation goes to `os2proc.exception`, which
answers whether to deliver it to the guest or to end the process
(`monitor/monitor.c:1231-1262`; D-297); an unexpected exit ends the process.

An unknown `VMCALL` writes a line in COM2 with the DLL and the ordinal, and
returns an error (D-23). 16-bit callers are accepted for the declared maps
(`VIOCALLS`, `KBDCALLS`): the frame is read from the 16-bit stack and the
pointers are translated with the LDT (D-274, D-279).

An internal error, such as a malformed reply, ends the process and never returns
to the guest (D-92). If the report itself fails, the thread waits for ever.

## 8. Handles

`objects` holds the table (index, owner, object, rights, OS/2 attributes) and
each owner holds its own references, with a generation in the handle, so that an
old handle cannot reach a new object (D-122, D-124, D-125). Open, duplicate,
inherit and close go through `objects`, which calls the owner synchronously.
Reads and writes do not. The file pointer belongs to the open object, so
duplicates share it.

Handles 0, 1 and 2 are references to the console object, installed by `os2` for
a program without a parent and inherited by a child.

## 9. Failures

| Failure | What happens | Where |
| --- | --- | --- |
| Exception of the program | Delivered to its handlers; without one, the process ends | `os2proc.exception`; H7b |
| Host fault of a process (monitor or native client) | The root task suspends it and notifies its owner, which ends it | `roottask/servicio.c:304-312` |
| **Fault of a server** | «S3 FALLO SERVIDOR», then `seL4_DebugHalt` in a debug kernel. Without a debug kernel only the root task is suspended, and the rest goes on without it | `roottask/servicio.c:238-246`, `292-303` |
| Server that does not answer | Nothing detects it; its callers wait for ever | [INF] from section 4 |
| Cleanup step that fails | Kept and retried at the next termination | `servers/proc/procesos.c:157-165` |
| Disk error | Status to the caller, diagnostic in COM2 | `servers/files/disco.c`; D-332 |
| Clock calibration failure | `time` stops the boot | `servers/time/time.c:91-111` |

Nothing restarts a server, a session or the interpreter, and nothing shuts the
system down in order.

## 10. Fixed limits

| Limit | Value | Source |
| --- | --- | --- |
| Tasks; threads in each task | 63; 15 | `idl/servers.toml:13-14` |
| OS/2 processes | 16 | `idl/servers.toml:19` |
| Untyped of each task | 4 MB | `idl/servers.toml:15` |
| Handles in each process | 256 | `idl/servers.toml:17` |
| Mutexes in each process | 64 | `idl/servers.toml:21` |
| Bytes of loaded modules | 1 MB, all processes together | `idl/servers.toml:27` |
| Module registry | 32 entries for each boot; a DLL entry is never freed | `lib/os2exec/os2exec.h:48`; H10a report, 5.4 |
| Modules in a process; imports and objects in a module | 16; 16; 16 | `lib/os2exec/os2exec.h:49-51` |
| Name of a module; `LIBPATH` entries | 31 characters; 8 | `lib/os2exec/os2exec.h:52`, `61` |
| Objects tracked in the LDT list | 320 | `lib/os2exec/os2exec.h:356` |
| Regions of 2 MB in the whole system | 512 | `servers/memory/mapeo.c:43` |
| Reservations in a space | 128 | `servers/memory/` |
| Open files; holds; volumes | 256; 128; 4 | `lib/files/files.h:52-57` |
| Files in `ram`; bytes of `ram` | 64; 1 MB | `lib/files/`; `idl/servers.toml:24` |
| Identities in use on the FAT volume | 512 | `lib/files/fat16.h:112` |
| Pipes; bytes of all the pipes | 64; 256 KB | `idl/servers.toml:25-26` |
| Console line read | 437 bytes, provisional | `servers/console/console.c:113` |
| Text sessions | 1, of 80 × 25 | `servers/console/console.c:126` |

Most of the values in `idl/servers.toml` carry the comment «Initial value, not
architecture».

## 11. Trust boundaries

### 11.1 What each component validates

- **Guest to monitor.** The monitor trusts nothing from the guest: it checks the
  range and the page map of each pointer, copies the input before the IPC and
  validates the output again (D-86, D-207). The code is generated (D-32).
- **Task to server.** The identity comes from the badge, minted by the root
  task; no field of a message can change it. The generated demultiplexer checks
  `callers` for each operation (D-201), and the server checks the ownership.
- **Server to transfer window.** The server derives the address of the window
  from the badge (D-222). The caller can change the bytes at any time, so the
  server copies before it decides (example: `servers/os2/os2.c:2417-2419`).
- **Disk to `files`.** FAT16 checks the boot sector, the cluster numbers, the
  length of the chain and that the FAT copies agree before it writes.
- **LX to `os2`.** `lib/lx` checks the module before any mapping. A 16-bit
  entry point or object is rejected (D-02).

### 11.2 What each component can touch

The second column is [OBS], from the capabilities that the root task and
`memory` give; the third is [INF].

| Component | Authority | Effect if it fails or is compromised |
| --- | --- | --- |
| Root task | Everything | The whole system |
| `memory` | Every guest and native frame, page maps and windows; VSpace of the personality and of the servers with a window | All the processes; not the memory of the root task |
| `os2` | Every OS/2 process: create, map, write, start, stop | All the OS/2 processes; not the kernel |
| `proc` | End of any process | Availability of the processes |
| `objects` | Handle tables | Redirection of the handles; the owner still checks its references |
| `console`, `files`, `pipes` | The transfer windows of **all** the threads, and their own devices | Data in transit of any process, also toward other servers |
| `time` | PIT ports, IRQ, clock page | Time and waits |
| Monitor | The guest space and the epoch slots of its own process | Its own process, and the isolation of its old frames (below) |

Accepted conditions, all recorded:

- `KernelIOMMU` is off in both configurations (`configs/A.cmake:9`,
  `configs/B.cmake:9`). The only disk driver uses port I/O without DMA, so no
  device writes memory today; a DMA driver would be trusted with all of it.
- The kernel is a debug build (`configs/A.cmake:10`, `configs/B.cmake:10`).
- The VT-x configuration of seL4 is not verified (D-138).
- **Isolation between OS/2 processes depends on the monitors.** The epochs
  assume that each monitor writes only its own slot. [DOC] A faulty monitor that
  wrote the slot could make `memory` recover a frame that a thread of that
  process still uses, and that frame could go to another process (D-207;
  `servers/memory/README.md:228-232`). The guest cannot write the slots, which
  have no guest address; the condition matters if the monitor has a defect that
  a guest can exploit.
- A window is visible to every server with `window = true` (D-222).

No defect of security or of data corruption was found in this survey. It was a
reading, not an audit: see [README.md](README.md), «Not reviewed».

## 12. Configurations and images

| Configuration | Use | VT-x | State |
| --- | --- | --- | --- |
| A | QEMU; host of the native images | Off | In use |
| B | VMware Fusion, nested virtualization; the OS/2 images | On | In use; the reference platform (D-336) |
| C | Real Intel PC | On | Planned; no machine and no `configs/C.cmake` (D-135 to D-138, D-257) |

`CMakeLists.txt` accepts 58 images in one `if`/`elseif` chain and builds one at
a time; the default is the S1 smoke test. Under `test/` there are 55 image
configurations, each a complete `servers.toml`:

| Servers in the image | Images |
| --- | --- |
| All eight of production | 22 |
| Without `pipes` | 16 |
| Without `files` and `pipes` | 15 |
| With an extra test server `sink` | 2 |

**Shared:** the IDL, the API maps, the code of the servers and the monitor, and
the limits and memory policy when the image does not declare them (D-245, 8).
**Duplicated:** the whole list of servers with its priorities, clients, calls,
orders and resources in each file, and a block of `add_subdirectory` in the
root `CMakeLists.txt`. **Different by compilation flag:** the disk
(`OS2_FILES_DISCO`), VGA (`CONSOLA_VGA`), PS/2 (`CONSOLA_PS2`), COM1
(`CONSOLA_SIN_COM1`), measurements and test stop points.

**Which would be the product.** [INF] None is declared as such. The nearest is
`h10` (`test/h10/imagen/`): the servers, `os2` and the monitor of production,
VGA and PS/2 without COM1, the FAT16 disk, and `H10SH.EXE` in the `startup`
list. `idl/servers.toml`, which is called production, has COM1, no disk ports
and no first program, so it cannot reach a prompt by itself. `h10` still has
`OS2_ESTADISTICAS` and a debug kernel, and carries test programs in its disk.

## 13. What is provisional

### 13.1 Provisional decisions and models

| Subject | Today | Source |
| --- | --- | --- |
| ATA driver inside `files` | Provisional place | D-320 |
| `files` synchronous | Until there is a measurement and a decision | D-324 |
| Load inside the loop of `os2` | Until there is a measurement and a decision | D-201, D-343 |
| Keyboard and screen drivers inside `console` | Differs from PPC | D-307 |
| Preloading of every LX object | The interface should allow a pager | D-19 |
| A server fault stops the system | «En el MVP» | D-58 |
| End of the interpreter leaves no prompt | Limitation of H10e | D-350 (4); `docs/specs/H10.md:1319` |
| 437-byte limit of a console line | Provisional | D-347 |
| OS Native ABI | Name and place reserved, no header | D-98, D-214 |
| Configuration C | Pending machine | D-257 |

### 13.2 API

Counted in `api/*.toml`: **78 public entries implemented** (49 `DOSCALLS`, 1
`NLS`, 28 text: 14 `TEXT32`, 10 `VIOCALLS`, 4 `KBDCALLS`) and **11 provisional**,
which return `ERROR_INVALID_FUNCTION` and write a line in COM2:

`DosSetFileInfo` 218, `DosSetPathInfo` 219, `DosQueryPathInfo` 223,
`DosGetDateTime` 230, `DosDelete` 259, `DosCreateDir` 270, `DosQueryFSInfo` 278,
`DosQueryFileInfo` 279, `DosQueryModuleHandle` 319, `DosQueryProcAddr` 321 and
`DosQueryCtryInfo` (NLS 5).

An import that is in no map makes the load fail. Provisional also inside
implemented calls: `DosExecPgm` with the modes above `EXEC_ASYNCRESULT`
(`servers/os2/os2.c:2428-2435`), the `APIRET` of a device failure during a load
(D-343, 8), and the civil clock, which `DosQuerySysInfo` reports as 0
(`servers/os2/os2.c:2720-2721`).

### 13.3 Accepted limitations at the closings

| Stage | Limitation | Source |
| --- | --- | --- |
| H7b | 18 pending points of exceptions and debugging | `docs/investigacion/h7b/2026-12-03-r5/README.md`, section 4 |
| H9 | Writes are not tolerant to a power failure; only IDE, channel 1, master | D-323, D-331 |
| H10a | A load blocks `os2`; registry entries of DLL are never reclaimed | `docs/specs/H10.md:123-160` |
| H10b | `ulAttribute` of `DosOpen` ignored; a full subdirectory does not grow | `docs/specs/H10.md:213-242`; D-339 |
| H10d | A key given to a thread that stops may be lost; a routine that never returns cannot be stopped | `docs/specs/H10.md:893-930` |
| H10 | ArcaOS has not checked a volume written by the interpreter; I-8, I-14 and I-15 open | `docs/specs/H10.md:1463-1475` |
