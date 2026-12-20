# Maintenance after H10b: I-10 and the H10b tests in ci.sh

Summary: `DosExecPgm` now writes the full path of the EXE in `pObjname`
when it fails with 32, as ArcaOS; `scripts/test-h10b.sh` and
`scripts/test-h10bn.sh` run in `scripts/ci.sh --run`. The closing run is
green on its third attempt. COM1 changes only in the line that I-10
corrects.

- Spec H10, «Closing of H10b», item «Maintenance after H10b, approved»;
  `docs/incidencias.md`, I-10.
- Date: 20 December 2026. Code: `71be75e` (I-10), `1dbddc4` (`ci.sh`), and
  the commit of this report.
- Baseline: `out/baseline-mant-H10b/`, taken at `67f2e89` before any
  change.
- Status: **to review**.
- Labels: **[OBS]** is observed, with the path of the evidence; **[DOC]** is
  documentation or a decision; **[INF]** is what I infer; **[UNK]** is what
  I do not know.

## 1. Evidence

| Path | Content |
| --- | --- |
| `evidencia/ci-run-resumen.txt` | Summary of the closing `scripts/ci.sh --run` (copy of `out/ci/` in `out/ci-mant-H10b-cierre/`) |
| `evidencia/intento1-ci-resumen.txt`, `evidencia/intento2-ci-resumen.txt` | The two failed attempts of the closing (`out/ci-mant-intento1/`, `out/ci-mant-intento2/`) |
| `evidencia/baseline-ci-resumen.txt` | Summary of the baseline run |
| `evidencia/baseline-resumen.txt` | Every serial file against `out/baseline-mant-H10b/serial/` (`scripts/compare-baseline.py`) |
| `evidencia/h10b-contraste.txt` | The contrast of H10b inside the closing run, `out/corridas/h10b/2026-12-20T171129-B` |

## 2. I-10: `pObjname` on error 32

[DOC] Scope: fill `pObjname` with the full path of the EXE when
`DosExecPgm` fails with 32, and adjust the expectation of the test of
H10a. The other errors keep their `pObjname`, because they wait for the
ArcaOS session before H10c.

[OBS] The change (`71be75e`):

- The error of the loader, `struct os2exec_error`, carries a new field
  `is_exe`. Only a failed hold of the EXE sets it (`lib/os2exec/registro.c`,
  `retener`); every other failure leaves it at 0.
- On `OS2EXEC_FALLO_COMPARTIDO` with `is_exe`, `servers/os2/os2.c` writes
  the full path of the EXE in `pObjname`. The path comes from the function
  that already built it for 193, now shared (`objeto_ruta_completa`).
- A DLL held by a writer still gives 32 with an empty `pObjname`, because
  ArcaOS was not observed in that case.

[OBS] Tests:

- `test/os2exec/test_arranque.c`: `is_exe` is 1 for a writer on the EXE,
  with its name, drive and directory, and 0 for a writer on a DLL and for
  an invalid LX. 183944 checks, 0 failures.
- `test/host/test_execpgm.c`: the facade copies `pObjname` on 32 up to
  `cbObjname`, and leaves `pRes` untouched.
- `scripts/h10a_comprobar.py`: the case `escritor` now expects
  `objeto="E:\H10ADOS.EXE"`. Before, the checker did not look at that
  field; the empty value appeared only in COM1 of `h10a`.
- `test/h10b/diferencias.toml`: the rule of class `defecto` goes, because
  nothing uses it any more. A rule without use makes the contrast fail.

[OBS] In the contrast of H10b inside the closing run, the cases
`f.ex_abierto_rw` and `f.ex_abierto_dw` of `H10EXEC` now write
`fail="C:\H10R1\F\ABIERTO.EXE"`, the value of ArcaOS. Both cases stay
«contrasted with differences», because of `code_terminate` and
`code_result`, which ArcaOS writes on a failure (class `basura`). The
totals do not change: 101 equal, 15 with differences, 13 not contrasted.

## 3. `ci.sh`

[OBS] `1dbddc4` adds, as an explicit exception like `test-h10a`:

