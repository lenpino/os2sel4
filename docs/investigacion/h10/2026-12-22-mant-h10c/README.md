# Maintenance after H10c: the H10c tests in ci.sh, I-12, D-203 and I-11

Summary: the four items are done, one commit each. The closing
`scripts/ci.sh --run` is green on its first attempt. Against the baseline,
COM1 changes only in the three lines of `h10a` that D-203 changes, and
every other difference is one already explained by the report of H10c.
The new contrast image `h10mx` agrees with ArcaOS in every case that it
runs.

- Spec H10, «Maintenance after H10c»; `docs/incidencias.md`, I-11 and I-12;
  D-203 with its precisions of 21 and 22 December 2026 (`f7d515e`).
- Date: 22 December 2026. Code: `3299ed8` (item 1), `6d61df7` (item 2,
  I-12), `81ecaaa` (item 4, I-11), `49a13ed` (item 3, D-203), and the
  commit of this report.
- Baseline: `out/baseline-H10-mant-h10c/`, taken at `c4e4792`, before any
  change. `c4e4792` and `f7d515e` only add documentation to `bb62f07`, so
  the code of the baseline is the code that `bb62f07` approved. The user
  accepted this baseline in their answers of 22 December 2026.
- Status: **to review**.
- Labels: **[OBS]** is observed, with the path of the evidence; **[DOC]** is
  documentation or a decision; **[INF]** is what I infer; **[UNK]** is what
  I do not know.

## 1. Evidence

All paths are relative to `evidencia/` unless they start with `out/`.

| Path | Content |
| --- | --- |
| `baseline-ci-resumen.txt` | The green baseline run, `ci.sh --run` (`out/baseline-H10-mant-h10c/`) |
| `baseline-intento1-ci-resumen.txt` | The failed first attempt of the baseline, `ci.sh --run --limpio` (`out/baseline-H10-mant-h10c/intento1/`) |
| `ci-run-resumen.txt` | The closing `ci.sh --run` (copy of `out/ci/` in `out/ci-mant-h10c-cierre/`) |
| `baseline-resumen.txt` | Every serial file of the closing against the baseline (`scripts/compare-baseline.py`, long lines cut at 300 characters) |
| `p1-*.txt` | Item 1: `ci.sh` and the three tests run before its commit |
| `p2-*.txt` | Item 2: `ci.sh` and the eight tests run before its commit |
| `p4-i11-detector.sh`, `p4-antes-6d61df7.txt`, `p4-despues-81ecaaa.txt`, `p4-ci.txt` | Item 4: the demonstration and its two outputs |
| `p3-ci-intento1.txt`, `p3-ci.txt` | Item 3: the failed and the green `ci.sh` before its commit |
| `p3-h10mx-*-resumen.txt`, `p3-h10mx-contraste.txt` | Item 3: the four runs of `h10mx` and the contrast of the last one |
| `p3-test-h10a-antes-de-191.txt` | Item 3: the run of `h10a` that showed the expectation of `malo` |
| `cierre-h10a-resumen.txt` | The checks of `h10a` inside the closing run, `out/corridas/h10a/2026-12-22T122915-B` |

## 2. Baseline

[OBS] Attempt 1, `ci.sh --run --limpio` at `c4e4792`, failed in `run-A`
after 75 s. `test-h6s` in A reported «consola: espera del transmisor
agotada en text.write_cells us=10000» and «H6S FALLA text.write_cells
0xd» (`baseline-intento1-ci-resumen.txt`). The steps before it passed:
`test-host` 209 s, `build-A` 322 s, `build-B` 800 s, `analisis` 762 s.

[INF] The machine was loaded: the load average was about 12 to 13 during
the run. The fault is the known intermittent one of `test-h6s` under load,
not a change of the code, because attempt 2 ran the same builds green.

[OBS] Attempt 2, `ci.sh --run` on the same clean builds, was green:
`test-host` 153 s, `build-A` 179 s, `build-B` 423 s, `analisis` 721 s,
`run-A` 153 s, `run-B` 1044 s (`baseline-ci-resumen.txt`). It printed the
usual warnings «medida tarde» in `B-h7` (one) and `B-s12n` (two).

## 3. Item 1: test-h10c and test-h10cn in ci.sh --run

