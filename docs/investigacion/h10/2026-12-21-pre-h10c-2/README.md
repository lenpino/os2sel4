# Second ArcaOS session before H10c

Summary: the session ran on 21 December 2026 and answered every open
question of the first one (`../2026-12-20-pre-h10c/`) except two that did
not repeat (f2 and m3). Section 4 gives the results and section 5 the
decisions they feed, with options; nothing is decided here.

- Status: **second stop, analysed** (sections 4 to 6). Sections 1 to 3 are
  the first stop, written before the session.
- Labels: **[OBS]** is observed, with the path of the evidence;
  **[OBS-P]** is what a screenshot of the operator shows; **[INF]** is what
  I infer; **[UNK]** is what I do not know. Nothing was run in B.

- Spec H10, «ArcaOS session before H10c (consolidated list)»; report of the
  first session, sections 4 to 8, 10 and 11; D-327 (2), D-334 (16), I-10.
- Research only: no product code changed, and no decision is recorded.
- Probes: `test/h10pc2/` (`H10SIG3`, `H10EXE3`, `H10LIB2`). Preparation:
  `scripts/h10_prec2.sh`. Instructions: `arcaos.md`.

## 1. What the first session taught, and how this round uses it

- A signal for a process whose thread 1 is inside a synchronous
  `DosExecPgm` arrives only when the call returns. So the parent of the
  first round could not show when the key was pressed. Here, in the
  «thread» cases, a second thread of the parent makes the call while
  thread 1 sleeps, and thread 1 records the key time.
- The slow handler of `H10SIG2` asked for one more Ctrl+C on every entry
  (`test/h10pc/h10sig2.c:131`), and a2 got 42 signals. Here the request
  appears once, and the handler records when it acknowledged, when it
  asked and when it returned.
- «If nothing happens within 5 s, press Enter» was not enough: m3 waited
  206 s and ended with signal 3. Here a timer thread of the child shows
  «now type z and Enter» after 6 s.
- Drive `A:` held the diskette image `S12-LLENO.IMG`, so `A:\H10X.EXE`
  gave 2 and not a device failure. Here the session empties the diskette
  drive first, and the probe also turns hard-error popups off with
  `DosError` for a first pass without a window.
- The free count of ArcaOS drifted by one unit per refused allocation near
  a full volume. Here the probe asks whether that also happens far from
  full and after refused writes, and the session reboots to see whether
  the count comes back.

## 2. The questions and the cases that answer them

Times are `QSV_MS_COUNT` values in ms, the same clock in every process.

### 2.1 A second Ctrl+C during a handler (first session 5.2; H10d decision 3)

| Case | First entry of the child's handler | Nested if the second signal comes … | Held if it comes … |
| --- | --- | --- | --- |
| a3 | acknowledges, then asks, then 8 s | before `first_t_leave` | at `first_t_leave` |
| a4 | asks, 8 s, never acknowledges | before `first_t_leave` | at `first_t_leave` |
| a5 | asks, acknowledges after 5 s, then 4 s | before `first_t_ack` (not held at all), or at `first_t_ack` (released by the acknowledgement) | at `first_t_leave` |

`kid_sig2_depth` says the same: 2 is nested, 1 is not.

### 2.2 The key time while the parent waits (first session 4.2 and 5.1)

- m4 is m1 of the first round, and f5 is f2, with the parent's call on a
  second thread. `parent_sig1_t` against `kid_t_wait` and `kid_t_end` says
  when the key came. `sleeps_interrupted` says whether the signal
  interrupted the parent's `DosSleep`.
- f6 is f2 again, on thread 1, to see whether its delay of 4139 ms repeats.
  With f5, the delay can be split into «key late» and «signal late».

### 2.3 A child that reads the console (first session 5.4)

- r1 is m3 again: the child has a handler without the focus and reads the
  console; the parent has the focus. The record says whether the read
  returns the line `z` and when the parent sees the signal.
- r2: the child has the focus. Does its read return 95, as the pipe read of
  b1 did, or does it go on until `z`?
