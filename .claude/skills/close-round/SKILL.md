---
name: close-round
description: Procedure of the developer to finish an authorized round of a spec of os2sel4 and present it for approval - acceptance criteria, scripts/ci.sh on a fixed commit, tests outside CI, baselines, evidence and report. Use it when the work of a round is done, also in Spanish («cierra la ronda», «cierra R2», «prepara el cierre», «informe de cierre»). Not for the independent review, for approving a round, or for starting the next one.
---

# Close a round

**Role: developer of the round.** The architect and the independent reviewer do not use this skill. The developer
presents evidence, and does not judge their own work: the promoter closes the round.

**This skill authorizes nothing:** no push, no merge, no tag, no change of a criterion and no new round. For each one,
use an authorization that already exists for this work, or ask. The rules are in `CLAUDE.md` and
`docs/decisiones.md` (D-185, D-245, D-293), and they win if something differs.

## 1. List what must be shown

1. From the spec: the text of the round, its acceptance criteria, and the cases where the developer stops. From the
   approvals of the promoter: the conditions that they added. Read the message or the record, not a summary.
2. Make one row for each criterion and condition: test, place (host, A, B, ArcaOS), expected result. A row without
   a test is a gap: say it now, not at the end.
3. Fix which run of `ci.sh` applies. D-293 asks for the complete `--run` to close a round, and D-245 (4) adds
   `--limpio` for the closing run of a spec. **Less than that needs the explicit approval of the promoter for this
   round.** A spec that asks only for `ci.sh` does not replace it: ask before the run, with the tests that would not
   run. Without an answer, the complete run applies. The report cites the approval and lists those tests. R4 of SG
   passed without `--run`, and R5 found two tests that it had left behind.
4. List the tests that `ci.sh` never runs, and choose those that touch the change:
   ```sh
   for f in scripts/test-*.sh; do s=${f#scripts/test-}; s=${s%.sh}
     grep -E '^TESTS_[AB]=' scripts/ci.sh | grep -qE "[( ]$s[ )]" || echo "$s"; done   # «host» runs in its own step
   ```
   Some only measure or need a person: their README says it. Say in the report which ones you left out, and why.

If the round needs a contrast with ArcaOS, it is done before this, with `contrast-arcaos`.

## 2. Fix the commit

Everything runs on one commit, with no uncommitted code. Write its full hash. In the iMac:

- the usual copy can be on another branch, and another agent can be using it: work in a clone apart, and do not
  change its branch;
- ask the coordinator or the promoter if other runs or measurements are in progress, and wait for them;
- if the commit is not there and there is no authorization to push, ask.

## 3. Run

`ci.sh` deletes `out/ci/` when it starts. So keep what is there **before** each run, and archive each attempt **when it
ends**, passed, failed or blocked:

```sh
archive() {   # archive <spec>-<round>-<attempt, or «before»> <directories>
  local d="out/corridas/ci-$1"; shift; [ ! -e "$d" ] || { echo "$d exists"; return 1; }
  mkdir -p "$d" && cp -Rp "$@" "$d/"
}
archive <name> out/ci out/previa   # blocked (code 3): only out/previa, because out/ci is of an earlier run
```

1. `scripts/ci.sh --previa --commit <hash>`, with the options of the real run. If it blocks (code 3), follow its
   steps and `CLAUDE.md`, «Verificación previa».
2. The same command without `--previa`; then the tests of step 1.4.

If something fails, find the cause before you repeat. Tell every attempt in the report, also the ones before a green
run. An intermittent failure goes to `docs/incidencias.md`. A correction makes a new commit, and the evidence is made
again on it.

**To keep a result of another commit**, a list of changed files (`git diff --stat`) is not enough. Show the three:

- the changes themselves, read with `git diff <old> <new>`, and why none can reach what the test checks;
- its dependencies: libraries, generated code, IDL, configuration, disks, scripts and expected outputs of the test,
  `toolchain.lock` and submodules;
- the binaries: the SHA-256 of the images and programs of the test, built from both commits. If they differ, or cannot
  be compared, run the test again.

Never change a test, an exception list, a baseline or a threshold only to pass. If the test is wrong, correct it in a
commit of its own and say why.

## 4. Compare with the baseline

Only a run with `--run` makes serial captures. If an authorized run did not have it, write **«comparison of serial
captures: not done»**, with the approval. Do not compare captures of an earlier run in its place.

```sh
python3 -I scripts/compare-baseline.py out/baseline-<previous> out/ci/serial
```

Every file that differs has a cause: expected by the spec, moved addresses, times, or **not expected**. The last ones
go to the promoter one by one, also if they look harmless. Keep the previous baseline. The new one has its own name,
and is the reference only after the approval.

## 5. Evidence

- Outputs of ArcaOS: versioned, as D-293 says.
- Logs of os2sel4: D-293 asks to version the ones that support the result. The repository is public: look first for
  personal paths and names, and ask the promoter before you publish logs that the spec does not mention. Those that
  stay in the iMac have their path and SHA-256 in the report.
- SHA-256 of each binary that was used, and the conditions accepted with `--aceptar`.

## 6. Report, and stop

**Read [report.md](report.md) now** and write `docs/investigacion/<spec>/<date>-<round>/README.md`. Its status is
**«presented, waits for the promoter»**, never «closed».

If this round closes the spec, D-233 also asks for the metrics.

**Independent review.** The automated one, N3, is deferred by D-243 until the promoter resumes it: do not
run `scripts/revisar.sh`, and do not present its absence as a fault. Another review is done if the spec or the promoter
asks for it, by somebody who did not write the round. Give them the commit and the evidence; do not choose their conclusions, and do not edit their report.

Present the summary to the promoter in Spanish, and stop. When the answer comes:

- **approved:** write in the report the date, what was approved and its conditions, and only then «closed»;
- **approved with corrections:** they are part of this round. Do them, run again what they touch, and present them;
- the next round starts only if the promoter names it. «Closed» does not start it.
