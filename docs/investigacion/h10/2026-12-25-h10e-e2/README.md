# H10e, round e2: the image h10, test-h10ds and the closing run before the demonstration

Spec H10, H10e (sections 3, 5, 7, 8, 9 and 10, and «Precisions of round e2»);
D-350. Round e2, authorized by the promoter on 25 December 2026 (`8ad500b`).
H10 is **not** closed: the architect reviews the addition of 26 December 2026
(section 14) and then records the closing.

**Changes of 26 December 2026.** After the demonstration by hand, authorized by
the promoter on that day, this report gained section 14. The summary, the table
of criteria of section 10, item 7 of section 11 and section 12 were updated, and
`test/h10/imagen/README.md` was corrected (section 14.4). Nothing else changed;
the limit of section 8 of H10e stays as it was.

**Summary.** The image `h10` and its automatic test pass at the first run, and
the three endings of the demonstration by hand behave as asked. `test-h10ds`
passes 111 of 111 checks on the final code, and the inventory of `H10SH.EXE`
shows no import that is absent or provisional. `scripts/ci.sh --run` is green at
the first attempt; against the baseline, six files differ, all in categories
known from the closing of e1. No condition to stop was met.

**Summary of the demonstration (26 December 2026).** The promoter did the 14
steps of the list in three runs by hand, all recorded as «completa» and with no
finding of the host checker. Every step but step 2 has a screen capture, a COM2
line or a file on the disk, or a confirmation of the promoter; step 2 has none
of them (section 14.2). No attempt showed a failure of os2sel4. The list of the
README had one error, the count of `DIR` in step 4, and two steps whose wording
led to attempts that the list did not intend.

Labels: [OBS] observed in this round, with its file; [DOC] read in a document
of the project; [INF] inferred; [UNK] not known.

## 1. Commits

| Commit | Content |
| --- | --- |
| `1777a45` | Step 1: the image `h10` |
| `8e6e34e` | Step 2: sequence, expected files and the test of `h10`, before the first run |
| `160f9c6` | Step 3: tests of the end of the demonstration by hand |
| `8fa8caf` | Step 4: the automatic part of `h10` in `scripts/ci.sh` |
| `2eea225` | Step 8: this report and its evidence |
| The commit of the addition | 26 December 2026: the demonstration by hand (section 14) and the README of the image |

## 2. Step 0: baseline and disk

- [OBS] `out/baseline-H10-e2/` is a copy of `out/ci` of the green closing run
  of e1, on `ab803c8` plus the change committed as `3a08827`. How it was
  checked is in `evidencia/baseline-commit.txt`: its `resumen.txt` is equal to
  `ci-resumen.txt` of the closing of e1; the 184 SHA-256 of
  `cierre-sha256.txt` of e1 verify with `shasum -c`; no file of `out/ci` is
  newer than `resumen.txt`; and outside `docs/` nothing changed between
  `3a08827` and `8ad500b`.
- [OBS] Free disk before the round: 40 GB. Before the closing run: 35 GB.
  Nothing was deleted. No VM of VirtualBox or of VMware Fusion was running
  before the first run of `h10`, before `test-h10ds` and before the closing
  run (`VBoxManage list runningvms`, `vmrun list`).

## 3. Step 1: the image `h10`

The image is described in `test/h10/imagen/README.md`. It is in
`test/h10/imagen/`, because `test/h10/` already holds the probes of R1.

- [OBS] Servers: the production ones, `os2` and the monitor. `console` has
  the VGA screen and the PS/2 keyboard and no COM1, as `h8i`
  (`CONSOLA_PS2`, `CONSOLA_SIN_COM1`). `files` has the ATA backend and the
  volume `disk`, as `h10t`. No test option is defined: no
  `CONSOLA_REGISTRO_TECLAS`. `OS2_ESTADISTICAS` stays, as in every image that
  builds `os2` (I-7).
- [OBS] Letters: `servers.toml` gives no `drives`, so the letters are those of
  D-288. The generated table gives `ram` for C:, `bootfs` for D: and `disk`
  for E: (`out/gen-h10/roottask/gen_boot_table.c`).