[OBS] `3299ed8` adds `h10cn` to the builds and tests of A, and `h10c` and
`h10cn` to those of B. The header comment of `scripts/ci.sh` names the
exception, as it does for `test-h10b` and `test-h10bn`. The comments of
`scripts/test-h10c.sh`, `scripts/test-h10cn.sh` and both READMEs now say
that `ci.sh --run` runs them.

[OBS] Before the commit, `ci.sh` gave `ci: OK` (`p1-ci.txt`).
`test-h10cn A` passed 12 of 12 checks, `test-h10c B` 243 of 243, and
`test-h10cn B` 12 of 12. The keys went by QMP in A and by the VNC of the VM
on 127.0.0.1 in B.

[OBS] A failed attempt of my own: the first launch of these three tests
returned 127 without running them. My shell loop used `set -- $t` under
zsh, which does not split words. I ran the same loop again under bash.

## 4. Item 2: I-12, the console declares the input

[OBS] `6d61df7` makes `io.query` and `console.query` of the console give
`0x7` (characters, output and input, D-60). The map of `pAttr` of
`DosQueryHType` in `api/doscalls.toml` takes 7 to 0x8083 instead of 3. The
other rows do not change.

[OBS] Only the four expectations that I-12 authorizes change:
`tools/stubgen/tests/test_contenido.py` (`(0x8083, 7)`),
`test/s7/s7test.c` and `test/s8/s8native.c` (flags `0x7`), and
`test/host/test_doscalls.c`. The case 13 of the last one now checks the
generated map one row per case: file 0 to 0, console 7 to 0x8083, read end
of a pipe 4 to 3, write end 2 to 5, and 3, 1, 5 and 6 as invalid values,
which leave the output untouched.

[OBS] I corrected the comments that said that the console has only
characters and output (`servers/console/console.c`,
`servers/console/README.md`, `api/doscalls.toml`). `docs/specs/S6b.md`
still says «caracteres y salida, `0x3`»; I did not change it, because a
spec records its own time.

[OBS] Before the commit, `ci.sh` gave `ci: OK`, and `test-s7` and `test-s8`
in A and B, and `test-s10p`, `test-h7`, `test-h7b` and `test-h6bk` in B,
gave 0 (`p2-*.txt`). In B, the lines of `DosQueryHType` of those runs are
identical to those of the baseline: the console gives type 1 and 0x8083
(`S10P remapeo` and `VIOKBD.htype1`), a file 0 and 0 (`HERENCIA`), and the
ends of a pipe 3 and 5 (`PIPES.crear r_attr` and `w_attr`). The closing
run of `h10mx` checks the same four values again (section 6.4).

## 5. Item 4: I-11, test-s10p judges complete lines

[OBS] `81ecaaa` makes the failure detector of `scripts/test-s10p.sh` read
COM2 through a function `completas`, which keeps only the lines that end
in LF, as `scripts/test-s10a.sh` does. No timeout changes.

[OBS] The demonstration, `p4-i11-detector.sh REV`, takes the detector of
`scripts/test-s10p.sh` at the commit REV and runs it alone, without a
boot. The COM2 log it feeds is made of the six «servidor listo» lines,
«S10P caso 1 OK», and a last line cut on purpose after «monitor: p»,
without its LF. That is the line of I-11.

- At `6d61df7`, before the change, the detector reports «monitor: p» and
  the script exits with 1 (`p4-antes-6d61df7.txt`).
- At `81ecaaa` it reports nothing. As a control, the script then completes
  the cut line as an excluded «monitor: paginación ...» line and adds a
  complete line «monitor: x». The detector reports «monitor: x», so it
  still judges complete lines (`p4-despues-81ecaaa.txt`).

[OBS] A failed attempt of my own, before the evidence above: my first
control appended «\nmonitor: x». That completed the cut line as
«monitor: p», which is itself a failure line, so the control failed for
the wrong reason. I changed the control as described.

[OBS] Before the commit, `ci.sh` gave `ci: OK` (`p4-ci.txt`), and
`test-s10p B` with this detector gave 0 (`p2-test-s10p-B.txt`).

## 6. Item 3: D-203, the search and the load of an EXE

### 6.1 What changed

[OBS] `49a13ed`, following D-203 and its precisions of 21 and 22 December
2026, and the three rules that the user approved:

- The search of the EXE (`lib/os2exec/busqueda.c`) goes on after a
  candidate that is not a file. If no candidate is a file, it gives 21
  [PROV] with the full path of the first candidate that failed by the
  device (`files.exists` with `IO_ERROR` or `CORRUPT`). Otherwise it gives
  the reason of the first candidate, with the name as given: 2, 3 (no
  directory), 5 (a directory), 15 (no volume) or 206 (a wildcard).
