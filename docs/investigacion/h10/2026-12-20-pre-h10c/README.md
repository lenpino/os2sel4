# ArcaOS session before H10c

Summary: the session ran on 21 December 2026; all 11 outputs and the image
came back, and the image is consistent. Items 1 (except `H10SH`), 4, 5 and
6 of the list are observed; item 2 is observed except two points that need
the operator's notes; item 3 found a drift in the free count of ArcaOS, not
in its FAT. Section 10 lists the decisions that H10c, H10d and I-10 need,
with options; nothing is decided here.

- Spec H10, «ArcaOS session before H10c (consolidated list)»; R1 report,
  section 10; D-327 (2), D-334 (16), D-341, D-343 (6 and 7), D-344 (4);
  I-10.
- Prepared on 20 December 2026 (`e41198f`); session on 21 December 2026.
- Status: **second stop, analysed.** The operator's notes for sections 3.2,
  3.3 and 3.4 of `arcaos.md` are pending (section 11).
- Research only: no product code changed, and no decision is recorded.
- Labels: **[OBS]** is observed, with the path of the evidence;
  **[OBS-P]** is what the promoter reported or what the screenshot shows
  (`arcaos/registro-promotor.md`); **[INF]** is what I infer; **[UNK]** is
  what I do not know. Statements about «os2sel4 today» come from reading
  the code at `e41198f`, not from a run in B, so they are **[INF]**.

## 1. Evidence in this directory

| Path | Content |
| --- | --- |
| `arcaos.md` | The instructions of the session, with the SHA-256 of the 25 binaries |
| `arcaos/salida/` | The 11 files of `Y:\H10PC\SALIDA`, byte for byte (CR LF); their SHA-256 in `arcaos/salida-sha256.txt` |
| `arcaos/registro-promotor.md` | The terminal output on the Mac and the transcription of the one screenshot |
| `arcaos/analisis-e.txt` | `scripts/h9c_r1.py analizar` of the returned image |
| `arcaos/comprobador-e.txt` | The host consistency checker (`test/comprobador/`) on the returned image |
| `arcaos/imagen-sha256.txt` | The SHA-256 of the image before and after the session |

The probes are in `test/h10pc/`; their README describes each case. The
image stays in `out/discos-h10/prec/` and is not versioned.

## 2. The run

- **[OBS]** `SALIDA/SHA256.TXT` equals `out/h10-prec/sha256-sesion.txt`
  except for the CR LF: the 25 binaries of the session are those of
  `e41198f`.
- **[OBS]** `VER.TXT` says «The Operating System/2 Version is 4.50», and
  every probe header gives version 20.45. `LIBPATH.TXT` starts with `.;`.
- **[OBS-P]** The image was detached with `VMState="poweroff"`. Its SHA-256
  went from `003e0f25…e4b91b` (the template) to `8780c6ab…81769e`.
- **[OBS]** Every probe that ends by itself wrote its line `fin ok=1`.
  `H10LEE2` ends at `d10.ctrlc cb=128`, because Ctrl+C ended it as
  planned. In cases n1 to n3 of `H10SIG2`, the child ends without its last
  lines, also as planned.
- **[OBS]** `PIPE2.TXT` holds the lines of the probe, of the writers and of
  the readers. The correction of R1 works: the probe's own lines no longer
  go through handle 1 while it points to the pipe.
- **[OBS-P]** `H10LEE2` showed on the screen what each case waited for, d8
  included. This was the correction of R1.

## 3. The returned image

- **[OBS]** The host checker finds nothing: `hallazgos=0`, 124 files, 8
  directories, 64 103 clusters in use and 7 free
  (`arcaos/comprobador-e.txt`).
- **[OBS]** Both FATs are equal. No cluster in use is unreached, and none
  is reached twice. The free clusters are 64 105 to 64 111, the last 7 of
  the volume (`arcaos/analisis-e.txt`, and a count of the zero entries of
  FAT1).
- **[OBS]** `CHKDSK E:` without `/F` reports 8 directories, 123 user files,
  4096 bytes of extended attributes, and «1 available allocation units»
  (`CHKDSK.TXT`). It reports no lost cluster.
- **[INF]** The checker counts `EA DATA. SF` as a file, and `CHKDSK` counts
  it as extended attributes: hence 124 against 123.

## 4. Item 1: the keyboard cases of R1 (`LEE2.TXT`, `SIG2.TXT`)

