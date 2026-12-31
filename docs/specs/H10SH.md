# Spec H10SH 0.2: file commands and pending defects

Version 0.2 of the interpreter adds `DEL`, `REN`, `MD` and `RD`, and corrects BUG-025, BUG-026 and the three defects of I-15. It uses only calls that os2sel4 already has. The new binary replaces 0.1, so it needs one ArcaOS session.

- **Status:** **approved** by the promoter on 30 December 2026, with I-20 (R2). R1 is approved, with
  its seven precisions and the corrections of its review (`docs/investigacion/h10sh/2026-12-30-r1/README.md`).
  R2 is approved (`docs/investigacion/h10sh/2026-12-30-r2/README.md`). The keyboard tests of Ctrl+C pass in B, and R3, with the ArcaOS session and the correction that followed, is approved
  (`docs/investigacion/h10sh/2026-12-30-r3/README.md`). R4 is in progress.
- **Base:** `main` at `d54e256`, with Spec SG closed.
- **Decisions that apply:** D-04, D-96, D-186, D-293, D-328, D-334, D-336, D-337, D-341, D-348, D-350, D-352, D-353.
- **New decision:** D-355, with the text of section 9. D-354 belongs to Spec SB.
- **Marks:** [OBS] observed, or read in the code; [DOC] documentation; [INF] inferred; [UNK] not known.

## 1. Points approved by the promoter

| Point | Approved | Main reason |
| --- | --- | --- |
| Include I-20 (error 112 instead of 82) | Yes, in its own round, R2 | The change is local to the FAT code, and the ArcaOS session of this spec can also observe the case of `MD`, which nobody has seen |
| `DEL` of every file of a directory | Ask `Y/N` first | It is the only command that can destroy much with one short line |
| ArcaOS session | One, after R1 and R2, done by the promoter | D-350 (3) leaves it to the promoter when the binary changes. Without it, 0.2 has no reference |

## 2. What exists today

### 2.1 The calls

| Command | Call | State in os2sel4 [OBS] |
| --- | --- | --- |
| `DEL` | `DosDelete` (259); `DosFindFirst`, `DosFindNext` and `DosFindClose` for patterns | Implemented |
| `REN` | `DosMove` (271) | Implemented inside one directory; between directories it gives 1 and changes nothing (R3b, deferred) |
| `MD` | `DosCreateDir` (270) | Implemented on the FAT volume; 1, provisional, on `C:` in memory |
| `RD` | `DosDeleteDir` (226) | Implemented on the FAT volume; 1, provisional, on `C:` in memory |

The interpreter has none of the four commands: today each word is searched as a program. D-336 (7) and D-337 (2) left them out of H10.

### 2.2 The defects

All of them are still in `guest/h10sh/h10sh.c`. On 30 December 2026 they were reproduced on the host, with the C code of 0.1 and substitutes of DOSCALLS. They were not reproduced in ArcaOS nor in an image. The tests are `test/review/h10sh.c` and `test/review/h10sh_i15.c`. I-15 says that its three defects were never reproduced; this is the first time.

| Defect | Result on the host [OBS] |
| --- | --- |
| BUG-025 | `>>` whose `DosSetFilePtr` fails: one open, no close |
| BUG-026 | `SET PATH=` without room gives error 8, and `PATH` disappears |
| I-15, S1 | A signal during `TYPE` does not stop it. The next `read_line` then drops everything that it read |
| I-15, S2 | `ECHO` with 0 bytes accepted by `DosWrite`: no message |
| I-15, S3 | A signal inside `DosExecPgm`: the program is not ended, and the flag stays set |

Three facts change the correction:

- **S1 loses more than one line.** With redirected input, `DosRead` brings up to 512 bytes. All the commands in them are dropped, and not only the next one.
- **S1 also happens at the prompt.** A signal just before `DosRead` starts makes the interpreter drop the line that is typed after it.
- **S2 is not only an ignored APIRET.** On a full FAT volume, ArcaOS gives APIRET 0 with 0 bytes written, and not 112 [OBS, S12 R0 and H10 R1]. To look only at the APIRET would not correct it.

### 2.3 One more risk, found while writing this spec

Version 0.1 cuts a command line at 512 bytes without a message [OBS]. With `DEL`, a cut name could be the name of another file. Section 4.6 refuses such a line.

## 3. Objective and scope

**Objective.** A person or a script manages files and directories from the console, and every failure of the interpreter is visible.

