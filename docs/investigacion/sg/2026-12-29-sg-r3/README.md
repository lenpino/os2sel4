# Spec SG, R3: results

`DosMove` inside one directory, `DosSetPathInfo` and `DosSetFileInfo` work in B, and
the neutral operations in A and B. The contrast
also found an old defect of `DosOpen` (section 2). **Approved by the promoter on 29
December 2026**, after an independent review. The corrections that followed are in
section 7. The move
between directories (R3b) stays out, and R4 is not started.

| Test | Result |
| --- | --- |
| `test-sgn.sh A` and `B` | 110 lines, all expected; A = B; host checker, 0 findings |
| `test-sg.sh B` | 1624 data equal to ArcaOS; 0 without a rule in the second run |
| `test-h10b.sh B` | every difference classified, as before R3 |
| `scripts/ci.sh` | the five steps pass in one run, with no new finding of the analysis |

The runs are of the iMac of the promoter. `manifiesto.txt` is the COM1 of the first run
of `sg`, of the commit `b337093`: 11 lines failed there. One came from the order of the rules,
three from rules that were missing, and seven are the case of section 2. The second run and
`ci.sh` are of `e820795`, with the same code of the system and the corrected rules. `contraste.txt` is the output of
`scripts/sg_contrastar.py` over that manifest with the rules of this round.

**What the 1624 equal data contain.** 196 are headers and preparation. 72 are the state
of the files whose move to another directory is refused. 13 are cases of directories,
which are of R4. The other 1343 are results of R2 and R3 and the state of the files.

## 1. What changed

- **File Services.** `files.rename`, `files.set_stat` and `io.set_stat`
  (`idl/core/`). A rename and a set are one write each, after every check. The first
  change of the data of a file sets ARCHIVE.
- **Personality.** `os2proc.move_file` and `os2proc.set_path`. `DosSetFileInfo` goes to
  the owner of the handle. DOSCALLS checks the values of the program and converts the
  dates, at the border of the ABI only.
- **`stubgen`.** A structure of the map can be an input. No pointer is checked by hand.
- **Baselines.** ARCHIVE changed no existing write: `test_fat16_same_writes` has the same
  hashes, and `h10b` the same differences.

## 2. Found in R3: `DosOpen` replaced a file with read-only access

The case `i.normal_replace_read` opens a normal file with
`OPEN_ACTION_REPLACE_IF_EXISTS` and `OPEN_ACCESS_READONLY`, with `cbFile` = 0.

- **ArcaOS** gives 5, and the file keeps its 10 bytes (`arcaos/I.TXT` of R1).
- **os2sel4** gives 0, and the file is empty.

It is a semantic difference, and it loses data. It is older than SG: `lib/files/files.c`
refuses this open only if `cbFile` is not 0, which is what IBM documents
(`cp1.inf`, `toc:759`). R2 did not run the case, and no document declares it. R3 did
not change it, because `DosOpen` is not part of the round.

The probe did not try the same open for a file that does not exist, so what ArcaOS does
there is not known.

**Corrected after this round.** The promoter chose on 29 December 2026 to correct it
before R4. The correction is I-16 of `docs/incidencias.md`, in a commit of its own. The
rules of this case left `diferencias.toml`, so `contraste.txt`, which is of the run
before the correction, still has them.

## 3. New differences with ArcaOS

Every one has a rule in `test/sg/image/diferencias.toml`. None is approved here.

**Declared in Spec SG:**

| Case | ArcaOS | os2sel4 | Where |
| --- | --- | --- | --- |
| Move to another directory, also of a file in use (32) or over an existing one (5) | 0, 32, 5 | 1, and nothing changes | 4.6 and 5 |
| 31 February in a set | kept | 3 March, or 2 March in a leap year | 4.8 |
| Date after a write | the current one, after the close | 1 January 1980 if the file grows; unchanged if not | 4.8 |
| ARCHIVE, size and date of an open file | shown after the close | shown at once | 4.8 |

**Corrected after this round: hidden and system files.** `DosOpen` replaced one of them
without the attribute in the call, and its content was lost: the probe left 2 of 10 bytes,
where ArcaOS gives 5. The promoter chose on 29 December 2026 to correct it (D-352, 12).
`objref.open` has the condition `refuse_attrs`, and `contraste.txt`, of the run before
the correction, still has the difference. Not known: what ArcaOS does with a file that has
both attributes, and which error comes first if the file is also in use.

**Not listed by name in the spec, or inferred:**

