# Contrast with the mapping of OS/2 PPC

27 December 2026. It follows [ppc-analysis-plan.md](ppc-analysis-plan.md): review
of the delivery (phase P3), contrast with the IBM documentation (P4), answers to
Q1-Q15 and the comparison table. **Nothing here is a decision or a proposal**
(D-186): the last column of the table is empty, for the architect and the
promoter.

**The rule applied.** On 27 December, after the delivery, the promoter authorized
the analysis of the binaries without reaching disassembly: only the interfaces are
reviewed, to understand their relations, and no code is exposed. He added that
Ghidra is used and that decompiled code is not reviewed. This document therefore
**uses only what the delivery obtained from interfaces**: imports, exports, symbols,
declared dependencies, format marks and configuration files. Results that come from
reading instructions are not used, and their content is not repeated here. The rule
is not yet recorded as a decision, and D-162 has not changed.

**Source.** Private repository `os2ppc-internals`, commit `9bdd78f` (26 December
2026), read outside this tree and not modified. Its documents are cited by name and
section («F8a §3») and its findings by number («finding H0116», not to be confused
with our milestones). I opened no binary.

**Marks.** [DOC] IBM documentation, with printed page: «FL» is *First Look*, «PFS» is
the *Physical File System Programming Guide and Reference*. [IFC] interface,
according to the mapping. [CFG] configuration file, according to the mapping. [INF]
inferred, by them or by me, as said. [UNK] not known. A symbol or a dependency does
not prove a call.

## 1. Summary

1. **Most of the delivery goes beyond the rule.** Its reports on File Services (F7)
   and on the console (F8b to F8g) read the instructions of selected functions. They
   say so themselves. They did not use decompiled code. 229 of the 249 findings are
   set apart; 15 can be used, 4 are about tools and 1 is a question already closed.
2. **With what is left, the mapping answers little:** 5 of the 15 questions in part,
   and none completely. The IBM documentation carries the rest.
3. **The IBM documentation gave more than the plan expected** on the first shell, the
   restart of services and the shutdown (section 5). Two of its statements disagree
   between themselves.
4. **No decision of ours is contradicted** by the usable part.

## 2. What can be used, and what is set apart

### The discrepancy

| Declared | In the delivery |
| --- | --- |
| Only interfaces, without disassembly | F7b to F7i and F8b to F8g state that they read functions with Ghidra, or with a small decoder of their own where Ghidra did not import the file. F6b says that it disassembled the functions that it cites. F7a counts calls in the bytes of the program |
| Decompiled code is not reviewed | **It agrees** for F6b to F8g: they say that the decompiler was not used, and in part it was blocked |
| No code is exposed | Almost: no listings. There are internal names, addresses, offsets of structures and a few loose instructions (F7f, F7i, `DICCIONARIO.md`). The one block of code found is quoted from the IBM manual (F7f §4.2) |

I do not say which side is right. The rule is later than the delivery, so its authors
could not know it.

### Usable

| Material | Method that it declares |
| --- | --- |
| F1, F2, F3 | Inventory, ELF metadata, dependencies. «Without Ghidra» |
| F4 (classification and File Services), F5 | Rules on that metadata. The classification also uses some text strings |
| F8a, findings H0114 to H0125 | Documentation, metadata and configuration. «No code was inspected» |
| Findings H0001, H0002, H0005 | Format marks, ABI, table of exports |

### Set apart

| Material | Why | Questions that depended on it |
| --- | --- | --- |
| F6b (H0008 to H0011, H0013, H0014) | Reading of the request functions | Q11 |
| F7a to F7e (H0015 to H0058) | Reading of the file server, its libraries and the microkernel | **Q1, Q2, Q3**, part of Q10 and Q11 |
| F7f (H0059 to H0073) | Reading of the disk driver | Q2, most of Q8 |
| F7g, F7h (H0074 to H0101) | Reading of the volume manager, the start programs and drivers | Start, media change |
| F7i (H0102 to H0113) | Reading, and a search of text strings | **Q6** |
| F8b to F8g (H0126 to H0249) | Reading of the console driver, `EWS`, `OS2CHAR`, `DOSCALLS`, `OS2SRV` and `CMD` | **Q9**, Q11, part of Q7 and Q10; console and handle rows of the table |
| F7 architecture and F7 contrast with os2sel4 | They summarize the previous ones. The second also uses our old commit `793fa1b` | The same |
| `DICCIONARIO.md` | It mixes metadata and reading of code in each entry | None. Used here only for the hashes and the version of the microkernel |

