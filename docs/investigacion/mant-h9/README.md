# Maintenance after H9: I-7, BUG-013, BUG-014 and BUG-016

Summary: four commits, one per item, each with a check or regression test
that fails without its fix and passes with it. `scripts/ci.sh` passed before
each commit, and `scripts/ci.sh --run` passed on `ad211d2`. Two COM1 files
differ from the baseline. h6s differs only in its known redraw variance,
and h7b shows two addresses inside `DOSCALLS.DLL`, which moved because
`xcpt.c` grew. The second one needs acceptance (section 6).

- Instruction of 14 December 2026, after the closing of H9 (`60df37b`).
  Decisions: D-123, D-287 (2), D-293, D-303 (3). Cards:
  `docs/revision-bugs/` (read only; not modified, not committed).
- Code: `7c3b0c0` (I-7), `dab0349` (BUG-013), `4660dae` (BUG-014),
  `ad211d2` (BUG-016).
- Status: **complete, for review.**
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]**
  is what I infer; **[UNK]** is what I do not know.
- No `.lock` file was active in `.git`, so nothing was renamed. The
  baseline `out/baseline-mant-H9/` was copied from `out/ci/serial` of
  `scripts/ci.sh --run` on `e227df4`, before any change. Outside `docs/`,
  `60df37b` differs from `e227df4` only in `README.md`, `CLAUDE.md` and
  the subcommand `preparar` of `scripts/h9c.py`, which no test runs.
- `docs/conocimiento/`, `docs/revision-bugs/` and `test/review/` were
  neither modified nor included. `test/review/h7_herencia.c` and
  `h7b_primera_causa.c` were read as reference only. The tests below are
  my own.

## 1. I-7: the link of `os2` without `OS2_ESTADISTICAS` (`7c3b0c0`)

- **[OBS] Fix.** `lib/CMakeLists.txt` makes `os2sel4_clients` depend on
  `kal42_objclient`, as `docs/incidencias.md` proposed. The generated
  stubs of `objects.close` and of the routed calls call `objclient_forget`.
