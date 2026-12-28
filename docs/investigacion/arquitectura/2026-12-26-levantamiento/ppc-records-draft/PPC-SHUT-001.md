# PPC-SHUT-001: end of the system

**State:** approved by the promoter on 28 December 2026, with the data marked «Missing»
still pending. The approval does not change
the class: the `RE-P` statements are not validated, and do not support a design argument. **Question:** Q6 of the plan.

**Weak record.** The main statements are `RE-P`. It can support a question, but not
a design argument, until the limitations of the method are resolved.

## Statements

1. `RE-P` The shutdown from the desktop is led by the desktop and Presentation Manager,
   in the client. They notify the windows, wait for their own late writes, and call
   `DosShutdown`.
2. `RE-P` `DosShutdown` asks the file server to write what is pending. It restarts the
   machine only if that is requested. If the writing fails, the restart is cancelled. One
   of its options goes on without asking for the writing.
3. `RE-C` The request to write covers the data and the control structures of each mounted
   volume. It does not dismount the volumes, and nothing was seen that stops later writes.
   `INF` What is written after it can be lost.
4. `RE-C` No order to empty the cache of the disk itself was seen in that path.
5. `RE-C` The file server has another operation, which writes and also dismounts all the
   volumes. `RE-P` Its only callers identified are the power driver, disabled in the
   configuration of the start, and a separate utility.
6. `RE-C` **Not identified:** the documented thread that directs the shutdown, the
   attributes that order it, and an ordered end of the servers. They were searched as
   text in 2148 files, and as direct calls in the programs that have symbols.

## Origin

| | |
| --- | --- |
| Investigation | `os2ppc-internals`, commit `9bdd78f`: F7i §1 to §9 and §13; findings H0102 to H0109 and H0113 |
| Copy studied | File server program, start of its SHA-256 `b9946757bede`; `DOSCALLS`, start `598cd0dc47eb`; OS/2 Server and Presentation Manager, none. **Missing:** complete hashes, and version of OS/2 PPC |
| Method | Ghidra for the file server and the microkernel. For the rest, a decoder that its authors call partial, without checked operands |

## Limits

- Statement 6 does not say that they do not exist. Indirect calls, messages built in
  another way and modules absent from the copy are not seen.
- The shutdown of the sessions of `EWS` was not studied. It may contain part of the
  documented sequence.
- The order between threads in statement 1 is inferred by the authors.
- The evidence is static. It says what the code of the copy describes, and does not prove a
  behaviour observed in execution.
- **To validate the `RE-P` statements (1, 2 and the second part of 5):** read the same passages
  of the OS/2 system library, Presentation Manager and the utility with a complete tool, with
  checked operands. For statement 5, follow the indirect calls too, or keep «identified».

## Against the documentation

| Statement | Result | Source |
| --- | --- | --- |
| 1, 6 | **Contradicts,** or not found: a thread of the OS/2 Server directs, and sends a message to each registered server, in order | *First Look*, pp. 69-70 |
| 2 | Agrees with one page: `DosShutdown` flushes the cache and does other requested actions | *First Look*, p. 70 |
| 3 | **Contradicts** another page of the same document: the file server also disables later writes | *First Look*, p. 71 |
| 4, 5 | Not located in the pages consulted | |

## Review

| Point of the list | Result |
| --- | --- |
| 1. Nothing that must not cross | |
| 2. Not too close to the original | |
| 3. A class for each statement | |
| 4. Origin, copy and limits | Not complete: see «Copy studied» |
| 5. IBM pages read in the original | |
| 6. Static evidence not presented as execution; limitations of `RE-P` resolved | Not complete: see «Limits» |
| Reviewer and date | The promoter, 28 December 2026. He approved the record as a whole, without a result for each point |