**In scope.** The four commands, the five defects, the line that is too long, and I-20.

**Out of scope.**

- `COPY`, `MOVE`, `2>&1`, batch files, `ERRORLEVEL` and compatibility with `CMD.EXE`.
- Switches of the new commands, such as `/P`, `/N` or `/S`.
- A pattern in `REN`, `MD` or `RD`, and names with spaces in the new commands.
- The move between directories (R3b), and the attributes of a new file (`ulAttribute`).
- I-19, the slow delete of a very fragmented file.
- Who restarts the interpreter after `EXIT` (D-350, 4).

**Independence.** This spec does not need Spec SB, and Spec SB does not need this one. R2 changes `lib/files`, so it changes the SHA-256 of the images. The baseline of SB must keep the commit on which it is measured.

## 4. Design

### 4.1 Common rules of the four commands

- `MKDIR`, `RMDIR`, `ERASE` and `RENAME` are other names of `MD`, `RD`, `DEL` and `REN`, as `CHDIR` is of `CD`.
- The number of words is exact: one for `DEL`, `MD` and `RD`, and two for `REN`. Any other number gives error 87, and no call is made. So `DEL A.TXT B.TXT` deletes nothing.
- An error is one line on handle 2, in the form that 0.1 has: `H10SH: DEL A.TXT: error 5`. A success writes nothing.
- The interpreter does not translate or hide an APIRET. The meaning of each one is in section 5 of Spec SG.
- In a pipe they give the explicit error of every internal command (D-337, 4).

### 4.2 DEL

**A name without `*` or `?`:** one `DosDelete`. A directory gives 5. `CMD.EXE` can empty a directory given by its name; H10SH does not.

**A pattern:**

1. The search asks for normal files only (attributes 0). Directories, hidden files and system files are not touched. Read-only files are found, and give 5.
2. The path of each file is the directory of the pattern and the name found. A path that does not fit in 260 bytes gives 206 for that file.
3. The files of one answer of the search are deleted, and then the search goes on. It does not start again.
4. After error 5, 32 or 206, the command reports the file and goes on. After any other error, it stops.
5. No file found: the error of `DosFindFirst`, which is 18.
6. The search is always closed.

**Confirmation.** If the last part of the pattern is `*` or `*.*`, the command asks first, on handle 2: `H10SH: delete all files of <pattern> (Y/N)?`

- Only an answer whose first character is `Y` or `y` deletes. Another answer, the end of the input or Ctrl+C deletes nothing.
- The answer is the next line of the input of the interpreter. In a script it is the next line of the script, and it is echoed as the commands are.
- With `<` in the same command, the question has no clear source: error 87, and nothing is deleted.

**Changes during a search.** In os2sel4 a search keeps a position in the directory, and a delete frees an entry without moving the others, so no file is skipped [INF]. ArcaOS gave the same transcript with 200 files (R3, `SH4.TXT`) [OBS].

### 4.3 REN

`REN old new`, for a file or a directory.

