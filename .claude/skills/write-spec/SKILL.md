---
name: write-spec
description: Procedure to write or revise a specification or a design of os2sel4 (docs/specs/*.md, a new round of a spec, the text of a D- decision). Use it whenever someone asks to draft, extend, correct or review a spec or a design, also in Spanish («redacta la especificación de…», «haz la spec», «diseña…», «propón el diseño»), and before proposing any design. It makes the agent consult the os2-library MCP and the approved OS/2 PPC records first, declare its sources and leave acceptance criteria that can be checked. Not for implementing an approved spec.
---

# Write a specification of os2sel4

A spec starts from the documentation, not from the idea of a solution. **Do steps 1 and 2 before
you write any design.** The rules are in `CLAUDE.md` and `docs/decisiones.md`; this procedure says
when to apply them, and does not replace them. If they differ, they win.

**Limits**

- The result is a proposal. The promoter approves the spec, its decision and each round.
- While you write a spec, do not implement it. If you were implementing one and found a gap in it,
  stop and ask (`CLAUDE.md`, «Rol»); this skill does not allow you to fill the gap.
- The repository is public. What you write in it can be read by anybody.

## 1. Fix the question

1. Write in one or two sentences the problem of os2sel4 that the spec solves, and what stays out.
2. Read the current state, not a summary of it: the code, the README of the component, the
   decisions that it cites, and the last reports in `docs/investigacion/`.
3. Look at the unmerged branches. A spec or a decision may exist only there:
   ```sh
   R=origin   # in the iMac the remote is called github
   git fetch "$R"
   for b in $(git branch -r --list "$R/*" --format='%(refname:short)'); do
     git diff --name-only "$R/main...$b" -- docs/specs 2>/dev/null | sed "s|^|$b |"
     git show "$b:docs/decisiones.md" 2>/dev/null | grep -oE 'D-[0-9]+' | sort -t- -k2 -n | tail -1 | sed "s|^|$b |"
   done
   ```
   The next free D- number is the one after the highest of all the branches.
4. List the questions that the documentation must answer: the calls and their errors, the limits,
   how OS/2 PPC divides the work, what seL4 allows. They are the queries of step 2.

## 2. Consult the documentation

### Reach the MCP `os2-library`

It runs only in the iMac of the promoter. Try in this order, and check with a real query:

| Where you are | How |
| --- | --- |
| A session in the iMac | The tools of the server `os2-library` (`os2_search`, `os2_get_chunk`, `os2_get_context`, `os2_list_sources`) |
| The cloud, with the iMac linked | The same tools with the prefix `mcp__remote-devices__os2-library__`. They may be deferred: load them with ToolSearch. Another computer of the promoter can be the linked one, and it does not have the MCP: check the name of the device |
| The cloud, without them | A Remote Control session in `~/os2sel4` of the iMac, read only, which receives the questions of step 1 and returns the citations with their locators |

**If none answers, tell the promoter at once,** with what you tried. Do not replace the MCP in
silence with your memory, the web or a copy. Meanwhile you can go on with the scope and with what
the code shows. A spec that was not contrasted says so in its **Status** line, not only at the end,
and is not presented as ready for approval.

### What to consult

Make at least one query for each question of step 1, in each source that applies:

| Source | What it supports |
| --- | --- |
| IBM documentation of the 4.5 level | What a program sees: signatures, errors, limits (D-178) |
| ArcaOS observations in `docs/investigacion/` and `docs/fuentes.md` | The observed behaviour. If one is missing, it becomes a probe in a round |
| IBM documentation of OS/2 PPC (`os2powerpc/`) | The architecture: who does what |
| Approved transfer records (`ppc-fichas/`) | The architecture, with their class. Never a compatibility value alone |
| seL4 manual (`l4/`), and the kernel at the tag of `toolchain.lock` | Any statement about seL4 |

- **Look at the records every time.** New ones arrive often, so list what `ppc-fichas/` has today;
  do not trust a list in a spec or in your notes. Search in Spanish and in English.
- **Only approved records.** Do not open `~/os2corpus/ppc-fichas-por-revisar/`,
  `~/os2corpus-restringido/`, the repository of the investigation, or `ppc-contrast.md` as a source.
- **An `RE-P` statement does not support a design argument.** It can only raise a question.
- For the E7 plan, the search modes, the printed page and the citations, follow `CLAUDE.md`
  («Biblioteca de documentación», «Contexto operativo OS/2») and
  `docs/guias/E7-revision-independiente.md`.

### Traps of the search

- A search can return one result for each page, even with a larger `limit`. Follow `next_offset`.
- To read a record, search «Título» (or «Title») with its exact `source_path`, then
  `os2_get_chunk`.
- Read the fragment, not only the line of the result, and check that it is not cut.
- «Not found» needs the queries and a positive control in the same scope. It means «not located»,
  not «does not exist».

### Keep the result

Note for each query: the source and its locator, what it says, and what the spec takes from it.
Also the version and the index generation of the MCP. A long log goes in the report of the spec,
in `docs/investigacion/`. A new compatibility datum gets its row in `docs/fuentes.md`.

**Of a record, write in the repository only its identifier and its class** (for example
«PPC-FS-001, `RE-C`») and the design conclusion in your own words. Never its text, a paraphrase
of it, or its title. This holds for commits, pull requests and reports too.

## 3. Compare before you decide

- **What a program can see differs** from the documentation, from ArcaOS or from a decision: it is
  semantic. Stop that part and ask.
- **The structure differs from OS/2 PPC:** it is architectural. If a decision already approves it,
  cite it. If it is new, put it in the table of D-186 (current decision, OS/2 PPC, conflict,
  proposal) for the promoter.
- **The sources disagree, or are silent:** say it. Propose a probe or a provisional rule, marked as
  such. Do not fill the gap with a value that seems reasonable.

## 4. Write the spec

In English, in `docs/specs/<ID>.md`, with the writing rules of `CLAUDE.md`. Use this order, and omit
a section only if it does not apply. `docs/specs/SG.md` is a complete example.

```markdown
# Spec <ID>: <what it gives>

- Status: **proposal**, waits for the promoter. <If a source was not consulted, say it here.>
- Depends on: <specs, commit of the code that was read>
- Applicable decisions: <D-…>
- Proposed decision: D-<n>, with the text of section 9.

**Summary.** <Five lines at most: the problem, the solution, what it does not give.>

**Marks.** [DOC] documentation; [OBS] observed, or read in the code; [CALC] arithmetic;
[INF] inferred; [UNK] not known.

## 1. Sources consulted
MCP version, index generation and date.
| Source and locator | What it supports | What this spec takes | Section |
**Consulted, not used:** … **Not located:** <queries and positive control>
**Records of OS/2 PPC:** <identifier and class; or «none applies», with the date of the list>

## 2. What exists today
## 3. Scope: included and excluded
## 4. Design
## 5. Errors and limits
## 6. Rounds and tests
## 7. Acceptance criteria
## 8. Relation with OS/2 PPC, extension and evaluation (D-186, D-353)
## 9. Text of the decision
## 10. Questions for the promoter, and what was not checked
```

- Each statement about OS/2, OS/2 PPC or seL4 has its mark and its source beside it.
- Section 8 answers the three questions of D-186 (other architectures, an API of 64 bits, one place
  for what is specific) and the criteria of D-353 (robustness, security, testability, diagnosis).
- A question for the promoter has options, a recommendation and its main reason.

### Acceptance criteria

Write them before the first measurement, numbered. Each one says:

- **what** is checked, and with which test or script;
- **where**: host, A, B or ArcaOS;
- **the expected result**: a value, a limit with its unit, or a baseline that must be identical;
- **the round** that closes it.

If a criterion measures time, say how it is judged and when the result is *inconclusive*. Cover at
least the normal case, each error of the design, a failure in the middle when data can be lost, and
that the previous baselines do not change. List the cases where the implementer **stops and asks**.
«Works correctly» or «good performance» is not a criterion.

## 5. Check before presenting it

- [ ] Every question of step 1 has a source, a «not located» or an [UNK].
- [ ] Section 1 exists, and each of its rows is used in the design.
- [ ] The `ppc-fichas/` list was read today, and no text of a record is in the repository.
- [ ] No design argument rests on `RE-P`, and no compatibility value rests on a record alone.
- [ ] Every design rule has an acceptance criterion, and every criterion has a round.
- [ ] No semantic difference is hidden: each one is a question or an approved decision.
- [ ] The D- number is free in all the branches. The decision is a proposal, not yet recorded in
      `docs/decisiones.md`.

Read the spec once more as the person who will implement it without this conversation. Then present
it to the promoter in Spanish, as `CLAUDE.md` says («Redacción de informes y preguntas»): what has
to be decided, which sources were used, and which could not be. Then wait: the approval of a spec
opens only the rounds that the promoter names.
