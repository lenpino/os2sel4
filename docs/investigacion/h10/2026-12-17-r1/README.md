# H10 R1: research round

Summary: the ArcaOS session ran on 17 December 2026 and all 18 outputs came
back. U2, U5 and U9 are closed. U1 is closed for a program started by
`CMD.EXE` and by `H10SH`. Three keyboard cases were not observed as planned,
and U6 stays partly open. The review decides what H10a to H10d take from
this report (section 9).

- Spec H10, R1; D-338. Uncertainties U1 to U9 of the spec.
- Date: 17 December 2026. Code: `07136b0` (no code changed after it).
- Status: **accepted** on 17 December 2026 (review of `e792985`), with
  option (a) of section 9; the decisions of the review are in section 10.
- Labels: **[OBS]** is observed, with the path of the evidence;
  **[OBS-P]** is what the promoter reported or what the screenshots show
  (`arcaos/registro-promotor.md`); **[DOC]** is documentation, with its
  row in `docs/fuentes.md` or in `corpus.md`; **[INF]** is what I infer;
  **[UNK]** is what I do not know.

## 1. Evidence in this directory

| Path | Content |
| --- | --- |
| `corpus.md` | Item 1: the corpus queries (guide E7), separated into documentation, observation and uncertainty |
| `inventario/` | Item 2: the inventory of D-328 for `H10SH.EXE` (`inventario.md`), the dumps of `tools/lxdump` and `wdump`, the dump of `H10RT.EXE`, the linker map and the SHA-256 |
| `arcaos.md` | Item 4: the instructions of the ArcaOS session |
| `arcaos/salida/` | The 18 files of `Y:\H10R1\SALIDA`, byte for byte (CR LF); their SHA-256 in `arcaos/salida-sha256.txt` |
| `arcaos/registro-promotor.md` | The transcription of the four screenshots and of the terminal output pasted after the session |
| `arcaos/analisis-e.txt` | `scripts/h9c_r1.py analizar` of the returned image |
| `arcaos/comprobador-e.txt` | The host consistency checker (`test/comprobador/`) on the returned image |
| `arcaos/imagen-sha256.txt` | The SHA-256 of the image before and after the session |

The probes of item 3 are in `test/h10/`, and the interpreter in
`guest/h10sh/`. The image stays in `out/discos-h10/r1/` and is not
versioned.

## 2. The run

- **[OBS]** The 13 files of `Y:\H10R1` have the SHA-256 of section 5 of
  `arcaos.md` (recomputed on the Mac after the session). `SALIDA/SHA256.TXT`
  and `SALIDA/SESION.TXT` are equal to `out/h10-r1/sha256-sesion.txt` and
  to `test/h10/SESION.TXT`, except for the CR LF.
- **[OBS-P]** `VER` says 4.50 in `CMD.EXE`, not 4OS2. `XCOPY` copied 14
  files, both `H10DA.DLL` included. No command of the automatic part showed
  a message, and no window or hard-error message appeared.
- **[OBS-P]** The image was detached with `VMState="poweroff"`. Its SHA-256
  went from `003e0f25…e4b91b` (the template) to `53210b9f…e60359`.
- **[OBS-P]** Section 3.3 is incomplete: after the Ctrl+C on
  `H10KID sig sh.bucle bucle nada`, the screen shows `exit` and nothing
  else. Steps 1 (Ctrl+C at the prompt of `H10SH`) and 2
  (`H10KID sig sh.leer leer nada`) were not run.
- **[OBS]** `LEE.TXT` ends at the line `d10.ctrlc cb=128`, and `SIGN.TXT`
  at `e.bucle.nada kid_cfg="nada"`: in both cases Ctrl+C ended the probe
  (section 4).

## 3. The returned image

- **[OBS]** The host checker finds nothing: `hallazgos=0`, 156 files, 6
  directories, 64 094 clusters in use (`arcaos/comprobador-e.txt`).
- **[OBS]** The analysis finds both FATs equal, no cluster in use that no
  entry reaches, and no cluster reached twice. Every chain matches its file
  size (`arcaos/analisis-e.txt`).
