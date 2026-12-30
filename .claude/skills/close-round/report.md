# Template of the report of a round

`docs/investigacion/sg/2026-12-29-sg-r5/README.md` is a complete example. Omit a section that does not apply. The
rules of writing are in `CLAUDE.md`, «Redacción de informes y preguntas».

```markdown
# Spec <ID>, <round>: <what it gives>

- Status: **presented, waits for the promoter.**
- Commit tested: <full hash>. Later commits: <what they change, or «none»>.
- Run of `ci.sh`: <options>. <If it is less than D-293 asks: the approval of the promoter, and the tests that did not run.>

**Summary.** <Three lines at most: the result, what is not met, what has to be decided.>

## 1. Runs
| Command | Commit | Machine and time | Result |
<Every attempt, with the failed ones and their cause. Tests outside `ci.sh`: run, or left out and why.>

## 2. Criteria and conditions
| Criterion | Result | Evidence |
<Result: met, not met, inconclusive or not verified. «Met with precisions» names each one.>

## 3. Differences
<With ArcaOS, with the baseline and with the spec. First those that nobody has accepted.
Without `--run`: «comparison of serial captures: not done».>

## 4. Discrepancies with OS/2 PPC that are new, and cost for later extensions
## 5. Not verified
## 6. Evidence: files, where they are, SHA-256
<Results kept from another commit: changes read, dependencies, and SHA-256 of the binaries of both.>
## 7. What the promoter has to decide
```

- «Not verified» is not «met». A criterion without a run on this commit is «not verified», unless its earlier
  result is kept with the three checks of `SKILL.md`, step 3.
- An «inconclusive» follows the rule that the spec fixed before the measurement.
- A failure of the environment (machine, sources, cache, tools) that could have been detected before the run says
  which condition was added to `scripts/preflight.toml`. A defect of the product does not go there: it gets its
  correction and its test.
