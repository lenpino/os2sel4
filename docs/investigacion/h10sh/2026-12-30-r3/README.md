# Spec H10SH, round R3: preparation, and Ctrl+C from the keyboard in B

30 December 2026. Spec: `docs/specs/H10SH.md`, section 7; D-355.

**Summary.** Ctrl+C from the PS/2 keyboard of the VM stops `TYPE`, and at the question of `DEL` it
deletes nothing. The interpreter goes on in every case. The ArcaOS session is prepared and has not been run:
its instructions are in `arcaos.md`.

## 1. Ctrl+C in os2sel4

`scripts/test-h10k.sh B` (`test/h10k/README.md`), with the same `H10SH.EXE` (`4734bb2f…d8b3db`). The run is in
`~/os2sel4/out/h10sh-r1/os2sel4/out/corridas/h10k/2026-12-30T101101-B`, commit `a20a305`; the logs stay on the
iMac.

| Case | Result |
| --- | --- |
| Ctrl+C at line 300 of `TYPE` | Stopped after line 384 of 65 536, with `H10SH: interrupted` |
| Ctrl+C at line 8000 of `TYPE` | Stopped after line 8064, with the same message |
| Ctrl+C at `(Y/N)?` of `DEL` | `H10SH: interrupted`; the five files keep their bytes |
| `Y` without Enter, and Ctrl+C | The same |
| Control: `Y` and Enter | The five files are deleted |
| After every case | The next command answers. `EXIT` ends with code 0. The host checker finds nothing |

**The first run failed because of the test** (`out/corridas/h10k/2026-12-30T100325-B`, commit `3fa9a04`). The behaviour was the same,
but the test expected no message, and section 4.5 of the spec asks for `H10SH: interrupted`. Only the test was
corrected. `H10SH.EXE` did not change.

`scripts/test-h10.sh B` also passed, with the new directory `E:\CTRLC` on its disk
(`out/corridas/h10/2026-12-30T101151-B`).

**What it does not show.** The key comes from the VNC server of the VM, and not from a physical keyboard. The
demonstration by hand of `h10` has the two cases, in steps 14 and 15, and has not been done.

## 2. `DosOpen` with an initial size

`H10CB.EXE` (`test/h10/h10cb.c`) asks for it in the same ArcaOS session, after `H10VOL.EXE`:

- `lleno`: a new file of 0, 1, 2048, 2049 and 65 536 bytes in the full subdirectory without space, and the same
  sizes in the root, as control.
- `resto`: the same sizes in the full subdirectory with one free cluster more, which is not enough for the file and the directory.

Until then, 112 is provisional (D-355, 8). The probe runs only in ArcaOS: it imports `DosQueryFSInfo`, which
os2sel4 does not have.

## 3. What the 82 of H10 R1 covers

`j2.crear` created a file of size 0. `DosQueryFSInfo` still reported one free unit, which ArcaOS did not give to any
file: one unit was refused in the root with 112 just before. So the evidence covers a new file without an initial
size on a volume that gives no more units. D-355 (8) and section 5 of the spec now say only that.

## 4. Not verified

- Everything in ArcaOS. `scripts/ci.sh` as a whole, which belongs to R4.
- The physical keyboard.
