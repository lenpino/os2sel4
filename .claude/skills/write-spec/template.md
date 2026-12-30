# Template of a spec

Omit a section only if it does not apply. `docs/specs/SG.md` is a complete example, with older marks.

```markdown
# Spec <ID>: <what it gives>

- Status: **proposal**, waits for the promoter. <If a source was not consulted, say it here.>
- Depends on: <specs>. Code read at <commit>.
- Applicable decisions: <D-…>
- Proposed decision: D-<ID>, with the text of section 10. It has no number until it is approved.

**Summary.** <Five lines at most: the problem, the solution, what it does not give.>

**Marks.** [DOC] documentation; [CODE] static reading of code; [OBS] observed in execution;
[CALC] calculated; [INF] inferred; [UNK] not known; [PROP] proposal of this spec.

## 1. Sources consulted
<Version of os2-library, index generation, date.>
| Source and locator | What it supports | What this spec takes | Section |
**Consulted, not used:** … **Not located:** <queries and positive control>
**Records of OS/2 PPC:** <identifier and class; or «none applies», with the date of the list>

## 2. What exists today
## 3. Scope: included and excluded
## 4. Alternatives, and the one chosen
## 5. Design: contracts, states, invariants and life cycle
## 6. Errors, partial failures and limits
## 7. Rounds and tests
## 8. Acceptance criteria <with the rules of measurement, if there are times>
## 9. Relation with OS/2 PPC, and cost of extension (D-186)
## 10. Text of the decision
## 11. Questions for the promoter, and what was not checked
```

- Section 9 answers the three questions of D-186: other architectures, an API of 64 bits, and one place
  for what is specific.
- A question for the promoter has its options, a recommendation and its main reason.
