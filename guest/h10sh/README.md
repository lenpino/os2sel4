# H10SH: the command interpreter of H10

Spec H10, R1; D-328, D-336, D-337, D-341.

`H10SH.EXE` is an ordinary 32-bit LX program that uses only public
DOSCALLS APIs. R1 builds its first version and runs it in ArcaOS; no image
of os2sel4 takes it yet (H10e will).

| File | Content |
| --- | --- |
| `h10sh.c` | The interpreter |
| `h10sh.lnk` | Its imports by ordinal, with the rows of `docs/fuentes.md` |
| `h10rt.c` | `H10RT.EXE`: an empty `main` with the same runtime, whose imports are those of the runtime start-up |

## Build

`scripts/guest.sh` compiles it with the Open Watcom of `toolchain.lock`
and its single-threaded C runtime (`wcc386 -bt=os2 -s -ox`, `wlink system
os2v2`). It writes `out/guest/H10SH.EXE`, the linker map `H10SH.map`, the
import dump `H10SH.imports.txt`, and `H10RT.EXE`.

The inventory of D-328 is `scripts/h10_inventory.py`, run in the container:

```
python3 scripts/h10_inventory.py out/guest/H10SH.EXE out/guest/H10RT.EXE guest/h10sh/h10sh.lnk DIR
```

It compares the imports given by `out/tools/lxdump` and by `wdump`, and
writes each import with its origin, its kind in `api/*.toml` and the stage
of H10 that needs it. The output of R1 is in
`docs/investigacion/h10/2026-12-17-r1/inventario/`.

## Behaviour

- **Prompt:** `[X:\dir]`, from `DosQueryCurrentDisk` and
  `DosQueryCurrentDir`.
- **Input:** `DosRead` on handle 0 with a 512-byte buffer. Lines end at LF;
  CR is dropped. When handle 0 is not a character device
  (`DosQueryHType`), the interpreter writes each command after the prompt,
  so that `H10SH < SESION.TXT` leaves a transcript. The end of the data
  ends the interpreter.
- **Internal commands (D-337, 2):** `CD` (`CHDIR`, `CD..`, `CD\`) and `X:`;
  `DIR` (normal files and directories, 64 entries per `DosFindFirst` or
  `DosFindNext` call); `TYPE`; `ECHO`; `SET` (list, one variable, assign,
  delete with an empty value; names in upper case); `VER`; `EXIT`.
- **External programs (D-337, 3):** a name without `.` gets `.EXE`. A name
  with `\`, `/` or `:` is used as given. Otherwise `DosSearchPath` with
  `SEARCH_CUR_DIRECTORY` looks in the current directory and then in the
  `PATH` of the interpreter's own environment. A relative result is made
  full with the current directory. `DosExecPgm` gets the full name, the
  interpreter's environment in `pEnv`, and `EXEC_ASYNCRESULT`.
  `DosWaitChild` then waits for the program. A nonzero `codeTerminate` is
  reported on handle 2.
- **Redirection:** `<`, `>` and `>>`, for internal and external commands.
  Handles 0 and 1 are saved with `DosDupHandle`, marked
  `OPEN_FLAGS_NOINHERIT`, and restored after the command.
- **Pipe (D-337, 4):** one `|` between two external programs. The ends are
  made with `DosCreatePipe` and marked `OPEN_FLAGS_NOINHERIT`. They reach
  the writer as handle 1 and the reader as handle 0. An internal command
  in a pipe, a second `|`, or a redirection that conflicts with the pipe
  is an error on handle 2.
- **Ctrl+C (provisional until U1 is observed):** thread 1 registers an
  exception handler and calls `DosSetSignalExceptionFocus(SIG_SETFOCUS)`.
  On `XCPT_SIGNAL_INTR` or `XCPT_SIGNAL_BREAK`, the handler acknowledges
  the signal. If a program runs, the handler ends its process tree with
  `DosKillProcess`. At the prompt, a new prompt is shown.
