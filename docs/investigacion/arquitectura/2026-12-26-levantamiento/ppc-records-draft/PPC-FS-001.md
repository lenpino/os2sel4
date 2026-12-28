# PPC-FS-001: locks of a file during a read or write

**State:** approved by the promoter on 28 December 2026, with the data marked «Missing»
still pending. **Question:** Q1 of the plan.

## Statements

1. `RE-C` The file server works with a group of threads. It starts small, and another
   thread is created when none is free. No maximum was seen.
2. `RE-C` Each file in use has one lock, of several readers or one writer. A writer that
   waits goes before new readers.
3. `RE-C` That lock is taken by the physical file system (FAT or HPFS), and not by the
   common layer above it. It is held while the size is checked, while the file grows and
   during the whole copy of the data. There is one exception: when FAT must write at once
   to the medium, it releases the lock before that writing.
4. `RE-C` If another program has locked a range of the file, the operation only checks it,
   and does not take a lock of the range for itself. The check comes after the file has
   grown. If it fails, the new size stays.
5. `RE-C` The position shared by those who use the same open file, and the search of the
   end of the file to append, are not protected. `INF` Two writers can use the same
   position.
6. `RE-C` HPFS takes, in addition, one lock common to all its volumes while it obtains the
   lock of a file. `INF` A busy file can delay operations on other files.
7. `RE-C` In FAT, the search for free space is protected by one lock for each volume.

## Origin

| | |
| --- | --- |
| Investigation | `os2ppc-internals`, commit `9bdd78f`: F7c §1 to §4; findings H0028 to H0030, H0032 and H0044 |
| Copy studied | File server program. SHA-256: only its start, `b9946757bede`. **Missing:** complete hash, and version of OS/2 PPC |
| Method | Static reading of selected functions with Ghidra; calls followed directly |

## Limits

- The evidence is static. It says what the code of the copy describes, and does not prove a
  behaviour observed in execution.
- Statements 5 and 6 describe a possibility, not a failure seen.
- The meaning of «append» in statement 5 is an interpretation of the authors.
- Not studied: what happens if the client ends in the middle of the operation.

## Against the documentation

| Statement | Result | Source |
| --- | --- | --- |
| 1 | Agrees, and adds the growth | *First Look*, p. 43: threads are used to serve several activities |
| 3 | Agrees: the file is locked, its size adjusted or extended, and the data copied, in that order | *PFS Programming Guide*, p. 2-38, which is an outline and not a description of a product |
| 4 | **Contradicts:** the outline locks the range before the copy and releases it after | The same page |
| 2, 5, 6, 7 | Not located in the pages consulted | |

## Review

| Point of the list | Result |
| --- | --- |
| 1. Nothing that must not cross | |
| 2. Not too close to the original | |
| 3. A class for each statement | |
| 4. Origin, copy and limits | Not complete: see «Copy studied» |
| 5. IBM pages read in the original | |
| 6. Static evidence not presented as execution | |
| Reviewer and date | The promoter, 28 December 2026. He approved the record as a whole, without a result for each point |
