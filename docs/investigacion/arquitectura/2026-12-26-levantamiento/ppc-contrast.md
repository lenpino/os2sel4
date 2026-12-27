# Contrast with the mapping of OS/2 PPC

27 December 2026. It follows [ppc-analysis-plan.md](ppc-analysis-plan.md): review
of the delivery (phase P3), contrast with the IBM documentation (P4), answers to
Q1-Q15 and the comparison table. **Nothing here is a decision or a proposal**
(D-186): the last column of the table is empty, for the architect and the
promoter.

**The rule and its exception.** On 27 December 2026 the promoter said, in this order:

- «autorizo el analisis de los binarios sin llegar a el desemsablado. Solo se revisan
  las interfaces para entender sus relaciones. No se expone codigo»: the binaries may
  be analysed without reaching disassembly, by interfaces only, and no code is exposed.
- «deja todo el protocolo utilizado como una excepcion y continuemos»: after knowing
  that most of the delivery had been obtained by reading instructions, he left the
  protocol that was used as an exception.

Scope of the exception, as this document applies it:

| | |
| --- | --- |
| **Covers** | The method that the delivery declares: static reading of selected functions with Ghidra 12.1.2 or with a small decoder of its own, without execution and without decompiled code. Its results can be used here as a guide |
| **Does not change** | Only functional descriptions, written by us, enter this repository: no code, instructions, disassembly, addresses, structure layouts or internal names |
| **Our reading, to confirm** | It is an exception for commit `9bdd78f`, and the rule (interfaces only) holds for the next batches |
| **Not answered** | Whether the mapping is a source under D-04, and who may read that repository. Until then, no spec, code or entry of `docs/fuentes.md` should rest on the marks [EXC] and [EXC-P] |

An earlier version of this document (commits `69cb0d0` and `547b273`) used only what
came from interfaces.

**Source.** Private repository `os2ppc-internals`, commit `9bdd78f` (26 December
2026), read outside this tree and not modified. Its documents are cited by name
and section («F7c §1») and its findings by number («finding H0028», not to be
confused with our milestones). I opened no binary.

**Marks.** [DOC] IBM documentation, with printed page: «FL» is *First Look*, «PFS» is
the *Physical File System Programming Guide and Reference*. According to the mapping:
[IFC] seen in interfaces (imports, exports, symbols, format marks); [CFG] seen in
configuration files; **[EXC] observed by reading instructions, usable only through the
exception**; **[EXC-P]** the same, but read wholly or partly with the decoder that its
authors call partial, without checked operands. [INF] inferred, by them or by me, as
said. [UNK] not known. A symbol or a dependency does not prove a call.

## 1. Summary

1. **The delivery is good as a guide and incomplete as evidence.** It separates what
   it observed from what it inferred and declares its limits. But the evidence files
   that it cites are not in it, everything is static reading, and nobody has repeated
   a sample. Recommended result: *partial* (section 2).
2. **It covers files, console and part of the shutdown.** It answers fully or in
   large part 8 of the 15 questions, 3 in small part and 4 hardly at all: loader,
   first shell, failure of a server, and exceptions with Ctrl+C. **Almost all of
   that rests on the exception**: interfaces alone help with 5 questions, in part.
3. **The largest contradiction is the shutdown.** IBM describes an ordered one,
   directed by a thread of the OS/2 Server. The mapping did not find it: it found a
   flush of the file systems, and a restart only if one is asked for.
4. **PPC does not support the idea that threads are the first answer to our slow
   disk** (T1). Each disk request there is also synchronous; what frees the others
   is the cache and the group of threads, and both rest on the IBM microkernel.
5. **Five provisional or observed rules of our console differ from PPC** (section 6).
   They need a look before more programs depend on them.

## 2. Acceptance

### Of the delivery

