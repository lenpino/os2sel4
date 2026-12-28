# Architecture of os2sel4

State of 26 December 2026, after milestone H10 (commit `2f220d2`; decisions up
to D-350). This document describes the system as it is. It does not tell the
history of each milestone: the reasons are in [decisiones.md](decisiones.md) and
the details in the [specs](specs/). If this document contradicts a decision,
the decision rules; if it contradicts the code, report it.

The evidence of each statement, with file and line, is in the
[survey of 26 December 2026](investigacion/arquitectura/2026-12-26-levantamiento/survey.md).

**Diagrams.** The seven that this document shows are current. The others in
[arquitectura/](arquitectura/) show the state of one spec or milestone and are
not updated.

## 1. What it is

os2sel4 is a modern implementation of OS/2 on the seL4 microkernel. Its objective
and principles are in D-353. Today it runs unmodified 32-bit OS/2 programs. The
product is a 64-bit system; the neutral services, with an OS/2 personality above
them, and the evolution to 64 bits are part of its architecture (D-96, D-97).
OS/2 for PowerPC is the main architectural reference, and not a mandatory
specification (D-186): its division in neutral servers and a personality is the
model, not its code.

![Context: layers and contracts](arquitectura/capas-contratos.svg)

Two contracts are planned over the same services:

- **OS/2 compatibility ABI** (D-99): defined by observable behaviour. In use. See
  [ejecucion-os2.md](contratos/ejecucion-os2.md).
- **OS Native ABI** (D-98, D-214): a stable library for 64-bit programs. Its name
  and place are reserved in `include/kal42/`; it is not specified. Today's native
  programs are test clients.

The IPC between tasks is internal, generated from the IDL, and is not a contract
for programs. The layer between the kernel and the personalities is called
`kal42` (D-214, D-229).

**Principles that shape the code**

- Nothing from the guest is trusted, and the code that checks it is generated
  (D-32, D-86).
- The identity of a caller is the badge of its endpoint, never a field of a
  message (D-55).
- Reads and writes go directly to the owner of the handle (D-125).
- Synchronous calls between servers never form a cycle (D-201).
- What is specific to x86 or to the 32-bit ABI stays in declared zones (D-143).
- Simplicity today, without mortgaging tomorrow: 64-bit OS/2 APIs and other
  architectures must remain possible (D-186).

## 2. Components

![Components and calls between servers](arquitectura/servidores.svg)

| Component | Responsibility |
| --- | --- |
| Root task (`roottask/`) | Boot; creates tasks and threads; gives capabilities; receives faults (D-53 to D-58) |
| `time` | Monotonic clock in a shared page, waits, alarms (D-187 to D-192) |
| `memory` | Address spaces, frames, EPT, transfer windows, budgets (D-207, D-211 to D-213) |
| `objects` | Handle table of each process (D-122 to D-126) |
| `proc` | Creation, end and wait of every process (D-196 to D-198) |
| `console` | One text session: keyboard, line input and screen, by VGA and PS/2 or by COM1 (D-263, D-306, D-307) |
| `files` | Names, volumes, open files, sharing and holds; three file systems and the disk driver (D-283, D-318 to D-324) |
| `pipes` | Anonymous pipes (D-285, D-295) |
| `os2` | The personality: LX loader, process tree, threads, mutexes, exceptions, signals, directories and searches (D-154, D-201) |
| Monitor (`monitor/`) | In each OS/2 process: runs the guest and turns its calls into IPC (D-13, D-18) |

Each server is a seL4 task written in C, with its own README. All but `os2` are
neutral: they know nothing of `APIRET`, drive letters or LX files. The one recorded
exception is the minimum budget of `memory`, which uses the layout of an OS/2
process (rule A1).
The logic of a server that does not need seL4 lives in a pure library under
`lib/`, with tests on the host.

`idl/servers.toml` declares for each server its order, priority, services,
clients, calls and hardware. `stubgen` checks it and generates the boot table
(D-57).

## 3. Execution of a program

An OS/2 process is a seL4 task. Each of its threads is one TCB with a vCPU, which
alternates between the **guest** (the 32-bit program, without a guest kernel)
and the **monitor** (64-bit code of the same thread). The threads share the EPT
(D-08, D-11, D-205).

