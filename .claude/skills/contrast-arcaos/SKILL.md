---
name: contrast-arcaos
description: Procedure to compare the behaviour of os2sel4 with ArcaOS, from the questions to the classified differences. Use it to prepare a probe or an ArcaOS session, to read its outputs, or to compare them with an image, also in Spanish («contrasta con ArcaOS», «prepara la sonda», «prepara la sesión de ArcaOS», «clasifica las diferencias»). Not for writing the spec, changing the system to remove a difference, or the independent review.
---

# Contrast os2sel4 with ArcaOS

ArcaOS serves for two things: to answer what the documentation leaves open, and to check by experiment what it does
say. The result is evidence: it decides nothing. The rules are in `CLAUDE.md` and `docs/decisiones.md` (D-04, D-158 to
D-162, D-178, D-293), and they win if something differs.

## Who does what

| Role | Part |
| --- | --- |
| Architect | Fixes in the spec the questions (step 1) and the rules for what is not deterministic (step 2), and proposes what to do with each semantic difference |
| Developer | Prepares the probe, the session and the comparison (steps 2 to 5), inside an authorized round |
| Promoter | Runs the ArcaOS session, and accepts or rejects each semantic difference |

Do only the part of your role. If a question is missing or ambiguous, the developer asks and does not add it. The
independent reviewer does not use this skill: they judge its result with their own method.

**This skill authorizes nothing:** no round, no push, no start of the VM and no change of the system.

## 1. Fix the questions

Each question has: the call and the case; what the documentation says, with its source; what os2sel4 does; and
which criterion or decision depends on the answer. Say if the question is open, or checks a documented behaviour. Do
not write the expected result into the probe.

First look for an answer that already exists. A report of SG said that ArcaOS had not been asked for a case that H10
had already observed:

```sh
grep -rn '<DosCall>' docs/fuentes.md docs/incidencias.md docs/investigacion test/*/diferencias.toml test/*/*/diferencias.toml
```

## 2. Choose the path, and reuse it

| Case | Path to follow |
| --- | --- |
| A call without disk or keys | S0 probe: `test/s0/README.md`, `S0.CMD`, `scripts/s0-collect.sh`, `scripts/s0-compare.py` |
| Files, a volume, keys or a session of its own | `test/sg/README.md`: probe, `RUN.CMD`, `scripts/sg_r1.sh`, `scripts/sg_contrastar.py`, `test/sg/image/` |
| Only a new comparison of old outputs | The `*_contrastar.py` of that probe. No session is needed |

Extend the probe or the script nearest to the case. A new one needs a reason in the report. Never change a
binary that already has outputs of ArcaOS: add another one.

**The same binary runs in both systems (D-158).** If it cannot, write the reason, and why the two probes are
equivalent: same source of the cases, same calls and arguments, and the differences of build, process layout,
handles, volume and preparation, each with its possible effect. A case whose equivalence is not shown is inconclusive.

**Before the first run, fix how to compare what is not deterministic** (times, races, order, counts, addresses): the
field, why it varies, the number of runs, and the rule, as a class, a limit, a set of values or an exclusion.
`test/s0/<probe>/reglas.txt` and `diferencias.toml` already have forms for it. A field that varies without a rule makes
its case inconclusive. If the spec has no rule, the developer proposes it and asks before the run. To add or change one
after seeing the outputs needs the approval of the promoter.

## 3. Prepare the probe and the session

**Read [session.md](session.md) now**, only if there is a session: what the instructions need, and the traps of
the earlier ones. Try the probe in os2sel4 first, if its imports allow it, so that a fault of the probe does not
cost a session. Then give the promoter the instructions, and stop until the outputs arrive.

## 4. Receive the outputs

1. Check that the run is complete: every group has its end line, the number of files is right, and the SHA-256 of
   the binary is the registered one. A group cut in the middle is «not observed», never «equal».
2. Keep the outputs without any edit, in `docs/investigacion/<spec>/<date>-<round>/arcaos/`, with what the
   promoter saw on the screen in a file apart.
3. Add the observed rows to `docs/fuentes.md`, with version, date, probe and volume. One observation holds for that
   version and that case.

## 5. Compare and classify

Run the probe in os2sel4 and compare with the script and the rules of step 2. Every difference needs a rule in
`diferencias.toml`, and every rule a difference.

- **Cause first, class after.** Read the header of an existing `diferencias.toml` and reuse its classes. The reason
  says what was verified, and marks what is inferred.
- **A semantic difference is not closed with a rule.** A «declared» rule cites the decision or the section of the
  spec that already accepts it. Without one, it stays without a rule, the test fails, and it goes to the promoter.
- **Fix the values in the rule.** A rule that takes any value hid that two files were never hidden or system.
- **Equal is not always proof.** Two sides can agree because the preparation failed in both, or because both refuse
  for another reason. Check the preparation and the state before each case; if they are not right, the case is
  inconclusive.
- Never adapt the probe, the interpreter or the expected output to hide a difference.
- Count apart: equal data that answer a question, headers and preparation, differences by class, inconclusive, and not
  observed.

## 6. Present

The report goes to the directory of step 4, and says for each question: documentation, ArcaOS, os2sel4, and one result:

| Result | Meaning |
| --- | --- |
| Equal, different | Both sides are valid, and the rule decides |
| Inconclusive | The case ran, but its data do not allow to decide: it varies, its preparation failed, or the probes are not equivalent |
| Not observed | There is no valid output: it did not run, or was cut before its result |

Neither of the last two counts as equal. Each one says what is missing to answer it. Start with the semantic
differences that nobody has accepted, each one with its effect on a program. The architect proposes to correct, declare or defer it, and the promoter decides.

Then stop. A correction, another session and the next round each need their own authorization.