| Criterion of the plan | State | Detail |
| --- | --- | --- |
| Section in the MCP | **Not met** | It arrived as a repository. `os2-library` has no such source (generation `ac92b637…`, 27 December), so the five points of the section were not tested |
| Exact version of OS/2 PPC, origin of the copy | **Not located** | Only the version of the microkernel image (IBM Microkernel 1.0) |
| Name, version, size, SHA-256 of each binary | **Partial** | Complete hashes for 12 binaries of the microkernel area, in the dictionary. Those of the file server, `DOSCALLS`, `OS2SRV`, `OS2CHAR` and `EWS` are not in a table; the inventory that has them is a database that was not delivered |
| Index from statement to evidence | **Partial** | 249 findings: 229 with a reference and 20 without one, almost all of them open questions; 220 with limitations. 193 cite a folder `evidence/` that is not in the delivery; 28 cite only their own reports |
| Scope declared | **Met** | By document, with what was not studied |
| Functional descriptions only | **Partial** | No binaries and no decompiled listings. There are internal names, addresses, offsets and a few loose instructions; the only block of code that I found is quoted from the IBM manual (F7f §4.2) |

### Of the statements

| Criterion | State | Detail |
| --- | --- | --- |
| Location | Mostly met | Binary, and address or symbol, in the reports |
| Method | Met | Static reading with Ghidra 12.1.2, without its decompiler for the parts studied, and symbols, imports and strings. **Nothing was executed** |
| Observed or inferred | Met | Marked line by line: 179 observations, 18 inferences, 12 hypotheses, 33 questions, 5 contradictions, 2 references |
| Confidence | Partial | Some reports give it. The scale is not ours, and one reading is often «high»; with our rule it is «medium» |
| Reproduction | Not verified | It needs the binaries and the evidence |
| Corrections visible | Met | Replaced findings name their successor |

**Reasons to return a batch.** None applies to the whole. Internal names come from
symbols, and the authors say when a name is theirs.

**Recommended:** accept as a provisional guide the areas of File Services, device
input and output, volumes, console, KBD, VIO and EWS. Keep as «to be repeated» what
depends on the partial decoder, which is most of the shutdown. The standard input
and output report (F8g) is still waiting for review in its own project. Nothing was
delivered to accept in the rest.

### What rests on the exception

| Material | Method that it declares | Questions |
| --- | --- | --- |
| F1 to F5, F8a; findings H0001, H0002, H0005, H0114 to H0125 (15) | **Interfaces and configuration.** No exception needed | Q5, Q8, Q9, Q11 and Q15, in part |
| F6b (H0008 to H0011, H0013, H0014) | Exception | Q11 |
| F7a to F7e (H0015 to H0058) | Exception | Q1, Q2, Q3, Q10, Q11 |
| F7f (H0059 to H0073) | Exception | Q2, Q8 |
| F7g, F7h (H0074 to H0101) | Exception, in part with the partial decoder | Q15, start |
| F7i (H0102 to H0113) | Exception, in large part with the partial decoder; also a search of text strings | Q6 |
| F8b to F8g (H0126 to H0249) | Exception | Q7, Q9, Q10, Q11; section 6 |
| `DICCIONARIO.md` | Mixed in each entry | Only its hashes and the version of the microkernel are used |

In numbers: 229 of the 249 findings rest on the exception and 15 do not. Of the other
5, 4 are about tools and 1 is a question already closed. On decompiled code, the
delivery agrees with what the promoter said: it declares that it was not used, and one
early attempt gave no result (F6a).

### What is missing, for whoever made the mapping

1. The version of OS/2 PPC and the origin of the copy.
2. The table of binaries with size and complete SHA-256.
3. The evidence, or a way for them to show it. It holds raw output, so it should not
   come to this repository nor to the MCP.
4. To repeat ten statements. I drew them at random (Python `random`, seed 20261227)
   from the 54 observations in force between H0028 and H0113: **H0033, H0037, H0052,
   H0056, H0062, H0081, H0098, H0105, H0106, H0107**. H0106 depends entirely on the
   partial decoder, H0081 does not come from the usual tool, and H0037, H0052 cite only
   a report.

**A limit of my contrast.** The plan asks to write the documentation first. For Q1 to
Q9 that was done in the survey, before the delivery. PFS chapter 6, used in Q3, Q5
and Q7, was read after the mapping.

## 3. Answers to the questions

Result, by the words of the plan: *agrees*, *more detail*, *contradiction*, *only
documentation*, *only mapping*.

### Priority 1

**Q1. Threads and locks of File Services.** *More detail.*

- [DOC] Several threads serve the server (FL p. 43). The PFS locks the file in a
  read or write, checks or extends its size, and copies (PFS p. 2-38).
