# ArcaOS session before H10c

Spec H10, «ArcaOS session before H10c (consolidated list)»; R1 report,
section 10; D-327 (2), D-334 (16), D-341, D-343 (6 and 7), D-344 (4); I-10.

- Date: 20 December 2026.
- Status: **prepared; the session has not run.** This is the first stop:
  probes, binaries with their SHA-256, and instructions. The report of the
  session (second stop) will be added to this file.
- Research only: no product code changes, and no decision is recorded.

## 1. What is ready

| Path | Content |
| --- | --- |
| `arcaos.md` | The instructions of the session, with the SHA-256 of the 25 binaries |
| `test/h10pc/` | The probes and their README |
| `scripts/h10_prec.sh` | The preparation on macOS: the shared folder `Y:\H10PC` and the disk `out/discos-h10/prec/e.img` |
| `docs/fuentes.md`, row «Pre-H10c session: `DosMove`» | The only new API of the probes |

## 2. Items of the consolidated list and their cases

| Item of the list | Probe and cases | Part of the session |
| --- | --- | --- |
| 1. Ctrl+C at the prompt of `H10SH`; `sh.leer` | `H10SH` (binary of R1), steps 1 and 2 | Keyboard, 3.3 |
| 1. Case d9 of `H10LEE` | `H10LEE2`, d8, d8b, d9 and d9b | Keyboard, 3.1 |
| 1. `H10SIG` with a handler in a loop | `H10SIG2` m1, twice, and m0, m2 and m3 for comparison | Keyboard, 3.2 |
| 1. Corrections of `H10LEE`, `H10PIPE` and `H10SIG` | `H10LEE2`, `H10PIPE2`, `H10SIG2` | Keyboard and automatic |
| 2. What H10d needs (D-327, 2) | `H10SIG2` f1 to f4 (focus), a1 and a2 (acknowledgement), n1 to n3 (no handler), b1 and b2 (blocked calls), `auto` | Keyboard, 3.2; automatic |
| 3. The free units (D-334, 16) | `H10LIB`, v0 to v9 and q; `CHKDSK`; the image | Section 4, the last one |
| 4. The lifetime of a DLL hold and the four cases of D-343 (7) | `H10MOD`, groups l, b, c, d and e | Automatic |
| 5. `pObjname` on the other errors of a load | `H10EXE2`, x1 to x12, and x13 (a drive without a medium) | Automatic; x13 in the keyboard part |
| 6. A directory changed during a search | `H10BUS`, s1 to s6 | Automatic |

Item 2b asks to repeat only what R1 left unclear. R1 observed who receives
the signal with the focus in the parent or in the child, and the cut of
`DosSleep` (322) and of `DosRead` (95) in the child that has the focus (R1
report, section 4). The new cases cover what R1 did not observe: the
counter of `DosSetSignalExceptionFocus`, where the focus goes when the
child releases it or ends, what `DosAcknowledgeSignalException` changes for
a second signal, a process with the focus and no handler, a handler that
passes the signal on, a blocked read of a pipe, and a blocked
`DosWaitChild`.

## 3. Checks of the first stop

- The 172 LX binaries of `out/s0/` and `out/guest/` that existed before are
  byte-identical after the change (SHA-256 of a build of `f2f6655` against
  a build with the new probes). The new probes are only in
  `out/s0/h10pc/`. `out/s0/S12-LLENO.IMG`, a diskette image and not an LX,
  differs between two builds of the same commit and is left out of the
  comparison.
- The imports of the new binaries were checked with `out/tools/lxdump`:
  `H10XI` imports `H10MA.99`, `H10XC` imports `H10MF.1`, `H10MF` imports
  `H10MZ.1`, and `H10MOD` imports `DOSCALLS.271`.
- `scripts/ci.sh` is green on the tree of this stop: host tests, builds of
  A and B, analysis and architecture (`out/ci/`, not versioned).

## 4. Limits of the design

- **[INF]** A signal that the operator presses before the line `WAITING`,
  or after `window over`, is attributed by its time, not lost; the notes of
  the operator are needed to call a signal lost.
- **[UNK]** Case x13 (`A:\H10X.EXE`) reproduces a device failure only if
  the VM has a drive `A:` without a medium. Otherwise it records another
  APIRET, and the device failure of the list stays unobserved.
- **[INF]** `H10LIB` knows the free units only through `DosQueryFSInfo`;
  the free clusters of the FAT come from the image after the session, so
  they are compared with the last query, not with each step. Each step
  compares the report with the units that the files of the probe hold.
