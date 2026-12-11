# H9b — Scope proposal: read-only FAT16 PFS

- Date: 11 December 2026. Author: architect (design chat).
- Status: **proposal under review**. It is not the spec and records no
  decision. Q1 to Q8 need the promoter's answer.
- Repository: `56aa265` (H9a closed, `4ffb4e1`).

## 1. Context consulted

- **Knowledge mechanism** (T0, publication `d70ff1d`): S12, D-101, D-140,
  D-254, D-255 and D-256 answered; D-282, D-283 and D-288 are outside the
  pilot, so the originals were read. Package: `out/contexto-h9b-2026-12-11/`.
- **Originals:** D-101, D-282, D-288, D-318, D-321, D-322, D-323, D-324,
  D-330, D-331; `docs/specs/H9.md` (H9b row, acceptance criteria 4 and 5);
  `lib/files/pfs.h`, `lib/files/files.h`, `servers/files/servidor.c`
  (`montar`), `lib/os2name/os2name.h`, `test/s12n/README.md`,
  `test/h9a/README.md`.
- **Corpus:** `OS2DOC/filesys/FILESYS.HTM` («FAT», block 41: FAT entries
  are 12-bit or 16-bit). No document in the corpus gives the rule that tells
  FAT12 from FAT16 (searches: `4085` literal, «12-bit FAT 16-bit FAT
  clusters»). The boot sector that ArcaOS writes says `FAT     ` at 0x36,
  not `FAT16` (H9 R1, `arcaos/analisis.txt`).

## 2. What H9b has to deliver

Spec H9, H9b: read-only disk PFS; mount of `/disk` and the letter `E:`
(D-322). Acceptance criterion 4: «the files of an image created by ArcaOS
are read with the OS/2 APIs and are identical byte by byte».

## 3. Starting point

| Piece | Today | H9b needs |
| --- | --- | --- |
| Block contract, partition view, ATA backend | Closed in H9a | Used as is |
| `pfs.h` | `buscar`, `tam` and `leer` cannot report an error (`leer` returns `void`) | A disk PFS can fail: an error path (Q3) |
| `files` volumes | `ram` and `bootfs` mounted in `montar()` | `disk`, mounted when the partition and the FAT16 volume are valid |
| `lib/os2name` | `C:` → `/ram/`, `D:` → `/bootfs/`, any other letter → `UNIDAD` | `E:` → `/disk/` (Q7) |
| Name rules | ram and bootfs: ASCII case-insensitive (D-282) | FAT rules from primary documentation and ArcaOS probes (D-282) |

## 4. A and B: the two clients of D-101

D-101 already requires every internal service to be tested with two
clients: the OS/2 facade and a native 64-bit client. S12 did it with `s12`
(OS/2 programs, B) and `s12n` (native processes, A and B). The OS/2
personality needs the monitor, and the monitor needs VT-x, which A does not
have (`test/h9a/README.md`).

```
                 ArcaOS (oracle)          B                         A
 OS/2 program    H9BOS2.EXE  ─────────►  H9BOS2.EXE                 —
 (same binary)      │                        │ DosOpen / DosRead
                    │                    facade (os2name, map)
 native client      —                    h9bn ───────┐   h9bn ─────┐
                                             │       │       │     │
                                         objects.open → files (LFS) → FAT16 PFS → view → ATA
 expected output: one manifest per run (name, size, hash, outcome) ── host compares
```

Proposal: one test program for OS/2, run unchanged in ArcaOS (the oracle,
on a copy of the template) and in B; one native client (`h9bn`) in A and B.
The native client uses `lib/os2name` to turn `E:\NAME` into the canonical
path, so A also exercises the letter. Every run writes the same manifest
format; the host compares B (OS/2) with ArcaOS, and the native runs of A
and B with B (OS/2) after mapping the neutral statuses to APIRET with the
same map as the facade.

## 5. D-318 and the acceptance criteria (review, no change)

- D-318 states the functional closing criterion without configurations:
  «write a file with the existing OS/2 APIs, reboot, recover its content and
  check that ArcaOS recognises and validates the volume».