- r3 is r1 with the parent's call on a second thread.

### 2.4 191 or 193, and `pObjname` (first session 8; I-10 options 2 to 4)

- y1 to y9: an EXE that starts with `LX`, `NE`, an `MZ` header whose new
  header is `NE`, `PE`, `LX` or beyond the end of the file, a DOS header
  with `e_lfanew` 0, one byte, and the two bytes `MZ`.
- z1 to z5: the DLL is a directory, its first 200 bytes, an empty file, a
  bare `LX` file, or an `MZ` header with `NE`. They show which name
  `pObjname` gets for each fault of a DLL.
- k1 to k6: `cbObjname` of 1, 2, 5, 6 and 7 on the 5 characters of
  `H10MZ`, and 1 on a missing EXE. They pin the rule «`cbObjname` − 1
  bytes and a zero» at its edges.
- w1 to w4: a relative path in a missing directory, a drive that does not
  exist, a wildcard, and a name without `.EXE`.

### 2.5 A device failure (first session 8, x13; I-10 option 5)

`H10EXE3 a`, with drive `A:` empty: `DosExecPgm`, `DosOpen` and
`DosLoadModule` with popups off (d1, d1b, d1c), then `DosExecPgm` with
popups on (d2). This gives the APIRET and `pObjname` of a device failure,
and the text of its window.

### 2.6 The free count (first session 6; D-334, 16)

- g1: five `DosOpen` with `cbFile` 1000 units above the free space, on the
  almost empty volume. Does each one lower the count by 1?
- k1 to k6: on a full volume, a write inside the last cluster of a file
  (k1, k2), a write that needs a new cluster (k3, k6), and `DosSetFileSize`
  inside and beyond the cluster (k4, k5). This is the slack question.
- h1, h2: refused writes of 1 byte and refused `DosOpen` of one unit,
  repeated, with a query after each.
- `q antes`, `CHKDSK1`, reboot, `q reinicio`, `CHKDSK2`, `d`, `q fin`: the
  count before and after the reboot, against the FAT of the returned
  image. If `q reinicio` equals the free clusters of the FAT while
  `q antes` does not, the count lives in memory. Comparing `CHKDSK1`
  with `q antes` shows whether `CHKDSK` without `/F` reports the same count.

## 3. First stop: checks

- **[OBS]** The 195 LX binaries of `out/s0/` and `out/guest/` outside
  `out/s0/h10pc2/` have the same SHA-256 before and after the change to
  `scripts/s0-build.sh`.
- **[OBS]** Imports (`out/tools/lxdump`, in the container): `H10EXE3`
  imports `DOSCALLS.212` (`DosError`), `H10LIB2` imports `DOSCALLS.272`
  (`DosSetFileSize`), and `H10XK`, `H10XT`, `H10XV` and `H10XW` import
  `H10MK.1`, `H10MT.1`, `H10MV.1` and `H10MW.1`.
- **[OBS]** `scripts/h10_prec2.sh` copied 11 binaries to `Y:\H10PC2`. The
  SHA-256 of `H10XD.EXE` and `MA/H10MA.DLL` equal those of the first
  session. The image has the SHA-256 of the template.
- **[OBS]** `scripts/ci.sh` was green after the change: host tests, builds
  of A and B, analysis and architecture.
- `DosError`, `DosSetFileSize` and the `FERR_*` constants have the row
  «Pre-H10c session, second round» in `docs/fuentes.md`.
- **[UNK]** Whether a DOS header (y7) makes ArcaOS open a DOS window. The
  instructions say what to do if it does.

## 4. Results of the session

Evidence in `arcaos/`: the 6 files of `Y:\H10PC2\SALIDA` in `salida/`
(SHA-256 in `salida-sha256.txt`), the analysis of the returned image
(`analisis-e.txt`), the host checker (`comprobador-e.txt`), the SHA-256 of
the image (`imagen-sha256.txt`) and the transcription of the screenshots
(`registro-promotor.md`).