![Path of a call](arquitectura/ejecucion.svg)

1. The stub in the system DLL puts the DLL and ordinal in EAX and the address of
   the arguments in EDX, and executes `VMCALL` (D-22).
2. The generated dispatch reads and checks the arguments with the page map.
3. For a handle, it takes the owner from the route cache, or asks `objects`. The
   cache is a hint: the owner always checks its own reference (D-122, D-123).
4. Up to 440 bytes travel in the message. More go through the 16 KB transfer
   window of the thread, in several chunks (D-221, D-224, D-253).
5. The monitor holds no access to guest memory during the IPC (D-207).
6. The answer goes to EAX as `APIRET`, and the results to guest memory, checked
   again.

Some calls never leave the DLL, such as `DosAllocThreadLocalMemory`, and some end
in the monitor, such as `DosSleep(0)`. `VIOCALLS` and `KBDCALLS` accept 16-bit
callers through generated shims (D-273 to D-279).

![Exit loop of the monitor](arquitectura/monitor.svg)

An exception goes to `os2`, which answers whether the guest handles it or the
process ends (D-297). Ctrl+C reaches the program as the exception
`XCPT_SIGNAL`: `console` recognizes the key, `os2` chooses the process that has
the focus of the session, the waits of its thread 1 end, and a notification
takes the monitor out of the guest (D-348).

## 4. Processes, handles and files

- **Handles.** `objects` keeps the table; each owner keeps its references. Open,
  duplicate, inherit and close go through `objects`; data does not. A child
  inherits its handles with the same numbers (D-287, D-294).
- **Loading.** `os2` creates the process, reads the EXE and its DLL through
  `files`, and places every page before the first instruction (D-19, D-343). DLL
  have the same address in all the processes (D-148, D-157).
- **End.** Threads stop; thread 1 runs the termination of the DLL; `proc` calls
  the participants in `exit_order` and destroys the task (D-198, D-251). A
  cleanup step that fails is retried later.

![Path of a file](arquitectura/camino-archivo.svg)

| Volume | File system | Access |
| --- | --- | --- |
| `C:` | `ram` | Read and write; lost at power off |
| `D:` | `bootfs`, the CPIO of the image | Read only |
| `E:` | FAT16 on an IDE disk, in the images that declare it | Read and write; names 8.3; subdirectories (D-318 to D-323, D-337 to D-339) |

The LFS (`lib/files`) holds what is common to the volumes; each file system is a
PFS behind one interface. A write on the disk answers after the device confirms
its cache is empty (D-323).

## 5. Boot

![Boot](arquitectura/arranque.svg)

The order is that of `boot_order` in `idl/servers.toml`. The first OS/2 program
comes from the `startup` list of `os2`. Production declares none; the image `h10`
starts the interpreter `H10SH.EXE` (D-350).

## 6. Memory

![Memory of an OS/2 process](arquitectura/memoria-invitado.svg)

- Linear addresses are guest-physical addresses, except the thread-local page.
  Only the EPT protects, by 4 KB pages (D-11, D-205).
- `memory` creates each frame and maps it in the EPT and in the host window of the
  task. A free frame returns to the pool only when no monitor can still use it:
  this is the function of the epochs and of the sentinel frame (D-207, D-212,
  D-213).
- Budgets keep a critical reserve and a quota for each space (D-211).
- The pages are given at commit time. There is no pager and no swap (D-19).

More in [servers/memory/README.md](../servers/memory/README.md).

## 7. Concurrency

- One core, and one thread for each server. A server runs one request to the end
  (D-201).
- A request that must wait for an event leaves a **deferred reply**: the server
  goes on and answers when the event comes (D-200). `time`, `proc`, `console`,
  `pipes` and `os2` use it. `files`, `objects` and `memory` never defer.
- Each OS/2 thread has its own monitor, so a call that waits stops only that
  thread.
- Upwards there are only notifications: a fault, the end of a process, an alarm or
  the break key.
- Two known exceptions wait inside a loop: the load of a program in `os2`, and the
  disk in `files` (D-201, D-324, D-343).