- `build-A`: the image `h10bn`;
- `build-B`: the images `h10b` and `h10bn`;
- `run-A`: `scripts/test-h10bn.sh A`;
- `run-B`: `scripts/test-h10b.sh B`, then `scripts/test-h10bn.sh B`, which
  compares the manifest of B with that of A of the same commit.

`test-h10bi.sh` stays out. Nothing else in `ci.sh` changes. The comments of
`scripts/test-h10b.sh`, `scripts/test-h10bn.sh` and the READMEs of
`test/h10b/` and `test/h10bn/` now say that `ci.sh --run` runs them.

[OBS] In the closing run, `test-h10bn` passed in A and in B, and A and B
gave the same 59 lines. `test-h10b` passed in B with every difference
classified.

## 4. Runs

### 4.1 Baseline

[OBS] The first attempt, `ci.sh --run --limpio` at `67f2e89`, failed in
run-A at `test-h6s`: «consola: espera del transmisor agotada en
text.write_cells us=10004», while 2001 bytes were being sent. The second
attempt, `ci.sh --run` on the clean builds, was green. The log of the
first attempt is kept in `out/baseline-mant-H10b/intento1-run-A.log`.

### 4.2 Closing

[OBS] Three attempts, with nothing changed between them:

1. Failed in run-B at `test-s10p` (`evidencia/intento1-ci-resumen.txt`).
   The failure detector of `scripts/test-s10p.sh` read the line
   `monitor: paginación tid=2 …` when COM2 only held `monitor: p`. That
   fragment does not match the exclusion `^monitor: paginación `, so the
   detector reported it. The full line is in the log, after cases 1 to 9.
2. Failed in run-B at `test-h6s`, with «espera del transmisor agotada»,
   the symptom of the first attempt of the baseline
   (`evidencia/intento2-ci-resumen.txt`).
3. Green (`evidencia/ci-run-resumen.txt`).

[OBS] During attempt 2 the load average was 6. A `java` process that is
not part of the project used 98 % of a CPU, and storage services of macOS
used more than 140 % in all. Attempt 3 ended with a load average of 2.65.

[INF] Neither failure comes from this maintenance. `h6s` does not call
`DosExecPgm`, and the same failure happened at the baseline commit. The
failure of `s10p` is a race in the detector of the test. [UNK] I did not
measure whether the load causes the failures of `h6s`.

## 5. Comparison with the baseline

[OBS] `evidencia/baseline-resumen.txt`:

- **COM1:** identical in every image except:
  - `B-h10a`: `S0 H10A.escritor objeto=""` becomes
    `objeto="E:\x5CH10ADOS.EXE"`. This is the line that I-10 corrects.
  - `A-h6s` and `B-h6s`: the screen output, which already varied between
    earlier baselines (report of H10b, section 4.2).
- **COM2:** the run identifier of `h9a` (TSC), the time stamps of the keys
  of `h6bk`, and the ns of `monitor: ldt cerrojo` and the TSC frequency in
  `h6b`. Nothing else changes.
- **New files:** `A-h10bn`, `B-h10b` and `B-h10bn`, which the baseline did
  not run.

[OBS] Unlike H10b, no address inside `DOSCALLS.DLL` moves: the change is
in the server `os2` and in `lib/os2exec`, not in the guest.

## 6. Open points

- [DOC] `pObjname` on the other errors of a load, and on 32 for a DLL,
  wait for the ArcaOS session before H10c (Spec H10, consolidated list).
- [OBS] The race of the failure detector of `scripts/test-s10p.sh`
  (section 4.2) is not corrected. It is outside the scope of this
  maintenance.
- [OBS] `test-h6s` failed twice in the seven runs of `ci.sh --run` of 20
  December 2026, once in A and once in B, both times with «espera del
  transmisor agotada». Two of those runs stopped before `test-h6s` of B.

## 7. Review

The report is for review. The approved scope is complete: I-10 is
corrected with its tests, and `ci.sh --run` includes `test-h10b` and
`test-h10bn`.