1. **Another directory is decided first.** A name that does not exist gives 1, and not 2,
   if the target is in another directory. The spec says «checks nothing else» (4.6).
   ArcaOS was not asked.
2. **Another drive.** 17 depends on the letters, before the file is looked for. In B, `C:`
   and `E:` are the same volume, and a move between them gives 17 too. The case
   `e.other_drive` agrees. A missing file with another drive was not asked [INF].
3. **Order of the checks of a set:** level, size, `flOptions`, values, and then the name or
   the handle. ArcaOS was asked for one error at a time only [INF].
4. **Dates of creation and of last access** have no effect, as in ArcaOS. A value there
   that is not valid is ignored too [INF]. The neutral operation supports the three times;
   HPFS will need a change in DOSCALLS.
5. **Extended attributes and long names.** `DosMove` gives 5 (4.6 and 4.7). ArcaOS was not
   asked.
6. **`DosSetFileInfo` of a file of `C:`** gives 1, provisional as in the spec, and a device
   gives 6. DOSCALLS tells them apart with a query.

No new architectural difference with OS/2 PPC was found in the text of the spec and the
code. The private research was not consulted.

## 4. The four corrections of the tests

1. **One process per group in `SG.EXE`.** `i.ro_write` now gives 0 in both systems, which
   confirms the inference of the review of R2 (1.2). The case `stdin` runs with the
   standard input open, and gives 6 in both: it is now evidence.
2. **`HID.TXT` and `SYS.TXT`** have their attributes: the preparation reports no failure of
   `DosSetPathInfo`. Both are deleted, as in ArcaOS.
3. **Second session.** The contrast reads `sgr2/K.TXT`. The rules of the preparation, and
   those of the lines without an oracle, have fixed values. The reasons that were wrong
   are corrected.
4. **`test_remove.c`** has the entry followed by another one, a chain that alternates
   between two sectors of the FAT, the write that is done and gives an error, and the read
   that fails. `test_change.c` does the same for a rename, a set and a write.

## 5. Tests

- **Host.** `test_change.c`: 501 checks. The refusals of a rename and of a set, and the uses
  of 4.3. A rename, a set and a write fail in each access to the disk; after each
  failure the entry is the old one or the new one, the host checker finds nothing, and
  the request can be repeated.
  `test_os2stat.c`: about one time of each day from 1980 to 2107, and every time of one day, there and back, and
  each size of buffer.
- **Native client.** 58 new lines (`test/sgn/README.md`), in `disk` and in `ram`: a file
  renamed while a client that did not ask for the protection has it open.
- **Contrast.** The groups e, g, h and the whole of i are new.

## 6. Not verified

- The groups c, d and j, and the rename of directories: R4.
- `SG.EXE` does not test a set at the end of a page. The pointer is checked by the code
  that `stubgen` generates, and the sizes by `test_os2stat.c`.
- `scripts/ci.sh --run` was not run for the round itself. It was run after the
  corrections (section 7).

## 7. Corrections after the round

The independent review found no defect that blocks R3. Four corrections followed on 29
December 2026, each in a commit of its own.

| Correction | Commit | Where |
| --- | --- | --- |
| A replacement with read-only access is refused | `941583d` (its test: `80f8e6d`) | I-16 |
| ARCHIVE after a failed change of attributes (found by the review) | `56a4a46` | replaced by the next one |
| The copy of a directory entry is read again after its write failed | `5e4182f` | I-17 |
| A replacement can refuse hidden and system files | `e7b13d8` | D-352 (12), Spec SG, 4.8 |

**Which decisions use the copy of the attributes** (question of the promoter). The check of
read-only does not: it uses what the lookup by name reads. Two do: whether ARCHIVE must
be written, and whether an identity is a directory, which no change of attributes alters.
The size and the first cluster, of the same copy, were affected (I-17).

**Results on the iMac, all of `e7b13d8`:**

| Test | Result |
| --- | --- |
| `test-sg.sh B` | 1644 data equal to ArcaOS; 0 without a rule, 0 rules without use |
| `test-sgn.sh A` and `B` | 114 lines, all expected; A = B |
| `scripts/ci.sh --run` | `ci: OK` in one run of 66 minutes: the five steps, 18 tests in A and 44 in B |

`ci.sh` gave four warnings of a late wait of the time server in B (I-8), of 0.45 to 0.5
seconds. They fail no test, and their cause was not investigated. `sg` and `sgn` are not in
the lists of `ci.sh`: they ran apart.

A refused replacement of a hidden or system file gives 5 and keeps the size, the attributes, the
date and the time, as in ArcaOS. In the host test, no byte of the disk changes.
