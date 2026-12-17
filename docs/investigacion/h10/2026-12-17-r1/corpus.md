# H10 R1: corpus queries (guide E7)

- Date: 17 December 2026. Index `sha256:68d49150…` (MCP `os2-library` 1.5.0).
  The E7 plan (`context_e7 plan --task-id h10-r1 --task-type
  runtime_behavior --mcp`) was not degraded: recipes
  `compare-runtime-behavior` and `verify-api-contract`.
- Method: each passage was located with `os2_search` of the MCP. Its full
  text was read in the local index `~/os2corpus/index/corpus.sqlite`, read
  only, as in the row of `DosQueryMem` of `docs/fuentes.md`: the MCP returns
  about 600 characters per call. The locators are the ones of the MCP.
- Every passage is in the corpus as **unverified** text (the INF files are
  «unreviewed»; `bsedos.h` is «IBM official, inferred»). Nodes marked
  *suspect* carry an uninterpreted byte 0x1D. Nothing below is verified
  semantics: what the probes of R1 observe decides.
- Tags: **[DOC]** documentation, **[OBS]** an existing observation of the
  project, **[UNK]** not settled. A negative means «not located with the
  queries listed», nothing more.

## 1. Current drive and directory, and their inheritance (U5; D-339)

- [DOC] `DosSetCurrentDir` (`cp1.inf` `toc:1550`): the directory does not
  change if any member of the path does not exist; it changes **only for the
  requesting process**; the case of the current directory «is set by
  `pszDir`, not by the case of the directories on the disk» (the example of
  the node is garbled).
- [DOC] `DosQueryCurrentDir` (`cp1.inf` `toc:1112`): the returned string has
  no drive letter and no leading backslash and ends with 0x00; `pcbBuf` gets
  the length without the null; with a short buffer the system returns the
  required length in `pcbBuf`. It also says the case «is set at the time of
  creation».
- [UNK] The two nodes contradict each other on the case. Probe `H10DIR`
  observes it.
- [DOC] PPC: `DosQueryCurrentDirUni` (`os2powerpc/APIREF.INF` `toc:1396`,
  `toc:1400`): per drive; returns 0, 15, 26, 108 and 111
  (`ERROR_BUFFER_OVERFLOW`), so a short buffer is 111 there.
- [DOC] `DosSetDefaultDisk` (`cp1.inf` `toc:1563`, `toc:1567` *suspect*):
  `disknum` 1 = A … 26 = Z; outside → error; returns 0 or 15.
- [DOC] `DosExecPgm` (`cp1.inf` `toc:456`): the child inherits the handles
  (except no-inherit) and the pipes. **Nothing about the current drive or
  directories** (also not in `toc:1550`, nor in the PPC `toc:1132`).
- [UNK] Inheritance by a synchronous and an asynchronous child, per drive,
  and the effect on the parent: observed by `H10DIR` (D-339, 3).

## 2. Enumeration (`DosFindFirst`, `DosFindNext`, `DosFindClose`)

- [DOC] Syntax `DosFindFirst(pszFileSpec, phdir, flAttribute, pfindbuf,
  cbBuf, pcFileNames, ulInfoLevel)` (`cp1.inf` `toc:507`); name with
  wildcards (`toc:508`); `HDIR_CREATE` 0xFFFFFFFF and `HDIR_SYSTEM` 1
  (`toc:509`); attribute bits: may-have 0x01 read-only, 0x02 hidden, 0x04
  system, 0x10 directory, 0x20 archived, must-have 0x100 to 0x2000,
  `FILE_NORMAL` 0 (`toc:510`); level 1 `FIL_STANDARD` gives `FILEFINDBUF3`,
  chained by `oNextEntryOffset`, 0 on the last (`toc:511`, `toc:514`);
  `pcFileNames` in: entries requested, out: entries returned (`toc:513`).
- [DOC] Returns of `DosFindFirst` (`toc:515`): 0, 2, 3, 6, 18
  (`ERROR_NO_MORE_FILES`), 26, 87, 108, 111 (`ERROR_BUFFER_OVERFLOW`), 113,
  206, 208, 254, 255, 275. Any nonzero return except 275 allocates no handle,
  18 included (`toc:517`).
- [DOC] `DosFindNext(hDir, pfindbuf, cbfindbuf, pcFilenames)` returns 0, 6,
  18, 26, 87, 111, 275 (`toc:527`); after 111 the next call starts from the
  same entry (`toc:529`). `DosFindClose(hDir)` returns 0 or 6; after it,
  `DosFindNext` on that handle fails (`toc:500`, `toc:502`).
- [UNK] Whether `.` and `..` are returned in a subdirectory and not in the
  root, the order, several entries per call, the short buffer: `H10FIND`.

## 3. `DosRead` on the console (U2; D-341)

- [DOC] `DosRead` remarks (`cp1.inf` `toc:1421`) cover files and pipes only:
  `pcbActual` 0 means end of file; `cbRead` 0 is a null operation.
- [DOC] Ctrl+Break reaches the process «only if input were in raw mode»
  (`cp2.inf` `toc:861`).
- [UNK] Line mode of standard input from the keyboard (echo, editing keys,
  terminator, `pcbActual`, short buffer): **not located** with the queries
  `cooked`, `echo AND DosRead`, `STDIN AND DosRead`, `KbdStringIn AND
  (cooked OR "ASCII")`. `H10LEE` observes it.