- [OBS] The startup list is `H10SH.EXE` alone, with the environment
  `PATH=D:\;E:\`.
- [OBS] `H10SH.EXE` in the CPIO of the build has SHA-256
  `1d8a36c5bc235995b15035f2f2ae2216fee265e084334a2d7688bade29817c17`, the
  binary of D-350 (1). `scripts/test-h10.sh` checks it before each boot
  (`evidencia/paso2/h10-intento1/cpio.txt`).
- [OBS] The disk is made from the template of H9 and adds `H10KID.EXE`,
  `H10AUNO.EXE`, `H10ADLL.DLL`, `H10ADOS.EXE`, `PIPES.EXE` and `HOLA.TXT`
  (31 bytes). Each file is checked by its SHA-256 when the disk is made
  (`evidencia/paso2/h10-intento1/disco.txt`).
- [OBS] The README says that when the interpreter ends nothing starts another
  one, as a limitation of this stage and not a decision on the architecture
  (section 9).
- [OBS] `scripts/ci.sh` before the commit: the first attempt failed in
  `test-host` (`evidencia/paso1/ci-intento1.txt`). The test of BUG-015
  rejected two pipes into `grep -q` in `scripts/test-h10.sh`: the wait for the
  VNC port and the wait for the release of the VM. I changed the first to read
  `netstat` into a variable, and the second to the reviewed form
  `vmrun list | grep -qF "$VMX"`. The second attempt was green
  (`evidencia/paso1/ci-intento2.txt`).

## 4. Step 2: the automatic part, `scripts/test-h10.sh B`

The sequence (`test/h10/imagen/secuencia.txt`) and the expected files
(`test/h10/imagen/esperado/`) were committed in `8e6e34e`, before the first
run.

**Sequence, expected and obtained.** One line per command. «Children» is the
number of processes that COM2 must show starting and ending.

| # | Keys | Children | Expected | Obtained |
| --- | --- | --- | --- | --- |
| 1 | `VER > E:\V.TXT` | 0 | `V.TXT`: `H10SH 0.1 (os2sel4 H10 R1), OS/2 version 20.45`, 48 bytes | Equal |
| 2 | `H10KID dir h10.bx`, Backspace, `s > E:\B.TXT` | 1 | `B.TXT`: the probe `h10.bs`, `disk=3`, `dir_c=""`, `dir_e=""`, six lines, 165 bytes | Equal |
| 3 | `TYPE E:\HOLA.TXT > E:\T.TXT` | 0 | `T.TXT`: the 31 bytes of `HOLA.TXT` | Equal |
| 4 | `H10ADOS segundo programa > E:\A.TXT` | 1 | `A.TXT`: `modulo="E:\x5CH10ADOS.EXE"` and `args="segundo programa"`, 102 bytes | Equal |
| 5 | `H10KID env h10.eco PATH \| PIPES H eco > E:\P.TXT` | 2 | `P.TXT`: `O:S0 H10KID.h10.eco kid_env="D:\x5C;E:\x5C"`, 45 bytes | Equal |
| 6 | `EXIT` | 0 | End of `H10SH.EXE` with code 0, and no process after it | Equal |

What each line shows:

- Line 2 shows the Backspace, because the probe name in `B.TXT` is `h10.bs`
  and not `h10.bxs`. It also shows that the child starts in `C:\`, the
  current directory of the interpreter: `disk=3` and `dir_c=""`.
- Line 4 runs `H10ADOS` by its name alone, with `C:\` current. The program is
  only on `E:`, so only `PATH=D:\;E:\` finds it. COM2 has
  `os2: execpgm /disk/H10ADOS.EXE`, and `A.TXT` gives the module
  `E:\H10ADOS.EXE`.
- Line 5 is a pipe between two programs. The child receives the `PATH` of the
  interpreter, and `PIPES.EXE` writes the line that it read with the prefix
  `O:`.

**Attempts.**

1. [OBS] `out/corridas/h10/2026-12-25T214704-B`, on `8e6e34e`: exit code 0 and
   no line «FALLA» (`evidencia/paso2/h10-intento1/salida.txt`). This is the
   only attempt before the closing run.
2. [OBS] In the closing run, `out/corridas/h10/2026-12-25T233843-B`, on
   `8fa8caf`: the same result. The five files and the SHA-256 of the disk
   before and after are the same as in attempt 1
   (`evidencia/cierre/h10/`).

**Synchronization by COM2.** [OBS] The keys of each line were sent only
after the COM2 line that the previous line needs:

- the start, `os2: exec H10SH.EXE pid=1`;
- after each external command, the `os2: execpgm` of each child with
  `padre=1`, and then its `os2: fin`. For the pipe, both starts
  (`pid=4` and `pid=5`) and both ends;
- after `EXIT`, `os2: fin pid=1 motivo=exit codigo=0`.

The internal commands `VER` and `TYPE` write nothing on COM2. An external
command follows each of them, and no two internal commands come one after the
other; `scripts/h10.py` refuses a sequence that breaks this rule. The times
are in `evidencia/paso2/h10-intento1/teclas.txt`: the session took 16.9 s from
the start of the interpreter. No time limit was reached, and no wait or log
was added.

**Order of the sequence.** [INF] The instructions list `TYPE` after the pipe
and before `EXIT`. `EXIT` is internal too, so `TYPE` there would be followed by
another internal command, and COM2 would not show that `TYPE` was read before
`EXIT`. I moved `TYPE` before `H10ADOS`. The set of commands is the same.

**Keys.** [OBS] The keyboard of the VM is the US layout of
`lib/consola/arch/x86_64/set1.c`. `scripts/h10.py` sends `>`, `|` and `:` as
Shift with the key that gives them on that layout, and `\` as its own key.
Nothing was added to `console`.

**VNC.** [OBS] Before the first key, the script waits for the port 5973 and
checks that it listens only on 127.0.0.1
(`evidencia/paso2/h10-intento1/vnc-escucha.txt`). By the code of the script,
if the port listens on another address, it powers the VM off and fails; that
case did not happen.

**After the run, with the VM off.** [OBS]

- The host checker on the image: 0 findings, 15 files, 0 directories.
- FAT1 equals FAT2.
- The five files are equal to `test/h10/imagen/esperado/` byte for byte.
- The ten files of the root that existed before the run are unchanged, and no
  other entry is in the root.
- SHA-256 of the disk: before `34f98063…37b89e8e`, after `cd77b540…55f2e8ec`
  (`sha256-disco.txt`).

**Captures.** [OBS] `pantalla-primer-externo.png` was taken after the first
external command. It shows the two first lines, with `h10.bs` after the
Backspace, and the prompt `[C:\]`. `pantalla-tras-exit.png` was taken after
the end of `H10SH.EXE`. It shows `EXIT` and the cursor on the next line, with
no prompt.

**Test of the checks.** [OBS] `test/host/test_h10_contraste.py`, 13 tests,
passes in `test-host`. Each of these makes the check fail: a changed byte; a
missing file; an extra file in the root; a changed file of the disk; a
finding of the host checker (a free cluster marked as used in both FATs); an
end of `H10SH.EXE` with another code; no end; a process that starts after the
end. It also tests the rule of the internal commands and the US keys.
`test-host` ran 488 Python tests instead of the 475 of the baseline.

## 5. Step 3: the demonstration by hand, `scripts/test-h10.sh B --manual`

The procedure, the list in the order of the promoter with the exact expected
results and a column «Observed», and the keys of the US keyboard are in
`test/h10/imagen/README.md`.

- [OBS] It refuses to start without a terminal. It uses the image of the last
  automatic run with exit code 0, or the run that `H10_CORRIDA` names, and
  does not rebuild it. It checks the SHA-256 of `kernel.elf32`,
  `roottask.elf` and `os2sel4.iso` of `out/B-h10/` against that run, and does
  not start if they differ (`evidencia/paso3/no-empieza.txt`).
- By the code of the script, if `vmrun list` shows a VM of `out/B-h10/` or
  `out/corridas/h10/`, it warns and does not start, and it does not power that
  VM off. [UNK] I did not test this case with a VM running.
- [OBS] Each demonstration has its own folder,
  `out/corridas/h10/<date and time>-B-manual/`, with its VM, its new disk,
  COM2, the captures and the summary.
- [OBS] There is no time limit. After step 14, the promoter presses Enter in
  the terminal. If COM2 has the end of `H10SH.EXE`, the state is «completa».
  Otherwise the script warns and asks for a confirmation, and the state is
  «incompleta». Ctrl+C in the terminal powers off only that VM and records
  «interrumpida». In all cases it takes a final capture, powers the VM off,
  runs the host checker on the disk and writes the summary with the path of
  the folder.

**Tests of the ending, without the demonstration.** `scripts/h10_prueba_manual.py`
runs `--manual` in a pseudo-terminal, without a window, with the folder named
`<date and time>-B-prueba-<case>`. Its runs used the image of the attempt 1 of
section 4.

| Case | What the test did | State recorded | Exit code of the script | Host checker |
| --- | --- | --- | --- | --- |
| completa | `EXIT` by VNC, waited for the end in COM2, then Enter | completa | 0 | 0 findings |
| incompleta | No key; Enter, then `s` to the confirmation | incompleta | 1 | 0 findings |
| interrumpida | No key; Ctrl+C in the terminal | interrumpida | 130 | 0 findings |

[OBS] The terminals and summaries are in `evidencia/paso3/<case>/`. After the
three tests, `vmrun list` showed no VM running, and the files of `out/B-h10/`
and of the folder of the automatic run kept their dates.

The demonstration was not done, and nothing here says that it was.

## 6. Step 4: `scripts/ci.sh`

[OBS] `h10` entered `VARIANTS_B` and `TESTS_B`, with the comment of the
exception of D-350 (5). `run-B` needs the image of `h10`, so it also entered
`build-B`, as `h10t` did in e1. `h10ds` and the demonstration by hand stay out.
`scripts/ci.sh` was green before the commit (`evidencia/paso4/ci-salida.txt`).

## 7. Step 5: `test-h10ds`

[OBS] `scripts/build.sh B h10ds` rebuilt the image on `8fa8caf`
(`evidencia/h10ds/build.txt`). `H10SH.EXE` kept its SHA-256.
`scripts/test-h10ds.sh B`, `out/corridas/h10ds/2026-12-25T223009-B`: exit code
0, **111 of 111 checks**, 0 failures, and no line «estado no declarado», «sin
respuesta válida», «banco de lecturas lleno» or «banco de esperas de teclado
lleno» in COM2 (`evidencia/h10ds/salida.txt`, `comprobacion.txt`). There is no
new difference with ArcaOS.

## 8. Step 7: inventory of `H10SH.EXE` (criterion 8)

The method is that of D-328 (2): `tools/lxdump` against `api/`, and `wdump`
as cross-check (D-74).

- [OBS] The binary is the same: SHA-256 `1d8a36c5…29817c17`
  (`evidencia/inventario/sha256.txt`).
- [OBS] The dump of `tools/lxdump` is byte for byte equal to that of R1
  (`docs/investigacion/h10/2026-12-17-r1/inventario/lxdump.txt`). The dump of
  `wdump -q -f -p` is byte for byte equal to that of R1 too.
- [OBS] `evidencia/inventario/inventario.py` reads the imports of the dump of
  `lxdump` and the import ordinals of the fixups of `wdump`. Both give the
  same 28 imports of `DOSCALLS`. It looks each one up in the current
  `api/doscalls.toml` (`comparacion.txt`):

| Kind in `api/` | Count | Imports |
| --- | --- | --- |
| remote | 20 | 220, 221, 224, 234, 235, 239, 256, 257, 260, 263, 273, 275, 280, 281, 282, 283, 299, 304, 348, 418 |
| local | 8 | 228, 255, 264, 265, 274, 354, 355, 378 |
| absent | 0 | — |
| provisional | 0 | — |

- [DOC] In R1, three imports were absent (`DosSetDefaultDisk`,
  `DosSearchPath`, `DosSetCurrentDir`) and five were provisional
  (`DosFindClose`, `DosFindFirst`, `DosFindNext`, `DosQueryCurrentDir`,
  `DosQueryCurrentDisk`). All eight have an entry now, remote or local.

**No path for the interpreter.** [OBS] `evidencia/inventario/sin-trato-especial.txt`
records how it was checked:

- `grep -rniI h10sh` finds nothing in `servers/`, `monitor/`, `lib/`,
  `roottask/`, `guest/doscalls/`, `guest/nls/`, `idl/`, `api/` or
  `tools/stubgen/`.
- In the code generated for `h10`, the only occurrence is the name in the
  startup list of `gen_boot_table.c`.
- `diff -r out/gen-h10t out/gen-h10` gives only the console of VGA and PS/2
  instead of COM1, the startup list (`H10T.EXE` against `H10SH.EXE`), the
  environment `PATH=D:\;E:\`, and `ram` instead of `disk` for C:.
- `DOSCALLS.DLL` and `NLS.DLL` have the same SHA-256 in the CPIO of `h10` and
  of `h10t`. The servers do not, because their generated tables differ, as
  listed above. [INF] The name of the program reaches `os2` only as a datum
  of the startup list, the same path as `H10T.EXE` in `h10t`.

## 9. Step 6: the closing run

- [OBS] `scripts/ci.sh --run` on `8fa8caf`, with no change outside the
  commits: green at the first attempt, from 22:36:46 to 23:39:16 of 25
  December 2026 (`evidencia/cierre/ci-salida.txt`, `ci-resumen.txt`).
  `test-host` ran 509 Python tests of `tools/stubgen` and 488 of
  `test/host`, all green.
- [OBS] Late waits: five warnings, all of class `irq_tardia`: `B-h10cn`
  (`edad_ms` 12 407), `B-h10dc` (12 623), twice `B-s12n` (11 671) and
  `B-s6b` (12 726). The closing run of e1 had six: the same ones and one in
  `B-h7`. None was in `h10`. I-8 was not reopened, and nothing was changed for
  it.
- [OBS] `scripts/compare-baseline.py out/baseline-H10-e2/serial
  out/ci/serial`: 122 files, 116 equal after the rules and 6 differ
  (`evidencia/cierre/baseline-veredictos.txt`, one verdict per file). The
  SHA-256 of the whole output (`out/h10e-e2/cierre-baseline.txt`, not
  versioned) is `571fac6eb0012c6a07623785d0989498aad0db294a1e299e8389044af535f02c`.
  The excerpts of the differences are in `evidencia/cierre/baseline-dif.txt`.
  All six are categories known from the closings of I-8 and e1:
  - `A-h9a.com2.log` and `B-h9a.com2.log`: cycles of `H9A medida` and the
    `id` of the boot.
  - `B-h6b.com2.log`: the `ns=` of `monitor: ldt cerrojo`.
  - `B-h6bk.com2.log`: the time stamp bytes of `VIOKBD.car_*`. The output of
    `compare-baseline.py` shows only the first lines of this difference.
  - `B-h10c.com1.log`: the last bytes of `info` of `a2.key` and `a3.key`, and
    the `ms=` values of `H10LEE`.
  - `B-h10de.com1.log`: the last bytes of `info` of the key `k3b`.
- [OBS] `A-h6s.com1.log` differed in the closing of e1 and is equal now.
- [OBS] `h10t` in the closing run, `out/corridas/h10t/2026-12-25T233756-B`:
  exit code 0. S1, S2 and S3 are byte for byte equal to those of the closing
  of e1, and S1 differs from `SH.TXT` of R1 in the same three lines. The disk
  has the same SHA-256 before and after each boot as in e1
  (`evidencia/cierre/h10t/`).
- [OBS] The three files of `h10` (`B-h10.com1.log`, which is empty,
  `B-h10.com2.log` and `B-h10.vmware.log`) are new and
  have no counterpart in the baseline. Every file of the baseline has its
  counterpart. [INF] `B-h10.com1.log` is empty because `console` does not use
  COM1 in this image (`CONSOLA_SIN_COM1`) and the interpreter writes to the
  screen.
- [OBS] SHA-256 of the binaries: `evidencia/cierre-sha256.txt`, in the format
  of e1. It holds 36 values for the 18 images of A, 141 values for the 47
  images of B (`kernel.elf32`, `roottask.elf` and `os2sel4.iso`), and 10
  binaries of the guest used by `h10t` and `h10`. The binaries of the images
  were modified between 22:50:22 and 22:58:16, within the run
  (`cierre-sha256-tiempos.txt`).
- [OBS] Of the 184 values that also exist in the list of e1, 138 are equal:
  every `kernel.elf32`, every `roottask.elf` and the 10 binaries of the guest.
  The 46 `os2sel4.iso` of B differ. [INF] As in e1, the ISO holds a date. The
  three values of `B-h10` are new.
- [OBS] The image of `out/B-h10/` verifies with `shasum -c` against
  `sha256.txt` of the run of the closing. That run is now the last automatic
  run with exit code 0, so `--manual` uses it.
- [OBS] Free disk after the closing run: 27 GB. Nothing was deleted.

## 10. Criteria of H10

The column «Evidence» names the file and the commit. «Missing» is what is
still needed before the criterion has its evidence.

| # | Criterion | Evidence | Missing |
| --- | --- | --- | --- |
| 1 | Same session, same binary | [OBS] S1 of `h10t` against `SH.TXT` of R1, three lines that E1 and E3 cover: `docs/investigacion/h10/2026-12-25-h10e-e1/evidencia/cierre/h10t/s1-diferencias.txt` (`a7ccc38`); again in the closing of e2 (section 9). `SH.TXT`: `docs/investigacion/h10/2026-12-17-r1/arcaos/salida/` (`8e0a6cc`) | Nothing |
| 2 | Two programs from `E:`, arguments, environment, handles | [OBS] S1 and S2 of e1 (`a7ccc38`); `h10a` (`docs/investigacion/h10/2026-12-18-h10a/`, `c12daee`); line 4 of `h10` (`evidencia/paso2/`) | Nothing |
| 3 | `SET PATH=` | [OBS] S1 of e1 (`sh.path`, `sh.path2`, `sh.env`, `a7ccc38`); `h10b` (`67f2e89`); in `h10`, without `SET`, the `PATH` of the startup list finds `H10ADOS` and reaches the child of the pipe (lines 4 and 5) | Nothing |
| 4 | Drive and directory of the parent; independence | [OBS] S1 (`sh.actual`) and S2 of e1 (`a7ccc38`); `h10b` (`67f2e89`); line 2 of `h10` (`disk=3`, `dir_c=""`) | Nothing |
| 5 | Redirected file after a reboot; host checker | [OBS] S3 of e1 and the host checker after both boots (`a7ccc38`); the host checker on every disk that `h10` wrote in e2 (sections 4 and 5). See the limit below | Nothing for the criterion as changed by D-350 (3) |
| 6 | Pipe and end of the data | [OBS] S1 and S2 (`sh.eco`) of e1 (`a7ccc38`); line 5 of `h10`; `PIPES.EXE` in `h7`; `test/pipes` | Nothing |
| 7 | Ctrl+C | [OBS] `test-h10ds`, 111 of 111 on the final code (section 7); steps 11 and 12 of the demonstration, runs 1 and 2 (section 14); R1 and the second session of ArcaOS (`docs/investigacion/h10/2026-12-24-h10d-d3/`, `eebfb7b`) | Nothing: the part on the screen was seen in the demonstration, steps 11 and 12 (section 14). Updated on 26 December 2026 |
| 8 | Inventory; no path for the interpreter | [OBS] Section 8 (`evidencia/inventario/`) | Nothing |
| 9 | Native client in A and B | [OBS] `test-h10bn`, `test-h10cn` and `test-h10dn` in A and B, in the closing run of e2 (section 9) | Nothing |
| 10 | Explicit failures | [OBS] S2 of e1: the internal command in a pipe and the creation in a full subdirectory fail, and the host saw no change (`a7ccc38`) | Nothing |
| 11 | COM1 of the existing images | [OBS] Comparison with the baseline (section 9) | Nothing new: the six differences are of the categories of the closings of I-8 and e1, for the review of the promoter |

What waited for the demonstration, as the precisions of round e2 say, and
where it stands since 26 December 2026:

- criterion 7, its part on the screen: seen in steps 11 and 12 (section 14).
  Its contrast with ArcaOS is `h10ds`;
- without a number, a person uses the console with the screen and the keyboard
  (D-336, 1): met. The promoter did the 14 steps in the window of the VM in
  VMware Fusion, with the keyboard (section 14);
- without a number, what the screen shows after `EXIT` (section 9 of H10e):
  met. After `EXIT` the screen keeps the line `[E:\]EXIT` and the cursor on
  the next line, with no prompt (run 2, capture of the promoter and capture of
  the script).

**Limit of section 8 of H10e, repeated without change.** ArcaOS has not
checked a volume written by the interpreter, nor one written after `1c1554f`.
The host checker is of the project, and it can share a wrong reading of the
format with `fat16.c`.

## 11. Decisions of interpretation, for the review

1. **Folder of the image.** `test/h10/imagen/`, because `test/h10/` holds the
   probes of R1.
2. **Order of the sequence.** `TYPE` moved before `H10ADOS` (section 4).
3. **Line with Backspace.** It runs `H10KID dir`, so that the result also
   shows the current directory of the child.
4. **Variables for the tests of the ending.** `H10_ETIQUETA` names the folder
   and `H10_VENTANA=0` starts the VM without a window. They exist only for
   `scripts/h10_prueba_manual.py`; the promoter does not need them.
5. **Image of the demonstration.** The last automatic run of `h10` with exit
   code 0, unless `H10_CORRIDA` names another. After the closing run, that is
   the run of the closing (section 9).
6. **Wait for the VNC port.** The script polls `netstat` until the port
   listens, with a limit of 60 s that only makes it fail. It does not use the
   fixed pause of `scripts/test-h8i.sh`.
7. **Expected `DIR` of the demonstration.** The dates of the files of the
   template in step 4 of the README are those of their directory entries,
   read from the image. **Updated on 26 December 2026:** the expectation was
   wrong. It listed `EA DATA. SF` and gave 10 files and 50960 bytes. `DIR`
   showed 9 files and 46864 bytes, without `EA DATA. SF`, and the dates of
   the nine lines that it showed are those of the expectation (section 14.4).

## 12. What was not checked

- [UNK] No new session of ArcaOS was made, by D-350 (3).
- [UNK] Until 26 December 2026 this item said that the demonstration by hand
  was not done. It was done on 25 and 26 December 2026 (section 14). Step 2
  has no record of its own (section 14.2).
- [UNK] Run 1 of the demonstration has no final capture of the script, and
  what caused it is not shown (section 14.3).
- [UNK] The case of another VM of `h10` running was not tested (section 5).
- [UNK] The static analysis was not extended to the programs of Open Watcom,
  as the instructions say.
- The three defects of `H10SH.EXE` of I-15 were neither reproduced nor
  corrected.

## 13. Evidence

`evidencia/` holds `baseline-commit.txt`; `paso1/` (the build of `h10` and both
attempts of `ci.sh`); `paso2/h10-intento1/` (the output, keys, COM2, captures,
summary, SHA-256 and the five files read from the image); `paso3/` (the three
tests of the ending and the refusals to start); `paso4/` (`ci.sh`); `h10ds/`
(the build, output, checks and COM2 of `test-h10ds`); `inventario/` (the dumps
of `lxdump` and `wdump`, the comparison with `api/`, its script and the check
of the servers); `cierre/` (the closing run); `demostracion/` (the three runs
by hand: summary, COM2, SHA-256, commit, address of VNC, the captures of the
script and of the promoter, and for run 1 an excerpt of `vmware.log`;
`capturas-sha256.txt` gives the SHA-256 of each capture). The disks and the
folders `vm` of the runs are not versioned; they stay in `out/corridas/h10/`.

## 14. The demonstration by hand

Added on 26 December 2026, authorized by the promoter on that day. Only
documentation: `scripts/ci.sh` was not repeated and the image was not rebuilt.

### 14.1 The runs

The promoter ran `scripts/test-h10.sh B --manual` three times. [OBS] Each run
used the image of the closing run, `out/corridas/h10/2026-12-25T233843-B`: the
three SHA-256 of `out/B-h10/` in its `sha256.txt` are those of the closing.
The VNC server listened only on 127.0.0.1:5974. The code was `2eea225`.

| Run | Folder in `out/corridas/h10/` | State | Host checker | Disk after |
| --- | --- | --- | --- | --- |
| 1 | `2026-12-25T234608-B-manual` | completa | 0 findings, 11 files | Changed: `DEMO.TXT` added |
| 2 | `2026-12-26T093614-B-manual` | completa | 0 findings, 10 files | Unchanged |
| 3 | `2026-12-26T094352-B-manual` | completa | 0 findings, 10 files | Unchanged |

[OBS] In the three runs COM2 has `os2: fin pid=1 motivo=exit codigo=0` of
`H10SH.EXE`, and no process starts after it. The disk of run 1 holds
`DEMO.TXT` with the 8 bytes `prueba` CR LF. The other files of its root are
those of before the run.

### 14.2 The 14 steps

Three sources are kept apart. «Screen» is a capture: of the promoter (P) or of
the script (S). «COM2 or disk» is a line of COM2 or a file read from the disk
after the run. «Promoter» is what the promoter confirmed. A dash means that the
source has nothing for the step.

| Step | Run | What was seen | Screen | COM2 or disk | Promoter |
| --- | --- | --- | --- | --- | --- |
| 1 | 1, 2, 3 | The prompt `[C:\]` | S: `pantalla-inicio.png` of each run | `os2: exec H10SH.EXE pid=1` | — |
| 2 | — | Not recorded | — | — (internal command) | — |
| 3 | 1 | `hola` | — | — (internal command) | Confirmed, to a direct question |
| 4 | 3 | `[E:\]`, then 9 files and `9 file(s) 46864 bytes, 0 dir(s)` | P: `corrida3-pasos-4-5-7.png`; S: `pantalla-final.png` of run 3 | — (internal commands) | — |
| 5 | 3 | `Hello from E:` and `H10e, round e2` | P: `corrida3-pasos-4-5-7.png` | — (internal command) | — |
| 6 | 1 | `args="uno dos"` | — | `os2: execpgm /disk/h10ados.EXE pid=2`, end with code 0 | Confirmed, to a direct question |
| 7 | 3 | `S0 H10KID.demo.env kid_env="hola"`, after two attempts | P: `corrida3-pasos-4-5-7.png`; S: `pantalla-final.png` of run 3 | One child, `H10KID.EXE` `pid=2`, code 7 | See below |
| 8 | 1 | `prueba` | — | `E:\DEMO.TXT`: `prueba` CR LF | Confirmed, to a direct question |
| 9 | 1, then 2 | Run 1: the whole test of `PIPES.EXE`. Run 2: `O:S0 H10KID.demo.eco kid_env="hola"` and `E:35` | P: `corrida1-pasos-9-a-13.png`, `corrida2-pasos-9-12-13-14.png`; S: `pantalla-final.png` of run 2 | Run 1: pids 5 and 6, and `PIPES.EXE` `pid=7 padre=6`. Run 2: pids 2 and 3 | — |
| 10 | 1 | `H10SH: cannot find noexiste: error 2`, then the prompt | P: `corrida1-pasos-9-a-13.png` | — (no process) | — |
| 11 | 1 | A new prompt `[E:\]` on the next line, without a message | P: `corrida1-pasos-9-a-13.png` | `os2: senal tecla cuenta=1 sesion=0 efectos=2`, `os2: senal entregar pid=1 tipo=1`; no process ends | — |
| 12 | 1, then 2 | `ESPERANDO: pulse Ctrl+C una vez`, then `H10SH: program ended, codeTerminate=3 codeResult=0` and the prompt | P: both captures; S: `pantalla-final.png` of run 2 | Run 1: `pid=8`, `os2: fin pid=8 motivo=kill`. Run 2: `pid=4`, `os2: fin pid=4 motivo=kill` | — |
| 13 | 2 | `H10SH 0.1 (os2sel4 H10 R1), OS/2 version 20.45` | P: `corrida2-pasos-9-12-13-14.png`; S: `pantalla-final.png` of run 2 | — (internal command) | — |
| 14 | 2 | `[E:\]EXIT`, the cursor on the next line, no prompt | P: `corrida2-pasos-9-12-13-14.png` | `os2: fin pid=1 motivo=exit codigo=0`, no process after it | — |

What each step needs to be read correctly:

- **Step 2.** [UNK] No capture shows the `VER` of step 2, `VER` writes nothing
  on COM2, and the promoter gave no confirmation of it. The same command gave
  the expected line in step 13 of runs 1 and 2 (captures of the promoter) and
  in the automatic part (`V.TXT`, section 4).
- **Step 3.** [OBS] There is no capture. The promoter confirmed `hola` in
  run 1.
- **Step 4.** [OBS] `DIR` showed 9 files and 46864 bytes. The list said 10
  files and 50960 bytes. The error was in the list: it counted
  `EA DATA. SF`, which `DIR` does not show (section 14.4). The capture of run 2
  also shows the prompt `[E:\]` after `e:`.
- **Step 6.** [OBS] There is no capture. The promoter confirmed
  `args="uno dos"` in run 1. COM2 of run 1 has the start and the end, with
  code 0, of `H10ADOS.EXE`.
- **Step 7.** [OBS] In run 3, the first two attempts put both commands on one
  line: `SET H10VAR=hola H10KID env demo.env H10VAR`, then
  `SET H10VAR=hola H10KID env demo.env`. `SET` kept the rest of the line as
  the value. After each attempt, `H10VAR` typed alone gave
  `H10SH: cannot find H10VAR: error 2`, which is correct: no program has that
  name. With the commands on two lines, the child gave `kid_env="hola"`. After
  that, `H10VAR` typed alone once more gave the same error 2. In the words of
  the promoter at that moment: «creo que el paso 7 no funciono». The result was
  the correct one; the wording of the list led to the confusion.
- **Step 8.** [OBS] There is no capture. The promoter confirmed `prueba` in
  run 1, and the disk of run 1 holds `DEMO.TXT` with `prueba`.
- **Step 9.** [OBS] In run 1 `PIPES.EXE` ran its whole test: the capture shows
  its last lines (`PIPES.grande`, `PIPES.tabla_llena`, `PIPES.cap_*`), and COM2
  shows that it started another `PIPES.EXE` as its child. COM2 also shows the
  name typed in lower case, `/disk/pipes.EXE`. [INF] It did not receive
  `H eco` with the upper case `H`. In run 2 the step gave `kid_env="hola"` and
  `E:35`.
- **Step 10.** [OBS] The name was typed in lower case, `noexiste`; the error
  names it so.
- **Step 11.** [OBS] Run 1. The capture shows a prompt with nothing after it,
  then a new prompt. COM2 has the key and the delivery of the signal to the
  interpreter, and no process starts or ends.
- **Step 12.** [OBS] In run 1 the word `bucle` was missing:
  `h10kid sig demo.bucle nada`. The program wrote `kid_handler=0`. [INF] By the
  code of `H10KID`, it waited for the keyboard, with a handler. Ctrl+C ended it
  with `codeTerminate=3`, and the interpreter went on. In run 2 the step was
  done as in the list, with the loop and without a handler, and gave the same
  result.
- **Step 13.** [OBS] Run 2. Run 1 also shows `ver` and its line after step 12.
- **Step 14.** [OBS] Run 2. Runs 1 and 3 also ended with `EXIT`: COM2 has the
  end of `H10SH.EXE` with code 0, and the final capture of run 3 shows `exit`.

[OBS] In run 1, COM2 has two more children of the interpreter between steps 6
and 9: `h10kid.EXE` with `pid=3` and with `pid=4`, each ending with code 7.
[UNK] No capture or confirmation says which commands they were.

No attempt was left out, and none showed a failure of os2sel4.

### 14.3 Run 1 has no final capture

[OBS] The folder of run 1 has `pantalla-inicio.png` and no
`pantalla-final.png`. Its `vm/vmware.log` shows (excerpt in
`evidencia/demostracion/corrida1/vmware-extracto.txt`; the times of the log are
UTC, three hours ahead of the local times of the files):

- the VNC server started on 127.0.0.1:5974, and one VNC connection opened and
  closed at 23:46:21 local time, the time of `pantalla-inicio.png`. No other
  VNC connection follows;
- at 00:07:34 local time on 26 December, a suspend through VIX automation:
  `VMAutomation_SuspendImpl: SoftSuspend failed`, then `SUSPEND: Start suspend`
  and `Checkpointed`; at 00:07:36, `VMX exit (0)`. The folder `vm` keeps the
  suspended state (`.vmss` and `.vmem`).

[OBS] The last write of `serial.log` is at 00:04:32 local time.
`serial-sin-cr.log`, `sha256-disco.txt` and `resumen.txt` were written at
09:36:01 to 09:36:03 on 26 December, eleven seconds before the folder of run 2.
[UNK] Who asked for the suspend, and why there is no final capture, is not
shown. The captures of the promoter cover steps 9 to 13 of run 1.

### 14.4 Corrections to `test/h10/imagen/README.md`

Made on 26 December 2026, documentation only:

- `DIR` shows 9 files and 46864 bytes, without `EA DATA. SF`. The README said
  that `DosFindFirst` of os2sel4 does not leave out hidden and system files.
  [DOC] It returns them only when asked (`OS2FIND_ASKED` in
  `lib/os2name/os2find.c`), and `H10SH.EXE` asks only for `FILE_DIRECTORY`
  (`guest/h10sh/h10sh.c`). [OBS] In R1, in ArcaOS, `H10FIND.c.dirs`, with the
  same attribute, returned neither `B1.DAT` (hidden) nor `S1.SYS` (system);
  `H10FIND.c.raiz` returned `EA DATA. SF` because it asked for 0x37
  (`docs/investigacion/h10/2026-12-17-r1/arcaos/salida/FIND.TXT`).
- Each command of steps 4, 7 and 8 is on its own line, with Enter after each.
- The key `=` is in the table of the US keyboard.
- The list warns that `H eco` and the name `H10VAR` go in upper case, and that
  `bucle` is typed twice in step 12.
- The column «Observed» stays empty; what was observed is here.