- **[OBS] Check.** `scripts/check-os2-link.sh` configures the image `h9b`
  of B in a build directory of its own, `out/build-check-os2-link`. It
  passes `KAL42_NO_STATS_CHECK=ON`, a CMake option of `CMakeLists.txt`
  that removes `OS2_ESTADISTICAS` from `os2`. It then builds only `os2`,
  and checks that the compile command of `servers/os2/os2.c` lacks the
  macro. It builds no product image. `scripts/ci.sh` runs it at the end
  of build-B.
  - Without the fix: «undefined reference to `objclient_forget'» from
    `gen_objects_client.c`, exit 1 (`check-os2-link-antes.txt`).
  - With the fix: `os2` links, exit 0 (`check-os2-link-despues.txt`).
- **[OBS]** Two corrections before the commit. The rule `kal42` rejected a
  new name with the old project prefix (first `OS2SEL4_NO_STATS_CHECK`),
  and BUG-015 rejected a pipe into `grep -q` whose status was used. Both
  are fixed in the commit.
- **[OBS]** I-7 is closed in `docs/incidencias.md`.

## 2. BUG-013: an add of `objref` without a valid reply (`dab0349`)

- **[OBS] Fix.** In `servers/objects/objects.c`, `agregar` now treats an
  `objref.add` whose reply is invalid as possibly registered. It requests
  its `objref.drop` through `deshacer_apertura`, as the undo of an open
  already did:
  - if the owner accepts the drop, the entry is cancelled;
  - otherwise the entry stays pending with its owner for `proclife.exit`
    (BUG-002).

  `deshacer_herencia` keeps the table of the child while such an entry is
  pending. The fix covers the undo of `objects.inherit` and of
  `objects.dup` (D-287, 2).
- **[OBS] Test.** `test/objects/test_objects.c` has a new test,
  `invalid_add_reply_is_dropped`, with three cases:
  - an inherit whose second add answers `INTERNAL`;
  - a dup to the lowest free index whose only add answers `INTERNAL`;
  - an inherit where the drop fails too.

  Without the fix it gives 4 failures (`bug013-antes.txt`): one drop
  instead of two in the inherit, and no drop in the dup, as the card says.
  With the fix: 1395 checks and 0 failures (`bug013-despues.txt`).
- **[OBS] What an owner answers to the drop of a reference that does not
  exist.** The three owners that implement `objref.drop` answer `OS_OK`
  and change nothing. This is how each one does it:
  - `files`: `files_cerrar` releases the object only if `objref_validar`
    finds the handle.
  - `console`: `objref_baja` returns if the handle is not in its table.
  - `pipes`: `pipes_soltar` finds no reference.

  New checks in `test/pipes/test_pipes.c` and `test/files/test_files.c`
  drop a handle that was never added, and show that the live reference is
  intact. `test/objref/test_objref.c` already covered `objref_baja` with
  an unknown handle. So the undo never breaks on that drop.

## 3. BUG-014: the first cause of a termination by exception (`4660dae`)

- **[OBS] Fix.** In `guest/doscalls/xcpt.c`, once a termination by an
  unresolved exception has started (`activa` without `salida`), `fin`
  sends `DOS_XCPT_END` with the first cause saved: `FIN_SIN_RESOLVER`,
  its number and its EIP. A normal exit keeps `DosExit` with its `accion`
  and `codigo`, as before.
- **[OBS] Test.** `test/host/test_xcpt_first_cause.c` compiles the real C
  of `xcpt.c` for the host. It covers three cases:
  - **The card:** a nested exception with a rejected chain in the
    termination notice. Without the fix it gives cause 2, number
    `0xE0015678` and EIP `0x1004` (`bug014-antes.txt`). With the fix it
    gives cause 1, `0xE0011234` and `0x1000`.
  - A normal exit, unchanged.
  - A rejected chain outside a termination, unchanged.

  With the fix: 9 checks and 0 failures.
- **[INF]** The personality takes `codeResult` from the low 16 bits of the
  number, so a parent now gets `0x1234` in this scenario. This was not run
  in a guest; no image runs the nested case.

## 4. BUG-016: `text.key_status` with PS/2 (`ad211d2`)

- **[OBS] Fix.** `servers/console/arch/x86_64/i8042.c` gains
  `i8042_estado`, the current state of its set 1 translator (`set1_estado`,
  `KBDSTF_*` bits). `text.key_status` returns it in the images with PS/2
  (`CONSOLA_PS2`), so `KbdGetStatus` reads it through `KBDINFO.fsState`.
  With the serial input it stays 0. The comment of `idl/core/text.toml`
  says so.
- **[OBS] Test.** `test/consola/arch/x86_64/test_i8042.c` runs the real
  `i8042.c` with a fake port read. The fake headers are in `fake/`, under
  `arch/`, because the rule of D-143 allows `seL4_X86_` names only there.
  The test does what the card describes:
  - Insert and Caps Lock are toggled, Shift is held and released, and the
    state is read between key presses;
  - the states are `0x80`, `0xC0`, `0xC2` and `0xC0`.

  Without the fix the test does not link, because the backend had no way
  to give its state (`bug016-antes.txt`). With the fix: 10 checks and
  0 failures (`bug016-despues.txt`).
- **[OBS]** In the first version of the test, Shift was held while Insert
  was pressed. `set1.c` treats a shifted Insert as a key outside the list
  and does not toggle it. The test now presses Insert first.
- **[UNK]** `KbdGetStatus` was not run in a PS/2 image. No image calls it,
  and the instruction asked for no new product image. The handler is the
  one line that calls `i8042_estado`.

## 5. Closing run

- **[OBS]** `scripts/ci.sh` passed before each commit (`ci-i7.txt`,
  `ci-bug013.txt`, `ci-bug014.txt`, `ci-bug016.txt`).
- **[OBS]** The first `scripts/ci.sh --run` on `ad211d2` failed in run-B
  (`ci-run-fallida.txt`).
  - h6s in B, case 15 «linea»: the transmitter of COM1 waited its
    10 ms limit repeatedly, and the case failed with `text.write_cells
    0xd` (`ci-run-fallida-h6s-B.txt`).
  - h6s passed in A in the same run, and passed in B when run alone right
    after (`h6s-B-sola.txt`).
  - The load average of the Mac was 23.8 over the 15 minutes before.
  - [INF] The host bridge of COM1 fell behind under load. BUG-016 changed
    only the PS/2 path, and h6s uses the serial input.
- **[OBS]** The second `scripts/ci.sh --run` on `ad211d2` passed every
  step: run-A in 149 s and run-B in 959 s (`ci-run-cierre.txt`).

## 6. Comparison with the baseline

`scripts/compare-baseline.py out/baseline-mant-H9 out/ci/serial`
(`compare-baseline-resumen.txt`, lines cut at 300 characters) found 98
files and 7 differences.

| File | What differs | Reason |
| --- | --- | --- |
| `B-h6s.com1.log` | The new file is 29 824 bytes longer, and the old one is a byte-for-byte prefix of it | More redraws at the end; the known variance of h6s (R2 of H9c) |
| `B-h7b.com1.log` | `S0 EXCEPCIONES.pila despachador1` 0x1FFE0667 → 0x1FFE067D; `S0 SENALES.pnulo dir` 0x1FFE0F8F → 0x1FFE0FA7 | Addresses inside `DOSCALLS.DLL`: the code of BUG-014 in `xcpt.c` moved the following code by 0x16 and 0x18 bytes |
| `B-h7b.com2.log` | The same EIP in the line `os2: excepcion … eip=`, and `time: tsc hz` | The same move; the TSC calibration varies in every run |
| `A-h9a`, `B-h9a`, `B-h6b`, `B-h6bk` (COM2) | Measurements, the random run id of h9a, the timing of h6bk | Variations seen in every comparison |

- **[OBS]** Apart from h6s and h7b, no COM1 changed.
- **[INF]** The two lines of h7b print where code of `DOSCALLS.DLL` lies.
  Any change of `xcpt.c` that changes its size moves them. The test of h7b
  passed, because it compares those lines with ArcaOS by meaning, not by
  value.
- **Decision for the reviewer.** The instruction asked for COM1 unchanged
  in every image. The change in `B-h7b.com1.log` is two code addresses, not
  behaviour. Keeping them identical would require padding `xcpt.c` to its
  old size. I recommend accepting it as a consequence of BUG-014.

## 7. Evidence in this directory

| File | Content |
| --- | --- |
| `check-os2-link-antes.txt`, `check-os2-link-despues.txt` | I-7: the link check without and with the fix |
| `bug013-antes.txt`, `bug013-despues.txt` | `test/objects` without and with the fix |
| `bug014-antes.txt`, `bug014-despues.txt` | `test_xcpt_first_cause` without and with the fix |
| `bug016-antes.txt`, `bug016-despues.txt` | `test_i8042`: the link error without the fix, and the run with it |
| `ci-i7.txt`, `ci-bug013.txt`, `ci-bug014.txt`, `ci-bug016.txt` | `scripts/ci.sh` before each commit |
| `ci-run-fallida.txt`, `ci-run-fallida-h6s-B.txt`, `h6s-B-sola.txt` | The first `scripts/ci.sh --run` and the h6s case that failed, and h6s in B alone |
| `ci-run-cierre.txt`, `compare-baseline-resumen.txt` | The green `scripts/ci.sh --run` and the comparison with the baseline |
