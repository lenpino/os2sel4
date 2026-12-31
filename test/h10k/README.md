# test/h10k: Ctrl+C from the keyboard during TYPE and at the question of DEL

Spec H10SH, section 7. B only (the monitor needs VT-x). Built by
`scripts/build.sh B h10k`, run by `scripts/test-h10k.sh B`. `scripts/ci.sh` does
not run it, as `h10ds`: it is run when `H10SH.EXE`, `console`, the signals or the
FAT code change, and at the closing of H10SH.

## The image

The servers of `h10`, with one difference: `console` writes on COM1, so that the
host can read what the interpreter says. It reads the PS/2 keyboard of the VM.
There is no option of a test. The bootfs holds `DOSCALLS.DLL`, `NLS.DLL` and
`H10SH.EXE` 0.2, the only program of the startup list. `E:` is the disk that
`scripts/h10.py disco` writes, the same as the one of `h10`. Its directory
`E:\CTRLC` is for these tests:

| Name | Content |
| --- | --- |
| `GRANDE.TXT` | 65 536 numbered lines of 64 bytes, 4 MB |
| `UNO\F0.TXT` to `F4.TXT` | The files that Ctrl+C must save |
| `DOS\F0.TXT` to `F4.TXT` | The files of the control case, deleted with `Y` |

## What it crosses

The VNC server and the PS/2 keyboard of the VM, IRQ 1, `console`, the signal, `os2`,
the monitor, `files` with the disk, and `H10SH.EXE`. No program of os2sel4 makes the
key. It does not cross a physical keyboard: that is the demonstration by hand of
`h10`, steps 14 and 15 (`test/h10/imagen/README.md`).

## The steps

`scripts/h10k.py teclas` sends each key after its text is on COM1, never after a
fixed time.

| Case | Keys | What must be seen |
| --- | --- | --- |
| 1 | `TYPE CTRLC\GRANDE.TXT`, and Ctrl+C at line 300 | `TYPE` stops before the end and says `H10SH: interrupted`; `VER` answers |
| 2 | The same, and Ctrl+C at line 8000 | `TYPE` stops before the end, with the same message |
| 3 | `DEL CTRLC\UNO\*`, and Ctrl+C at `(Y/N)?` | `H10SH: interrupted`; `DIR` shows the five files |
| 4 | The same, with `Y` typed and not entered, and Ctrl+C | `H10SH: interrupted`; `DIR` shows the five files |
| 5 | `DEL CTRLC\DOS\*`, `Y` and Enter | The control: the question works, and `DIR` shows no file |
| 6 | `VER` and `EXIT` | The interpreter answers, and ends with code 0 |

## Checks

`scripts/h10k.py comprobar`, with the VM powered off:

- COM1: each command has its own prompt. The output of `TYPE` is a start of the file,
  character by character, and not the whole of it. The text after each Ctrl+C is
  exactly the expected one.
- COM2: `H10SH.EXE` ended with `EXIT` and code 0, and nothing started after it.
- The disk: the host checker finds nothing, FAT1 equals FAT2, `UNO` and `GRANDE.TXT`
  have the bytes that the host wrote, and `DOS` is empty.

`test/host/test_h10k.py` tests the checks: a `TYPE` that ends, one without
the message, one with another message, one that loses a byte, a `DEL` that deletes, one
with another message, and an interpreter that stops answering, all fail.

The run is kept in `out/corridas/h10k/<date and time>-B/`.