### 4.1 Console reads (`H10LEE2`)

| Case | Buffer (bytes) | APIRET | Bytes returned | Wait |
| --- | --- | --- | --- | --- |
| d8 | 0 | 0 | none | 20 594 ms |
| d8b | 128 | 0 | `7A 0D 0A` | 0 ms |
| d9 | 6 | 0 | `61 62 63 64 0D 0A` | 14 471 ms |
| d9b | 128 | 0 | `7A 0D 0A` | 16 613 ms |

- **[OBS]** A read of 0 bytes waits for a whole line, returns 0 bytes, and
  leaves the line for the next read, which returns it after 0 ms. This
  confirms R1 (section 5), now with the instruction on the screen.
- **[OBS]** A line that fills the buffer exactly, CR LF included (d9),
  comes back whole. The next read waits for a new line, so nothing was
  left over. R1 could not observe this case.
- **[OBS]** d1, d3 to d7 and d10 give the same bytes as in R1.
- **[OBS]** d2 gave `61 62 78 58 0D 0A` (`abxX`), and the screen shows the
  same echo. **[INF]** The keys typed were not those of the instruction:
  the echo shows no Backspace. R1 already observed d2 as planned.
- **[OBS-P]** In d10, Ctrl+C ended `H10LEE2`, which has no handler.
  `CMD.EXE` showed «The external process was cancelled by a Ctrl+Break or
  another process.» and `^C`, as in R1.

### 4.2 The gap of R1: a child with a handler in a loop (`H10SIG2` m0 to m2)

The parent has a handler and the focus; the child is started with
`EXEC_SYNC`. Times are `QSV_MS_COUNT` values in ms, the same clock in both
processes.

| Case | Child | What the child records | End of the child | Parent records signal 1 | Parent records the return of `DosExecPgm` |
| --- | --- | --- | --- | --- | --- |
| m0 | no handler, loop | nothing in 20 000 ms | 667 757 | 667 867 | 667 929 |
| m1 | handler, loop | nothing in 20 000 ms | 719 630 | 719 685 | 719 732 |
| m1, second run | handler, loop | nothing in 20 000 ms | 784 697 | 784 775 | 784 810 |
| m2 | handler, `DosSleep` | nothing; the sleep returns 0 after 20 059 ms | 838 525 | 838 593 | 838 625 |

- **[OBS]** In every case the parent records one signal 1, 55 to 110 ms
  after the end of the child and before its own record of the return of
  `DosExecPgm`. The child records nothing.
- **[INF]** The signal was not lost. It was held while the parent waited
  inside a synchronous `DosExecPgm`, and delivered when the call returned.
  This also explains the case «loop, child with a handler» of R1, where
  `H10SIG` had no wait after the child and recorded nothing.
- **[UNK]** The files do not say when the key was pressed. The operator's
  notes should confirm that it was inside the window (section 11).

### 4.3 `H10SH` (section 3.3 of `arcaos.md`)

- **[UNK]** Ctrl+C at the prompt of `H10SH`, and `sh.leer`: the screen is
  their only record, and neither a screenshot nor a note of it arrived
  (section 11).

## 5. Item 2: what H10d needs (`SIG2.TXT`)

### 5.1 The focus counter (`auto`, f1 to f4)

- **[OBS]** `DosSetSignalExceptionFocus` keeps a counter per process. In
  `auto`, the counter goes to 1, 2, 1 and 0; an unset at 0 gives 300
  (`ERROR_ALREADY_RESET`), at the start and at the end, and flag 2 gives 1
  (`ERROR_INVALID_FUNCTION`).
- **[OBS]** With 300 or 1, ArcaOS does not write the counter: the probe's
  sentinel `0xEEEEEEEE` stays. **[INF]** os2sel4 today writes 0 in both
  cases (`lib/os2exec/proceso.c:1052`).
- **[OBS]** f1: the child sets the focus twice and unsets it once. It
  receives the signal 2211 ms after its wait starts, and the parent
  records nothing.
- **[OBS]** f2: the child sets the focus and unsets it. It records nothing
  in 20 000 ms. The parent records signal 1 at 1 194 320, 4139 ms after the
  end of the child and before the return of `DosExecPgm`.
- **[OBS]** f3: the child takes the focus and ends without releasing it.
  Then the parent, which has its own focus, receives signal 1.