## 4. Programs: `DosSearchPath` and the search of `DosExecPgm` (D-337, 3; D-340)

- [DOC] `DosSearchPath(flag, pszPathOrName, pszFilename, pBuf, cbBuf)`
  (`cp1.inf` `toc:1514`); `SEARCH_CUR_DIRECTORY` 0x1 (current directory
  first), `SEARCH_ENVIRONMENT` 0x2 (`pszPathOrName` names an environment
  variable), `SEARCH_IGNORENETERRS` 0x4 (`toc:1521` *suspect*); returns 0,
  1, 2, 87, 111, 203 (`toc:1520`); it «issues `DosFindFirst` on a series of
  names» and does not check them (`toc:1522`). Same flags in PPC
  (`os2powerpc/APIREF.INF` `toc:1534`).
- [DOC] PPC `DosExecPgmUni` (`toc:1130`): a name with `:` in second position
  or with `\` is loaded from there, with its extension; otherwise the
  current directory, then the `PATH` of the current process environment.
- [OBS] `DosExecPgm` searches with the `PATH` of the parent's environment,
  not of `pEnv` (Spec H7, «Decisiones de implementación aceptadas», 1;
  D-337, 3).
- [UNK] Relative paths and subdirectories in `DosExecPgm`; running an EXE
  that another process holds open for writing: `H10EXEC`.

## 5. DLL and `LIBPATH` (D-340)

- [DOC] `DosLoadModule` (`cp1.inf` `toc:725`): with a full path, that DLL;
  otherwise, a DLL already loaded is used; otherwise the `LIBPATH` of
  `CONFIG.SYS`, first match; the current directory is searched only if it is
  in `LIBPATH`.
- [DOC] `cp2.inf` `toc:910`: `LIBPATH` is set at startup and cannot change;
  `BeginLIBPATH`/`EndLIBPATH` are the dynamic extensions (out of H10,
  D-340, 3). `toc:787`: load-time DLLs must be along `LIBPATH`.
- [DOC] PPC: the module already loaded first, then `LIBPATH`
  (`os2powerpc/APIREF.INF` `toc:1256`, already cited by D-340).
- [UNK] The entry `.` of `LIBPATH`: `H10DLL`.

## 6. Device names (U4; D-341, 2)

- [DOC] Reserved names, with precedence over file names; `DosOpen` checks a
  device name first (`cp2.inf` `toc:939`): `CLOCK$`, `COM1`–`COM4` (with the
  driver), `CON`, `KBD$`, `LPT1`–`LPT3`, `MOUSE$`, `NUL`, `POINTER$`,
  `PRN`, `SCREEN$`. `NUL`: writes are discarded, a read gives end of file
  (`cp2.inf` `toc:773`).
- [UNK] Which ones the interpreter imports or opens: the inventory decides
  (D-341, 2); `H10DEV` only if it shows them.

## 7. Ctrl+C: `XCPT_SIGNAL` and the signal focus (U1; D-327)

- [DOC] `XCPT_SIGNAL` 0xC0010003; `ExceptionInfo[0]` 1 `XCPT_SIGNAL_INTR`,
  3 `XCPT_SIGNAL_KILLPROC`, 4 `XCPT_SIGNAL_BREAK`; default action: the
  process ends; sent only to thread 1; one signal of each type is held until
  `XCPT_CONTINUE_EXECUTION` or `DosAcknowledgeSignalException`, not queued
  (`cp2.inf` `toc:861`).
- [DOC] Without `DosSetSignalExceptionFocus`, Ctrl+C and Ctrl+Break are not
  passed to the handler and the process is terminated (`cp2.inf` `toc:813`).
  Ctrl+C goes to «the current keyboard focus» (`toc:861`).
- [DOC] `DosSetSignalExceptionFocus(flag, pulTimes)`: `SIG_UNSETFOCUS` 0,
  `SIG_SETFOCUS` 1; `pulTimes` = calls with 1 minus calls with 0
  (`cp1.inf` `toc:1755` to `toc:1757`); returns 0, 1, 300, 303, 650
  (`toc:1758`); the caller becomes the focus of its screen group
  (`toc:1760`).
- [UNK] `toc:861` is inconsistent (it attributes the focus to
  `DosAcknowledgeSignalException` and to `DosSetSession`). Who gets Ctrl+C
  when a child runs in the foreground, with and without handler and focus,
  in a loop, in `DosSleep` and in `DosRead`: `H10SIG`.
- [DOC] PPC: no passage on signals was located (`XCPT_SIGNAL_INTR`,
  `SetSignalExceptionFocus` in `os2powerpc/`).

## 8. Ordinals

From the IMPDEF records of `os2386.lib`
(`docs/investigacion/h6/2026-11-13/lib/os2386.impdef.tsv`, the main source
of names since H6 R1): DOSCALLS 220 `DosSetDefaultDisk`, 227 `DosScanEnv`,
228 `DosSearchPath`, 255 `DosSetCurrentDir`, 263 `DosFindClose`, 264
`DosFindFirst`, 265 `DosFindNext`, 272 `DosSetFileSize`, 278
`DosQueryFSInfo`, 322 `DosFreeModule`.
