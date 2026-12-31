# H10e: the image h10t

Spec H10, section H10e, sections 3 and 4; D-350 (2 and 5).

`h10t` (B only) repeats, without keys, the session of H10 R1 that ran in
ArcaOS with `H10SH.EXE` 0.1, now with `H10SH.EXE` 0.2 (Spec H10SH; D-355; its
SHA-256 is `H10SH_SHA` of `scripts/h10t.py`), and adds four more sessions. It is built by `scripts/build.sh B h10t` from
`servers.toml` and `CMakeLists.txt`, and run by `scripts/test-h10t.sh B`,
also from `scripts/ci.sh --run` (D-350, 5).

## The image

The servers, `os2` and the monitor of production, as `h10b`: `files` mounts
the FAT16 volume `disk` over the ATA PIO backend, with no injected failure.
`os2` is built with `OS2_ESTADISTICAS`, which every image that builds `os2`
defines today (I-7). The personality maps `C = "disk"`, `D = "bootfs"` and
`E = "disk"`; `libpath` is `.` then `D:\` (D-344, 6); the image sets no
`PATH`. The bootfs holds `DOSCALLS.DLL`, `NLS.DLL` and `H10T.EXE`, which the
startup list runs once. COM1 carries the lines of the launcher; there are no
keys.

| File | Content |
| --- | --- |
| `h10t.c` | `H10T.EXE`, the launcher |
| `S2.TXT` to `S5.TXT` | The scripts of the sessions S2 to S5 |
| `esperado/SH2.TXT` to `esperado/SH5.TXT` | Their expected transcripts, written before the first run |
| `esperado/ECO.TXT`, `SAL.TXT`, `KID.TXT` | The expected bytes of the files that the sessions write by redirection |
| `servers.toml`, `CMakeLists.txt` | The image |

`scripts/s0-build.sh` compiles `H10T.EXE` into `out/s0/h10t/`, with
`test/h10/h10.h` and the imports of `test/h10/h10.lnk`.

## The launcher

`H10T.EXE` does for each session what `CMD.EXE` did in ArcaOS for
`H10SH < SESION.TXT > SH.TXT 2>&1`: it makes C: the current drive and
`\H10R1` its current directory, opens the script as handle 0 and the
transcript as handles 1 and 2, and runs `H10SH.EXE` with one `DosExecPgm`
that waits (`EXEC_SYNC`). The handles are redirected and put back as
`H10SH.EXE` does it for its own commands. It interprets no command and
starts no server.

The startup list carries no arguments, so the launcher chooses the boot by
what the disk holds: if `C:\H10R1\S5.TXT` exists, it is boot 3 and runs S5;
if `C:\H10R1\SH.TXT` exists, it is boot 2 and runs S3;
otherwise boot 1, which runs S1, S2 and then S4. Its lines on COM1 are
`S0 H10T.<case> <field>=<value>`, the last one `S0 H10T.fin ok=1`.

## The disk

`scripts/h10t.py disco` writes a copy of the H9 template
(`test/fixtures/h9/plantilla`), checked against its SHA-256. Every binary is
checked against its SHA-256 before it is written.

| Path | Source | SHA-256 |
| --- | --- | --- |
| `\H10R1\H10SH.EXE` | `out/guest/H10SH.EXE` | `H10SH_SHA` of `scripts/h10t.py` |
| `\H10R1\H10KID.EXE`, `\H10R1\F\SUB\H10KID.EXE` | `out/s0/h10/H10KID.EXE` | `3ff90202…42f8a793`, R1 |
| `\H10R1\G1\H10DA.DLL` | `out/s0/h10/g1/H10DA.DLL` | `b3a6a377…5cfe136b`, R1 |
| `\H10R1\SESION.TXT` | `SESION.TXT` of R1, the bytes of ArcaOS | `afca58b6…fc95bf0a`, R1 |
| `\H10R1\B.TXT` | `B.TXT` of R1, 14 bytes | — |
| `\H10R1\PIPES.EXE` | `out/s0/PIPES.EXE`, S0, unchanged | `d237a4af…05ad3ee2` |
| `\H10AUNO.EXE`, `\H10ADLL.DLL`, `\H10ADOS.EXE` | `out/s0/h10a/`, H10a | in `scripts/h10t.py` |
| `\H10R1\S2.TXT`, `\H10R1\S3.TXT`, `\H10R1\S4.TXT` | this directory | — |
| `\H10R1\LLENO\` | 62 empty files: with `.` and `..`, its one cluster has no free entry | — |

The paths of R1 are those of the session in ArcaOS
(`docs/investigacion/h10/2026-12-17-r1/arcaos.md`). The entries that
`DIR G1` lists (`.`, `..` and `H10DA.DLL`) get the dates seen in ArcaOS,
2026-12-17 20:25, 20:27 and 19:27; every other entry has the date of D-325.

**The full disk of boot 3** (`h10t.py disco SALIDA --lleno`; Spec H10SH, 5) is
another copy of the template, with the names that `H10VOL.EXE` leaves in ArcaOS:
`\SUBF\`, one cluster with 62 empty files; `\HOLGURA.TXT`, 1100 bytes; and
`\L000.DAT`, which takes every cluster but one. That one goes to the transcript
with its first line, so none is free when the first command runs. The
transcript must stay under one cluster, 2048 bytes.

## The sessions

**Boot 1, S1.** `SESION.TXT`, the 38 lines of R1. `scripts/h10t.py s1`
contrasts `SH.TXT`, read from the disk after the power-off, with `SH.TXT`
of R1 (104 lines), line by line. The only differences allowed are the line of
`VER`, which must say 0.2 with the same version of OS/2, and those of section 4: E1 (`DIR E:\SAL.TXT` gives `1980-01-01 00:00`), E2 (the lines of
`sh.w` and `sh.r` keep their order inside each process; the order between
both is free) and E3 (`reader_reads` at least 2 and `reader_max` from 1 to
3000; the total, the last APIRET and the last count equal). Any other
difference fails, and no rule is added to make a run pass.

**Boot 1, S2.** `S2.TXT`, of os2sel4 only:

- `H10AUNO.EXE`, whose `H10ADLL.DLL` is in its own directory, the root of
  E:, and `H10ADOS.EXE` with arguments, both run from E:. `LIBPATH` starts
  with `.`, the current directory of the child (D-344, 6), so the session
  runs them with E:\ as the current directory.
- `H10KID cd` changes the drive and the directory of the child; `CD` and
  `CD E:` show that the interpreter keeps its own.
- `ECHO lleno> E:\H10R1\LLENO\NUEVO.TXT`: the directory grows by one cluster
  (Spec SG, 4.6; D-352, 9). The host checks the bytes of `NUEVO.TXT`, that the
  second cluster of `LLENO` holds only its entry, and that the first one is
  equal to the one before the boot. Until R4 of Spec SG the session gave error
  82 there (D-339, 5, replaced by D-352).
- `ECHO x | H10KID r s2.interno > E:\NOPIPE.TXT`: the error of S1 for an
  internal command in a pipe; the host checks that `NOPIPE.TXT` does not
  exist, and the session asks `TYPE` for it.
- `H10KID env sh.eco H10VAR | PIPES H eco > E:\ECO.TXT`, with a value of
  `H10VAR` of 42 different characters. `PIPES.EXE` copies what it reads
  from handle 0 (up to 78 bytes) to handle 1 after `O:`, and writes the
  count on handle 2. The line of `H10KID`, with its CR LF, has 71 bytes:
  `ECO.TXT` must hold `O:` and that line, and the transcript `E:71`.

`SH2.TXT` must equal `esperado/SH2.TXT` byte for byte, and `ECO.TXT`
`esperado/ECO.TXT`.

**Boot 1, S4** (Spec H10SH, section 7). `S4.TXT`, the file commands of 0.2 in
`E:\H10F`: `DEL`, `REN`, `MD` and `RD` with their other names, the errors that a
script can cause (2, 3, 5, 16, 18, 32, 87 and 251), the question of `DEL` with
`N` and with `Y`, and a directory of 200 files. The same script is for the
ArcaOS session of R3. `SH4.TXT` must equal `esperado/SH4.TXT`, written before
the first run from the errors of section 5 of Spec SG; it is not a transcript
of ArcaOS yet.

**Boot 2, S3.** `S3.TXT`: `TYPE` and `DIR` of `E:\SAL.TXT`, `E:\KID.TXT`
(written by S1) and `E:\ECO.TXT` (written by S2), and of what S4 left in
`E:\H10F`. `SH3.TXT` must equal
`esperado/SH3.TXT`, and the three files read from the image must have the
expected bytes and be equal to those after boot 1.

**Boot 3, S5** (Spec H10SH, 5; I-20). `S5.TXT` on the full disk: a new file in
the full `SUBF` gives 82, by `ECHO` and by `TYPE`; `MD` gives 82 there and 112 in
the root; an output without space gives `H10SH: write: error 112`; an append that
fits in the last cluster works; and a deleted entry is a place again. The same
script is for R3, after `H10VOL.EXE`. `SH5.TXT` must equal `esperado/SH5.TXT`,
byte by byte the transcript of ArcaOS (Spec H10SH, R3). Written before the first run, it had 112
for `MD SUBF\SUB`, which the promoter approved to correct.

After `S5`, `H10T.EXE` itself asks for `DosOpen` with an initial size, in the full `SUBF` and in the
root, with the calls and the sizes of `H10CB.EXE`. That program ran in ArcaOS and cannot run here,
because it asks `DosQueryFSInfo` for the free units. `scripts/h10t.py cb` compares every other field
with `CB1.TXT` of ArcaOS, without an accepted difference.

The host then checks `SUBF`, `HOLGURA.TXT`, `L000.DAT` and the free clusters.

After each boot, `scripts/h10t.py imagen` runs the host checker of
`test/comprobador/` on the image, and checks the SHA-256 of `H10SH.EXE` and, in boots 1 and 2, of
both `H10KID.EXE`, `G1\H10DA.DLL` and `SESION.TXT` read from it.
`test/host/test_h10t_contraste.py` tests the checks on the outputs of R1
and on the expected files: a changed line, a missing line, an extra line
and a changed byte of `ECO.TXT` fail.

## Limits

`EXIT` and the end of the interpreter: `H10T.EXE` ends after the last
session, and nothing starts another program (section 9, a limitation of
this stage). Ctrl+C is not tested here: handle 0 is a file (section 5).
