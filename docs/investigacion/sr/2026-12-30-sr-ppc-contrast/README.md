# Spec SR against OS/2 PPC and the documentation of IBM

**Nothing in the approved spec has to change.** This contrast is for the review before R2. It changes no
decision. One point is left to watch with DMA (section 3).

**How it was read.** 30 December 2026, with `os2-library`, index generation `sha256:516e86b7…`. Two kinds
of source:

- The 13 approved transfer records on OS/2 PPC. They are cited only by identifier, statement and class;
  their text is not in this repository. `RE-C` is static evidence: it does not show a behaviour seen in
  execution, and gives no compatibility value alone. Statements of class `RE-P` and `HYP` were not used.
- Two references of IBM for OS/2 PPC, whose text is not verified in the corpus: *API reference*
  (`os2powerpc/APIREF.INF`) and *Physical File System reference* (`os2powerpc/PHYFSREF.INF`).

## 1. What coincides

| Point of SR | Source |
| --- | --- |
| `objects` runs one request at a time in each process, and other processes go on (D-358, 2) | IBM: other threads of a process may wait until a `DosOpen` is complete, also with a slow device; it advises several processes to avoid it (`APIREF.INF`, node `toc:1329`) |
| `read` and `write` go to `files` and not through `objects` | The same node excludes `DosRead` and `DosWrite` from that wait |
| A completion that arrives before the wait is not lost (4.1; tested in R1) | IBM describes that race in the asynchronous input and output of a file system, and gives a lock to avoid it (`PHYFSREF.INF`, node `toc:477`) |
| Deferred answers with one use, and late answers that change nothing (D-200; 4.2) | L1-T09, statements 3 and 4, `RE-C` |
| Drain of the requests of a thread that ends (section 5) | L1-T09, statement 8, `RE-C`: the reason why a server needs it |
| A notice only says that there is something to collect (4.2) | L1-T10, statement 5, `INF`; statements 2 and 3, `RE-C` |
| Check of the size, growth and copy under one protection | IBM, outline of `vn_rdwr` (`PHYFSREF.INF`, node `toc:186`); PPC-FS-001, statement 3, and L1-T05, statement 1, `RE-C` |

## 2. What differs

| Point | Source | Kind |
| --- | --- | --- |
| One thread with suspended requests, and not a group of threads | PPC-FS-001, statement 1, `RE-C` | Architectural, approved in D-358 |
| One turn for each volume, and not a lock for each file with several readers | PPC-FS-001, statements 2, 3, 6 and 7; L1-T05, statement 1; `RE-C` | Architectural, approved (SR, 3.1). Stricter, with less parallel work |
| The turn is kept while FAT writes to the disk | L1-T05, statement 2, `RE-C` | Architectural. It keeps D-255 and D-323 |
| The shared position and the append are serial | PPC-FS-001, statement 5; L1-T06, statements 1 and 3; `RE-C` | Ours is stricter, as today. No program can depend on the collision |
| A write answers after it is on the disk, and its error reaches the caller | L1-T01, statement 1; L1-T02, statements 1, 2 and 8; `RE-C` | Of before SR (D-323). SR does not change it |

**Semantic differences:** none was found in what SR changes. What a program receives is one of the results that
it could receive before. Only the time changes.

## 3. To watch

- **A read waits for an open of the same volume.** IBM excludes `DosRead` and `DosWrite` from the wait of
  `DosOpen`, but in SR the turn of the volume covers both. It is so today, and only time shows it. It
  belongs to G2b, which stays pending with DMA (SR, 3.7).

## 4. For the spec of the disk server

These questions do not affect SR, and are noted for the first draft of that spec:

- Which layer retries after an error, how many times, and who receives the last error (L1-T02, statements
  4 to 7, `RE-C`).
- What «complete» means for the driver and what it means for the medium, with the order to empty the cache of
  the disk (L1-T01, statements 8 and 9; PPC-SHUT-001, statement 4, `RE-C`).
- The end of the system and the dismount with requests in progress (L1-T03, statements 1 to 5; PPC-SHUT-001,
  statement 3, `RE-C`). os2sel4 does neither today.
  The records disagree with IBM on one point, and that spec must not settle it by the record alone: whether the file
  server refuses the writes that arrive after the shutdown began (PPC-SHUT-001, statement 3 and its table against
  *First Look*, p. 71).
- The identity of the medium when an order is issued again (L1-T04, statements 4 to 6, `RE-C`).

## 5. Limits

**Records in two passages.** Eight of the 13 records are split in two in the index, and a search gives only one. On
30 December 2026, after a warning, the second passages of the six that this contrast uses were read: L1-T01,
L1-T02, L1-T03, L1-T04, PPC-FS-001 and PPC-SHUT-001. They hold the copy studied, limits, and the comparison of the
record with IBM. They have no other statement, and no conclusion of this contrast changes. The point on the
shutdown in section 4 comes from there. The other seven are L1-T08 and PPC-CON-001, also split and not read, and
five of one passage.

`L1-T07`, `L1-T08` (memory) and `PPC-CON-001` (console) do not apply to SR and were not read for this
contrast. The records come from one copy of the system, read without executing it. That nothing else
was found means only that it is not in the records and nodes named here.
