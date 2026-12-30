---
name: write-spec
description: Procedure of the architect to write or revise a specification or a design of os2sel4 (docs/specs/*.md, a new round of a spec, the text of a D- decision). Use it whenever someone asks to draft, extend or correct a spec or a design, also in Spanish («redacta la especificación de…», «haz la spec», «diseña…», «propón el diseño»), and before proposing any design. It makes the agent consult os2-library and the approved OS/2 PPC records first, weigh alternatives, define invariants, and leave criteria that can be checked. Not for implementing an approved spec, nor for an independent review.
---

# Write a specification of os2sel4

**Role: architect.** The developer and the independent reviewer do not use this skill. A developer who
finds a gap in a spec stops and asks (`CLAUDE.md`, «Rol»); this skill does not allow to fill it.

A spec starts from the documentation, not from the idea of a solution. The result is a proposal: the
promoter approves the spec, its decision and each round. The rules are in `CLAUDE.md` and
`docs/decisiones.md`; this skill says when to apply them, and they win if something differs.

## 0. Choose the depth

| Work | What to do |
| --- | --- |
| New spec, or relevant architectural change | All the steps |
| Extension of a round | Steps 1 to 5 for the change and its impact. Evidence already in the spec is reused if its source, version and code have not changed; say which one was reused |
| Semantic correction | Steps 1, 2 and 5 for that behaviour: the documentation, and an ArcaOS observation or a probe. Check which criteria and baselines change |
| Editorial correction, without change of meaning | Read the affected section and its references. No query is needed |

If in doubt between two, take the deeper one. If an «editorial» change alters a rule, a limit or a
criterion, it is not editorial. **The depth never changes the rules** on sources, authorizations,
traceability and separation of roles. Say in the presentation which depth you used.

## 1. Fix the question

1. Write in one or two sentences the problem of os2sel4 that the spec solves, and what stays out.
2. Look for specs and decisions that exist only in unmerged branches:
   ```sh
   R=$(git remote | grep -qx github && echo github || echo origin)   # the iMac has no origin
   git fetch "$R"
   for b in $(git for-each-ref --format='%(refname:short)' "refs/remotes/$R/*" "refs/remotes/$R/claude/*"); do
     [ "$b" = "$R" ] || [ "$b" = "$R/HEAD" ] && continue
     git diff --name-only "$R/main...$b" -- docs/specs docs/decisiones.md 2>/dev/null | sed "s|^|$b |"
   done
   ```
3. Read the current state, not a summary: the code, the README of the component, the decisions that it
   cites and the last reports in `docs/investigacion/`. The working copy can be on an old branch:
   choose the base commit, normally `$R/main`, read with `git show "<commit>:<path>"`, and write it
   in the spec.
4. List the questions that the documentation must answer: calls and errors, limits, how OS/2 PPC
   divides the work, what seL4 allows.

## 2. Consult the documentation

**Read [os2-library.md](os2-library.md) now**: how to reach the MCP, and the traps that give half a
record or a false «not found». Make at least one query for each question, in each source that applies:

| Source | What it supports |
| --- | --- |
| IBM documentation of the 4.5 level | What a program sees: signatures, errors, limits (D-178) |
| ArcaOS observations in `docs/investigacion/` and `docs/fuentes.md` | Observed behaviour. If one is missing, it becomes a probe in a round |
| IBM documentation of OS/2 PPC (`os2powerpc/`) | The architecture: who does what |
| Approved transfer records (`ppc-fichas/`) | The architecture, with the class of each statement. Never a compatibility value alone |
| seL4 manual (`l4/`), checked against the version of `toolchain.lock` | Any statement about seL4 |

- **If the MCP does not answer, tell the promoter at once.** Do not replace it in silence with your
  memory, the web or a copy. A spec that was not contrasted says so in its **Status** line, and is
  not presented as ready for approval.
- List the records every time; new ones arrive often. An `RE-P` or a `HYP` only raises a question.
- **The repository is public. Of a record, write only its identifier and class** (for example
  «PPC-FS-001, `RE-C`») and your design conclusion. Never its text, a paraphrase or its title, also in
  commits, pull requests and reports.
- Note for each query the source, its locator, what it says and what the spec takes. A new
  compatibility datum gets its row in `docs/fuentes.md`.

### Marks of evidence

| Mark | Meaning |
| --- | --- |
| [DOC] | Reference documentation |
| [CODE] | Static reading of code: what the code says, not what happens |
| [OBS] | Behaviour observed in execution, with its environment and its record |
| [CALC] | Result of a calculation |
| [INF] | Inference |
| [UNK] | Not known |
| [PROP] | Design proposed by this spec |

**Static evidence never becomes [OBS] (D-04).** A statement of a record keeps its own class (`RE-I`,
`RE-C`…). Specs before this skill use [OBS] also for code that was read: check which of the two it was
before you reuse it.

## 3. Design

### Differences

- **In what a program can see**, with the documentation, ArcaOS or a decision: semantic. Stop that part
  and ask.
- **In the structure, with OS/2 PPC**: architectural. Cite the decision that approves it. If it is new,
  put it in the table of D-186 for the promoter.
- **The sources disagree or are silent**: say it, and propose a probe or a provisional rule.

### Alternatives

For each relevant decision (it changes the structure, a contract, who owns a resource, or is costly to
undo), compare at least the options that apply:

1. keep the present implementation;
2. a solution inspired by OS/2 PPC;
3. an own solution that uses seL4 and modern hardware.

Compare them in: architectural and semantic fidelity, maintainability, performance, robustness,
security, testability, ease of diagnosis, extension, and evolution to 64 bits. Write only the criteria
that distinguish the options, and why each other option was discarded. OS/2 PPC is the reference, not
something to reproduce literally (D-353, D-186). **A significant refactoring justifies its benefit**
against option 1, with evidence of the problem that it solves.

### Invariants and life cycle

It is not enough to say what a component does: say also what it can **never** violate. Define those
that apply:

- owner of each resource, and its life from creation to release;
- states, transitions and invariants;
- contracts between components: what each one promises and what it requires;
- concurrency, and order of the operations;
- cancellation, and end of a thread or process in the middle;
- partial failures and recovery;
- consistency and durability of the data;
- guarantee of progress, and why there is no deadlock.

Write each invariant so that a test can break it, with who maintains it. If one of the points does not
apply and a reader would expect it, say why in one line.

## 4. Write the spec

In English, in `docs/specs/<ID>.md`, from [template.md](template.md), with the writing rules of
`CLAUDE.md`. Each statement about OS/2, OS/2 PPC or seL4 has its mark and its source beside it.

### Acceptance criteria

Numbered. Each one says **what** is checked and with which test, **where** (host, A, B or ArcaOS), the
**expected result** (a value, a limit with its unit, or an identical baseline) and **the round** that
closes it. Cover the normal case, each error, each invariant, a failure in the middle when data can be
lost, and that the previous baselines do not change. List the cases where the developer stops and asks.
«Works correctly» or «good performance» is not a criterion.

### Performance criteria

Only if the spec promises or can worsen a time. SB4 and D-356 are the reference (`docs/specs/SB.md`,
3.3 and 3.4; until it is merged, only in its branch). **Fix these rules before measuring; to change one later needs the explicit approval of
the promoter:**

- **Method:** load, images, number of repetitions and samples, and statistics (median, 95th percentile,
  maximum). A delay counts from the scheduled start; if not, a long wait gives one sample and hides.
- **Environment:** its variation, measured with the same image against itself; other work in the
  computer; the resolution of the clock.
- **Cost of the instrument**, measured and written beside the results.
- **Two different values:** the architectural goal, and the experimental threshold that this machine can
  distinguish. The second one does not replace the first.
- **Regressions:** ten alternating pairs and the control, with the limit of D-356. If the variability
  does not allow to tell, the result is *inconclusive*: neither passed nor failed, and it goes to the
  promoter.
- **Discarded data:** by a rule fixed before, never by hand. Keep the full and the adjusted result.

### Number of the decision

**A draft has no number.** It uses `D-<ID>`, for example `D-SR`, also in the names that cite it. The
number is taken only when the promoter approves the decision, just before it is recorded, with a tag:
the server accepts each name once, so two agents cannot take the same one.

```sh
R=$(git remote | grep -qx github && echo github || echo origin); ID=SR
git fetch "$R"
last=$( { git ls-remote --tags "$R" 'decision/D-*' | grep -oE 'D-[0-9]+'
  git for-each-ref --format='%(refname)' refs/remotes/"$R" refs/heads | while read -r b; do
    git grep -hoE '^\| D-[0-9]+' "$b" -- docs/decisiones.md 2>/dev/null | grep -oE 'D-[0-9]+'; done
  } | sort -t- -k2 -n | tail -1); n=$(( ${last#D-} + 1 ))
git tag -a "decision/D-$n" -m "D-$n: Spec $ID" && git push "$R" "refs/tags/decision/D-$n"
```

**Run it in the iMac.** The cloud cannot publish tags (error 403, 30 December 2026), so an agent of the
cloud does it with a Remote Control session. The number is yours only if `git ls-remote --tags` shows
your tag. If the push is rejected because the tag exists, somebody took it: delete your local tag and
repeat. With any other error there is no reservation: ask. Then replace `D-<ID>` by the number
and record the decision. A number that was taken is never used again, and its tag is not moved.

## 5. Check and present

- [ ] Every question has a source, a «not located» with its queries, or an [UNK].
- [ ] Every record cited was read whole today, and none of its text is in the repository.
- [ ] No design argument rests on `RE-P` or `HYP`, no compatibility value on a record alone, and no
      [CODE] is presented as [OBS].
- [ ] Every relevant decision has its alternatives, and every invariant has an owner.
- [ ] Every rule and invariant has a criterion, and every criterion has a round.
- [ ] No semantic difference is hidden: each one is a question or an approved decision.
- [ ] The decision is not yet in `docs/decisiones.md`, and has no number.

Present it to the promoter in Spanish, as `CLAUDE.md` says («Redacción de informes y preguntas»): what
has to be decided, which sources were used and which could not be. Then wait: an approval opens only
the rounds that the promoter names.