- [EXC] One group of threads serves file requests, page requests, the clock and the
  answers of the disk. It starts with three, creates another when none is free, and
  no maximum was seen. One more thread writes the modified data every 15 s (F7c §1;
  findings H0028, H0053).
- [EXC] The lock of a file is taken by the PFS, not by the LFS: several readers or
  one writer, during the whole operation, copy included. FAT has one lock for each
  volume to assign clusters. HPFS takes a global lock while it obtains the lock of a
  file, so a busy file can delay the others (F7c §1 and §3; H0030, H0044).
- [EXC] The file position and the append have no lock (H0032).
- [UNK] What happens if the client ends during a request. There is no complete graph
  of locks.

**Q2. The path of a read.** *More detail.*

- [DOC] The pager does the I/O to the drivers and shields the PFS from the device. A
  PFS may do its own I/O in special cases (FL pp. 42-43; PFS p. 3-3).
- [EXC] `DosRead` is one request without data. The server receives, with it, a right
  to the memory of the client, and the microkernel copies once between the cache and
  the client (F7d §3 and §4; H0033, H0045).
- [EXC] If the page is absent, the pager asks the PFS where it is on the disk and
  calls the driver, **and waits for the answer**. The buffer belongs to File
  Services; the driver only pins it. Meanwhile, other threads serve other files
  (F7f §8 and §10; H0061, H0064).
- [EXC] FAT and HPFS do read some structures without the pager (F7f §13). It agrees
  with the option that IBM describes.
- [UNK] Programmed I/O or DMA in a real machine; the read-ahead policy.

**Q3. The cache and its writing.** *More detail, and one contradiction at shutdown.*

- [DOC] A cache shared by the system (FL p. 42). The microkernel chooses the pages to
  remove, and the PFS can write or synchronize them at any time (PFS pp. 3-2, 3-3).
- [EXC] A normal write ends in memory. The data goes to the disk by the 15 s thread,
  by an explicit order, by page replacement, or when the file node is reused. HPFS
  also writes on close; FAT writes at once on media that are not fixed (F7e §9;
  F7f §13.1; H0053).
- [EXC] On a fixed FAT disk, the explicit order for one file does not write the
  allocation table. [INF, theirs] For up to one period, the directory can point to
  clusters whose table entry is not yet on the disk.
- [EXC] No order to empty the cache of the disk itself was found (H0071).
- [UNK] Who tells a program that a late write failed (H0054).

**Q4. Loading a module.** *Only documentation.*

- [DOC] One loader, in the OS/2 Server (FL pp. 65-66). Pages are brought by the pager
  of their context (FL pp. 60, 62).
- [UNK] Units, waits and concurrency. It is the most useful gap to close for T1 and
  T3. The mapping did not determine whether the loader uses mapped files (F7
  architecture §8).

**Q5. The first shell and its end.** *Only documentation, and only the start.*

- [DOC] The OS/2 services start the Workplace Shell (PFS p. 6-7; design of 1994).
  This corrects the «No» of the plan, for the first half.
- [CFG] `CONFIG.SYS` names the desktop program in `PROTSHELL`, and another in `RUN`
  (F8a §3). It agrees with the document.
- [UNK] What happens when it ends.

**Q6. Order of the shutdown.** *Contradiction*: see section 4.

**Q7. Failure of a system server.** *Only documentation, which changes with time.*

- [DOC] 1994: the initialization routine must be told when a service is not working,
  to try to restart it (PFS p. 6-6). 1995: release 1.0 has no provision to restart;
  the architecture allows it (FL p. 72).
- [IFC] Close to the subject: `EWS` does not import the notice of the death of a port,
  so it was not seen to detect the death of its clients (H0151).
- [EXC] No request to the console, `EWS` or File Services was seen with a time
  limit in the paths of session switch and shutdown (F8c; F7i §11).
- [UNK] The death of File Services or of the OS/2 Server.

### Priority 2

**Q8. Drivers.** *Agrees, more detail.*

- [DOC] Drivers can be user tasks; in the first release several run inside the kernel,
  for performance, and the model would be replaced (FL pp. 31-32).
- [IFC] The disk driver has a module with the format mark of a kernel extension
  (F4 classification; H0001).
- [EXC] The disk driver of the configured start has two parts: a user task that
  registers it and asks for the hardware, and an extension inside the kernel that
  serves the I/O. A version in user space exists and is not loaded (F7f §2 and §3;
  H0059, H0070).