- **[OBS]** f4: the same, but the parent has a handler and no focus. It
  receives signal 3 (`XCPT_SIGNAL_KILLPROC`), acknowledges it, and goes
  on to the end.
- **[INF]** The signal goes to the most recent process that set the focus,
  is alive, and still has a counter above 0. When no process has it,
  `CMD.EXE` has it and ends the tree of the program (R1, section 4). That
  is how the parent of f4 got signal 3.
- **[UNK]** Why the delay of f2 is 4139 ms, when the other cases are under
  200 ms.

### 5.2 Acknowledgement and a second signal (a1, a2)

The child's handler records the signal. In a1 only, it then calls
`DosAcknowledgeSignalException`. In both cases, when it is not nested, it
then spins for 8 s.

- **[OBS]** a1, with acknowledgement: signal 1 at 2094 ms; a second signal
  1 at depth 1, 8384 ms later, just after the first handler returned; a
  third at depth 2, 1743 ms after the second, inside the second handler.
- **[OBS]** a2, without acknowledgement: 42 signals in 354 877 ms. The six
  recorded ones are all at depth 1, 8129 to 14 348 ms apart.
- **[OBS]** The probe has a defect. The handler asked for «Ctrl+C once
  more» on every entry that was not nested, not only on the first, as its
  comment says (`test/h10pc/h10sig2.c:131`). **[INF]** The operator
  followed the instruction each time. This explains the 42 signals of a2
  and the third signal of a1.
- **[INF]** Without acknowledgement, a signal pressed during the handler
  is held until the handler returns, then delivered: no signal of a2 was
  nested. With acknowledgement, a signal can be nested (the third of a1).
- **[UNK]** Why the second signal of a1 was not nested, if it was pressed
  during the first handler. This needs the operator's note of when the key
  was pressed (section 11).
- **[OBS]** `DosAcknowledgeSignalException` of 1, 3 and 4 with no signal
  pending gives 0; of 0 and 5 it gives 209 (`ERROR_INVALID_SIGNAL_NUMBER`).
  os2sel4 already does this (D-304).

### 5.3 No handler (n1 to n3)

- **[OBS]** n1 and n2: a child with the focus and no handler, in a loop or
  in a console read, ends with `codeTerminate` 3 (`TC_KILLPROCESS`) and
  `codeResult` 0. The parent, which also has the focus, records nothing.
- **[OBS]** n3: a handler that returns `XCPT_CONTINUE_SEARCH` sees signal 1,
  and the process then ends the same way, with `codeTerminate` 3.

### 5.4 Blocked calls (b1, b2, m3)

- **[OBS]** b1: a child with the focus, blocked in `DosRead` of an empty
  pipe, gets signal 1, and the read returns 95 (`ERROR_INTERRUPT`) with 0
  bytes. The parent, which polls with `DCWW_NOWAIT`, records nothing.
- **[OBS]** b2: the parent has the focus and is blocked in `DosWaitChild`
  with `DCWW_WAIT`. It records signal 1 at 1 826 398, and the wait returns
  95 at 1 826 455, 1483 ms after it started. The child goes on, and a
  second wait returns 0 when the child ends.
- **[INF]** So a parent blocked in `DosWaitChild` is interrupted at once,
  and a parent blocked in a synchronous `DosExecPgm` is not (section 4.2).
- **[OBS]** m3: the child, with a handler and no focus, waits in `DosRead`
  of the console for 206 723 ms. Then the child records signal 3 and its
  read returns 95. The parent records signal 3, then signal 1, before the
  return of `DosExecPgm`.
- **[UNK]** What ended the wait of m3 after 206 s. The instruction was to
  press Enter after 5 s, which would have returned a line, not 95. Signal 3
  suggests that `CMD.EXE` ended the tree, after a Ctrl+Break or another
  action. This needs the operator's note (section 11).

## 6. Item 3: the free units (`LIB.TXT`, `CHKDSK.TXT`, the image)

Each step compares the free units that `DosQueryFSInfo` reports with the
free units at the start minus the units that the probe's files hold. A
unit is 2048 bytes.