- The load (`lib/os2exec/registro.c`) gives 193 for a file that starts
  with MZ, LX or NE or has 0 or 1 byte, and 191 for another of 2 bytes or
  more. It gives 21 when `files.hold` or `files.read` give `IO_ERROR` or
  `CORRUPT`, for an EXE or a DLL. Memory stays at 8. Another status of
  `files.read` is not a device and stays at 8, as before.
- A directory in place of a DLL counts as not found: the search goes on
  to the next `LIBPATH` entry and gives 2 if none is left. Any other
  failure of `files.hold` in `LIBPATH` still ends the search.
- `pObjname` is the full path for an EXE with 191, 193, 21 and 32, and the
  module name without extension for a DLL, also with 191, 193, 21 and 32.
  `servers/os2/os2.c` keeps `cbObjname - 1` bytes and a zero, and writes
  nothing with `cbObjname` 0.
- COM2 names the operation, the status and the path of a 21, for example
  «os2: execpgm falla apiret=21 files.read IO_ERROR E:\FALLA.EXE».
  `IO_ERROR` and `CORRUPT` stay distinct there.
- An EXE once chosen whose load fails ends the call, and no other
  candidate runs. [OBS] The code already behaved so: the search returns
  the first file it finds, and the load does not search again. I added
  tests, not a mechanism.
- `idl/os2/os2proc.toml` declares the new APIRETs of `os2proc.exec_pgm`,
  and `api/errors.toml` adds 21 (`ERROR_NOT_READY`) and 191
  (`ERROR_INVALID_EXE_SIGNATURE`), with a new row in `docs/fuentes.md`.

[DOC] The new row of `docs/fuentes.md` cites `cp1.inf`: «21
ERROR_NOT_READY» in the return codes of `DosRequestVDD` (`toc:1469`), and
«191 ERROR_INVALID_EXE_SIGNATURE» in those of `DosLoadModule`
(`toc:1065`) and `DosExecPgm` (`toc:454`). The text of those nodes is
suspect and unverified. The values were also observed in ArcaOS: 191 in
`EXE2.TXT` (x3, x10), and 21 in `EXE3.TXT` (d1, d1c, d2).

[OBS] A design change during the work: my first patch added an input
`objname_max` to `os2proc.exec_pgm`, so that `os2` would know
`cbObjname`. The generated demultiplexer already passes it as the
capacity of the segment of `pObjname` (`objname_cap`, at most 264), so I
removed the field. The IDL keeps its inputs, and the textual tests of
stubgen (`test_h7r2.py`) do not change.

### 6.2 Expectations that changed

I listed the first three to the user before I changed them. The fourth
appeared during the verification of the commit, and I added it then.

1. `test/os2exec/test_arranque.c`: `Q:\HIJOS.EXE` gives 15, not 2. A
   drive without a volume gives 15 (precision of 21 December 2026).
2. `test/os2exec/test_arranque.c`: the `is_exe` of `MALO.EXE` is 1, not 0.
   Every failure of the EXE now sets it, because `pObjname` carries its
   full path with 191, 193 and 21.
3. `tools/stubgen/tests/test_contenido.py`: the errors of
   `os2proc.exec_pgm` add 3, 5, 15, 206, 191 and 21.
4. `scripts/h10a_comprobar.py`: `malo` gives 191, not 193. `MALO.EXE` is
   the text «os2sel4 H10a: MALO.EXE no es un modulo LX», which starts with
   neither MZ, LX nor NE. I also updated its comment, `test/h10a/README.md`
   and the header comment of `test/h10a/h10a.c`. [OBS] `H10A.EXE` keeps
   its SHA-256: after the build, only the two new binaries of
   `out/s0/h10mx/` differ from the 184 binaries recorded before item 3.

[OBS] In COM2 and COM1 of `h10a`, `falla` now gives 21 with
`pObjname` «E:\FALLA.EXE», not 8 with an empty `pObjname`.
`scripts/h10a_comprobar.py` accepts any nonzero value there, so that
expectation does not change.

### 6.3 Host tests

[OBS] `test/os2exec/test_arranque.c` has two new tests over the fake
device of `test/os2exec/falso.c`, which gains directories, missing
directories, failures of `files.exists` and any status for `files.hold`.

