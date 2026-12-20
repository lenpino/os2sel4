# H10b: the contrast image

Spec H10, section H10b; D-344 (7) and its precisions of 18 December 2026.

The image `h10b` (B only) is built by `scripts/build.sh B h10b` from
`servers.toml` and `CMakeLists.txt`. It has the servers of `h10a` without
the injected read failure. The personality maps the letters
`C = "disk"`, `D = "bootfs"` and `E = "disk"`: C: is the FAT16 volume, as in
the session of H10 R1 in ArcaOS (precision 1), and E: names the same volume.
`libpath` is `.` then `D:\` (D-344, 6). `H10B.EXE` of the bootfs runs once.

| File | Content |
| --- | --- |
| `h10b.c` | `H10B.EXE`, in the bootfs: the start of the session and the case `letras`, one `S0 H10B.<case> <field>=<value>` line per datum on COM1 |
| `diferencias.toml` | Every difference with ArcaOS and its class |
| `servers.toml`, `CMakeLists.txt` | The image |

`scripts/s0-build.sh` compiles `H10B.EXE` into `out/s0/h10b/`, with
`test/h10/h10.h` and the imports of `test/h10/h10.lnk`. The probes are the
binaries of `out/s0/h10/` that ran in ArcaOS: their SHA-256 is in
`docs/investigacion/h10/2026-12-17-r1/arcaos.md`.

## Disk

`scripts/h10b.py disco` writes a copy of the H9 template
(`test/fixtures/h9/plantilla`) with `\H10R1` and the four binaries of R1
(`H10DIR.EXE`, `H10FIND.EXE`, `H10EXEC.EXE`, `H10KID.EXE`). It also creates
the directories that the probes create with `DosCreateDir`, which is a
provisional entry in os2sel4 (precision 2): `\H10R1\A`, `\H10R1\A\SUB`,
`\H10R1\F`, `\H10R1\F\SUB`, `\H10A`, `\H10C`, `\H10C\SUB` and `\H10F`. The
probes create every file themselves, so the disk changes during the run.

## Cases

1. `H10B.EXE` makes C: the current drive and `\H10R1` its current
   directory, as `C:` and `CD \H10R1` in the session of R1.
2. It runs `H10DIR.EXE`, `H10FIND.EXE` and `H10EXEC.EXE` by their relative
   names with `DosExecPgm` (`EXEC_SYNC`). `H10EXEC.EXE` receives
   `PATH=C:\H10R1\F\SUB;D:\`. `H10DLL.EXE` is not run: `DosLoadModule` is
   out of H10b (precision 4).
3. `letras` (precision 1): `C:\H10R1\B.TXT` open through C: with
   deny-write; through E: an open for writing gives 32 and one for reading
   gives 0. With `C:\H10R1\H10KID.EXE` open for writing through C:,
   `DosExecPgm` of `E:\H10R1\H10KID.EXE` gives 32; after the close it runs.

## Test

`scripts/test-h10b.sh B` runs `scripts/h10b_correr.sh B`. It rebuilds the
disk, boots the image in VMware Fusion with the disk in `ide0:0`, and keeps
the run in `out/corridas/h10b/<date and time>-B/`.
`scripts/h10b_contrastar.py` aligns, probe by probe, the lines of COM1
with `DIR.TXT`, `FIND.TXT` and `EXEC.TXT` of
`docs/investigacion/h10/2026-12-17-r1/arcaos/salida/`. The lines of a probe
run from its header to its line `fin` and include those of its child
`H10KID.EXE`, which show the inheritance of the drives and the module name
of a program run through a relative path. Every difference must
match a rule of `diferencias.toml`. A case with a missing line, or with a
difference of class `provisional` or `precondicion`, counts as not
contrasted. The lines of `H10B.EXE` are checked against fixed values. The
image runs in `scripts/ci.sh --run`, in B, since the maintenance after
H10b. `test/host/test_h10b_contraste.py`
tests the contrast on the outputs of R1.
