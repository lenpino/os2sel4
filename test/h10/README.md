# H10 R1: the probes for ArcaOS

Spec H10, R1, item 3; D-327, D-337, D-339, D-340, D-341; D-334 (16).

The probes run only in ArcaOS, in the session of
`docs/investigacion/h10/2026-12-17-r1/arcaos.md`. Their outcomes are
observed, not decided in advance. They write lines in the format of the S0
probes, `S0 <PROBE>.<case> <field>=<value>` (`test/s0/lib/s0.h`).

| File | Probe | Item | Content |
| --- | --- | --- | --- |
| `h10dir.c` | `H10DIR.EXE` | a, b | Current drive and directory; inheritance by synchronous and asynchronous children; `DosOpen` with relative names |
| `h10find.c` | `H10FIND.EXE` | c | `DosFindFirst`, `DosFindNext`, `DosFindClose` |
| `h10lee.c` | `H10LEE.EXE` | d | `DosRead` on the console (keyboard) |
| `h10sig.c` | `H10SIG.EXE` | e | Ctrl+C with a child in the foreground (keyboard) |
| `h10exec.c` | `H10EXEC.EXE` | f | `DosSearchPath`; `DosExecPgm` with relative names; an EXE that is open |
| `h10dll.c`, `h10da.c` | `H10DLL.EXE`, `H10DA.DLL` (twice) | g | `DosLoadModule` and `LIBPATH`; a module already loaded |
| `h10pipe.c` | `H10PIPE.EXE` | i | A pipe between two processes; the end of the data |
| `h10vol.c` | `H10VOL.EXE` | j, k | A full subdirectory, with and without free clusters; the slack of the last cluster on a full volume |
| `h10cb.c` | `H10CB.EXE` | — | R3 of Spec H10SH, after `H10VOL.EXE`: `DosOpen` with an initial size in the full subdirectory, without space and with one free cluster; built into `out/s0/h10cb/` |
| `h10kid.c` | `H10KID.EXE` | — | The child of the probes and of the session of the interpreter |
| `h10.h`, `h10.c`, `h10.lnk` | — | — | Declarations, helpers and imports common to the probes |
| `SESION.TXT` | — | — | The script for `H10SH < SESION.TXT` |

Item h (`NUL` and `CON`) has no probe. The inventory of R1 shows no device
name in `H10SH.EXE`, and the prompt asks for the probe only in that case
(D-341, 2).

## Build

`scripts/s0-build.sh` compiles the probes with the Open Watcom of
`toolchain.lock`, without runtime, on `test/s0/lib/inicio.asm` and
`lib/s0.c`, into `out/s0/h10/`. `test/s0/lib/s0.h` does not change, so the
binaries of the other probes stay the same (D-293). The new declarations
are in `h10.h`, and the new imports in `h10.lnk`.

`scripts/h10_r1.sh`, on macOS, copies the binaries, `H10SH.EXE` and
`SESION.TXT` to `$S0_SHARED/H10R1` (`Y:\H10R1` in the VM). It also writes
a fresh copy of the H9 template, `out/discos-h10/r1/e.img`, with its VMDK
descriptor.