- **[OBS]** `CHKDSK E:` without `/F` asked nothing and reported no error
  (`CHKDSK.TXT`).
- **[OBS]** `E:\SAL.TXT`, written by `ECHO … >` and `>>` in `H10SH`, holds
  `line one` and `line two` after the shutdown. `E:\KID.TXT` holds the
  lines of `H10KID` written by the redirection `>` of `H10SH`.
- **[OBS]** The FAT of the returned image has 16 free clusters (64 096 to
  64 111). At the end of `H10VOL`, `DosQueryFSInfo` reported 1 free unit
  (`VOL.TXT`, `llenar free=1`), and `CHKDSK` reported 1 available unit.
- **[UNK]** Why ArcaOS reports 15 free units fewer than the FAT holds. At
  the start of `H10VOL` the two counts agreed: `free=64080` equals 64 095
  free units of the template minus the 15 clusters that `H10DIR`,
  `H10FIND`, `H10EXEC` and `H10SH` used. H9c R3 saw a difference of 1
  after a refused `cbFile` (D-334, 16, precision of 14 December 2026).
  Here the fill made 16 `DosOpen` calls with `cbFile` that were refused with APIRET 112, and 14 that succeeded.

## 4. U1: who receives Ctrl+C (`SIGF.TXT`, `SIGM.TXT`, `SIGN.TXT`, `SH.TXT`)

The parent is `H10SIG`; the child is `H10KID`, started with `EXEC_SYNC`.
Signal 1 is `XCPT_SIGNAL_INTR` and signal 3 is `XCPT_SIGNAL_KILLPROC`
(**[DOC]**, row «H10 R1: Ctrl+C, signal focus…» of `docs/fuentes.md`).
`codeTerminate` 3 is `TC_KILLPROCESS` (**[DOC]**, row «Terminación de
DLL»).

| Parent | Child | Loop | `DosSleep` | `DosRead` |
| --- | --- | --- | --- | --- |
| handler and focus | none | parent gets 1; child runs 20 s and ends with 0 | parent gets 1; the sleep is not cut | parent gets 1; the read waits for Enter |
| handler and focus | handler | nobody records a signal | parent gets 1 | parent gets 1 |
| handler and focus | handler and focus | child gets 1 after 1392 ms | child gets 1; `DosSleep` returns 322 after 244 ms | child gets 1; `DosRead` returns 95 with 0 bytes after 133 ms |
| handler only | none | child ends with `codeTerminate` 3; parent gets 3 and goes on | the same | the same |
| none | none | parent and child end | not run | not run |

- **[OBS]** With the parent in «handler and focus», every child ended
  normally, with `codeTerminate` 0 and `codeResult` 7.
- **[OBS]** The last process that took the focus receives the signal. A
  handler without focus receives nothing from the keyboard, as `cp2.inf`
  `toc:813` says (**[DOC]**).
- **[OBS]** With the focus in the child, Ctrl+C cuts `DosSleep` with 322
  (`ERROR_TS_WAKEUP`) and `DosRead` of the console with 95
  (`ERROR_INTERRUPT`). With the focus in the parent, the blocked calls of
  the child are not cut.
- **[INF]** When neither process has the focus, `CMD.EXE` has it. It ends
  the tree of the program, so the child receives `TC_KILLPROCESS` and the
  parent receives `XCPT_SIGNAL_KILLPROC`. A parent that acknowledges signal
  3 and continues survives. The message «The external process was
  cancelled by a Ctrl+Break or another process» comes from `CMD.EXE`.
- **[UNK]** Case «loop, child with handler»: no line of the parent or of
  the child records a signal, and the child ran its 20 s. Either the
  Ctrl+C was lost, or it was pressed too late. The screenshot does not
  tell which.
- **[OBS]** `H10SH` (handler, focus, and `DosKillProcess` of the tree on
  signal 1 or 4) ended `H10KID sig sh.bucle bucle nada` with
  `codeTerminate=3 codeResult=0` and showed its prompt again
  (`registro-promotor.md`, section 4). This is acceptance criterion 7 of
  the spec, in ArcaOS.