- `busqueda_razones`: a directory with the name of the program in the
  current directory and the file in `PATH` runs the one of `PATH`; without
  the file in `PATH`, 5; a wildcard, 206, without a query; 15 and 3; a
  device failure in a `PATH` entry runs the file of a later entry, and
  without it gives 21 with the path and the status (`IO_ERROR`,
  `CORRUPT`) of the first candidate that failed so.
- `fallas_d203`: 193 and 191 by the first bytes, for an EXE and a DLL; a
  directory in place of a DLL; `IO_ERROR` and `CORRUPT` in `files.hold`
  and `files.read`, for the EXE and a DLL (21 and its line of COM2); 32 on
  a DLL with the module name; another status of `files.read` gives 8; the
  cut of the line of COM2; no hold is left after every failure.

[OBS] **Tested only in the host:** the failures of `files.exists`, the
failures of `files.hold`, and the status `CORRUPT`, in the search and in
the load. B cannot provoke them: the image injects only a refused read of
a sector (`OS2_FILES_FALLA_LECTURA`, `servers/files/disco.c`), which gives
`files.read IO_ERROR`.

### 6.4 The contrast image h10mx (B)

[DOC] `h10mx` is a new image of B, not run by `ci.sh` (item 1 is the only
change to `ci.sh`). It has the servers of `h10b` with the injected read
failure of `h10a`. `H10MX.EXE` runs from the bootfs with
`PATH=C:\H10MX\BIN` (`test/h10mx/README.md`).

[OBS] The probes are `H10EXE2.EXE`, the binary of the first session, and
`H10EXE3M.EXE`, the unchanged source of `H10EXE3.EXE` built for os2sel4.
os2sel4 has neither `DosError` nor `DosLoadModule`, and `h10exe3.c` calls
them only in its mode «a». The build renames both with macros to
substitutes that are never called (`test/h10mx/sustituto.c`).

[OBS] The last run, `out/corridas/h10mx/2026-12-22T112443-B`
(`p3-h10mx-contraste.txt`):

- Of the 60 cases of the two probes, 9 are contrasted without
  differences, 40 are contrasted with differences of the classes
  `entorno` or `basura`, and 11 are not contrasted. In every contrasted
  case `exec_rc`, `fail` and `fail_len` are those of ArcaOS. That covers
  191 (x3, x10), 193 (x4, x5, y1 to y9, z2 to z5), 2 for a directory in
  place of a DLL (z1), 3, 15, 206, 32 on a DLL with its name (x9, x9b),
  the cuts of `cbObjname` (x11, k1 to k6), and 5 for a directory as the
  EXE (x12).
- The 11 cases that are not contrasted: the two `cabecera`, two `prep`
  (`DosCreateDir` is provisional; the disk has the directories
  beforehand), and the seven parts of mode «a» (x13, d1, d1b, d1c, d2 and
  two `fin_a`), which the image does not run.
- The differences of class `basura`: on a failure ArcaOS writes into
  `RESULTCODES` (0 or 0xFFE0 in `codeTerminate`; 0xA1D0, 0xFFFF or 0x1518
  in `codeResult`), and os2sel4 does not write it unless the call returns
  0 (D-203).
- The 40 fixed values of `H10MX.EXE` are the expected ones: `d.path` runs
  `C:\H10MX\BIN\PROG.EXE`; without `PATH`, 5 with «PROG.EXE»; a wildcard,
  206; `m` 193, `l` 21 and `w` 32, each with the full path. After each of
  the three, an open of the file for writing gives 0, so no hold is left.
  `PROG.EXE` of `PATH` (`H10KID.EXE`) runs only in `d.path`.
- `DosQueryHType` gives 1 and 0x8083 for the console, 0 and 0 for a file,
  and 2 with 3 and 5 for the ends of a pipe.
- COM2 has «os2: execpgm falla apiret=21 files.read IO_ERROR
  C:\H10MX\L\PROG.EXE».

[OBS] The failed attempts of `h10mx`, all caused by my own work:

1. `2026-12-22T104820-B` and `2026-12-22T105508-B`: COM2 stopped after
   «VTX unrestricted=1», before «S3 pool», and COM1 stayed empty for
   300 s. `roottask.elf` had 224 KB instead of about 1 MB. I had not added
   `h10mx` to the list of images of `roottask/CMakeLists.txt` that link a
   CPIO, so the root task had no servers. The second run repeated the
   first one before I found the cause.