- [EXC] The interface is a list of extents in records of the device, with a list of
  results. Data goes by reference. The driver orders the queue by block and joins
  neighbours (H0060, H0065).

**Q9. Session, input and focus.** *Agrees, more detail.*

- [DOC] A session has an input queue and a video buffer; `EWS` sends the events to the
  current queue and notifies the owners (FL pp. 32-34).
- [IFC] `EWS` offers 43 functions through its client library (F8a §6.4). The console
  driver has an interface to grant and revoke the console, which `EWS` and others have
  too (H0117). IBM does not describe it.
- [EXC] `EWS` reads the console driver and sends each event to the session in the
  foreground at that moment. Its queue lives in memory shared by the processes of the
  session, not in `EWS`. Ten threads serve requests (F8c §3; F8d §1; H0146, H0147).
- [EXC] The change of session asks one side to leave and the other to enter, and
  waits for both without a time limit seen. The ownership of the physical console is
  another mechanism, in the driver: the focus and the console are not the same thing
  (F8b; F8c §4).
- [EXC] Of the five types of input message in FL p. 35, only two are reached from the
  path of the driver: keyboard and pointer (F8c §2.2).

**Q10. Protection between clients.** *Only mapping, in part.*

- [EXC] The client gives the server a right to its own memory in each request. The
  server receives the identity that the kernel adds and does not use it in reads and
  writes (F7d §3). Mounting and shutdown check a privilege, if there is a token
  (F7g §9; F7i §7).
- [EXC] The blocks of the text sessions have no owner: any process with access to the
  memory reads and writes them (F8d §3.4).
- [UNK] What stops a client from using a handle of another. A port right would be the
  means, by the design of the microkernel; it was not studied as a question.

**Q11. Local calls and server calls.** *Agrees, more detail.*

- [DOC] One handle table for each process, on the client side; file and device use
  only the client side, pipes use both (FL pp. 57-58). File calls go straight to File
  Services (FL p. 63).
- [IFC] `DOSCALLS` depends on the client library of File Services (F4 File Services).
  One DLL, `OS2CHAR`, publishes VIO, KBD and MOU (H0116).
- [EXC] The OS/2 Server creates the table in the memory of the process, copying that
  of the parent; `DOSCALLS` manages it without any server (F8g §2). Files go to File
  Services, pipes to a pipe server, and the console **to a library in the same
  process**, which has VIO and KBD (F8g §1). Drive letters and current directory are
  data of the personality (H0080, H0081).
- [UNK] Memory, processes, threads, semaphores and queues.

**Q12. Pages of a module; unloading a DLL.** *Only documentation* (FL pp. 60, 62, 66).
The pager of files was studied, but not its use by the loader.

### Priority 3

**Q13. Exceptions and Ctrl+C in a wait.** *Only documentation*, for exceptions (FL pp.
64-65). Signals are the next phase of the mapping, not started (F8g §10).

**Q14. Inside the OS/2 Server.** *Only documentation* for the list of components and
threads (FL pp. 53-65). The mapping looked only at drive letters, handle inheritance
and the restart call.

**Q15. Different from what IBM published.** Section 4, and what follows, all with the
mapping as the only source of the second part, and all through the exception:

| Published | Found |
| --- | --- |
| File Services loads each PFS as the volumes need it (PFS p. 6-5) | The three PFS are linked inside; another server recognizes the format (H0076) |
| One port for each memory object (PFS p. 3-3 speaks of its port) | A port shared by objects, plus an identifier (H0056) |
| The volume manager watches the devices (FL p. 47) | A fixed list of names; the watching was not found (H0084, a question) |
| Operations between LFS and PFS | The same 32 for files, in the same order: here the document describes the product well (F7a contrast) |

## 4. Contradictions

None is resolved here. Both sides stay, with their evidence.

**Inside the IBM documentation** (no binary needed)

