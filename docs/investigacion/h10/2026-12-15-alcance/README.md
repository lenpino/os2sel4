# H10 — Scope proposal: the command interpreter

- Date: 15 December 2026. Author: architect (design chat).
- Status: **proposal under review**. It is not the spec and records no
  decision. Q1 to Q10 need the promoter's answer.
- Repository: `da3ed80` (H9 closed `60df37b`; maintenance after H9 closed
  `da3ed80`).

## 1. Context consulted

- **Knowledge mechanism** (`knowledge/query/context.py`): `preparar` with
  S12, D-101, D-254, D-255 and D-256 answered; H10, D-287, D-303, D-327 and
  D-328 are outside the pilot, without known coverage. Package:
  `out/contexto-h10-2026-12-15/` (not versioned). The originals were read.
- **Originals:** D-106, D-149, D-254 (4), D-280, D-286 to D-291, D-301,
  D-303, D-310, D-318, D-327, D-328 and D-333 (8); Spec H9, «Dependencias
  hacia H10» (F1 to F9) and «Requisitos previos de H10»; the report of the
  maintenance after H9 (`docs/investigacion/mant-h9/README.md`).
- **Corpus (MCP `os2-library`, index `68d49150…`):** `os2powerpc/APIREF.INF`
  `toc:1592` names `CMD.EXE` as the default command processor of a non-DOS
  session. No PPC document describes the semantics of an interpreter beyond
  that. [UNK] Nothing else was searched yet: R0 of H10 does it (Q4).

## 2. What H10 has to deliver

The road map H9 → H10 → Developer Preview (Spec H9, «Dependencias hacia
H10»). H10 gives os2sel4 an interactive OS/2 command interpreter: a prompt
on the console, a small set of commands, programs started from the disk,
redirection and pipes, and Ctrl+C that interrupts the program in the
foreground. The interpreter is a 32-bit LX program of the project, built
with the Open Watcom of `toolchain.lock`, using only public OS/2 APIs, and
the same binary runs in ArcaOS and in os2sel4 (D-328). It is not `CMD.EXE`.

## 3. Starting point

