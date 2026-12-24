# h10c: line input with DosRead (Spec H10, H10c)

Spec H10, H10c; D-347 (1) to (9); the provisional rules of H10c in
`docs/specs/H10.md`. B only: the image has the monitor, which needs VT-x.

The image has the servers of production. Two things differ from production:

- console reads the PS/2 keyboard (`CONSOLA_PS2`, IRQ 1, ports 0x60 and
  0x64) instead of the receiver of COM1, so that the test can send keys by
  the VNC of the VM;
- the startup list runs `H10C.EXE` from the bootfs.

console still writes on COM1, so `com1.log` holds the output of the
programs and the echo of the keys, in order.

| File | Content |
| --- | --- |
| `h10c.c` | `H10C.EXE`, the guest (built by `scripts/s0-build.sh` into `out/s0/h10c/`) |
| `servers.toml` | The servers of production with the console of this image |
| `CMakeLists.txt` | The image and its bootfs |

The bootfs holds `DOSCALLS.DLL`, `NLS.DLL`, `TEXT32.DLL` (for `KbdCharIn`),
`H10C.EXE`, `H10LEE.EXE` of R1 (`out/s0/h10/`, the binary that ran in
ArcaOS, SHA-256 in `docs/investigacion/h10/2026-12-17-r1/arcaos.md`) and
`H10SH.EXE` (`out/guest/`).

## Run

```
scripts/build.sh B h10c
scripts/test-h10c.sh B
```

`scripts/ci.sh --run` runs `scripts/test-h10c.sh` in B since the
maintenance after H10c. It starts the VM
with its VNC on 127.0.0.1 only, checks that with `netstat` before any key,
and runs `scripts/h10c.py teclas`, which waits for the marker of each case
on COM1 and then sends its keys. At the end, `scripts/h10c.py comprobar`
checks COM1. The run is kept in `out/corridas/h10c/`.

## Cases of H10C.EXE

Each case that needs keys writes «S0 H10C.<case> cb=<n>» (or `wait=1`)
before it reads; the result follows as «S0 H10C.<case> rc=… pcb=…
bytes="…"». Cases without keys read what the previous line left.

| Group | Cases | What they show |
| --- | --- | --- |
| r | r1 to r10 | The rules of D-347 (1) and the delivery of D-347 (5): Backspace, Esc, Ctrl+Z alone, empty line, Tab, short buffer and its rest, a read of 0 bytes, a buffer filled exactly, CR and LF in two reads |
| z | z1 to z3 | Ctrl+Z after the first character [PROV], with the buffer of 2 bytes |
| c | c1 to c3 | Other control characters shown as `^X`, arrows and F1/F3 ignored, Backspace over `^A` and over a Tab at the edge of a row [PROV]. Since d2 of H10d, c1 has no Ctrl+C: it is a signal with os2 subscribed, and its cases are in `test/h10de/` |
| l | l1 to l5 | The limit of 437 bytes: 436, 437 and 438 characters, Backspace at the limit, a line of 437 bytes with control characters |
| a | a1 to a4 | Arbitration (D-347, 6): two threads, DosRead then KbdCharIn, KbdCharIn then DosRead, a write during a pending read |
| o | o1 to o3 | Ownership (D-347, 7): a child ends while it edits (DosExit of another thread), a child killed with DosKillProcess while it waits, the rest of a line after the end of its reader |
| h | h1 to h6 | Rights: DosRead on handles 1 and 2, DosQueryFHState of 0, 1 and 2, DosDupHandle, a file opened read-only and write-only, both ends of a pipe |
| i | i1 to i3 | Handle 0 redirected to a file and to a pipe: the bytes come raw, without the rules of the console |

Then `H10C.EXE` runs `D:\H10LEE.EXE`, with the keys of R1, and
`D:\H10SH.EXE`, with `echo hola`, `ver` and `exit`.

Around `H10LEE.EXE` only, `H10C.EXE` links a handler, with its record on
the stack, and removes it after (Spec H10, «Expectations that change in
d2»). It does not take the focus. The Ctrl+C of d10 finds no process with
the focus, so rule 3 sends `KILLPROC` to the session: `H10LEE.EXE` has no
handler and ends with `codeTerminate` 3 and `codeResult` 0 (rule 7), and
`H10C.EXE` continues its own `KILLPROC` once, after `DosExecPgm` returns,
so that `H10SH.EXE` still runs. The handler continues only `XCPT_SIGNAL` of
type 3.

## Expected differences with ArcaOS

- d10 of `H10LEE`: since d2 of H10d it is compared with ArcaOS again. Only
  Ctrl+C is sent; `H10LEE.EXE` ends there, as in ArcaOS, so the case has
  only `cb=128` and there is no `H10LEE.fin`. The difference that D-310
  accepted (the read returned `03 0D 0A`) is gone: with `os2` subscribed,
  Ctrl+C is a signal (D-348); without a subscriber, console delivers the
  key 0x03. D-310 ended in the OS/2 sessions when H10d closed.
- The field `ms` of `H10LEE` is not compared.