| # | One side | The other |
| --- | --- | --- |
| C1 | `DosShutdown` «simply flushes the file system cache», and does other requested actions (FL p. 70) | It asks File Services to flush **and to disable writes**, while it still serves page faults (FL p. 71) |
| C2 | The initialization routine must be told of services that do not work, to try to restart them (PFS p. 6-6, 1994) | Release 1.0 has no provision to restart a service; the architecture allows it (FL p. 72, 1995) |
| C3 | The initialization routine of the OS/2 services starts File Services and receives the ports of the tasks, which are used in the shutdown (PFS pp. 6-5, 6-6, 1994) | The bootstrap task starts File Services (FL p. 69), and the servers to notify are found by an attribute in the name space (FL p. 70, 1995) |

**Between the documentation and the mapping.** The version of the copy is not stated, so
it is [UNK] whether both sides describe the same one.

| # | Documentation | Mapping | Basis | Comment |
| --- | --- | --- | --- | --- |
| C4 | The bootstrap task creates the OS/2 Server (FL p. 69) | The comments of `BOOT.CFG` present it as a default option of the program that prepares the paging space (F8a §3) | [CFG] | [INF] The second starts it for the first |
| C5 | System services are neutral (FL p. 31) | The program of `EWS` imports from `DOSCALLS` and from PM (H0115) | [IFC] | Neutral by design, with OS/2 dependencies in this release |
| C6 | The sharing of the console is described through `EWS` (FL p. 32) | A lower interface grants and revokes the console (H0117); the driver keeps one owner (F8b) | [IFC], [EXC] | Two mechanisms, not one |
| C7 | File Services loads each PFS when a volume needs it (PFS p. 6-5, 1994) | The symbols of the three are inside its program; they are linked and registered in a fixed table (H0076) | [IFC], [EXC] | FL p. 44 says only that the PFS attaches as part of the task, compatible with both |
| C8 | A thread of the OS/2 Server directs the shutdown, with messages to each registered server, in an order given by an attribute (FL pp. 69-70) | The attributes do not appear in the 2148 files searched; no coordinator and no ordered end were identified. The sequence is led by the desktop, in the client (F7i §9; H0108) | [EXC-P] | [INF] The document may describe the design, and the copy a simpler result. The authors say «not determined»: they do not see indirect calls and did not study the session shutdown (H0113) |
| C9 | `DosShutdown` disables writes (FL p. 71) | It asks only for a flush; volumes stay mounted and accept writes (F7i §5 and §8) | [EXC-P] | The mapping agrees with FL p. 70. See C1 |
| C10 | The volume manager watches the device tree (FL p. 47) | Not found (H0084) | [EXC] | A negative result, not a proof |

Two effects for us. C8 weakens PPC as a model of an ordered shutdown: the **design** is
documented, but we have no evidence that it was built. And no decision of ours is
contradicted by C1 to C10: os2sel4 has no shutdown, and it links its PFS statically too.

## 5. Table of comparison

The columns «today», «documentation» and «decision» come from the plan. In the
mapping column, every statement about behaviour rests on the exception; what comes only
from interfaces or configuration carries its mark.

