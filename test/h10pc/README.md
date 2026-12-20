# Probes of the ArcaOS session before H10c

Spec H10, «ArcaOS session before H10c (consolidated list)»; R1 report,
section 10; D-327 (2), D-334 (16), D-343 (6 and 7), D-344 (4); I-10.

The probes run only in ArcaOS, in the session of
`docs/investigacion/h10/2026-12-20-pre-h10c/arcaos.md`. Their outcomes are
observed, not decided in advance. They write lines in the format of the S0
probes, `S0 <PROBE>.<case> <field>=<value>` (`test/s0/lib/s0.h`).

The binaries of R1 in `out/s0/h10/` do not change: `H10DIR`, `H10FIND`,
`H10EXEC` and `H10KID` run in B with the same bytes that ran in ArcaOS
(D-293). The corrections of R1 are therefore new binaries with new names,
and these probes link the unchanged `test/h10/h10.o`.

| File | Binary | Item | Content |
| --- | --- | --- | --- |
| `h10lee2.c` | `H10LEE2.EXE` | 1, 2a | `H10LEE` corrected: every case says when keys may be typed; d8 says what it waits for; d8b takes the line that d8 may leave, so that d9 observes a line that fills the buffer exactly |
| `h10pipe2.c` | `H10PIPE2.EXE` | 1 | `H10PIPE` corrected: its own lines go to a duplicate of handle 1, never to the pipe; the report of the writer reaches the same output |
| `h10sig2.c` | `H10SIG2.EXE` | 1, 2a, 2b | Ctrl+C with absolute times: the gap of R1 (a child with a handler in a loop), the focus counter, where the focus goes back, acknowledgement and nested signals, no handler, a blocked pipe read and a blocked `DosWaitChild`. The program is its own child |
| `h10mod.c`, `h10m.c`, `h10x.c` | `H10MOD.EXE`, `H10MA.DLL` to `H10ME.DLL`, `H10MI.EXE` | 2d | How long a DLL in use refuses writing, and the four DLL cases of D-343 (7) |
| `h10exe2.c`, `h10x.c`, `h10mf.c`, `h10m.c` | `H10EXE2.EXE`, `H10XD`, `H10XI`, `H10XC`, `H10XS`, `H10XJ`, `H10MF.DLL`, `H10MS.DLL` | 2e | `pObjname` of `DosExecPgm` on the errors of a load (I-10) |
| `h10bus.c` | `H10BUS.EXE` | 2f | A directory of `E:` changed during a search |
| `h10lib.c` | `H10LIB.EXE` | 2c | The free units that `DosQueryFSInfo` reports, step by step, against the units that the files of the probe hold; it fills `E:` |
| `h10pc.h`, `h10pc.c`, `h10pc.lnk` | — | — | Declarations, helpers and the import of `DosMove` |

## Modules

`h10m.c` is built once per module name and id, each in its own directory,
so that a module that one group of cases leaves loaded cannot change
another group. Ordinal 1 returns the id; ordinal 2 counts its calls in the
data of the module.

| Directory | Module | Id | Used by |
| --- | --- | --- | --- |
| `MA` | `H10MA` | 1 | `H10MOD` group l, `H10MI.EXE`, `H10XI.EXE` (ordinal 99, absent) |
| `MB1`, `MB2` | `H10MB` | 1, 2 | `H10MOD` group b |
| `MC1`, `MC2` | `H10MC` | 1, 2 | `H10MOD` group c |
| `MD` | `H10MD` | 1 | `H10MOD` group d |
| `ME`, `ME2` | `H10ME` | 1, 2 | `H10MOD` group e |
| `MF` | `H10MF` | — | `H10XC.EXE`; it imports `H10MZ.1`, which does not exist |
| `MS` | `H10MS` | 1 | `H10XS.EXE` |
| `MJ` | `H10MJ` | — | `H10XJ.EXE`; `H10EXE2` writes it as 64 bytes that are not LX |

## Build

`scripts/s0-build.sh` compiles them with the Open Watcom of
`toolchain.lock`, without runtime, on `test/s0/lib/inicio.asm` and
`lib/s0.c`, into `out/s0/h10pc/`. `scripts/h10_prec.sh`, on macOS, copies
them with `H10KID.EXE` of R1 and `H10SH.EXE` to `$S0_SHARED/H10PC`
(`Y:\H10PC` in the VM), and writes a fresh copy of the H9 template,
`out/discos-h10/prec/e.img`, with its VMDK descriptor.
