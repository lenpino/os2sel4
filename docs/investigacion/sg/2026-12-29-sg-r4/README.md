# Spec SG, R4: results

`DosCreateDir`, `DosDeleteDir`, the rename of a directory inside its parent, the
protection of current directories, the search bound to its directory and the growth of a
full subdirectory work in B, and the neutral operations in A and B. **Approved by the promoter on
29 December 2026**, with the corrections of section 7 and the differences of section 3. R3b
stays out, and R5 is not started.

| Test | Result |
| --- | --- |
| `test-sg.sh B` | 1864 data equal to ArcaOS; 0 without a rule, 0 rules without use |
| `test-sgn.sh A` and `B` | 151 lines, all expected; A = B; host checker, 0 findings |
| `test-h10b.sh B`, `test-h10mx.sh B` | every difference classified |
| `test-h9c.sh B`, `test-h9cn.sh A` and `B` | pass |
| `scripts/ci.sh` | `ci: OK` in one run: the five steps, with no new finding of the analysis |

The runs are of the iMac of the promoter, all of the commit `87be866`, which has the corrections
of section 7. The runs before the corrections gave the same results, and the manifest of `sg`
is byte for byte the same.

**Two failures of `ci.sh` before that run.** The first: `s4` did not link, because the test
programs of `s4`, `s10p` and `h10dc` did not have the two new operations of `os2proc`
(corrected in `5c5282c`; the three tests pass there). The second: the analysis reads every
`out/build-*`, and that machine had six images that `ci.sh` does not build (`h9cm`, `i8`, `h10am`,
`h10amd`, `h10bi`, `h10ds`), with generated headers older than R4. They were built again, with no
change of the code.

The manifest of `sg` and
its contrast are not versioned: they are in that machine, in
`out/corridas/sg/2026-12-29T124306-B/`.

| File | Lines | SHA-256 |
| --- | --- | --- |
| `manifiesto.txt` | 2179 | `042e35533e109c5b6546bb1996ac4113206d6004f9c4954f11c01c1bf1c8e3c4` |
| `contraste.txt` | 588 | `2412bfb63460422dbf22647c14f35c141339107c2af02377f9616dc37f0c0c9d` |

Data equal to ArcaOS in the groups of directories: c, 46 of 50; d, 46 of 52; e, 88 of 130; j, 63
of 65; z, 20 of 25. Two of the others in each group are the header of the processor.

**`DosOpen`, checked before the round.** The two corrections that the promoter asked for
(I-16 and D-352, 12) were in the starting code, with their tests. In the runs of this round,
`i.normal_replace_read` and `i.ro_replace_read` give 5 and the file keeps its 10 bytes, as in
ArcaOS.

## 1. What changed

- **File Services** (`idl/core/files.toml`). `make_dir`, `remove_dir` and `release` are
  new. `files.hold` takes a protected hold or a search reference, and `files.list` lists by
  the reference and not by the path. The status `NOT_EMPTY` is new.
- **Personality.** `os2proc.create_dir` and `os2proc.delete_dir`. Each current directory
  other than the root has a protected hold, and a child takes its own ones. `os2` decides
  between 16, 251 and 5; `files` only says `BUSY` (4.4).
- **Search.** `DosFindFirst` takes a search reference. A removal ends it before the
  answer, and an ended reference keeps no identity (4.5).
- **FAT16.** Make, remove and rename a directory, and grow a full one, in the order of 4.6.
- **DOSCALLS.** 270 is local and has no provisional stub, and 226 is new.
- **Capacity.** `files` has 193 holds of directories, apart from the 128 of files: 16
  processes, each with 4 current directories and 8 searches, and one more for the change of
  directory. It is the number that 4.4 left to this round.

## 2. Writes on the disk

The host tests count them, on a volume with clusters of 4 sectors and two FATs.

| Operation | Spec SG, 6 | Counted |
| --- | --- | --- |
| Make a directory | 4 + 3 | 8: one more, the end mark of the parent |
| Remove a directory of one cluster | 1 + 2 | 3 |
| Rename a directory | 1 | 1 |
| Create a file in a full directory | not given | 8: 6 to grow it, the end mark and the entry |
| Make a directory in a full one | not given | 14: 6 to grow it, and 8 |

If the end of the chain and its link are in different sectors of the FAT, the growth takes
one more write in each copy of the FAT.

## 3. Differences with ArcaOS

Every one has a rule with fixed values in `test/sg/image/diferencias.toml`. The promoter
accepted them with the round, on 29 December 2026.

**Declared in Spec SG, seen now for directories:**

| Case | ArcaOS | os2sel4 | Where |
| --- | --- | --- | --- |
| Move of a directory to another one (`e.dir_other_parent`) | 0 | 1, and nothing changes | 4.6, R3b |
| Move of a file into a full root (`z`, `move_in_rc`) | 82 | 1, and nothing changes | 4.6, R3b |
| Date of a new directory | the current one | 1 January 1980 | 4.8 |