| Component | os2sel4 today | PPC, documentation | PPC, mapping | Conflict | Decision in force | Proposal |
| --- | --- | --- | --- | --- | --- | --- |
| File system | `files`: one thread, LFS and three PFS, no cache | One task, several threads; LFS, PFS and pager with a cache (FL pp. 40-43) | Same division. Threads on demand; lock for each file, in the PFS; the cache is the pages of the kernel; late writes, every 15 s. FAT looks for a free cluster from a hint, and does not walk the table on a write (F7c, F7e; contrast with os2sel4 §4) | Threads, cache, late writes, search in the FAT | D-201, D-283, D-323, D-324 | |
| Disk driver | Inside `files`, polling | Behind the pager; user space, some in the kernel (FL pp. 31, 42) | In the kernel ([IFC] by its format mark), by interrupts, with an ordered queue; one synchronous call for each request of the pager (F7f) | Place, polling, queue | D-320, D-331 | |
| Loader | In `os2`, whole module, 440 bytes for each read | In the OS/2 Server (FL pp. 65-66); pages by pagers (p. 62) | Not studied | Preloading | D-19, D-201, D-343 | |
| Personality server | `os2`: one thread, deferred replies | One task, several threads (FL pp. 53-54) | Not studied as a whole | Threads | D-201 | |
| Processes | `proc` neutral; tree in `os2` | Process table in the OS/2 Server (FL p. 59) | Not studied | Neutral `proc` is ours | D-112, D-197 | |
| Handles | Table in `objects`; cache in the monitor | Table in the client (FL pp. 57-58) | In the process; created by the OS/2 Server, managed by `DOSCALLS` (F8g §2) | Place of the table, already reviewed in D-287. Inheritance of 0-2: section 6 | D-122 to D-124, D-287, D-294 | |
| Pipes | Neutral server `pipes`, deferred replies | Neutral Pipe Server (FL pp. 48, 63) | A synchronous request that stays pending in the thread; the server was not studied (H0239) | None known | D-285 | |
| Console and sessions | One session; line editing and drivers inside `console` | `EWS` with sessions, owners and queues; drivers apart (FL pp. 32-35) | [IFC] Separate modules. Three parts: driver, `EWS`, and a library **in each process** that has VIO, KBD, the line editing and the logical screen, shared by the session (F8b to F8g) | Sessions; place of the drivers and of the line editing; rules of section 6 | D-263, D-306, D-307, D-347 | |
| Memory | `memory` neutral; no pager | Memory objects, default pager and OS/2 pager (FL pp. 60-62) | Pager of files studied, not the others. Replacement belongs to the kernel (F7e) | Pagers | D-19, D-114 | |
| Time | `time` neutral; clock page | Direct calls to the microkernel (FL p. 64) | Not studied | seL4 has no such service | D-187 to D-190 | |
| Exceptions | Monitor, and `os2` decides | In the OS/2 Server (FL pp. 64-65) | Not studied | Mechanism | D-105, D-297 | |
| Start | Root task, fixed order, static graph | Bootstrap task, `BOOT.CFG`, name server (FL pp. 67-69) | [CFG] The configuration agrees. File Services starts without volumes; the boot volume is mounted later, and then the OS/2 Server mounts the rest and gives letters (F7g §4 and §12) | Name server | D-53, D-201 | |
| Shutdown | None | Ordered, by the OS/2 Server (FL pp. 69-71) | Flush, and restart if asked; no coordinator identified; a failed flush cancels the restart (F7i, [EXC-P]) | Missing in ours; C1, C3, C8, C9 | None | |
| Failure of a server | The system stops | No restart in release 1.0 (FL p. 72); C2 | Not studied | Different answer | D-58 | |

## 6. Differences in the console, found outside the questions

They come from F8g, not yet reviewed in its project, and from F8d: **all rest on the
exception**. Our rules come from
ArcaOS, which is Intel. For the behaviour that a program sees, a difference with PPC
is not a defect of ours; it goes to the review because D-186 asks for it.

| # | os2sel4 | PPC, mapping | Our basis |
| --- | --- | --- | --- |
| 1 | After Ctrl+Z, the next read works normally | The handle stays at end of file, and each later read gives 0 bytes. It was not seen where it ends (H0233, H0246) | **Observed in ArcaOS** (D-347, 1) |
| 2 | A line of `DosRead` holds up to 437 bytes (`servers/console/console.c:113`) | Up to 255, the limit of `KbdStringIn`, through which `DosRead` passes (F8g §5) | Provisional (D-347, 2). PPC gives the relation that was missing |
| 3 | The rest of a line belongs to the session, and survives the process | It belongs to the process [INF, theirs] (F8g §5) | Provisional (D-347, 7) |
| 4 | An active line read owns the input; others wait in order | No owner and no order: two readers can share the keys of one line (F8d §5) | Provisional (D-347, 6) |
| 5 | A handle marked «no inherit» is excluded, whatever its number (`servers/objects/objects.c:315`) | 0, 1 and 2 are always inherited, even if marked (H0228) | Observed in ArcaOS for file handles (H7 R0); whether 0 to 2 were tried with the mark was not checked here |

Differences 2, 3 and 5 can be observed in ArcaOS, which would settle them better than
PPC. For 4, our rule protects more, and nothing known depends on the other one.

## 7. What it changes in the tensions

Reading for the review, not proposals. Options are those of [tensions.md](tensions.md).
All the effects rest on the exception, except the documented design in T2.