- `new` is a name alone. If it has `\`, `/` or `:`, the command gives 87 and makes no call.
- A `*` or `?` in either name gives 87.
- 87 also for a first name that ends in `\`, `/` or `:`, and for a name, first or new, whose last component is exactly `.` or `..`. The rule looks at the whole component: `A.`, `..A` and `A..` are ordinary names (precision of R1, approved on 30 December 2026).
- The interpreter builds the target with the directory of `old`: `REN E:\SUB\A.TXT B.TXT` calls `DosMove` with `E:\SUB\B.TXT`. Without this rule, `B.TXT` would be taken in the current directory.
- So `REN` never asks for a move between directories, and does not depend on R3b.

### 4.4 MD and RD

- `MD` makes one directory. The directories above it must exist.
- `RD` removes one empty directory, and never its content.
- On `C:` in memory both give error 1, the provisional limit of D-352 (10).

### 4.5 Signals (I-15, S1 and S3)

| Moment of Ctrl+C | Result in 0.2 |
| --- | --- |
| At the prompt | A new prompt. No line that was already read is lost |
| Just before `DosRead` starts | No line is lost. The signal can have no visible effect |
| During `TYPE`, `DIR`, `SET` or `DEL` with a pattern | The command stops before its next call and says `H10SH: interrupted`. What was deleted stays deleted |
| During one `DosDelete` | That file is finished first. File calls are not interrupted (H10d, rule 6) |
| While a program starts | The program is ended as soon as its PID is known |
| Between the two programs of a pipe | The first is ended, and the second is not started |
| While a program runs | As in 0.1 |

Three rules give these results:

1. The handler always sets the flag, and also ends the programs whose PID it knows.
2. After `DosExecPgm`, the interpreter first stores the PID and then looks at the flag. If the flag is set, it ends the program. A signal at any point is seen by one of the two, or by both; ending a program twice does no harm [INF].
3. The flag is cleared just before each `DosRead` of a command. After it, only APIRET 95, or 0 bytes with the flag set, gives a new prompt. Data that arrived are always used.

**Known limit [INF].** Between the end of `DosWaitChild` and the clearing of the PID, a signal can ask to end a program that has already ended. It has no effect unless the PID was used again at that moment.

### 4.6 Output and command line (I-15, S2)

- Every write looks at the APIRET and at the count. A part written is followed by the rest.
- APIRET 0 with 0 bytes is a failure, and the interpreter reports it as 112. That number is a choice of the interpreter, because ArcaOS gives no error there.
- After the first failure, the command writes nothing more on handle 1 and stops. It reports once on handle 2, after the redirection ends: `H10SH: write: error 112`.
- APIRET 95 stops the command as a Ctrl+C.
- A failure of the prompt, of the echo of a command or of handle 2 is ignored. There is no other place to report it.
- The file keeps what was written before the failure.
- A line of more than 512 bytes gives `H10SH: line too long`, and nothing of it runs.

### 4.7 BUG-025 and BUG-026

- **BUG-025.** If `DosSetFilePtr` fails, the function that opened the file closes it before it returns the error.
- **BUG-026.** `SET` computes the size of the final environment before it changes anything. If the new value does not fit, it gives 8, and the environment stays byte for byte as it was.

### 4.8 Version

`VER` says `H10SH 0.2 (os2sel4)`, and then the version of OS/2 as today.

## 5. I-20: 82 for a new file without space for its directory

It is a change of the FAT code and not of the interpreter. A new file needs one more cluster for its directory, and there is none:

| Case | Before R2 | Now | Evidence |
| --- | --- | --- | --- |
| New file of size 0, full subdirectory, no free cluster | 112 | 82 | ArcaOS gives 82 [OBS, H10 R1, section 8] |
| New file with a size, full subdirectory, no free cluster | 112 | 82 | ArcaOS gives 82 for 1, 2048, 2049 and 65 536 bytes [OBS, H10SH R3, section 6] |
| New file with a size; clusters are free, but not enough for both | 112 | 112 | ArcaOS gives 112 for 65 536 bytes with one usable cluster, and leaves the directory extended [OBS, H10SH R3]; os2sel4 writes nothing |
| Free clusters exist, but they are promised to other writers | 112 | 112 | Own rule of os2sel4 (D-255) |
| `DosCreateDir` in a full subdirectory without space | 112 | 82 | ArcaOS gives 82 [OBS, H10SH R3, `SH5.TXT`] |

The FAT code answers `DIRECTORY_FULL` in the three cases of 82. That status already means «a directory without a free entry for a new file», and `DosOpen` and `DosCreateDir` already give 82 for it. So no public interface, no error table and no other server changes. Nothing is written in any of the refused cases, as before.

**The size, and the two layers.** The LFS (`lib/files/files.c`) refuses a size that does not fit before it asks the PFS to create the entry, so that nothing is written. Only the PFS knows whether a directory can take one more name. So the internal interface `pfs.h` has a query, `entry_fits`, that writes nothing: when the space refuses the size of a new file, the LFS asks it, and the full directory wins. The LFS knows nothing about clusters or FAT entries, and a PFS without growing directories leaves the query empty. The free space that the LFS sees, and its reservations, are those of D-255.

**What ArcaOS showed exactly.** In `j2.crear` of H10 R1, `DosQueryFSInfo` still reported one free unit. That unit could not be used: a file of one unit was refused in the root with 112 just before, and `CHKDSK` also counted it as available. So the observation is «a volume that gives no more units», and not «a free count of 0».

**After the session of R3.** The second and the last row were provisional at 112 until ArcaOS gave 82, and the promoter approved the correction before R4 (30 December 2026; `docs/investigacion/h10sh/2026-12-30-r3/README.md`, sections 6, 8 and 10).

**Observable difference with ArcaOS, approved by the promoter (30 December 2026).** When a full subdirectory needs a cluster and there is one, but not enough for the data too, both systems refuse the file with 112. ArcaOS has already extended the directory, and leaves it so: the free space goes down by one cluster, and the next new name of size 0 in that directory fits. os2sel4 writes nothing, so the free space does not change. That new name fits too, because it takes the cluster itself. A program sees the difference only in the free space, or if something else takes the cluster in between. The rule of os2sel4 keeps the refused operation without effects.

A new file with a size in a full **root**, on a volume without space, was not observed; it stays at 112. The documentation consulted (`cp1.inf`, `cp2.inf`, `os2powerpc/APIREF.INF`, `misc/fatspec.pdf` and the approved PPC cards) does not say which code belongs to these cases (section 7 of that report).

## 6. What the new binary touches

- **Imports.** Four are added: 226, 259, 270 and 271. All have their source in `docs/fuentes.md` and are implemented. The inventory of D-328 is made again.
- **Fixed SHA-256.** `scripts/h10.py`, `scripts/h10ds.py` and `scripts/h10t.py` check the one of 0.1. All of them take the new one in the same commit.
- **Expected texts.** `VER` appears in `h10`, `h10ds` and `h10t`, and in the list of the demonstration by hand.
- **Evidence of 0.1.** Its transcripts in `docs/investigacion/h10/` do not change. They stay as the record of 0.1.

## 7. Rounds and tests

| Round | Content | Where | Stop |
| --- | --- | --- | --- |
| R1 | The interpreter: section 4, with host tests, and the images `h10t`, `h10` and `h10ds` prepared | Cloud. The runs in B need the iMac | Review by the promoter |
| R2 | I-20, with host tests | Cloud | Review, with R1 or apart |
| R3 | One ArcaOS session with the final binary | VM of the promoter | Analysis; any difference without a rule |
| R4 | The interactive tests of Ctrl+C below (`test-h10k`, and `h10` by hand), `DosOpen` with an initial size in os2sel4 (`h10t`, boot 3; asked by the promoter), Ctrl+C at the empty prompt in ArcaOS or that limit of the evidence approved, `scripts/ci.sh --run`, `test-h10ds`, `test-sg` and `test-sgn`, demonstration by hand, closing report | iMac | Closing |

**Required before H10SH closes** (promoter, 30 December 2026): Ctrl+C from the real keyboard during `TYPE` and at the question of `DEL`, in os2sel4; the contrast with ArcaOS in R3; and the whole validation of R4. The simulated tests do not replace the first ones: they must cross the keyboard driver, the console, the delivery of signals, the I/O and the interpreter. At the question of `DEL`, Ctrl+C must delete nothing and leave the interpreter ready for the next command. If R3 shows a difference in a delete during a search, the first step is to know if it belongs to the interpreter or to File Services; the interpreter does not hide it.

R1 does not use the iMac while a performance measurement runs there.

**Host tests.** They compile the real `h10sh.c` with substitutes of DOSCALLS, and enter `scripts/test-host.sh`. `test/review/h10sh.c` is their start.

- Each defect of section 2.2 has a test that fails with 0.1 and passes with 0.2.
- A signal is injected before and after every call of each command, one place at a time. After each one: no program stays alive, no line is lost, no handle stays open, and the interpreter answers the next command.
- `DosWrite` fails at each call, with an error, with 0 bytes and with a part.
- `DEL`: 0, 1, 64, 65 and 200 files; read-only and in-use files in the middle; every form of the answer; a device error.
- `REN`: the target built from each form of the first name, and every form that is refused without a call.

**Session in ArcaOS (R3).** One visit, with the same binary that os2sel4 runs, on a new copy of the H9 template:

1. `SESION.TXT` of R1 again. Except the line of `VER` and the dates, it must equal the transcript of 0.1.
2. A new script with the four commands: files, directories, patterns, 200 files in one directory, the question with `Y` and with `N`, and each error that a script can cause.
3. After `H10VOL`, which fills the volume and leaves a full subdirectory: `ECHO` and `TYPE` into a file, a new file and `MD` in that subdirectory. This shows S2 and I-20. `H10CB.EXE` (`test/h10/h10cb.c`), added at the request of the promoter, runs before and after it: `DosOpen` with an initial size in the same subdirectory, without space and with one free cluster.
4. By keyboard: Ctrl+C at the prompt, during `TYPE` of a file of 1 MB, at the question of `DEL` and on a running program.
5. `CHKDSK` without `/F` before step 3 and at the end.

**Image `h10k`** (`test/h10k/README.md`). `H10SH.EXE` with its text on COM1, the PS/2 keyboard of the VM and a disk. `scripts/test-h10k.sh B` presses Ctrl+C during `TYPE` and at the question of `DEL`, and checks COM1, COM2 and the disk. The demonstration by hand of `h10` has the same two cases, for the physical keyboard.

**Image `h10t`.** It adds the new script as one more session, and compares it with ArcaOS line by line. After it restarts, it lists the directories again, and the host checker examines the disk. The full volume is tested in os2sel4 with a disk prepared by the host.

## 8. Acceptance criteria

1. The same binary, with one SHA-256, gives the same transcripts in ArcaOS and in B, except differences recorded before the comparison.
2. The transcript of the 38 lines of `SESION.TXT` changes only in `VER` and in the rules E1 to E3 of H10e.
3. BUG-025, BUG-026 and S1 to S3 of I-15 have a test that fails with 0.1 and passes with 0.2.
4. No injected signal leaves a program alive or loses a line that was read.
5. No output is lost without a message, on a full disk or in a closed pipe.
6. A refused command makes no call that changes the disk.
7. After every test the host checker finds nothing, and `CHKDSK` reports no error on the disk of the session.
8. The inventory of D-328 has no import that is absent or provisional, and no server has a special path for the interpreter.
9. The three rows of section 5 with 82 give it on the host, and in B (`h10t`, boot 3: size 0 and `MD` through the interpreter, and the other sizes from `H10T.EXE`); the other rows stay at 112.
10. `scripts/ci.sh --run` and `test-h10ds` pass. The other images do not change in COM1, except what R2 explains.

## 9. Decision

> **H10SH 0.2** (precises D-336, 7, and D-337, 2; applies D-328, D-350 and D-352). (1) The interpreter adds the internal commands `DEL`, `REN`, `MD` and `RD`, with the other names `ERASE`, `RENAME`, `MKDIR` and `RMDIR`, over public OS/2 calls. (2) `DEL` accepts a pattern, touches only normal files, and asks before it deletes every file of a directory. (3) `REN` renames inside the directory of its first name, and never asks for a move. (4) A failed or short write is an error that the user sees. (5) Ctrl+C stops internal commands between two calls, and never drops a line that was read. (6) A line that does not fit is refused whole. (7) The binary 0.2 replaces 0.1 in every image, after one ArcaOS session with the same SHA-256. (8) With I-20: a new file of any initial size (`cbFile`), or a new directory, in a full subdirectory that cannot be extended because the volume has no free cluster, gives 82, as observed in ArcaOS (H10 R1, `j2.crear`; H10SH R3, `CB1.TXT` and `SH5.TXT`): the place of the name comes before the space of the data. All other lack of space stays at 112: in a directory with free entries; with free clusters that are not enough; and with free clusters that are promised to other writers, by a rule of os2sel4 (D-255), which does not change. A refused request writes nothing, while ArcaOS can leave the directory extended: an observable difference, approved by the promoter. The PFS answers whether the directory can take the name, and the LFS orders the two checks. Approved by the promoter after the session of R3 (30 December 2026). Compatibility with `CMD.EXE` stays out.

**Relation with OS/2 PPC (D-186).** The interpreter is a program of the project (D-328), and nothing in its design depends on PPC. No new architectural difference was found.

**Cost of extension (D-186).** Nothing is specific to x86. The commands know paths and APIRET, and not FAT, so they would work on HPFS or JFS. Names with spaces would need quotes, which 0.2 does not have. A 64-bit version would change types and not the design.

## 10. Evidence and limits

- **The iMac was not used,** because a measurement can be running there. So the corpus `os2-library` was not consulted for R1, and no E7 plan was made. It was consulted in R3 for section 5.
- The calls and their errors come from Spec SG and `docs/fuentes.md`, which already cite IBM and ArcaOS.
- The rules of the commands are a design of the project, and not a compatibility datum. The question of `DEL` follows the idea of the OS/2 command reference, consulted only through a web copy and not verified. R1 does not need it as a source.
- The reproductions of section 2.2 ran on the host with substitutes. They show the logic of the C code, and not the behaviour of the LX binary.
- A delete during a search of the same directory gives in ArcaOS the same transcript as in os2sel4 (R3, `SH4.TXT`, 200 files) [OBS].
- &#91;UNK] In ArcaOS: the count that `DosWrite` leaves with APIRET 95.