### 4.1 The run and the image

- **[OBS]** `VER.TXT` says 4.50, and every probe header gives 20.45. Every
  probe wrote its line `fin ok=1`.
- **[OBS-P]** After the session the VM was in `VMState="poweroff"`, the
  image was detached and the diskette `S12-LLENO.IMG` was back in `A:`.
  The SHA-256 of the image went from `003e0f25…e4b91b` to `6ddcb80e…3e445`.
- **[OBS]** The host checker finds nothing (`hallazgos=0`), and the FAT has
  64 091 free clusters, the value of `q fin` (`LIB2.TXT`).

### 4.2 A second Ctrl+C during a handler (a3 to a5, `SIG3.TXT`)

Times are relative to the first entry of the child's handler.

| Case | Acknowledgement | Second signal | Handler returned | Depth of the second |
| --- | --- | --- | --- | --- |
| a3 | at 27 ms | at 1260 ms | at 8063 ms | 2 |
| a4 | never | at 8090 ms | at 8008 ms | 1 |
| a5 | its call started at about 5018 ms | at 5020 ms | at 9055 ms | 2 |

- **[OBS]** After an acknowledgement, a second signal is delivered at once,
  nested (a3).
- **[OBS]** Without an acknowledgement, the second signal comes 82 ms after
  the handler returns, at depth 1 (a4).
- **[OBS]** When the handler acknowledges late, the second signal comes
  2 ms after the call of `DosAcknowledgeSignalException` started, nested
  (a5; the record `first_t_ack` is taken after that call returns, 35 ms
  later, because the nested handler ran inside it).
- **[INF]** A signal that arrives while a handler for a signal runs, and
  has not acknowledged it, is held. `DosAcknowledgeSignalException`
  releases it at once; otherwise the return of the handler does. This
  answers the question of a1 in the first session, and explains its third
  signal at depth 2.

### 4.3 The key time and the parent's wait (m4, f5, f6)

- **[OBS]** m4 and f5: with the parent's `DosExecPgm` on a second thread,
  thread 1 of the parent receives signal 1 at 2072 ms (m4) and 1945 ms
  (f5) after the child shows `WAITING`, inside the window. One `DosSleep`
  of thread 1 returned an error in each case (`sleeps_interrupted=1`).
- **[INF]** So the key of m0 to m2 and f2 was pressed inside the window, as
  the operator was told, and the hold of section 4.2 of the first report
  holds only while thread 1 is inside the synchronous `DosExecPgm`.
- **[OBS]** f6 repeats f2 on thread 1: the parent records signal 1 53 ms
  after the end of the child. The delay of 4139 ms of f2 did not repeat.
- **[UNK]** Why f2 took 4139 ms. Seen once in two runs.
- **[OBS]** `DosWaitThread` returned 309 in the three thread cases,
  because the thread had already ended. This is a detail of the probe.

### 4.4 A child that reads the console (r1 to r3)

- **[OBS]** r1: the child has a handler without the focus; its read returns
  `7A 0D 0A` (`z`, CR, LF) after the timer asked for it. The parent records
  signal 1 65 ms after the end of the child.
- **[OBS]** r2: the child has the focus. Its read returns 95
  (`ERROR_INTERRUPT`) with 0 bytes, 115 ms after its handler saw signal 1.
  The timer never asked for a line.
- **[OBS]** r3: as r1, with the parent's call on a second thread. The parent
  receives signal 1 2420 ms after `WAITING`, and the child's read returns
  `z`.
- **[INF]** The wait of 206 s and signal 3 of m3 did not repeat. Something
  outside the instructions ended that case; it is not a behaviour to
  imitate.

### 4.5 `H10SH` by hand (screenshots)

- **[OBS-P]** Ctrl+C at the prompt of `H10SH` shows a new prompt and no
  message; `VER` then answers «H10SH 0.1 (os2sel4 H10 R1), OS/2 version
  20.45».