2. `2026-12-22T110200-B`: the image ran, but the contrast found no line
   of the probes. The line pattern of `scripts/h10b_contrastar.py` takes
   letters only after «H10», and the probes are called H10EXE2 and
   H10EXE3. `scripts/h10mx_contrastar.py` now uses its own pattern;
   `h10b_contrastar.py` does not change. I wrote
   `test/h10mx/diferencias.toml` from this run's differences.
3. `2026-12-22T112443-B`: green.

[OBS] The other failed attempt of item 3: its first `ci.sh` failed in
`analisis` (`p3-ci-intento1.txt`). `scripts/check_analisis.py` analyses
every `out/build-*`, and those of `h10am`, `h10amd` and `h10bi` came from
old builds that `ci.sh` does not redo. Their generated `gen_errors.h`
lacked 21 and 191. I rebuilt the three images, and `ci.sh` gave `ci: OK`
(`p3-ci.txt`). [INF] The same will happen to any image outside `ci.sh`
whose `out/build-*` is older than a change of `api/` or `idl/`.

## 7. Closing run and comparison with the baseline

[OBS] `scripts/ci.sh --run` at `49a13ed` was green on its first attempt
(`ci-run-resumen.txt`): `test-host` 133 s, `build-A` 135 s, `build-B`
351 s, `analisis` 694 s, `arquitectura` 3 s, `run-A` 208 s, `run-B`
1400 s. It printed four warnings «medida tarde»: one in `B-h10cn`, one in
`B-h7` and two in `B-s12n`. [INF] They are the usual warnings of the
baseline; the one in `B-h10cn` is new only because `h10cn` did not run in
the baseline.

[OBS] `scripts/compare-baseline.py` compared the 106 serial files of the
baseline (`baseline-resumen.txt`). 98 are identical after the masks of the
script, and 8 differ:

- `B-h10a.com1.log`: three lines, all from item 3. `malo exec_rc` goes
  from 193 to 191, `falla exec_rc` from 8 to 21, and `falla objeto` from
  "" to «E:\FALLA.EXE».
- `B-h10a.com2.log`: the lines «execpgm falla apiret=193 LX» become
  «apiret=191 LX», and «apiret=8 files.read» become «apiret=21 files.read
  IO_ERROR E:\FALLA.EXE». The other differences are the boot lines with
  the size of the boot module, one page less in the pool of S3 and in the
  `tareas` figure of `os2: estadisticas`, and the frequency of the TSC.
- `A-h6s.com1.log` and `B-h6s.com1.log`: the shorter file is a prefix of
  the longer one (`cmp` reaches the end of the shorter one without a
  difference). In A the new capture is shorter (2840393 bytes against
  2870217), and in B it is longer (3317271 bytes against 3287447). [INF]
  It is the length of the capture of the same screen drawing, as in the
  report of H10c, section 4.2.
- `A-h9a.com2.log` and `B-h9a.com2.log`: the cycles of the reads, the
  run identifier and the frequency of the TSC.
- `B-h6b.com2.log`: the boot lines with the size of the boot module, the
  pool of S3 and the frequency of the TSC.
- `B-h6bk.com2.log`: the boot lines, the pool and `tareas`, and the time
  stamps of the keys of `VIOKBD`.

[INF] The last five are the categories that the report of H10c already
explained (its sections 4.2 and 4.3). The boot module grew by two pages
with the code of item 3, and the pool has one page less.

[OBS] The files of `A-h10cn`, `B-h10c` and `B-h10cn` are not in the
baseline, which did not run them, so `compare-baseline.py` does not
compare them. Their checks inside the closing run passed.

## 8. What I do not know

- [UNK] What ArcaOS gives for a device failure in the middle of a load.
  21 there stays provisional, as D-203 says. B observes only the injected
  refused read.
- [UNK] Whether a `CORRUPT` volume gives 21 in ArcaOS. Only the host
  tests reach that status.
- [UNK] What os2sel4 gives in the mode «a» of the probes (drive A:
  without a diskette). The images have no drive A:.

## 9. Changes outside the four items

[OBS] None in the code. `scripts/ci.sh` changes only in item 1. I did not
touch `docs/conocimiento/`, `docs/revision-bugs/`, `test/review/`,
`README.md` or `docs/assets/`, and I recorded no decision.