- Some of these findings contain an interface fact inside, for example an import that
  is absent. I did not extract them one by one: that separation belongs to whoever
  made the mapping, with a declared method for each statement.
- **Text strings are a doubtful case.** They are not code, but they live in data
  pages, whose dump D-162 forbids. I base no statement on them.
- **I had read the whole delivery before the rule arrived.** What I read is not
  written here, but I cannot unread it. It matters for section 7, point 2.

## 3. Acceptance

| Criterion of the plan | State | Detail |
| --- | --- | --- |
| Section in the MCP | **Not met** | It arrived as a repository. `os2-library` shows no such source (generation `ac92b637…`, 27 December) |
| Version of OS/2 PPC, origin of the copy | **Not located** | Only the version of the microkernel image, 1.0 |
| Name, version, size, SHA-256 of each binary | **Partial** | Complete hashes for 12 binaries of the microkernel area. The full inventory is in a database that was not delivered |
| Index from statement to evidence | **Partial** | Every finding has a reference, but 193 cite a folder `evidence/` that is not in the delivery |
| Scope declared | **Met** | Each report says what it did not study |
| Functional descriptions only | **Not met with the rule** | See above |
| Method, and observed or inferred | **Met** | Marked in each report. It is what made this separation possible |
| Confidence | **Partial** | The scale is not ours |
| Reproduction | **Not verified** | A sample must be repeated by whoever made the mapping |

**Recommended result: partial.** Accept as a provisional guide the usable material,
and return the rest, to be redone from interfaces or withdrawn. The sample of ten
statements should be drawn after that, from the new batch.

## 4. Answers to the questions

| # | IBM documentation | Mapping, interfaces only | Result |
| --- | --- | --- | --- |
| Q1 Threads and locks of File Services | [DOC] Several threads serve it (FL p. 43). In a read or write, the PFS adjusts or extends the size, locks the range, copies, and then unlocks the range and the file node (PFS p. 2-38) | Nothing usable | Only documentation. The number of threads and the locks of a volume stay [UNK] |
| Q2 Path of a read | [DOC] A page fault reaches the pager. The pager, or the PFS if it prefers, gets the data from the device and returns it to the microkernel (PFS p. 3-3). The pager shields the PFS from the device (FL p. 42) | Nothing usable | Only documentation. Who waits stays [UNK] |
| Q3 Cache and its writing | [DOC] A cache shared by the system (FL p. 42). The microkernel chooses the pages to remove and asks to write them (PFS p. 3-3). A PFS can write or synchronize at any time (PFS p. 3-2). A file can be opened with synchronization on close (PFS p. 2-7) | Nothing usable | Only documentation. The period of late writes stays [UNK] |
| Q4 Loading a module | [DOC] One loader, in the OS/2 Server, with the aim of being a system service (FL pp. 65-66) | Not studied | Only documentation, in part |
| Q5 First shell and its end | [DOC] The OS/2 services start the Workplace Shell (PFS p. 6-7). **It corrects the «No» of the plan** for the start | [CFG] The desktop program is named in `PROTSHELL` of `CONFIG.SYS`, and another in `RUN` (F8a §3) | Agrees on the start. What happens at the end stays [UNK] |
| Q6 Shutdown | [DOC] Section 5 | Nothing usable | Only documentation |
| Q7 Failure of a server | [DOC] Section 5 | Not studied | Only documentation |
| Q8 Drivers | [DOC] User tasks by design; several in the kernel in the first release, for performance (FL p. 31) | [IFC] The disk driver has a module with the format mark of a kernel extension (F4, «Cambios de F4b»; H0001) | Agrees. The interface with File Services is not covered |
| Q9 Session, keys and focus | [DOC] A session has an input queue and a video buffer. `EWS` sends the events to the current queue and notifies the owners (FL pp. 32-34) | [IFC] `EWS` offers 43 functions through its client library (F8a §6.4). The console driver has an interface to grant and revoke the console, which `EWS` and others have too (H0117) | Agrees, and one interface is only in the mapping. The change of focus is not covered |
| Q10 Protection between clients | Not located | Nothing usable | [UNK] |
| Q11 Local and server calls | [DOC] The handle table is in the client. Files and devices use only the client side, pipes use both (FL pp. 57-58). File calls go to File Services without the OS/2 Server (FL p. 63) | [IFC] `DOSCALLS` depends on the client library of File Services (F4 File Services). VIO, KBD and MOU are published by one DLL, `OS2CHAR`, that depends on `EWS`, the video library and PM (H0116; F8a §2 and §4) | Agrees, more detail in the modules |
| Q12 Pages and unloading of a DLL | [DOC] Page faults go to the default pager, the OS/2 pager, the loader or File Services by context (FL pp. 60, 62); modules are unloaded at the end of the process or by request (FL p. 66) | Not studied | Only documentation, in part |
| Q13 Exception or Ctrl+C in a wait | [DOC] Exceptions: a thread of the OS/2 Server receives those of the microkernel (FL pp. 64-65). Ctrl+C: not located | Not studied | Only documentation, in part |
| Q14 Inside the OS/2 Server | [DOC] Its components and threads (FL pp. 53-65) | Not studied | Only documentation |
| Q15 Different from what IBM published | | Section 5 | In part |