- **[OBS-P]** `H10KID sig sh.leer leer nada`, with Ctrl+C at `ESPERANDO`:
  `H10SH` shows «program ended, codeTerminate=3 codeResult=0» and its
  prompt comes back. **[INF]** Enter was not pressed: no empty line shows.
- **[OBS-P]** `EXIT` returns to the prompt of `CMD.EXE`.

### 4.6 191 or 193, and `pObjname` (`EXE3.TXT`)

| Case | File | APIRET | `pObjname` |
| --- | --- | --- | --- |
| y1, y2 | `LX` or `NE` and zeros, no `MZ` | 193 | the path |
| y3 to y7 | `MZ` header; new header `NE`, `PE`, `LX`, beyond the end, or none | 193 | the path |
| y8, y9 | one byte `M`; the two bytes `MZ` | 193 | the path |
| z1 | the DLL is a directory | 2 | `H10MK` |
| z2, z3 | the DLL is its first 200 bytes; an empty file | 193 | the module |
| z4, z5 | the DLL is `LX` and zeros; `MZ` with `NE` | 193 | `H10MW` |
| k1 to k5 | missing DLL `H10MZ`, `cbObjname` 1, 2, 5, 6, 7 | 2 | empty, `H`, `H10M`, `H10MZ`, `H10MZ` |
| k6 | missing EXE, `cbObjname` 1 | 2 | empty |
| w1 | `NODIR\X.EXE`, relative | 3 | as given |
| w2 | `Q:\X.EXE`, no such drive | 15 | as given |
| w3 | `C:\H10PC\H10X?.EXE` | 206 | as given |
| w4 | `C:\H10PC\H10XD`, no extension | 2 | as given |

- **[OBS]** No window opened (`H10EXE3: end` came; no note says otherwise).
  y7, the DOS header, gave 193 and opened nothing.
- **[INF]** With x3 and x10 of the first session (64 letters: 191), the
  rule is: a file whose first two bytes are `MZ`, `LX` or `NE` gives 193
  for any fault after them; a file of two bytes or more that starts with
  anything else gives 191; a file of 0 or 1 byte gives 193. The same holds
  for a DLL.
- **[OBS]** For every fault of a DLL, `pObjname` holds the module name,
  never the path. A directory in place of the DLL counts as not found (2).
- **[OBS]** `pObjname` gets the first `cbObjname` − 1 bytes of the name and
  a zero, or the whole name and a zero when it fits. With `cbObjname` 1 it
  gets only the zero.
- **[OBS]** `DosExecPgm` does not add `.EXE` to a name without extension.

### 4.7 A drive without a diskette (`H10EXE3 a`)

- **[OBS]** With popups off (d1) and on (d2), `DosExecPgm` of `A:\H10X.EXE`
  returns 21 (`ERROR_NOT_READY`) with the path in `pObjname`. `DosOpen`
  returns 21 too. `DosLoadModule` of `A:\H10MA.DLL` returns 21 and leaves
  its buffer unwritten.
- **[OBS-P]** No window appeared, also after `DosError(FERR_ENABLEHARDERR)`.
- **[UNK]** Why no window appeared with popups on. The hard error may be
  handled before a popup for this kind of drive, or a setting of the
  session may suppress it. It does not change the APIRET.

### 4.8 The free count (`LIB2.TXT`, `CHKDSK1.TXT`, `CHKDSK2.TXT`)

| Step | Reported free units | Note |
| --- | --- | --- |
| v0.dir | 64 094 | after the directory |
| g1.1 to g1.5 | 64 093 to 64 089 | five refused `DosOpen` (112), one unit less each |
| s | 64 086 | three files of one unit |
| f | 1 | the fill wrote 64 084 units; 2 should remain |
| k1 to h2 | 1 | ten refused allocations, no change |
| q antes | 1 | `CHKDSK1`: 1 unit |
| q reinicio | 7 | `CHKDSK2`: 7 units |
| d, q fin | 64 091 | `FILL.DAT` deleted; the FAT has 64 091 |