The final list of group e (`e.all`) differs only because of the refused moves: three more
names are in the directory, and the order of the others is the same.

**Not listed by name in the spec, or inferred:**

1. **No space.** `DosCreateDir`, or a file created in a full directory, gives 112 when no
   cluster is free [INF]. *Correction of R5:* for `DosCreateDir` ArcaOS was not asked, but for a
   file it was, in H10 R1 (section 8): it gives 82. It is I-20 of `docs/incidencias.md`.
2. **Extended attributes of `DosCreateDir`.** A second parameter that is not 0 gives 87,
   provisional. It creates nothing.
3. **Name of a device** in `DosCreateDir` gives 3 [INF].
4. **Long names, volume labels and directories with extended attributes.** Rename and
   removal give 5 (4.6 and 4.7). ArcaOS was not asked.
5. **A name that ends in `.`**, as `D\.`, in `DosMove`: ArcaOS was not asked [UNK].
6. **A current directory that is not empty** gives 16 to its removal, as the spec says.
   ArcaOS was asked only for an empty one.
7. **A removal that fails in a read**, before any write, also ends the searches of that
   directory. The spec asks for it in an error «in the middle». It is conservative: a
   search stops early, and never lists another directory.
8. **A child that cannot take the hold** of an inherited directory still starts, and its
   directory is not protected. COM2 says «os2: directorio actual sin retener». No run of
   the contrast has that line.
9. **Reservations.** A new directory, or the growth of one, gives «no space» if it would take
   the clusters that a write in progress reserved (D-255, 3). ArcaOS was not asked [INF].

**Architecture.** No new difference with OS/2 PPC was found in the text of the spec and the
code. The private research was not consulted.

## 4. The rules of the contrast

The review of R3 asked for fixed values. The rules `e.dir_*` and `e.all`, which accepted any
value, are gone: those cases now agree with ArcaOS or have a rule for each datum. The
rules of `f.level2*`, `f.handle_level2` and `f.full*` fix 124, 0 bytes written and no data.

The first run (commit `98fb719`) had 37 differences without a rule: 10 dates, 7 of
`e.dir_other_parent`, 1 of `z` and 19 of `e.all`. None was a defect, and no code of the
system changed for them.

## 5. Tests

- **Host.** `test_dirs.c` is new: 16 cases, 11 070 checks with the
  corrections of section 7. Five operations fail in each
  write, lost or done, and in each read. After each failure the volume is mounted again:
  the request had its whole effect or none, only lost clusters stay, and a search never
  shows another directory. Also: the same name, the same entry and the same cluster used
  again after a removal, and old numbers of reference.
- **Native client** (`test/sgn`). 151 lines, with the cases of directories in `disk` and in
  `ram`, and a client that asks for no protection.
- **Contrast.** The groups c, d, j and z are new, and the directories of e. The images `h10b`
  and `h10mx` now make their directories with `DosCreateDir`, so their disks do not bring
  them, and their rules for it are gone.

## 6. Not verified

- The names of the errors 16, 250 and 251 were read only in the header of Open Watcom,
  which is secondary evidence. The values are observed in ArcaOS (`docs/fuentes.md`).
- `scripts/ci.sh --run` was not run for the round. It is of R5.
- The cases marked above as not asked to ArcaOS.

## 7. Corrections after the independent review

The review of 29 December 2026 recommends approving R4 with corrections. They are in commits
of their own.

| Point | Result |
| --- | --- |
| 2.1. `make_dir` could write in the chain of another file | Corrected: I-18 of `docs/incidencias.md` |
| 2.2. A new directory could take the space reserved for a write | Corrected, by the recommendation of the review; accepted by the promoter with the round |
| 2.3. What a failure leaves | The text below |

**2.1.** The cause that the review gives is right, and it was reproduced on the host. The case
that `test_dirs.c` did not have is now `last_entry_of_a_cluster`. The other operations of
`fat16.c` were read, and none has the same pattern.

**2.2.** `crear` and `make_dir` of the PFS get one more argument: the bytes that must stay free.
The LFS gives the reservations of D-255, and the size of the file that it makes. D-255 does not
change, and no other part of File Services does. It is one commit, which can be reverted
alone. Without it, a directory made between two parts of a `DosWrite` left that write partial.

**2.3. The limit of «only lost clusters».** The rule of 4.6 holds: no entry reaches a free
cluster. But a failure between the two copies of the FAT leaves them different.

- **While clusters are freed** (a removal or a truncation): a cluster is free in FAT1 and not in
  FAT2, and `files` refuses to take it (D-334, 13). After a new mount, making a directory or
  writing a new file gives `CORRUPT` when it is the turn of that cluster, until an external tool
  repairs the disk. A file whose own chain is equal in both copies can still be deleted.
- **While clusters are taken** (a new directory, or one that grows): FAT1 has the
  cluster in use, so it is not taken again, and the next requests work. The cluster is lost, or
  belongs to the directory.

It is the limit that D-334 accepts, older than R4. The program of the review shows both cases.
With the corrections, that program finds no violation in 24 000 random requests with failures.