| Tension | Effect |
| --- | --- |
| T1, slow disk | **Supports B first.** PPC avoids the walk of the FAT with a hint and keeps the pages in memory: both are parts of B. It does not support F by itself: its threads serve a pager and wait for synchronous calls, and their locks gave the authors several cases without atomicity. For D and E, it offers the interface with extents and a queue in the driver |
| T2, life cycle | The documented shutdown is still a valid design, but without evidence that it worked. The risk to retain is concrete: after the flush, PPC accepts writes that may be lost. An ordered shutdown before any late write (C) stays justified |
| T3, memory | No new evidence on loading |
| T4, isolation | PPC is not a better model: the server receives a right to the whole memory of the client. Our window exposes less |
| T8, sessions | Useful: focus, ownership of the screen and session are three different things. Also a warning: a session that does not answer can stop the switch |
| T7, T9, T10 | Little: the OS/2 Server was not studied as a whole |

**Do not copy.** What rests on the IBM microkernel: memory objects, rights to the
address space of the client, groups of ports, drivers in the kernel. And the five
candidate defects that the authors record for storage (DC-01 to DC-05), plus the two
for reading the console (H0244, H0245); none is confirmed.

**Outdated in the delivery.** Its own comparison with os2sel4 used our commit
`793fa1b`, of 23 December. Use the table above.

## 8. What the promoter must answer

1. **Scope of the exception.** Does it cover only this delivery, or also the next
   batches? This document reads the first. Two of the questions of section 9 probably
   need the second.
2. **D-04.** Does the mapping have its own category, below the IBM documentation, from
   which only functional descriptions cross to this repository? I recommend it. The
   answer decides whether a spec can cite section 5.
3. **Who may read that repository?** I recommend that whoever writes specs and code of
   os2sel4 reads this document and not the repository, and that whoever uses Ghidra
   does not write them. The exception makes this more important, not less. I read it
   whole, so the same applies to me.
4. **Accept the delivery as partial,** with the four points of section 2 that are
   missing?

### Text proposed for D-162

`docs/decisiones.md` was not changed. If the promoter and the architect want to record
the exception, this is a draft. The parts in brackets are not answered yet.

> **D-162 (exception, 27 December 2026).** The analysis of the OS/2 PPC binaries is made
> in a separate project, by interfaces only: imports, exports, symbols, declared
> dependencies, format marks and configuration. It does not reach disassembly. As an
> exception, the results of its first delivery (`os2ppc-internals`, commit `9bdd78f`)
> are accepted as an architectural guide (D-186), although they were obtained by static
> reading of selected functions, without execution and without decompiled code. Only
> functional descriptions written by this project enter os2sel4: no code, instructions,
> disassembly, addresses, structure layouts or internal names. Each use says that it
> rests on the exception. For any other IBM or ArcaOS binary, D-162 does not change.
> [Category of the mapping as a source, D-04.] [Who may read that repository.]

## 9. Request for the next batch

Written so that the promoter can hand it over. As he explains it, two agents work on
the mapping: one writes the specs and returns results, and another analyses them and
answers with the next spec. The request is for whoever defines the next spec. I have
not contacted them.

**Method.** Interfaces first: imports, exports, symbols, declared dependencies, format
marks and configuration. If that is not enough, the answer is «not determined with
interfaces», and the promoter decides whether the exception is extended to it. **Every
finding says its method.** No code, instructions or addresses in the text.

1. **Delivery.** The version of OS/2 PPC and the origin of the copy; a table of the
   binaries studied, with size and SHA-256.
2. **Repetition.** The ten findings of section 2, repeated by someone who did not make
   them. This one uses the method of the exception.
3. **Loader (Q4, Q12).** Which module publishes the operations to load, query and
   unload modules, and which ones import them? Does the loader depend on the client
   library of File Services? Does it use mapped files or requests of read?
4. **First shell (Q5).** Which program does each configuration file name as the first
   one, and what governs its restart, if there is anything?
5. **Shutdown of sessions (Q6).** It is the gap that limits C8. Which modules publish
   and import it, and who receives it?
6. **Exceptions and signals (Q13).** Which modules publish and import their operations?
   What happens to a wait in a server when a signal arrives? The second part probably
   needs more than interfaces.
7. **OS/2 Server (Q14, Q7).** Which modules depend on it, which services does it import,
   and does it or File Services import a notice of the death of a client?
8. **End of file of the console.** Where does the mark left by Ctrl+Z end (H0246)? It
   probably needs more than interfaces.

Questions 3 to 7 follow the default order of the plan. The programs of the next stage,
not chosen yet, may change it.
