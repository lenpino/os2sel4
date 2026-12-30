# H10e: the image h10

Spec H10, section H10e, sections 3, 5 and 9, and «Precisions of round e2»;
D-350 (1, 2, 4 and 5).

`h10` (B only) is the console of H10 for a person: `H10SH.EXE` 0.1 (SHA-256
version 0.2, checked against `H10SH_SHA` of `scripts/h10t.py`) on the VGA screen and the
PS/2 keyboard. It is built by `scripts/build.sh B h10` from `servers.toml` and
`CMakeLists.txt` of this directory (`test/h10/` holds the probes of H10 R1), and
run by `scripts/test-h10.sh B`, the automatic part, also from
`scripts/ci.sh --run` (D-350, 5), and by `scripts/test-h10.sh B --manual`, the
demonstration by hand.

## The image

The servers, `os2` and the monitor of production. `console` writes on the VGA
text screen and reads the PS/2 keyboard, without COM1, as `h8i`
(`CONSOLA_PS2`, `CONSOLA_SIN_COM1`); it has no `CONSOLA_REGISTRO_TECLAS` nor
any other option of a test. `files` mounts the FAT16 volume `disk` over the ATA
PIO backend, as `h10t`. `os2` is built with `OS2_ESTADISTICAS`, which every
image that builds `os2` defines today (I-7). The letters are those of D-288:
`C:` ram, `D:` bootfs, `E:` disk. `libpath` is `.` then `D:\` (D-344, 6). The
bootfs holds `DOSCALLS.DLL`, `NLS.DLL` and `H10SH.EXE`, the only program of the
startup list, with `PATH=D:\;E:\` in its environment. COM2 carries the lines of
the kernel and of the servers.

**When the interpreter ends, nothing starts another one.** After `EXIT`, or if
`H10SH.EXE` ends for any other reason, the screen stays without a prompt until
the VM is restarted. This is a limitation of this stage, not a decision on the
architecture: who starts the session, and who restarts its shell or closes the
system, stays open for a later stage (section 9; D-350, 4).

| File | Content |
| --- | --- |
| `servers.toml`, `CMakeLists.txt` | The image |
| `HOLA.TXT` | The short text file of the disk, for `TYPE` |
| `secuencia.txt` | The keys of the automatic part, one command per line |
| `esperado/` | The bytes of the files that the automatic part writes on `E:\` |

## The disk

`scripts/h10.py disco` writes a copy of the H9 template
(`test/fixtures/h9/plantilla`), checked against its SHA-256, and adds to its
root, each binary checked against its SHA-256:

| File | Source | Bytes |
| --- | --- | --- |
| `H10KID.EXE` | `out/s0/h10/`, R1 (`3ff90202…42f8a793`) | 6333 |
| `H10AUNO.EXE`, `H10ADLL.DLL` | `out/s0/h10a/`, H10a | 3217, 419 |
| `H10ADOS.EXE` | `out/s0/h10a/`, H10a | 3217 |
| `PIPES.EXE` | `out/s0/`, S0, unchanged (`d237a4af…05ad3ee2`) | 11165 |
| `HOLA.TXT` | this directory | 31 |
| `CTRLC\` | `scripts/h10.py`: `GRANDE.TXT`, and `UNO\` and `DOS\` with five files each, for Ctrl+C by hand and for `h10k` | 4194304; 7 each |

The template already holds `H9A.TXT`, `VARIOS.TXT`, `NOMBRE-L.TXT` and
`EA DATA. SF`. `DIR` does not list `EA DATA. SF`, which is hidden and system
(attribute 0x27). `DosFindFirst` of os2sel4 returns hidden and system files only
when they are asked for (`OS2FIND_ASKED` in `lib/os2name/os2find.c`), and
`H10SH.EXE` asks only for `FILE_DIRECTORY`. ArcaOS did the same in R1: with that
attribute, `H10FIND.c.dirs` returned neither `B1.DAT` (hidden) nor `S1.SYS`
(system), and `H10FIND.c.raiz` returned `EA DATA. SF` because it asked for 0x37
(`docs/investigacion/h10/2026-12-17-r1/arcaos/salida/FIND.TXT`). Corrected on
26 December 2026, after the demonstration by hand: this README said before that
`DIR` lists `EA DATA. SF`, with 10 files and 50960 bytes.

`H10AUNO.EXE` finds its DLL only with `E:\` as the current directory, because
`LIBPATH` starts with `.`.

## The automatic part

`scripts/test-h10.sh B`, without a window. The VNC server of the VM listens on
127.0.0.1:5973 only; the script checks it before the first key and otherwise
powers the VM off and fails. `scripts/h10.py teclas` types
`secuencia.txt` on the US keyboard (Shift with the base key for upper case
letters and for `>`, `|` and `:`):

| Keys | Children | What it shows |
| --- | --- | --- |
| `VER > E:\V.TXT` | 0 | `VER`, internal, into a file |
| `H10KID dir h10.bx`, Backspace, `s > E:\B.TXT` | 1 | A line corrected with Backspace; the child starts in `C:\` |
| `TYPE E:\HOLA.TXT > E:\T.TXT` | 0 | `TYPE` of a file of `E:` into another file |
| `H10ADOS segundo programa > E:\A.TXT` | 1 | `PATH`: from `C:\`, the program of `E:` by its name alone, with arguments |
| `H10KID env h10.eco PATH \| PIPES H eco > E:\P.TXT` | 2 | A pipe between two programs; its content |
| `EXIT` | — | The end of the interpreter |

**Synchronization, by COM2 only.** The keys start after `os2: exec H10SH.EXE`.
After an external command the script waits for `os2: execpgm` and `os2: fin` of
every child of `H10SH.EXE`; for the pipe, both starts and both ends, because the
first child can end before the second starts. An internal command leaves no
line, so it is always followed by an external one, whose lines prove that both
were read; two internal commands are never chained, because the queue of
`console` keeps 32 keys. After `EXIT` the script waits for `os2: fin` of
`H10SH.EXE`. The pause between keys (40 ms held, 40 ms after) is the pace of the
keyboard. A time limit only makes the run fail; it never gives the next step.
No Ctrl+C is sent to a program: without the text of the screen it could fall in
the window of S3 (I-15).

**Checks, with the VM powered off.** `H10SH.EXE` ended with code 0, and COM2
has no start of a process after that line. The SHA-256 of `H10SH.EXE` in the
CPIO of the image. The host checker of `test/comprobador/` and FAT1 equal to
FAT2. The five files of `E:\` equal to `esperado/` byte for byte; the files of
the disk unchanged; no other entry in the root. A capture of the screen after
the first external command and another after `EXIT` stay in the run, as
evidence; no program reads them. `test/host/test_h10_contraste.py` tests the
checks: a changed byte, a missing file and a finding of the host checker fail.

The run is kept in `out/corridas/h10/<date and time>-B/`.

## The demonstration by hand

Run it in a terminal of macOS:

```
scripts/test-h10.sh B --manual
```

The script does not start without a terminal. It uses the image of the last
automatic run that passed, without rebuilding it, and checks its SHA-256; if
they differ, it does not start. If another VM of `h10` is running, it says so and
does not power it off. Everything stays in
`out/corridas/h10/<date and time>-B-manual/`: the VM, COM2, a new disk, the
captures and the summary.

The window of the VM opens. Click in it to give it the keyboard; Ctrl+Command
gives the keyboard back to macOS. Follow the list below in the window. Ctrl+C is
the Control key and C, not Command.

**Ending.** After step 16 (`EXIT`), look at the screen. Then go back to the
terminal and press Enter. The script looks for the normal end of `H10SH.EXE` in
COM2 (`motivo=exit codigo=0`): if it is there, it records «completa»; if not, or
if `H10SH.EXE` ended in another way (BUG-027), it says so and asks for a
confirmation, and records «incompleta». Then it takes the last capture, powers
the VM off, runs the host checker on the disk and writes `resumen.txt`, with
the path of the folder. Ctrl+C in the terminal powers off only that VM, keeps
what was gathered and records «interrumpida». There is no time limit.

**The keyboard of the VM is the US one.** Fusion sends the position of each key,
and `console` reads it with the US table. Whatever the labels of the keyboard of
the Mac, these characters come from these keys of the US layout:

| Character | Key on the US layout |
| --- | --- |
| `\` | The key above Enter, right of `]` |
| `:` | Shift and the key right of `L` (`;`) |
| `\|` | Shift and the key of `\` |
| `<` | Shift and the key right of `M` (`,`) |
| `>` | Shift and the key left of `/` (`.`) |
| `_` | Shift and the key right of `0` (`-`) |
| `=` | The key left of Backspace, right of `-` |

**The list.** Type each command on its own line and press Enter after each
one. Where a step has more than one command, they go one after the other, each
with its Enter, never on the same line: on one line, `SET` takes the rest of
the line as the value. Type upper case where the list has it: `H eco` of
`PIPES` and the name `H10VAR`. In step 12, `bucle` is typed twice.
Press Ctrl+C only where a step says it.

The column «Observed» stays empty: what was observed is in the report of round
e2 (`docs/investigacion/h10/2026-12-25-h10e-e2/README.md`, section 14).

| Step | What to do | What must be seen | Observed |
| --- | --- | --- | --- |
| 1 | Nothing | The prompt `[C:\]` | |
| 2 | `VER` | `H10SH 0.2 (os2sel4), OS/2 version 20.45`, then `[C:\]` | |
| 3 | Type `ECHO holx`, press Backspace once, type `a`, press Enter | `hola`, then `[C:\]` | |
| 4 | `E:` and Enter; then `DIR` and Enter | The prompt `[E:\]`, then the ten lines below and `9 file(s) 46864 bytes, 1 dir(s)` | |
| 5 | `TYPE HOLA.TXT` | `Hello from E:` and `H10e, round e2` | |
| 6 | `H10ADOS uno dos` | `S0 H10A.dos modulo_rc=0`, `S0 H10A.dos modulo="E:\x5CH10ADOS.EXE"`, `S0 H10A.dos args="uno dos"` | |
| 7 | `SET H10VAR=hola` and Enter; then `H10KID env demo.env H10VAR` and Enter | `S0 H10KID.demo.env kid_env="hola"` | |
| 8 | `ECHO prueba> DEMO.TXT` and Enter; then `TYPE DEMO.TXT` and Enter | `prueba` | |
| 9 | `H10KID env demo.eco H10VAR \| PIPES H eco` | `O:S0 H10KID.demo.eco kid_env="hola"`, and on the next line `E:35` followed by the prompt `[E:\]` | |
| 10 | `NOEXISTE` | `H10SH: cannot find NOEXISTE: error 2`, then `[E:\]` | |
| 11 | Ctrl+C at the prompt | Another prompt `[E:\]` on the next line, without a message | |
| 12 | `H10KID sig demo.bucle bucle nada` (`bucle` twice); when `ESPERANDO: pulse Ctrl+C una vez` appears, Ctrl+C once, within 20 s | `H10SH: program ended, codeTerminate=3 codeResult=0`, then `[E:\]` | |
| 13 | `VER` | `H10SH 0.2 (os2sel4), OS/2 version 20.45`: the interpreter goes on | |
| 14 | `TYPE CTRLC\GRANDE.TXT`; while the numbered lines go by, Ctrl+C once | The lines stop before `LINEA 065536`, then `H10SH: interrupted` and `[E:\]` | |
| 15 | `DEL CTRLC\UNO\*`; at the question `(Y/N)?`, press `Y` without Enter, and then Ctrl+C once. Then `DIR CTRLC\UNO` and Enter | After Ctrl+C, `H10SH: interrupted` and `[E:\]`; `DIR` answers with `F0.TXT` to `F4.TXT` and `5 file(s) 35 bytes, 2 dir(s)` | |
| 16 | `EXIT` | No prompt; the screen stays so (section 9) | |

The ten lines of `DIR` in step 4, in this order (the date and time of the files
of the template come from their entries, those of the files added by
`scripts/h10.py` are those of D-325). The demonstration of 26 December 2026
showed the first nine so; `CTRLC` was added on 30 December 2026 for steps 14 and 15,
Spec H10SH, section 7):

```
2026-12-09 23:21          40 H9A.TXT
2026-12-09 23:21       22400 VARIOS.TXT
2026-12-09 23:21          42 NOMBRE-L.TXT
1980-01-01 00:00        6333 H10KID.EXE
1980-01-01 00:00        3217 H10AUNO.EXE
1980-01-01 00:00         419 H10ADLL.DLL
1980-01-01 00:00        3217 H10ADOS.EXE
1980-01-01 00:00       11165 PIPES.EXE
1980-01-01 00:00          31 HOLA.TXT
1980-01-01 00:00      <DIR>  CTRLC
```

In step 12, `H10KID` ends by itself after 20 s without a Ctrl+C, with no
message; then the step did not test Ctrl+C and must be repeated.
