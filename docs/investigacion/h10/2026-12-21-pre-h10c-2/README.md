# Second ArcaOS session before H10c

Summary: the first session (`../2026-12-20-pre-h10c/`) left open questions
on Ctrl+C, the errors of a load and the free count. This round asks them
again with probes that record the answer themselves, so that no answer
depends on the operator's memory. Status: **first stop**, probes and
instructions ready; nothing has run.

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