- **[UNK]** What `H10SH` does with Ctrl+C at its own prompt, and with a
  child blocked in `DosRead`: steps 1 and 2 of section 3.3 were not run.
- **[OBS]** `H10LEE` has no handler: Ctrl+C in d10 ended it, and `CMD.EXE`
  showed its message.

## 5. U2: `DosRead` of the console in line mode (`LEE.TXT`)

Handle 0 is a character device: `DosQueryHType` gives type 1 and attribute
0x8083.

| Case | Keys | Buffer | APIRET | Bytes returned |
| --- | --- | --- | --- | --- |
| d1 | `abc` Enter | 128 | 0 | `61 62 63 0D 0A` |
| d2 | `abcX`, Backspace, `d`, Enter | 128 | 0 | `61 62 63 64 0D 0A` |
| d3 | `abc`, Esc, `xy`, Enter | 128 | 0 | `78 79 0D 0A` |
| d4 | Ctrl+Z, Enter | 128 | 0 | none |
| d5 | Enter | 128 | 0 | `0D 0A` |
| d6 | `a`, Tab, `b`, Enter | 128 | 0 | `61 09 62 0D 0A` |
| d7 | `abcdefgh` Enter | 4 | 0 | `61 62 63 64` |
| d7b | none | 128 | 0 | `65 66 67 68 0D 0A`, after 0 ms |
| d8 | none expected; `z` Enter | 0 | 0 | none, after 34 902 ms |
| d9 | none | 6 | 0 | `7A 0D 0A`, after 0 ms |
| d9b | `z` Enter | 128 | 0 | `7A 0D 0A` |