## 5. Contradictions and differences

Both sides stay, with their evidence. None is resolved here.

**Inside the IBM documentation** (no binary needed)

| # | One side | The other |
| --- | --- | --- |
| C1 | `DosShutdown` «simply flushes the file system cache», and does other requested actions (FL p. 70) | It asks File Services to flush **and to disable writes**, while it still serves page faults (FL p. 71) |
| C2 | The initialization routine must be told of services that do not work, to try to restart them (PFS p. 6-6, 1994) | Release 1.0 has no provision to restart a service; the architecture allows it (FL p. 72, 1995) |
| C3 | The initialization routine of the OS/2 services starts File Services and receives the ports of the tasks, which are used in the shutdown (PFS pp. 6-5, 6-6, 1994) | The bootstrap task starts File Services (FL p. 69), and the servers to notify are found by an attribute in the name space (FL p. 70, 1995) |

C2 and C3 look like a design that changed in a year [INF]. C1 is in the same document.

**Between the documentation and the usable mapping**

| # | Documentation | Mapping | Comment |
| --- | --- | --- | --- |
| C4 | Finally, the bootstrap task creates the OS/2 Server (FL p. 69) | [CFG] The comments of `BOOT.CFG` present the OS/2 Server as a default option of the program that prepares the paging space (F8a §3) | [INF] The second starts it for the first. That the default applies is an inference of the authors |
| C5 | System services are neutral, and are not part of the OS/2 Server (FL p. 31) | [IFC] The program of `EWS` imports from `DOSCALLS` and from PM (H0115) | Neutral by design, with OS/2 dependencies in this release. The use of each import is [UNK] |
| C6 | The sharing of the console is described through `EWS` (FL p. 32) | [IFC] There is a lower interface to grant and revoke the console (H0117) | Only in the mapping. Its policy is not covered |
| C7 | File Services loads each PFS when a volume that needs it is mounted (PFS p. 6-5, 1994) | [IFC] The symbols of FAT, HPFS and CD are all inside the program of File Services (F4 File Services) | [INF] They are linked in, in this copy. Symbols alone do not exclude that others can be loaded |

## 6. Table of comparison

The columns «today», «documentation» and «decision» come from the plan. In the mapping
column, «not usable» means that the delivery treats the subject, but by reading code.