- **[OBS]** Each refused `DosOpen` lowers the reported count by one also on
  a volume far from full (g1). The fill lowered it by one more. At a
  reported count of 1, further refusals do not lower it.
- **[OBS]** After the reboot, the count is 7 and matches the FAT; after the
  delete it is 64 091, the free clusters of the returned image.
- **[OBS]** `CHKDSK` without `/F` reports the same count as `DosQueryFSInfo`:
  1 before the reboot, 7 after.
- **[INF]** The drift lives in memory while the volume is mounted, and it
  refuses real space: with 7 clusters free in the FAT, ArcaOS refused every
  allocation.
- **[OBS]** On the full volume, writes inside the last cluster of a file
  work (k1: 1 byte; k2: 1947 bytes up to 2048). A write that needs a new
  cluster returns 0 with 0 bytes, even when part of it would fit in the
  cluster (k6: 2000 bytes at offset 100, size stays 100). `DosSetFileSize`
  to 2048 works and to 2049 returns 112.
- **[INF]** On a full volume ArcaOS writes all or nothing: it does not
  write the part that fits. This answers the slack question of D-334 (16).

## 5. Decisions needed, with options

Nothing here is decided. The numbering follows section 10 of the first
report.

### 5.1 H10d (Ctrl+C, D-327)

1. **The hold during a synchronous `DosExecPgm`** (first report, 10.2.1):
   the new data narrow it to thread 1. Recommended: option (a) of the
   first report, «hold while thread 1 is inside the call».
2. **Where the focus goes** (10.2.2): no change; f5 confirms that the focus
   goes back to the parent once the child unsets it.
3. **A second signal during a handler** (10.2.3). (a) Hold it until the
   handler acknowledges or returns, whichever comes first, as observed.
   (b) Always deliver it nested. (c) Always hold it until the return.
   Recommended: (a), because it is observed in three cases with times.
4. **The counter after an error** (10.2.4): no new data.
5. **New: a console read with the focus.** (a) A signal for a process
   blocked in `DosRead` of the console ends the read with 95 and 0 bytes,
   as for a pipe. (b) The read goes on until a line. Recommended: (a), as
   observed in r2; it touches H10c only if H10c implements the wait.

### 5.2 I-10 (`pObjname` and the APIRET of a failed load)

1. **The name for a DLL** (10.3.1): the module name for every fault, as
   observed in z1 to z5 and x6 to x11. Recommended as before: (a).
2. **191 against 193** (10.3.2). (a) 193 when the first two bytes are
   `MZ`, `LX` or `NE`, or the file has fewer than two bytes; 191 for any
   other file. (b) Always 193. Recommended: (a); the rule is now observed
   at its edges.
3. **Missing paths** (10.3.3). (a) 3 for a missing directory, 15 for a
   missing drive, 206 for a wildcard, 5 for a directory as the EXE, and no
   `.EXE` added, all with the name as given. (b) Keep 2. Recommended: (a).
4. **A short `cbObjname`** (10.3.4): confirmed at 1, 2, 5, 6 and 7.
   Recommended as before: (a), `cbObjname` − 1 bytes and a zero.
5. **A device failure** (10.3.5). (a) Replace the provisional APIRET 8 by
   21 with the path, and close I-10. (b) Keep 8. Recommended: (a), the
   observed value; `DosLoadModule` leaves its buffer unwritten.

### 5.3 D-334 (16)

(a) os2sel4 keeps reporting the free clusters of its FAT, does not imitate
the drift, and writes all or nothing on a full volume, as observed.
(b) Imitate the drift too. Recommended: (a). The drift refuses space that
exists and disappears at the next mount; it looks like a defect, not a
contract. **[UNK]** Whether os2sel4 today writes a partial write on a full
volume: not checked here.

## 6. What stays open

- f2: one delay of 4139 ms, not repeated in f6 (section 4.3).
- m3: one wait of 206 s ended by signal 3, not repeated in r1
  (section 4.4).
- The missing window of a device failure with popups on (section 4.7).

None of the three blocks a decision of section 5.