- **[OBS]** The line ends with CR LF, and `pcbActual` counts both bytes.
  The console echoes the keys. Backspace removes a character from the
  screen and from the line. Esc drops the line typed so far, shows `\` and
  starts a new line. The Tab is returned as 0x09 and shown as spaces.
- **[OBS]** Ctrl+Z and Enter return 0 bytes with APIRET 0, which the
  program cannot tell apart from the end of the file. The screen shows
  `^Z`.
- **[OBS]** With a buffer shorter than the line, `DosRead` returns what
  fits. The rest stays for the next read, which returns at once.
- **[OBS]** With a buffer of 0 bytes (d8), `DosRead` waited until a line
  was entered (34 902 ms), returned 0 bytes, and left the line for the
  next read: d9 returned `z` CR LF after 0 ms. `cp1.inf` `toc:1421` says
  that a read of 0 bytes is a null operation (**[DOC]**); on the console,
  ArcaOS waits for a line.
- **[INF]** d8 has no line on the screen. The promoter therefore took its
  wait for the one of d7b, and typed `z` for it. So `abcd` was never
  typed for d9.
- **[UNK]** The case «a line that fills the buffer exactly» (d9) was not
  observed as planned.

## 6. U5: the current drive and directories (`DIR.TXT`, `SH.TXT`)

- **[OBS]** A child, synchronous or asynchronous, starts with the current
  drive of its parent and with the current directory of each drive of its
  parent (`a.hijo_sync`, `a.hijo_async`, `a.hijo_e`). Changes made by the
  child change nothing in the parent (`a.hijo_cambia`,
  `a.hijo_cambia_e`). `H10SH` shows the same (`sh.actual`, `sh.path`).
- **[OBS]** `DosQueryCurrentDir` keeps the case written in
  `DosSetCurrentDir` (`a.mayus`: `h10r1\a\SUB`). `/` is accepted as a
  separator (`a.barra`).
- **[OBS]** `DosSetCurrentDir` returns 3 for a path that does not exist,
  for a file, for an empty string, for `..` from the root, and for a path
  with a final `\`. The current directory does not change then.
- **[OBS]** `E:..` and `E:H10A` change the directory of `E:` without
  changing the current drive. `DosSetDefaultDisk` with 0 or 27 returns 15.
  `DosQueryCurrentDir` with drive 27 returns 15.
- **[OBS]** `DosQueryCurrentDir` with a short buffer returns 111 and
  writes the required length (6 for `H10R1`, null included) in `pcbBuf`.
- **[OBS]** `DosOpen` resolves `FILE.TXT`, `.\FILE.TXT`, `..\B.TXT`,
  `E:E.TXT`, `E:..\E0.TXT`, `../B.TXT` and `C:\H10R1\.\A\..\B.TXT`. It
  returns 3 for `\..\H10R1\B.TXT` and for a final `\`, and 5 for a
  directory.

## 7. Programs, DLLs, enumeration and pipes

**Programs (`EXEC.TXT`).**
- **[OBS]** `DosExecPgm` with a relative name (`SUB\H10KID.EXE`,
  `.\SUB\…`, `..\H10KID.EXE`, `E:H10KID.EXE`, `C:/…`) loads it from the
  current directory of its drive. A bare name with extension is found
  along the `PATH` of the parent. A name without extension fails with 2: no
  extension is added.
- **[OBS]** An EXE open by another handle for writing (deny none or deny
  write) gives 32 (`ERROR_SHARING_VIOLATION`). Open for reading, it runs.
- **[OBS]** After a failed `DosExecPgm`, `RESULTCODES` does not keep the
  value it had before the call: ArcaOS writes values with no meaning
  (0x9A68, 0xFFE0, 0xFFFF).
- **[OBS]** `DosSearchPath`: the first match in the order of the path;
  `SEARCH_ENVIRONMENT` with a variable that does not exist gives 203; a
  short buffer gives 111; empty elements are skipped; an element with a
  final `\` works; a name with a subdirectory is joined to each element; a
  full name is not searched (2); a wildcard is returned as written, without
  a search for a match; the case of the path and of the name is kept
  as written.

**DLLs (`DLL.TXT`, `LIBPATH.TXT`).**
- **[OBS]** The `LIBPATH` of ArcaOS starts with `.`. `DosLoadModule("H10DA")`
  finds `G1\H10DA.DLL` from `C:\H10R1\G1` and fails with 2 from
  `C:\H10R1`. A relative path (`G1\H10DA.DLL`) and a name with extension
  load the DLL.
- **[OBS]** With `G2\H10DA.DLL` loaded by its full path, `H10DA` from
  `C:\H10R1\G1` loads `G1\H10DA.DLL` (`id=1`, another handle): the module
  loaded by path is not used. `cp1.inf` `toc:725` says that a module
  already loaded is used (**[DOC]**).
- **[UNK]** Whether a module already loaded through `LIBPATH` is reused by
  name. The probe did not load it that way while another copy was on the
  path.

**Enumeration (`FIND.TXT`).**
- **[OBS]** A subdirectory returns `.` and `..` (attribute 0x10, size 0) and
  the root does not. The order is the order of the entries.
- **[OBS]** Files with attribute 0x02 or 0x04 are returned only when asked
  for; `MUST_HAVE_DIRECTORY` returns only directories. `SUB` and `SUB\.`
  return the entry `SUB`.
- **[OBS]** The entries are aligned to 4 bytes in the buffer. A buffer of
  36 bytes returns one entry per call. A buffer of 20 bytes gives 111. A
  count of 0 gives 87. No match gives 18, and a missing directory 3.
  `DosFindNext` after `DosFindClose` gives 6.

**Pipes (`PIPE.TXT`, `SH.TXT`).**
- **[OBS]** The reader sees the end of the data as APIRET 0 with 0 bytes
  once every write end is closed, and again on the next read. This holds
  with the parent as the reader and with two children, and also when the
  write end is inherited a second time (`i.heredado`).
- **[OBS]** The reader of `H10PIPE` counts 70, 76, 72 and 84 bytes more
  than the writer wrote. They are the lines `start=` and `exec_rc=` that
  `H10PIPE` writes while its handle 1 points to the pipe, an error of the
  probe: in `i.vacio`, those two lines are 42 and 30 bytes. In `H10SH`,
  `H10KID w … | H10KID r …` moved exactly 3000 bytes.

## 8. U6 and U9: a full subdirectory and the slack (`VOL.TXT`)

- **[OBS]** U9: after the fill, ArcaOS reported 1 free unit and refused to
  allocate it. Creating a file in a subdirectory whose cluster is full then
  returned 82 (`ERROR_CANNOT_MAKE`), the same APIRET as a full root
  (D-334, 9). The root, with free entries, still accepted an empty file.
- **[OBS]** With free units, ArcaOS extends a full subdirectory: the 63rd
  file of `E:\SUBL` was created with APIRET 0 and one free unit less, and
  `SUBL` has the chain 33, 34. D-339 (5) records that os2sel4 does not
  extend a full subdirectory; this is the difference it foresaw.
- **[OBS]** A write that needs a new unit when ArcaOS gives none returns
  APIRET 0 with 0 bytes: one byte into an empty file of `E:\SUBF`
  (`j2.byte`), and 2000 bytes that cross the end of the last cluster of
  `HOLGURA.TXT` (`k4`). This is the result that D-255 (1) and D-334 (14)
  already give for a first chunk.
- **[OBS]** U6: with ArcaOS refusing every new unit, a write of 1000 bytes
  inside the last cluster of `HOLGURA.TXT` succeeded (`k3`, size 1100).
- **[INF]** U6 is closed for ArcaOS: its free space does not limit a write
  inside the slack. It is not closed for the difference of D-334 (16, a).
  On this image the FAT has 16 free clusters, so the reservations of
  os2sel4 would also accept `k3`. The case where os2sel4 would refuse (no
  free cluster in its own count) was not reached.

## 9. What the review decides

I report the results of R1, and I need you to decide how to cover what was
not observed.

1. **The gaps of the keyboard part.** Steps 1 and 2 of section 3.3, case
   d9, and case «loop, child with handler» were not observed. Option (a):
   observe them in the ArcaOS contrast of H10c and H10d, which need a
   session anyway. Option (b): a short ArcaOS session now, before H10a. I
   recommend (a): H10a and H10b do not depend on them, and the main case
   (Ctrl+C on a running program, the interpreter goes on) is observed.
2. **The free units that ArcaOS does not report** (section 3). Nothing to
   decide for H10 now; it bears on D-334 (16).
3. **The decisions that the spec leaves to R1**: D-339 (3) and (5),
   D-341 (1), the Ctrl+C model of D-327, and the order of program and DLL
   search of D-337 (3) and D-340. Sections 4 to 8 give the observations.
   These decisions are taken outside the repository (D-05).

After the review, I will record the decisions in the report and write the
detail of H10a when you specify it.

## 10. Decisions of the review (17 December 2026)

The promoter accepted the report of `e792985` and chose option (a) of
section 9, item 1.

1. **Deviation from D-338.** D-338 makes R1 a single research round with
   one ArcaOS session. R1 did not cover its whole scope in that session.
   The keyboard cases that were not observed are observed in a later ArcaOS
   session, held before H10c is specified:
   - Ctrl+C at the prompt of `H10SH` (step 1 of section 3.3 of
     `arcaos.md`);
   - `H10KID sig sh.leer leer nada` in `H10SH` (step 2);
   - case d9 of `H10LEE`;
   - the case of `H10SIG` with the parent in «handler and focus» and the
     child with a handler in a loop, where no signal was recorded.
   The same session covers what H10d needs.
2. **Corrections of the probes before that session.**
   - `H10LEE`: case d8 shows on the screen what it waits for, and every
     case says clearly when keys may be typed.
   - `H10PIPE`: its own lines never go through handle 1 while handle 1
     points to the pipe.
   - `H10SIG`: the case «child with a handler, in a loop» distinguishes a
     lost signal from a signal that arrives late.
3. **Free units.** The same session adds a probe of the difference of
   section 3: ArcaOS reported 1 free unit while the FAT held 16 free
   clusters. It relates to D-334 (16) and blocks nothing.
4. **H10a does not start yet.** The promoter reviews the whole report
   first and then gives the decisions of H10a.