| Component | os2sel4 today | PPC, documentation | PPC, mapping (interfaces) | Conflict | Decision in force | Proposal |
| --- | --- | --- | --- | --- | --- | --- |
| File system | `files`: one thread, LFS and three PFS, no cache | One task, several threads; LFS, PFS and pager with a cache (FL pp. 40-43) | One program with the symbols of the LFS and of FAT, HPFS and CD; a separate client library (F4 File Services). Threads and cache: not usable | Threads and cache | D-201, D-283, D-323, D-324 | |
| Disk driver | Inside `files`, polling | Behind the pager; user space, some in the kernel (FL pp. 31, 42) | A module marked as kernel extension (H0001). The rest: not usable | Place | D-320, D-331 | |
| Loader | In `os2`, whole module, 440 bytes for each read | In the OS/2 Server (FL pp. 65-66); pages by pagers (p. 62) | Not studied | Preloading | D-19, D-201, D-343 | |
| Personality server | `os2`: one thread, deferred replies | One task, several threads (FL pp. 53-54) | Not studied | Threads | D-201 | |
| Processes | `proc` neutral; tree in `os2` | Process table in the OS/2 Server (FL p. 59) | Not studied | Neutral `proc` is ours | D-112, D-197 | |
| Handles | Table in `objects`; cache in the monitor | Table in the client (FL pp. 57-58) | Not usable | Place of the table, reviewed in D-287 | D-122 to D-124, D-287, D-294 | |
| Pipes | Neutral server `pipes` | Neutral Pipe Server (FL pp. 48, 63) | Not usable | None known | D-285 | |
| Console and sessions | One session; line editing and drivers inside `console` | `EWS` with sessions, owners and queues; drivers apart (FL pp. 32-35) | Separate modules: console driver, `EWS` with its client library, video library, and `OS2CHAR` for VIO, KBD and MOU (F8a §3 and §6). Behaviour: not usable | Sessions; place of the drivers and of the text interface | D-263, D-306, D-307, D-347 | |
| Memory | `memory` neutral; no pager | Memory objects, default pager and OS/2 pager (FL pp. 60-62) | Not usable | Pagers | D-19, D-114 | |
| Time | `time` neutral; clock page | Direct calls to the microkernel (FL p. 64) | Not studied | seL4 has no such service | D-187 to D-190 | |
| Exceptions | Monitor, and `os2` decides | In the OS/2 Server (FL pp. 64-65) | Not studied | Mechanism | D-105, D-297 | |
| Start | Root task, fixed order, static graph | Bootstrap task, `BOOT.CFG`, name server (FL pp. 67-69) | [CFG] `EWS` and PM start with `RUNSERVER`, which FL p. 56 shows for `EWS` (F8a §3); C4 | Name server | D-53, D-201 | |
| Shutdown | None | Ordered, by the OS/2 Server (FL pp. 69-71); C1, C3 | Not usable | Missing in ours | None | |
| Failure of a server | The system stops | No restart in release 1.0 (FL p. 72); C2 | Not studied | Different answer | D-58 | |

**Effect on the tensions.** None of the recommendations of [tensions.md](tensions.md)
changes, and none is reinforced by the mapping. For T2, C2 adds that IBM considered the
restart of services and shipped without it. For T8, the usable part confirms that
driver, session service and text interface are separate modules in PPC.

## 7. What the promoter must answer

1. **What to do with the part set apart?** Options: (a) return it, to be redone from
   interfaces or withdrawn; (b) extend the rule expressly to the reading of
   instructions, with only functional descriptions crossing to this project.
   I recommend (a): it follows the rule already given, and is easier to defend. Its
   price is known: Q1, Q2, Q3, Q6 and most of Q9 will rest on the IBM documentation.
2. **Who may read the delivery?** It still contains the part set apart. I recommend that
   whoever writes specs and code of os2sel4 reads this document and not that
   repository, and that whoever uses Ghidra does not write those specs. The promoter describes two agents in
   the mapping project; whether either of them also writes for os2sel4 is not stated. I
   read the delivery whole, so the same question applies to me.
3. **D-04.** Is the mapping a valid source, in a category apart from the IBM
   documentation? Not answered yet. Until then no spec, code or entry of
   `docs/fuentes.md` should rest on its column.
4. **Are text strings interfaces?** Names of services and attributes appear only there.

## 8. Request for the next batch

Written so that the promoter can hand it over. As he explains it, two agents work on
the mapping: one writes the specs and returns results, and another analyses them and
answers with the next spec. The request is for whoever defines the next spec. I have
not contacted them.

**Method for every answer:** imports, exports, symbols, declared dependencies, format
marks and configuration files. No reading of instructions, no code, no addresses. If a
question cannot be answered in that way, the answer is «not determined with
interfaces», which is also useful.

1. **Delivery.** Which version of OS/2 PPC is it, and where does the copy come from? A
   table of the binaries studied, with size and SHA-256.
2. **Separation.** For each finding already delivered, which method supports it? Which
   ones stand on interfaces alone?
3. **Loader (Q4, Q12).** Which module publishes the operations to load, query and
   unload modules, and which modules import them? Do they depend on the client library
   of File Services?
4. **First shell (Q5).** Which program does each configuration file name as the first
   one, and which statement or option governs its restart, if there is one?
5. **Shutdown (Q6).** Which modules publish shutdown operations, and which import
   them? Include those of the sessions of `EWS`.
6. **File Services and driver (Q2, Q8).** Which operations does the file server import
   from the device library, by name?
7. **Exceptions and signals (Q13).** Which modules publish and import the operations on
   exceptions and signals?
8. **OS/2 Server (Q14).** Which modules depend on it, and which services does it import?

Questions 3 to 8 follow the default order of the plan. The programs of the next stage,
not chosen yet, may change it.
