# H10SH: the command interpreter of H10

Spec H10, R1; Spec H10SH; D-328, D-336, D-337, D-341, D-355.

`H10SH.EXE` is an ordinary 32-bit LX program that uses only public
DOSCALLS APIs. The version is 0.2. The images `h10`, `h10t` and `h10ds`
take it and check its SHA-256, which is written once, as `H10SH_SHA` of
`scripts/h10t.py`. Its host tests are in `test/h10sh/`.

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
of H10 that needs it. The output for 0.1 is in
`docs/investigacion/h10/2026-12-17-r1/inventario/`, and the one for 0.2 in
`docs/investigacion/h10sh/2026-12-30-r1/inventario/`.

## Behaviour

- **Prompt:** `[X:\dir]`, from `DosQueryCurrentDisk` and
  `DosQueryCurrentDir`.
- **Input:** `DosRead` on handle 0 with a 512-byte buffer. Lines end at LF;
  CR is dropped. When handle 0 is not a character device
  (`DosQueryHType`), the interpreter writes each command after the prompt,
  so that `H10SH < SESION.TXT` leaves a transcript. The end of the data
  ends the interpreter. A line of more than 512 bytes gives
  `H10SH: line too long`, and nothing of it runs. If `DosRead` fails, the
  interpreter says it and ends, and a part of a line does not run.
- **Internal commands (D-337, 2):** `CD` (`CHDIR`, `CD..`, `CD\`) and `X:`;
  `DIR` (normal files and directories, 64 entries per `DosFindFirst` or
  `DosFindNext` call); `TYPE`; `ECHO`; `SET` (list, one variable, assign,
  delete with an empty value; names in upper case); `VER`; `EXIT`.
- **File commands (Spec H10SH, 4.1 to 4.4):** `DEL` (`ERASE`), `REN`
  (`RENAME`), `MD` (`MKDIR`) and `RD` (`RMDIR`). The number of words is
  exact; any other gives 87 without a call. `DEL` accepts a pattern, touches
  only normal files, goes on after 5, 32 and 206, and asks `(Y/N)?` when the
  last part is `*` or `*.*`. It asks before it opens the redirections of the
  command, so an `N` leaves nothing changed. `REN` builds the target with the
  directory of the first name. A first name that ends in a separator or `:`
  gives 87, and so does a name whose whole last component is `.` or `..`;
  `A.` and `..A` are ordinary names.
- **Refused arguments (criterion 6):** the arguments of an internal command
  are checked before its redirections are applied, so a refused command makes
  and empties no file.
- **Output (4.6):** a write that fails, or that writes nothing, stops the
  command, and `H10SH: write: error N` appears after the redirection ends.
  0 bytes without an error are reported as 112. After a partial write, a
  Ctrl+C stops the output of a command before the next call. The prompt, the
  echo and what goes to handle 2 are always finished.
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
- **Ctrl+C (4.5):** thread 1 registers an exception handler and calls
  `DosSetSignalExceptionFocus(SIG_SETFOCUS)`. On `XCPT_SIGNAL_INTR` or
  `XCPT_SIGNAL_BREAK`, the handler acknowledges the signal, sets a flag, and
  ends with `DosKillProcess` the process trees whose PID it knows. `TYPE`,
  `DIR`, `SET`, `DEL` and every command that writes stop before their next
  call and say `H10SH: interrupted`. A program that was starting is ended as
  soon as its PID is known. At the prompt, a new prompt is shown. In a script,
  the lines after the interrupted command run.
