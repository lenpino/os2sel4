# h10mx: the contrast image of the search and the load of an EXE

Spec H10, «Maintenance after H10c», item 3; D-203 and its precisions of 21
and 22 December 2026; I-12.

The image `h10mx` (B only) is built by `scripts/build.sh B h10mx` from
`servers.toml` and `CMakeLists.txt`. It has the servers of `h10b`: files
over the ATA PIO backend, the FAT16 volume as C: and as E:, the bootfs as
D:, and `libpath` `.` then `D:\`. It adds the injected read failure of
`h10a` (`OS2_FILES_FALLA_LECTURA`, `servers/files/disco.c`). `H10MX.EXE` of
the bootfs runs once, with `PATH=C:\H10MX\BIN`.

| File | Content |
| --- | --- |
| `h10mx.c` | `H10MX.EXE`, in the bootfs: it runs the two probes and then its own cases, one `S0 H10MX.<case> <field>=<value>` line per datum on COM1 |
| `sustituto.c` | `DosError` and `DosLoadModule` for `H10EXE3M.EXE`, never called |
| `diferencias.toml` | Every difference with ArcaOS and its class |
| `servers.toml`, `CMakeLists.txt` | The image |

`scripts/s0-build.sh` compiles `H10MX.EXE` and `H10EXE3M.EXE` into
`out/s0/h10mx/`. `H10EXE3M.EXE` is the unchanged source
`test/h10pc2/h10exe3.c`, built for os2sel4. os2sel4 has no `DosError` and
no `DosLoadModule`, and `h10exe3.c` calls them only in its mode «a» (drive
A: without a diskette), which this image does not run. The macros
`-dDosError=MxDosError` and `-dDosLoadModule=MxDosLoadModule` give them the
names of the substitutes, so the binary has no import of them.
`H10EXE2.EXE` and the other binaries are those of `out/s0/h10pc/` and
`out/s0/h10pc2/`, the same bytes that ran in ArcaOS (their SHA-256 are in
the `arcaos.md` of each session).

## Disk

`scripts/h10mx.py disco` writes a copy of the H9 template
(`test/fixtures/h9/plantilla`) with:

- `\H10PC`, as before H10EXE2 and H10EXE3 ran in the two ArcaOS sessions
  (`docs/investigacion/h10/2026-12-20-pre-h10c/arcaos.md` and
  `2026-12-21-pre-h10c-2/arcaos.md`): `H10EXE2.EXE`, `H10EXE3M.EXE`, the
  `H10X*.EXE` that they run, and `MA\H10MA.DLL`, `MF\H10MF.DLL` and
  `MS\H10MS.DLL`. It also creates the directories that the probes create
  with `DosCreateDir`, which is a provisional entry in os2sel4 (precision 7
  of D-344): `X`, `MJ`, `Y`, `MK`, `MK\H10MK.DLL`, `MT`, `MV` and `MW`.
- `\H10MX`, for the cases of `H10MX.EXE`: `BIN\PROG.EXE` (`H10KID.EXE` of
  `out/s0/h10/`), the directory `D\PROG.EXE`, `M\PROG.EXE` (128 bytes, «LX»
  and zeros), `L\PROG.EXE` (`H10KID.EXE` with the mark of the injected read
  failure at the start of its second sector, as `E:\FALLA.EXE` of
  `scripts/h10a.py`) and `W\PROG.EXE` (`H10KID.EXE`).

## Cases of H10MX.EXE

| Case | What it does | Expected |
| --- | --- | --- |
| `d.path` | `PROG.EXE` from `C:\H10MX\D`, where `PROG.EXE` is a directory | 0; `H10KID.EXE` writes `C:\H10MX\BIN\PROG.EXE` as its module |
| `d.sinpath` | The same in a child without `PATH` | 5, pObjname `PROG.EXE` |
| `d.comodin` | `PRO?.EXE` | 206, pObjname `PRO?.EXE` |
| `m` | `PROG.EXE` from `C:\H10MX\M` (not an LX module) | 193, the full path; `PROG.EXE` of `PATH` does not run |
| `l` | `PROG.EXE` from `C:\H10MX\L` (the read fails) | 21, the full path; `PROG.EXE` of `PATH` does not run |
| `w` | `PROG.EXE` from `C:\H10MX\W`, open for writing by `H10MX.EXE` | 32, the full path; `PROG.EXE` of `PATH` does not run |
| `htype.*` | `DosQueryHType` of the console, a file and both ends of a pipe | type 1 and 0x8083; 0 and 0; 2 and 3; 2 and 5 (I-12: the values do not change) |

After `m`, `l` and `w`, an open of the file for writing must give 0: no
hold is left.

## Contrast

`scripts/test-h10mx.sh B` builds the disk, runs the image and calls
`scripts/h10mx_contrastar.py`. That script aligns the lines of
`H10EXE2.EXE` and `H10EXE3M.EXE` with `EXE2.TXT` and `EXE3.TXT` of the two
sessions, as `scripts/h10b_contrastar.py` does. Every difference must have a
rule in `diferencias.toml`. It also checks the lines of `H10MX.EXE` against
the values of the table. The test is not run by `scripts/ci.sh`.

The failures of `files.exists` and `files.hold` and the status `CORRUPT` are
not provoked here: the host tests of `test/os2exec/` cover them with the
fake device of `test/os2exec/falso.c`.