| Step | What it does | Free units reported | Free units expected | Missing units |
| --- | --- | --- | --- | --- |
| v0, v1 | a directory, then a file of 10 units and 1 byte | 64 075 | 64 075 | 0 |
| v2a to v2c | three `DosOpen` with `cbFile` one unit above the free space: 112 each | 64 072 | 64 075 | 3 |
| v3 | `cbFile` equal to the free space: 112 | 64 071 | 64 075 | 4 |
| v4 | `cbFile` one unit below the free space: created | 1 | 5 | 4 |
| v6 | a file filled until a write of 1 byte returns 0 bytes | 1 | 6 | 5 |
| v8 | that file deleted | 64 070 | 64 075 | 5 |
| v9 | the same fill again | 1 | 7 | 6 |

- **[OBS]** Each `DosOpen` refused with 112 lowers the reported free space
  by one unit, and so does each fill that ends with a refused write. After
  the session, the FAT has 7 free clusters, and ArcaOS reports 1 both
  through `DosQueryFSInfo` (`LIB.TXT`, case q) and through `CHKDSK`.
- **[OBS]** The difference is not on the disk: the analysis and the checker
  find no lost cluster, and the 7 clusters are free in both FATs.
- **[OBS]** In v3, a `cbFile` equal to the reported free space is refused
  with 112. The fills stop when ArcaOS reports one free unit.
- **[OBS]** v7: with one unit reported free, `DosOpen` creates `S00.TXT`,
  and `DosWrite` of 1 byte returns 0 with 0 bytes written. The empty file
  stays on the disk (`analisis-e.txt`).
- **[INF]** ArcaOS keeps a count of free units in memory. The count drops
  by one on each refused allocation, and is not given back while the
  volume stays mounted. ArcaOS also never allocates the last unit it
  reports. This is the behaviour that R3 of H9c saw once (D-334, 16).
- **[UNK]** Whether the count comes back after a reboot, and whether
  `CHKDSK` without `/F` reads the count or the FAT.
- **[UNK]** The slack question of D-334 (16) stays open. Every fill ended
  on a full cluster, so no write grew inside the last cluster of a file on
  a full volume.

## 7. Item 4: DLL holds and the cases of D-343 (7) (`MOD.TXT`)

`open_rw`, `open_r` and `open_rdw` open the DLL file for reading and
writing, for reading only, and for reading with deny write.

- **[OBS]** While a DLL is loaded, by `DosLoadModule` or as a static import
  of a running program, opening it for writing gives 32. Opening it for
  reading, with or without deny write, works.
- **[OBS]** The write ban ends with the last reference, at once: after
  `DosFreeModule` (checked at 0 ms and after 1 s), when the program with
  the static import ends, and when a child that loaded it ends without
  freeing it. With two loads in one process, the first free keeps the ban
  and the second lifts it. While a child still uses the DLL, the ban stays
  after the parent frees it.
- **[OBS]** Two loads of the same file in one process give the same handle
  and the same data: the per-process counter of the DLL reaches 2. A child
  that loads the same file starts its own counter at 1.
- **[OBS]** Two DLLs with the same name in different directories
  (`MB1\H10MB.DLL` and `MB2\H10MB.DLL`), loaded by name from each
  directory through `.` in `LIBPATH`, are two modules with different
  handles, even in the same process. A child gets the one of its own
  current directory.
- **[OBS]** A DLL loaded by full path and then by name is the same module
  only when the search finds the same file (`c1b`, `same_as_path=1`).
  From another directory, the name loads the other file. A load by name
  followed by a load by the full path of the same file gives the same
  handle.
- **[OBS]** A DLL replaced on disk while loaded: copying over it, deleting
  it and renaming it (`DosMove`) all give 32. After the free, the copy
  works, and a new load gets the new version (`id=2`).
- **[INF]** This confirms D-343 (6) and (7): the hold of a DLL lives until
  its last reference, and the identity of a module is its file, not its
  name. Because the rename was refused, the cases «new version loaded
  while the old one is in use» were not reached. In ArcaOS they cannot
  happen through these calls.

## 8. Item 5: `pObjname` on the errors of a load (`EXE2.TXT`)

The probe fills the 127-byte buffer with `#`. «`#`» in the table means that
ArcaOS did not write the buffer.

