# H9c — Scope proposal: writing on the FAT16 volume

- Date: 13 December 2026. Author: architect (design chat).
- Status: **proposal under review**. It is not the spec and records no
  decision. Q1 to Q9 need the promoter's answer.
- Repository: `2978c3f` (H9b closed, `014adce`).

## 1. Context consulted

- **Knowledge mechanism** (T0, publication `d70ff1d`): S12, D-101, D-254,
  D-255 and D-256 answered. Package: `out/contexto-h9c-2026-12-13/`. The
  decisions of H9 (D-318 to D-332) are outside the pilot; the originals were
  read.
- **Originals:** D-255 (lack of space, contract observed in ArcaOS on FAT),
  D-318 (precision of 11 December), D-322, D-323, D-325, D-329, D-330,
  D-332; Spec H9, H9c row, acceptance criterion 5, U7 and «What the review
  of H9b R2 fixes» (point 4); `lib/files/pfs.h`; `api/doscalls.toml`
  (`DosWrite`, `DosResetBuffer`, `DosSetFilePtr`; `DosDelete` is
  provisional).
- **Corpus:** `misc/fatspec.pdf` (FAT32 File System Specification v1.03),
  `OS2DOC/filesys/FILESYS.HTM`, and the observations of H9 R1, H9a R1 and
  H9b R1.

## 2. What H9c has to deliver

Spec H9, H9c: create, write, truncate, close and `DosResetBuffer`,
synchronous; the functional criterion of D-318 with the two clients of
D-101 (precision of 11 December): an OS/2 program in B and in ArcaOS, the
native client in A and B; ArcaOS recognises the volume and `CHKDSK` reports
no errors.

## 3. Starting point

| Piece | Today | H9c needs |
| --- | --- | --- |
| `pfs.h` | `buscar`, `crear` and `leer` return `os_status`; `quitar`, `truncar` and `escribir` return nothing; `crecer` returns 0 or 1 | An error path for every operation that writes the disk (Q5) |
| `fat16.c` | Read-only | Allocation, chains, directory entries, both FAT copies |
| Durability | `escribir` of the block contract is durable (D-323, D-331) | Order of the writes of one request (Q1) |
| Lack of space | D-255 (1): `DosWrite` gives 0 with `pcbActual` 0, observed on FAT in ArcaOS | Same contract on the disk volume |
| `EA DATA. SF` and word 0x14 | Preserved, not interpreted (D-330) | Never modified; value of word 0x14 for new files (Q3) |
| Validation | Host contrast of manifests; image unchanged | Persistence across a reboot; `CHKDSK` in ArcaOS (U7, Q6) |

## 4. Model

```
 H9COS2.EXE (B; ArcaOS)        h9cn (A and B, native)
       │ DosOpen (create, replace), DosWrite, DosSetFilePtr, DosResetBuffer, DosClose
 objects.open, io.write, io.read, ...
       │
 files ─ LFS ─ pfs.h (error path for writes)
       │
 fat16.c: first-fit allocation; data → FAT1 and FAT2 → directory entry; each write durable
       │
 partition view ─ ATA backend (FLUSH CACHE when announced, D-323)

 boot 1: write the cases      boot 2: read them back      host: own consistency checker
                                                           ArcaOS: CHKDSK on a copy (U7)
```

## 5. Questions

| Id | Question | Options (recommendation first) |
| --- | --- | --- |
| Q1 | Order of the writes of one request | (a) Data clusters first, then FAT1 and FAT2, then the directory entry; every step through the durable `escribir` of the view. No tolerance to a power loss in the middle (D-323). (b) Directory entry first. |
| Q2 | Cluster allocation | (a) First fit from the start of the FAT; contiguity not required. (b) Next fit from the last allocated cluster. |
| Q3 | Fields of a new directory entry | (a) Attribute 0x20 (archive, as observed on copied files); date and time fixed by D-325; word 0x14 = 0, the value observed on files without extended attributes; name in the case that ArcaOS stores (Q4). Existing entries keep every field they do not need to change (D-330). (b) Leave word 0x14 to the R1 probe as well. |
| Q4 | Name rules on creation | (a) R1 probe in ArcaOS: case stored for a lower-case name, a name outside 8.3 (expected 206 as in H9b), the root directory full, and `cbFile` on creation (size and content of the new region). Outcomes observed, not decided in advance. (b) Take them from the corpus only. |
| Q5 | Error path of the writing operations of `pfs.h` | (a) `crear`, `quitar`, `crecer`, `truncar` and `escribir` return `os_status`; `ram` and `bootfs` keep their behaviour; lack of space stays the D-255 contract; a full root directory gets the status that matches the APIRET of the R1 probe, reusing an existing one where it fits. (b) Only `escribir` and `crecer`. |
| Q6 | How the volume is validated (U7) | (a) Two checks. On the host, in every run: a consistency checker of our own, from `fatspec.pdf` (FAT1 equals FAT2, every chain matches its file size, no lost or shared clusters, valid entries). In ArcaOS, at the closing: a copy of each image written by os2sel4 is attached, ArcaOS boots, and `CHKDSK E:` without `/F` runs before anything writes on E:; the criterion is no «Errors found». (b) Only `CHKDSK` in ArcaOS. |
| Q7 | Clients and the reboot | (a) `H9COS2.EXE` (B and ArcaOS) and `h9cn` (A and B): boot 1 creates and writes the cases, boot 2 reads them back and writes nothing; the same program runs in ArcaOS on a copy of the template as the oracle. The contrast is logical (names, sizes, content hashes, APIRETs), not byte equality of the images, because allocation may differ. (b) Byte equality with the ArcaOS image. |
| Q8 | Production at the closing of H9 | (a) Keep the disk in the test images; integrating ATA and `disk` into the production `servers.toml` is a separate step after H9 (it changes the boot of every image). (b) Integrate it at the closing of H9c. |
| Q9 | The four unconfirmed choices of H9b and I-7 | (a) The four choices of `fat16.c` (row «H9b R2: rules of lib/files/fat16.c») become cases of `H9COS2.EXE` in the R1 session; I-7 goes to a maintenance after H9 closes. (b) Leave both for later. |

## 6. Proposed rounds

| Round | Content | Stop |
| --- | --- | --- |
| R0 | This proposal | Review |
| R1 | `H9COS2.EXE` and its run in ArcaOS on copies of the template: the oracle of the write cases (Q4) and the four unconfirmed choices (Q9); the `CHKDSK` protocol rehearsed on the oracle image (Q6) | Review |
| R2 | The error path of the writing operations of `pfs.h`; writing in `fat16.c`; the host consistency checker; host tests with mutations, lack of space and device errors in every step of Q1 | Review |
| R3 | Images `h9c` (B) and `h9cn` (A and B) in two boots; the host contrast and checker; `CHKDSK` in ArcaOS on copies of the images written in A and B; `ci.sh --run` | Closing of H9c and of H9 (D-293) |

## 7. Out of scope

Subdirectories, `DosFindFirst`, `DosDelete`, `DosMove` and extended
attributes (D-318); tolerance to power loss (D-323); optimisations without
measurement (D-324); the production integration if Q8 (a); the OS/2
personality in A.

## 8. Uncertainties

| Id | Topic | Closed by |
| --- | --- | --- |
| C1 | Case stored by ArcaOS for a name created in lower case | R1 |
| C2 | APIRET of a full root directory | R1 |
| C3 | Content of the region created by `cbFile` | R1 |
| C4 | Whether `CHKDSK` without `/F` on a freshly booted ArcaOS reports a FAT volume written by another system as clean (U7) | R1 rehearsal, R3 |