- Spec H9, criterion 4 (H9b) names no configuration. Criterion 5 (H9c) says
  «in A and B» for an OS/2 program, which A cannot run.
- The difference has to be resolved by the promoter (Q2). It must not be
  changed by the spec.

## 6. Questions

| Id | Question | Options (recommendation first) |
| --- | --- | --- |
| Q1 | Validation model in A and B | (a) The two clients of D-101: the OS/2 program in B and in ArcaOS (oracle); the native client in A and B; the host contrasts the manifests. (b) OS/2 program in B only; A covered only by host tests of the PFS. |
| Q2 | Wording of the criteria | (a) Precision of D-318 and of criteria 4 and 5: «in B with an OS/2 program; in A with the native client of D-101 over the same PFS; equivalent results contrasted with the ArcaOS oracle». (b) Keep the literal wording: needs the OS/2 personality in A, outside H9. (c) Drop A from H9b and H9c. |
| Q3 | Error path of `pfs.h` | (a) `buscar` and `leer` return `os_status` (ram and bootfs always `OS_OK`); the disk PFS maps every result other than `BLQ_OK` to `OS_IO_ERROR`, keeping the block diagnostic on COM2 (closes the translation left open by D-331). (b) Keep `void` and stop `files` on a disk error. |
| Q4 | Source to tell FAT12, FAT16 and FAT32 apart (D-321 rejects FAT12 and FAT32) | (a) The promoter curates into the corpus a primary FAT specification (D-04, precision) and the rule is cited from it. (b) Observation only: accept just the class observed in H9 R1 and H9a R1 (512-byte sectors, two FATs, 16-bit entries, root directory of fixed size) and reject the rest. |
| Q5 | FAT name rules and error codes (D-282) | (a) R1 probe in ArcaOS with the same OS/2 program: case of the name, 8.3 limits, a long name, a missing file, `EA DATA. SF`, a write attempt on a read-only open; the observed APIRETs become the expected outcomes. (b) Take them from the corpus only. |
| Q6 | Read cache (D-323 allows a read-only cache; D-324 asks to measure first) | (a) No cache: every read goes to the view; measure the loop of `files` and the wait of `objects`. (b) A small FAT-sector cache from the start. |
| Q7 | Letter `E:` in images without a disk | (a) `os2name` maps `E:` to `/disk/` in every image; with no volume mounted, the result is the one ArcaOS gives for a letter without a volume (observed in the R1 probe), checked against the baselines of the existing images. (b) Map `E:` only in the H9b images. |
| Q8 | Images | (a) `h9b` (B, OS/2 program) and `h9bn` (A and B, native client), each with its own `servers.toml` with the ATA ports, as `h9a`; production `servers.toml` unchanged until H9c closes. (b) One image per configuration. |

## 7. Proposed rounds

| Round | Content | Stop |
| --- | --- | --- |
| R0 | This proposal | Review |
| R1 | Answer to Q4; the OS/2 test program and its run in ArcaOS on a copy of the template (the oracle manifest and the probes of Q5 and Q7) | Review |
| R2 | FAT16 read-only PFS in `lib/files`, the `pfs.h` error path and its propagation, host tests over the template with the mutation policy of SQ | Review |
| R3 | Mount of `/disk`, `E:` in `os2name`, images `h9b` and `h9bn`, contrast of the manifests with the oracle, D-324 measurements in A (and in B if the clock allows it), `ci.sh --run` | Closing of H9b (D-293) |

## 8. Out of scope

Writing (H9c); subdirectories, `DosFindFirst`, `DosDelete`, `DosMove`,
extended attributes (D-318); the meaning of `EA DATA. SF` (D-330);
optimisations without measurement (D-324); the OS/2 personality in A.

## 9. Uncertainties

| Id | Topic | Closed by |
| --- | --- | --- |
| B1 | The TSC inside `files` in Fusion repeats values (H9a R3): latencies of B | R3, or recorded as unknown |
| B2 | Whether ArcaOS lets a program open `EA DATA. SF` | R1 probe |
| B3 | APIRET for a letter without a volume in ArcaOS | R1 probe |
| B4 | Primary source for the FAT12/FAT16/FAT32 rule | Q4 |
