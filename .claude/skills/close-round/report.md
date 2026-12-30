# Template of the report of a round

`docs/investigacion/sg/2026-12-29-sg-r5/README.md` is a complete example. Omit a section that does not apply. The
rules of writing are in `CLAUDE.md`, «Redacción de informes y preguntas».

```markdown
# Spec <ID>, <round>: <what it gives>

- Status: **presented, waits for the promoter.**
- Commit tested: <full hash>. Later commits change only <documentation>.

**Summary.** <Three lines at most: the result, what is not met, what has to be decided.>

## 1. Runs
| Command | Commit | Machine and time | Result |
<Every attempt, with the failed ones and their cause. Tests outside `ci.sh`: run, or left out and why.>

## 2. Criteria and conditions
| Criterion | Result | Evidence |
<Result: met, not met, inconclusive or not verified. «Met with precisions» names each one.>

## 3. Differences
<With ArcaOS, with the baseline and with the spec. First those that nobody has accepted.>

## 4. Discrepancies with OS/2 PPC that are new, and cost for later extensions
## 5. Not verified
## 6. Evidence: files, where they are, SHA-256
## 7. What the promoter has to decide
```

- «Not verified» is not «met». A criterion without a run on this commit is «not verified».
- An «inconclusive» follows the rule that the spec fixed before the measurement.
- A failure that the previous checks did not detect says which condition was added to `scripts/preflight.toml`.