## 8. Trust

| Boundary | What is checked |
| --- | --- |
| Guest to monitor | Range and access of every pointer, before and after the IPC |
| Task to server | Badge, allowed callers of the operation, ownership of the handle |
| Window to server | Address derived from the badge; the data is copied before it is used for a decision |
| Disk to `files` | Boot sector, chains and FAT copies |
| LX file to `os2` | The complete module, before any mapping |

A server touches only its capabilities. The accepted conditions, such as the
kernel without IOMMU or the epochs that depend on correct monitors, are in the
[survey, section 11](investigacion/arquitectura/2026-12-26-levantamiento/survey.md#11-trust-boundaries).

## 9. Configurations and images

| Configuration | Platform | Use |
| --- | --- | --- |
| A | QEMU, without VT-x | Native images and drivers |
| B | VMware Fusion, nested VT-x | OS/2 images; reference platform (D-336) |
| C | Intel PC | Planned; there is no machine (D-135 to D-138, D-257) |

An image is one boot disk with a set of servers and programs. `idl/servers.toml` is
the configuration called production; each test image has its own `servers.toml`
under `test/`. The image `h10` is the only one with a prompt, a screen, a keyboard
and a disk together.

## 10. Build and quality

`stubgen` (Python, only at build time) reads the IDL (`idl/`), the API maps
(`api/`) and `servers.toml`, and generates the guest stubs, the dispatch of the
monitor, the clients and demultiplexers, the server table and the limits (D-23,
D-30 to D-32).

`scripts/ci.sh` runs the host tests, the static analysis, the architecture rules
of [reglas-arquitectura.toml](reglas-arquitectura.toml), the portability rule and
the builds. `scripts/ci.sh --run` adds the integration tests in A and B (D-185,
D-230 to D-239).

## 11. Known limits

These are limits of the current state, not permanent properties.

| Limit | Status |
| --- | --- |
| 16 OS/2 processes, 15 threads in each one, and other fixed sizes | Initial values; list in the [survey, section 10](investigacion/arquitectura/2026-12-26-levantamiento/survey.md#10-fixed-limits) |
| 1 MB for the bytes of all the loaded modules; 32 modules for each boot | Initial values (D-157, D-343) |
| `files` serves one request at a time and polls the disk | Provisional (D-320, D-324) |
| A load stops `os2` until it ends | Until there is a measurement and a decision (D-201, D-343) |
| When the interpreter ends, there is no prompt; there is no shutdown | Limitation of H10 (D-350, 4) |
| The fault of a server stops the system | Decided for the MVP (D-58) |
| One text session | Current scope (D-263) |
| A console line has at most 437 bytes | Provisional (D-347) |
| No pager, no high memory | D-16, D-19; high memory is an objective (D-178) |
| 11 API entries are provisional; others are absent | [Survey, 13.2](investigacion/arquitectura/2026-12-26-levantamiento/survey.md#132-api) |
| OS/2 programs ran only on VMware Fusion, with one core | C is pending (D-257) |
| Debug kernel and no IOMMU | Current configurations |
| Open incidents | [incidencias.md](incidencias.md) |

## 12. Open tensions

Nothing here is decided. Each one has its evidence, options and cost in
[tensions.md](investigacion/arquitectura/2026-12-26-levantamiento/tensions.md).

| Tension | Question |
| --- | --- |
| T1. Synchronous chain to the disk | How should `files` and the loader stop blocking the rest? |
| T2. Life cycle | Who restarts the interpreter, shuts down, and answers to a server fault? |
| T3. Memory | When do fixed limits and preloading stop being enough? |
| T4. Isolation | Which threat must the system contain, and what must change for a driver with DMA? |
| T5. The product | Which configuration is os2sel4, and how are the others derived? |
| T6. Hardware | When and where is VT-x validated without nesting? |
| T7. API coverage | Which programs define the next stage? |
| T8. Sessions | Who owns a text session? |
| T9. Native ABI | When is it defined, and for whom? |
| T10. `os2.c` | When is it divided? |
| T11. This document | How is it kept up to date? |
