# Spec H10SH, round R1: the interpreter 0.2

30 December 2026. Base: `c012d98`. Spec: `docs/specs/H10SH.md`, section 4; D-355.

**Summary.** `H10SH.EXE` 0.2 has `DEL`, `REN`, `MD` and `RD`, and the five defects are
corrected. All the host tests pass, and the three images compile. **Nothing ran in B
yet**: it needs the iMac, which another measurement was using.

## 1. Binary

| | 0.1 | 0.2 |
| --- | --- | --- |
| SHA-256 | `1d8a36c5bc235995b15035f2f2ae2216fee265e084334a2d7688bade29817c17` | `07459e4435566fff8258a74861a6d514c2d22fd0020556efc03be6681a631641` |
| Imports | 28 | 32: also 226, 259, 270 and 271 |

- The Open Watcom of `toolchain.lock`, installed in the cloud, gives the registered SHA-256
  for the source of 0.1. So the environment builds the same bytes as the container of the iMac.
- The inventory of D-328 is in `inventario/`. No import is absent or provisional in `api/`.
- The SHA-256 is now written once, as `H10SH_SHA` of `scripts/h10t.py`. The three images use it.

## 2. Host tests

`test/h10sh/` runs the real `h10sh.c` over a simulated OS/2, with ASan and UBSan, and it is
part of `scripts/test-host.sh`. Its README explains the simulation.

- **Defects.** The tests of BUG-025, BUG-026, S1, S2, S3 and of the line that is too long
  fail with the source of 0.1 and pass with 0.2 (criterion 3).
- **Signals.** 10 575 sessions, with Ctrl+C at one point each, over 29 commands. No program
  stays alive, no handle stays open, and each line that was read is echoed. Only the line
  with the signal can stay undone, and then the interpreter says `interrupted` (criterion 4).
- **Writes.** Each write of six commands fails in four ways. A failure is always reported
  once, and nothing more is written (criterion 5).
- **`DEL`.** 0, 1, 64, 65 and 200 files; errors 1, 5, 21, 32 and 206 in the middle; every
  answer to the question.
- **Refused commands** make no call at all (criterion 6).

## 3. Images

`h10t`, `h10` and `h10ds` compile for B with the new binary. `h10t` has one more session, S4:
`S4.TXT` has the four commands, a directory of 200 files, the question of `DEL` with `N` and
with `Y`, and the errors 2, 3, 5, 16, 18, 32, 87 and 251. Boot 2 lists what S4 left.
`esperado/SH4.TXT` was written from section 5 of Spec SG, before any run. It is a prediction,
and not an observation.

The full volume in `h10t` is not here. It is left for R2, because its expected error depends on I-20.

## 4. Precisions that the spec did not have

None changes a rule of the spec. They are for the review.

1. **The question of `DEL` comes before the redirections are opened.** So `DEL * > LOG` with
   `N` does not make or empty `LOG`, and the question and the echo of the answer stay on the console.
2. **`REN` also refuses, with 87, a first name that ends in `\`, `/`, `:`, `.` or `..`, and the new
   names `.` and `..`.** The target would be in another directory, which D-355 (3) forbids.
3. **A signal between the echo and `DosDelete` stops also a `DEL` of one name.** The spec says it
   only for a pattern. `MD`, `RD`, `REN` and `CD` finish their only call.
4. **A failed `DosRead` of the commands** gives `H10SH: read: error N` before the interpreter ends,
   and the part of a line that had arrived does not run. Version 0.1 ran it.
5. **A pipe whose redirection fails** says `H10SH: pipe: error N`. Version 0.1 said nothing.
6. **After Ctrl+C in a script, the next lines run,** as in 0.1. The spec asks that no line is lost.
7. **A line that is too long** is echoed up to its byte 512, before the message.

## 5. Not verified

- The behaviour in B and in ArcaOS: the LX binary did not run.
- `scripts/ci.sh` as a whole. The cloud ran `scripts/test-host.sh` and the builds of the three images.
- What `DosWrite` leaves in the count with APIRET 95 stays [UNK]: the interpreter does not use it.

**PPC (D-186).** No new difference. **Extension.** Nothing is specific to x86. `ULONG` is now
`unsigned int`, 32 bits on every compiler, instead of `unsigned long`.