| Case | What fails | APIRET | `pObjname` | os2sel4 today **[INF]** |
| --- | --- | --- | --- | --- |
| x1 | missing EXE, full path | 2 | the path as given | the same |
| x1b | missing EXE, relative name | 2 | `NOEXISTE.EXE`, as given | the same |
| x2 | missing directory of the EXE | 3 | the path | 2 |
| x3 | 64 bytes of letters, no `MZ` | 191 | the path | 193 |
| x4, x4b, x5 | truncated LX, `MZ` header only, empty file | 193 | the path | the same |
| x6 | missing DLL | 2 | `H10MZ`, the module | the same |
| x7 | missing import (`H10MA.99`) | 0, and the child ends with `codeTerminate` 1 and `codeResult` 14 | `#` | the same (D-203) |
| x8 | the EXE imports `H10MF`, which imports the missing `H10MZ` | 2 | `H10MZ`, the missing one | the same |
| x9, x9b | DLL open for writing by the parent | 32 | `H10MS`, the module | empty (I-10) |
| x9c | DLL open for reading by the parent | 0; the program runs | `#` | — |
| x10 | DLL of 64 bytes of letters | 191 | `H10MJ`, the module | 193 with the path |
| x11 | missing DLL, `cbObjname` 4 | 2 | `H10` and a zero | `H10M`, no zero |
| x11b | missing DLL, `cbObjname` 0 | 2 | `#` | the same |
| x11c | missing EXE, `cbObjname` 4 | 2 | `C:\` and a zero | `C:\N`, no zero |
| x12 | a directory as the EXE | 5 | the path | not known |
| x13 | `A:\H10X.EXE` | 2 | the path | — |

- **[OBS]** On these failures ArcaOS writes `RESULTCODES` anyway: `0` and
  `0xA1D0`, and `0xFFE0` and `0xFFFF` in x1b. D-203 already records this
  and does not imitate it.
- **[INF]** The column «os2sel4 today» comes from `servers/os2/os2.c`,
  lines 1672 to 2071: `poner_objeto` adds the zero only if room is left,
  and `idl/os2/os2proc.toml` says that the map copies up to `cbObjname`.
  The search of the EXE gives 2 for any EXE not found. Nothing was run in
  B.
- **[UNK]** x13 is not a device failure: it gave 2, like a missing file.
  The operator's notes should say whether a window appeared and whether
  the VM has a drive `A:` (section 11). The device failure of the list
  stays unobserved.

## 9. Item 6: a directory changed during a search (`BUS.TXT`)

Each case searches a subdirectory that holds `A1` to `A8`, one name per
call, and changes it after a given name. The volume is FAT, with 8.3
names.

| Case | Change | Names returned after the change | Fresh listing |
| --- | --- | --- | --- |
| s1 | create `Z1` after `A1` | `A2` to `A8`, then `Z1` | `Z1` at the end |
| s2 | delete `A6` after `A1` | `A2` to `A5`, `A7`, `A8` | without `A6` |
| s3 | after `A3`, delete `A1` and create `Z3` | `A4` to `A8`; no `Z3` | `Z3` in the slot of `A1` |
| s4 | rename `A7` to `Z4` after `A1` | `A2` to `A6`, `Z4`, `A8` | `Z4` in the slot of `A7` |
| s5 | create 70 files after `A1` | `A2` to `A8`, then all 70 | the same order; the directory grew to 2 clusters |
| s6 | delete `A2` just after it was returned | `A3` to `A8` | without `A2` |

- **[OBS]** Every search ends with 18 (`ERROR_NO_MORE_FILES`), and no name
  is returned twice.
- **[INF]** The search of ArcaOS on FAT is a cursor over the positions of
  the entries: it sees a change after the cursor and misses one before it.
  A new entry takes the first free slot (s3), and a rename keeps its slot
  (s4).

## 10. Decisions needed, with options

Nothing here is decided.

### 10.1 H10c (`DosRead` of the console, D-341)

No new decision is needed. The new observations fit D-341 (1), «as
observed in ArcaOS»: a read of 0 bytes waits for a line and keeps it, and
a line that fills the buffer leaves nothing behind.

### 10.2 H10d (Ctrl+C, D-327)

1. **A signal for a process blocked in a synchronous `DosExecPgm`.**
   (a) Hold the signal until the call returns, and interrupt
   `DosWaitChild` with 95 at once, as observed. (b) Interrupt both with
   95. (c) Hold the signal in both. Recommended: (a), because it is what
   ArcaOS does; (b) would end a synchronous `DosExecPgm` while its child
   still runs.
2. **Where the focus goes.** (a) To the most recent process that set the
   focus, is alive and has a counter above 0. Without one, the signal goes
   to the root of the session, which in os2sel4 is the interpreter.
   (b) Only to the process that holds the focus, with no fallback, so a
   signal with no holder is dropped. Recommended: (a), the reading of f1
   to f4 and of R1.
3. **A second signal during a handler.** (a) Without acknowledgement, hold
   it until the handler returns; with acknowledgement, deliver it nested.
   (b) Always hold it until the handler returns. Recommended: decide after
   the operator's note on a1 (section 5.2). If the second signal of a1 was
   pressed late, (a); otherwise, run a1 again with the probe fixed.
4. **The counter after an error of `DosSetSignalExceptionFocus`.** (a) Leave
   it unwritten, as ArcaOS does. (b) Keep writing 0, as os2sel4 does
   today, and record it as a difference. Recommended: (a), a small fix
   that fits in H10d or in a maintenance.

No option is needed for a process without a handler, which ends with
`codeTerminate` 3, also after `XCPT_CONTINUE_SEARCH`. None is needed for
`DosRead` of a pipe either, which returns 95.

### 10.3 I-10 (`pObjname` and the APIRET of a failed load)

1. **Error 32 on a DLL.** (a) The module name without extension, as
   observed and as for a missing DLL. (b) The full path of the DLL, as for
   the EXE. Recommended: (a), because it is observed.
2. **A file that does not start with `MZ`.** (a) 191 for a file of at
   least two bytes that does not start with `MZ`, and 193 for the rest,
   the empty file included, as observed. (b) Keep 193 and record 191 as a
   difference. Recommended: (a), with its limit stated: a bare LX file
   without an `MZ` header was not observed.
3. **A missing directory, and a directory as the EXE.** (a) 3 and 5, with
   the path, as observed. (b) Keep 2. Recommended: (a); both are small
   changes in the search of the EXE.
4. **A short `cbObjname`.** (a) Copy `cbObjname` − 1 bytes and a zero, and
   write nothing when it is 0, as observed. (b) Keep the copy without the
   zero. Recommended: (a); with (b), a program that reads the name as a
   string can read past its buffer.
5. **A device failure.** (a) Close I-10 without it, and keep APIRET 8 as
   provisional (D-343, precision of 18 December 2026). (b) Keep I-10 open
   until a session reproduces one. Recommended: (a), unless the notes of
   section 3.4 show a way to reproduce it.

### 10.4 Two other items

- **D-344 (4).** os2sel4 neither deletes nor renames files in H10, so only
  s1 and s5, creation during a search, can be contrasted in B. (a) Add
  them to the closing tests of H10. (b) Only document them. Recommended:
  (a), if the cursor of os2sel4 is a position, as the design of D-344 (4)
  suggests.
- **D-334 (16).** (a) os2sel4 keeps reporting the free clusters of its FAT,
  and records the drift of ArcaOS as a difference that it does not
  imitate. (b) Imitate the drift. Recommended: (a); the drift is not on
  the disk, and imitating it would make os2sel4 report less space than
  it has. The slack question stays open.

## 11. Notes needed from the operator

- 3.2, m0 to m2 and f2: whether Ctrl+C was pressed inside the window.
- 3.2, m3: what was done during the 206 s, and whether Enter was pressed.
- 3.2, a1: whether the second `signal received` came before or after
  `leaving the handler`. a2: how many times Ctrl+C was pressed.
- 3.2, n1 to n3: any message of `CMD.EXE`.
- 3.3, `H10SH`: what Ctrl+C at the prompt showed, whether `VER` answered,
  and what happened with `sh.leer`.
- 3.4, `H10EXE2 a`: whether a window appeared, and its text.

## 12. First stop: checks before the session

- The 172 LX binaries of `out/s0/` and `out/guest/` that existed before are
  byte-identical after the change (SHA-256 of a build of `f2f6655` against
  a build with the new probes). The new probes are only in
  `out/s0/h10pc/`. `out/s0/S12-LLENO.IMG`, a diskette image and not an LX,
  differs between two builds of the same commit and is left out of the
  comparison.
- The imports of the new binaries were checked with `out/tools/lxdump`:
  `H10XI` imports `H10MA.99`, `H10XC` imports `H10MF.1`, `H10MF` imports
  `H10MZ.1`, and `H10MOD` imports `DOSCALLS.271`.
- `scripts/ci.sh` was green on `e41198f`: host tests, builds of A and B,
  analysis and architecture.