| Piece | Today | H10 needs | F |
| --- | --- | --- | --- |
| Loader | EXE and DLL only from the bootfs (`D:`) | EXE from `E:`; DLL along a `LIBPATH` | F1, F2 |
| Current directory and drive | Fixed in `C:\`; `DosQueryCurrentDir/Disk` provisional; `DosSetCurrentDir`, `DosSetDefaultDisk` absent | Per process, inherited by the child | F3 |
| Paths | The facade refuses any separator | Paths with subdirectories (Q5) | F4 |
| Enumeration | `DosFindFirst/Next/Close` provisional | Enumeration of a directory | F5 |
| Console input | `io.read` on the console is `NOT_SUPPORTED` | `DosRead` on standard input, line mode | F6 |
| Device names | Only `C:`, `D:`, `E:` | At least `CON` and `NUL` if the interpreter uses them (Q8) | F7 |
| Ctrl+C | The character 0x03 (D-310) | `XCPT_SIGNAL` to the process with the focus (D-327) | F8 |
| Other APIs | Unknown | The inventory of the binary (D-328) | F9 |
| Disk in the images | Only in the test images (D-333, 8) | In the image of the interpreter (Q9) | — |
| Prerequisites | BUG-013, BUG-014, BUG-016 fixed (`da3ed80`) | Pending checks: `codeResult` after BUG-014 (H10d); `KbdGetStatus` on PS/2 (H10e, if used) | — |

## 4. Model

```
 console (VGA + PS/2, or COM1)
      │ DosRead (line mode, H10c)      Ctrl+C → XCPT_SIGNAL to the focus (H10d)
 H10SH.EXE  (the project's interpreter; same binary in ArcaOS, D-328)
      │ internal commands: CD, DIR, TYPE, ECHO, SET, VER, EXIT (Q2)
      │ DosExecPgm + DosWaitChild; redirection < > and | (existing pipes)
 os2 personality: cwd and default drive per process (H10b)
      │
 loader: EXE from E:, DLL along LIBPATH (H10a)
      │
 files ─ LFS (paths, H10b) ─ fat16.c (subdirectories, Q5)

 oracle: the same H10SH.EXE in ArcaOS, the same scripted session, transcripts contrasted
```

## 5. Questions

| Id | Question | Options (recommendation first) |
| --- | --- | --- |
| Q1 | Closing criterion of H10 | (a) In B, with the disk in the image: the interpreter starts at boot, and a scripted session runs `VER`, `CD`, `DIR`, `TYPE`, `SET`, an external program from `E:`, a redirection to a file and a pipe, and Ctrl+C interrupts a running program; the same binary and session in ArcaOS give the same transcript, except recorded expected differences; in A, the same session without the parts that need PS/2. (b) Only B. |
| Q2 | Internal commands | (a) `CD` (and `X:` to change drive), `DIR`, `TYPE`, `ECHO`, `SET`, `VER`, `EXIT`, plus external programs, `<`, `>`, `>>` and `|`. No batch files, no `MD`/`RD`/`DEL`/`COPY` in H10. (b) Also batch files (`.CMD`). (c) Also `MD`, `DEL` and `COPY`. |
| Q3 | Stages | (a) Keep the preliminary order approved on 9 December (D-327, 3): R0 research; H10a loader from disk; H10b directories and paths; H10c `DosRead` on the console; H10d Ctrl+C; H10e the interpreter. Each stage with its own stop, rounds and `ci.sh --run`. (b) Build the interpreter first (H10e) on what exists and add each capability after. |
| Q4 | R0 (research, no product code) | (a) One R0 for all of H10: the semantics of Ctrl+C (D-327, 2), of `DosRead` on the console in line mode, of the current directory per process and of `DosFindFirst` at the level H10 uses, from the corpus (guide E7) and one ArcaOS session; the inventory of D-328 on a first build of the interpreter; and the slack probe of D-334 (16) in the same session. (b) Research inside each stage. |
| Q5 | Subdirectories | (a) Paths with subdirectories for lookup, read, enumeration and creation of files inside existing directories, in the LFS and in `fat16.c`; creating and removing directories (`DosCreateDir`, `DosDeleteDir`) stays out, and the interpreter does not import them. (b) Root only: `CD` only to `\`. (c) Full directories, `MD` and `RD` included. |
| Q6 | `LIBPATH` and the search of programs | (a) `LIBPATH` and the initial `PATH` fixed in the configuration of the image (`servers.toml`), not from a `CONFIG.SYS`; the search of EXE follows the existing rules (D-291) extended to disk paths. (b) Parse a minimal `CONFIG.SYS` from `C:`. |
| Q7 | Console input (H10c) | (a) `DosRead` on standard input in the line mode observed in ArcaOS (echo, backspace, Enter, the terminator and `pcbActual` observed, not decided in advance); the interpreter reads its commands with `DosRead`. (b) The interpreter reads with `KbdStringIn`/`KbdCharIn` and `DosRead` on the console stays out. |
| Q8 | Device names | (a) Only the ones the inventory of D-328 shows (expected `NUL` for `> NUL`, maybe `CON`), each with its own row and observation. (b) A general device namespace. |
| Q9 | Disk in the images | (a) A new image `h10` (B) and `h10n` (A) with the disk, as the test images of H9; the integration of the disk into the general images (D-333, 8) stays a separate change, decided at the closing of H10 or before the Developer Preview. (b) Integrate the disk into every image at the start of H10. |
| Q10 | Pending checks and limits | (a) The `codeResult` of BUG-014 is checked in H10d; `KbdGetStatus` in H10e only if the inventory shows it; the rest of D-106 (other signals, Must Complete) stays out; no pager, no boot from disk, no HPFS/JFS. (b) Widen H10 with more of D-106. |

## 6. Proposed rounds

| Round | Content | Stop |
| --- | --- | --- |
| R0 | This proposal | Review |
| R1 (research) | Q4: corpus and one ArcaOS session; first build of the interpreter and its inventory (D-328) | Review; decisions per stage |
| H10a | Loader from disk (EXE from `E:`, DLL along `LIBPATH`) | Review, `ci.sh --run` |
| H10b | Current directory and drive per process; paths with subdirectories; enumeration | Review, `ci.sh --run` |
| H10c | `DosRead` on the console | Review, `ci.sh --run` |
| H10d | Ctrl+C as `XCPT_SIGNAL` (D-327) | Review, `ci.sh --run` |
| H10e | The interpreter, the scripted session, the contrast with ArcaOS | Closing of H10 (D-293) |

## 7. Out of scope

The rest of D-106; batch files and file-management commands if Q2 (a);
creating and removing directories if Q5 (a); `CONFIG.SYS` if Q6 (a); boot
from disk; pager (D-19); extended attributes; other file systems; the
integration of the disk into the general images if Q9 (a); the technical
debt that does not block H10 (D-334, 16).

## 8. Uncertainties

| Id | Topic | Closed by |
| --- | --- | --- |
| U1 | To which process Ctrl+C goes and what happens without a handler (D-327, 2) | R1 |
| U2 | Line mode of `DosRead` on the console: echo, editing keys, terminator, `pcbActual` | R1 |
| U3 | Whether the runtime start-up of Open Watcom imports APIs that os2sel4 lacks (D-328, 2) | R1 inventory |
| U4 | Device names the interpreter needs | R1 inventory |
| U5 | How the current directory is inherited and reported (`DosQueryCurrentDir` format) | R1 |
| U6 | The slack of the last cluster on a full volume (D-334, 16) | R1 ArcaOS session, if feasible |
