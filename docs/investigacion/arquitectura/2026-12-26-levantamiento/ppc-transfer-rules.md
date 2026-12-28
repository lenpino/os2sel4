# Rules for the transfer of knowledge from OS/2 PPC to os2sel4

**In force since 27 December 2026, with the precisions of the promoter of 28 December
2026.** The decisions are D-353 and the precisions of D-04, D-162 and D-186
(`docs/decisiones.md`). If this document contradicts a decision, the decision rules.

**Two projects.** The *investigation* is the one that analyses the binaries
(`os2ppc-internals`, private). The *product* is os2sel4.

**Frame.** D-353 has the objective and the principles of os2sel4. Section 10 compares its
statement with the rules that were in force before.

**Marks.** **[S]** comes from that statement. **[L]** is answered or asked by the
promoter, on 27 or 28 December 2026. **[D]** is asked by the designer. **[P]** was proposed
here, to complete it, and approved with the rest. A decision number is a rule in force.

## 1. Summary

1. The technique used in the investigation and the information that crosses are two
   things, with two rules **[D]**. Reading instructions is admitted there **[L]**. Here only
   functional and architectural descriptions arrive.
2. What crosses is a **transfer record**: a short description, written anew, with its
   class of evidence (section 5). The repository of the investigation does not cross
   **[L]**.
3. F7 and F8 are not repeated, except where it is necessary to validate a finding without
   enough evidence. They are the raw material of the first records **[D] [L]**.
4. PPC is the main architectural reference, and not a mandatory specification. A
   difference alone does not justify a refactoring **[D] [S]**.
5. The evidence is static. It does not prove a behaviour observed in execution **[L]**.
6. A semantic discrepancy stops the affected work. An architectural one is documented and
   evaluated **[L]** (section 6).

## 2. What may cross

**It crosses [D]:** semantics and behaviour; interfaces and contracts; responsibilities
of the components; ownership and life cycle of resources; communication, synchronization
and concurrency; guarantees, restrictions and error conditions; architectural principles.

**It never crosses [D]:** disassembled, decompiled or translated code, or a literal
reconstruction of the original implementation.

The boundary cases need a rule **[P]**:

| Case | Crosses? | Rule |
| --- | --- | --- |
| Name of a published API, module or configuration file | Yes | It is public or visible to any user |
| Internal name of a function, structure or variable | No | The record names the responsibility: «the periodic writer» |
| Address, offset, layout of an internal structure, message number | No | They describe the binary, not its behaviour. An offset documented by IBM is cited from IBM |
| A number that is behaviour (a period, a limit, a count of threads) | Yes, marked | As a property of that system. It is not a value for ours |
| Order of steps | Only if it is a guarantee | «The data is written before the directory entry» crosses. The sequence of calls of a routine does not |
| Algorithm | As an idea | «It looks for free space from the last place used» crosses. Pseudocode does not (D-04) |
| Diagram | Yes | Of components, states or ownership. Not the flow graph of a function |
| Candidate defect | Yes, as a hypothesis | As a risk that our design must avoid |
| Binary, dump, listing, output of a tool | No | They stay in the investigation. The record cites them by reference |

**Test for the doubtful cases [P].** If a programmer could rebuild the original routine
from the text, and not only a routine that does the same, the text is too close. It is
written again with less detail.

## 3. Admitted sources

The classes stay separate from the first record to the last document that cites it
**[D]**. The detail of the table is **[P]**.

| Class | What it is | It can support | It cannot support alone |
| --- | --- | --- | --- |
| `IBM` | Official documentation, with printed page | A spec, and a compatibility value | |
| `RE-I` | Observed in interfaces or configuration | Structure and dependencies | That a call happens |
| `RE-C` | Observed by static reading of instructions, or of text strings in the data of the file | Architecture, and the behaviour that the code of that copy describes | A compatibility value; what happens in execution |
| `RE-P` | Like `RE-C`, with a partial tool or without checking | A question, or a reason to look again | A design argument, until it is validated |
| `INF` | Inference, with the observations that it uses | An argument, said as inference | A requirement |
| `HYP` | Hypothesis, with a way to test it | A question | Anything else |

**Static evidence [L].** `RE-I`, `RE-C` and `RE-P` come from reading files. They say what the
code of a copy contains, and not what the system was seen to do. No class of this table
means «observed in execution», because nothing was executed. A record does not write «the
system does», but «the code of the copy describes».

**Validation of `RE-P` [L].** To repeat the reading with the same method does not validate
it. The limitations of the method must be resolved, and the record says how each one was:

| Limitation, for example **[P]** | Resolved when |
| --- | --- |
| A tool that decodes only a part, or without checked operands | The same passage is read with a complete tool, and both agree |
| Only direct calls are followed | The indirect ones are followed, or the statement is reduced to what was followed |
| A program that the tool does not import | It is read by another complete way |
| An absence, found by search | The search covers the modules and forms in which it could appear, or it stays «not identified» |

Then the statement passes to `RE-C`. If a limitation stays, it is still `RE-P`.

A negative result says where and how it was searched, and is never «it does not exist».
Third-party code follows the amendment of D-04. The observation of ArcaOS follows D-103
and D-178.

**When two sources disagree [P].** Both are kept, and nobody averages them. Who weighs
more depends on the question:

| Question | Order |
| --- | --- |
| What a program must see | IBM documentation of the 4.5 level, then ArcaOS as oracle (D-178). PPC, in any class, only helps to understand |
| What the design of OS/2 PPC was | IBM documentation, then `RE-*` |
| What was really built in that copy | `RE-C`, then `RE-I`, then the documentation |
| What seL4 does | Its manual and its source (D-186). PPC does not count |

The architect resolves the disagreement when it affects a decision. A document of 1994
and a copy of a later date may both be right: the difference can be a design not
finished.

## 4. Responsibilities

| Role | Does | Does not |
| --- | --- | --- |
| **Promoter** | Approves these rules, their exceptions and the access; answers for the origin of the copy and the legal doubts; **reviews every transfer record [L]**, with the list of section 5, before it enters the MCP | Write the records that he reviews **[P]** |
| **Designer or architect** | Asks the questions, uses the approved records, decides for os2sel4 and writes its specs (D-05) | Read the investigation repository; take a record as a specification |
| **Investigation agent** | Analyses the binaries under the spec of its project; states the method and the class of each result | Write specs or code of os2sel4; draw decisions for it |
| **Analysis agent** | Analyses those results, sets the next spec of the investigation, and drafts the transfer records | Copy text of the reports without rewriting it |
| **Implementer** (Claude Code) | Works from approved specs and tests; can read the approved records | Read the investigation repository or the drafts; use binaries or their tools |

**The two agents.** The promoter described them: one writes the specs and returns
results, and the other analyses them and answers with the next spec. I read them as the
investigation agent and the analysis agent of the table. Asked whether either of them
writes specs or code of os2sel4, he answered on 27 December 2026: «no, no escribe sobre
os2sel4». I read it as valid for both. The separation of this section therefore already
exists on that side.

**The review.** The promoter answered: «las fichas las reviso yo». I read it as all the
records, and not a sample. To keep that work small **[P]**: a record has about one page,
a batch has at most ten, and the author marks what he should look at first (doubtful
cases of section 2, contradictions with IBM, and every `RE-P`).

**Access to the investigation repository [L].** Only the promoter, the investigation agent
and the analysis agent. The architect and the developer of os2sel4 use **only the approved
records**. A doubt is resolved by a query to the investigation project, and the answer
arrives as a new or a corrected record, and not as a fragment of a report. The query passes
through the promoter **[P]**.

**What this leaves outside.** The drafts of
[ppc-records-draft](ppc-records-draft/README.md) and the contrast
([ppc-contrast.md](ppc-contrast.md)) are not approved records. They serve the review of the
promoter and the request to the investigation. The architect and the developer do not use
them as a source.

**The case of this survey.** The assistant that wrote these documents read that repository
whole on 27 December 2026, before the restriction. Its copy no longer exists, and it does
not open the repository again. It does not write specs or code of the areas of F7 and F8
in this work. The records are completed by the analysis agent.

## 5. The transfer record

One record for each statement or small group of statements **[P]**:

| Field | Content |
| --- | --- |
| Identifier and title | Stable, for example `PPC-FS-003` |
| Statement | One to ten sentences, in our words, by responsibility and behaviour |
| Class | One of section 3, for each sentence if they differ |
| Origin | Commit, document and finding of the investigation; page, if IBM |
| Copy studied | Version of OS/2 PPC, and SHA-256 of the binary |
| Limits | What was not studied, conditions, that the evidence is static, and for `RE-P`, each limitation of the method and whether it was resolved |
| Against the documentation | Agrees, adds, contradicts, or not documented |
| State | Draft, approved, replaced by |

It does not contain a proposal for os2sel4. That belongs to section 6.

**Path of a record**

1. The designer, or the plan, asks a question.
2. The investigation answers with its technique. Its evidence stays there.
3. The analysis agent writes the record, without copying the report.
4. The promoter reviews it with the list below **[L]**.
5. The record enters the documentation MCP, in its own section.
6. The architect cites it in a decision, or in a table of D-186.

**List for the review [P].** (1) Nothing of the «no» rows of section 2 appears. (2) It passes
the test of section 2. (3) Each sentence has a class, and an inference is not written as
an observation. (4) Origin, copy and limits are complete. (5) The IBM page, if cited, was
read in the original. (6) No sentence presents static evidence as observed in execution, and
no `RE-P` passes to `RE-C` without its limitations resolved. If one fails, the record goes back.

**In the MCP [P].** The promoter said that the material will arrive in a section of
`os2-library`. That section should hold **only approved records**, not the reports, the
dictionary or the evidence. A search must show the class in each result, and be able to
leave the section out. It matters because everyone in this project searches the MCP before
working on OS/2: what enters there reaches the implementer.

**F7 and F8 [L].** They are not redone, except where it is necessary to validate a finding
without enough evidence. The analysis agent writes records from them, in the order in which
a decision needs them. `RE-P` results, which are most of the shutdown, are validated as
section 3 says before they support a design argument.

## 6. How it is used in os2sel4

- The knowledge serves four purposes **[S]**: to understand the semantics, to recover
  architectural principles, to identify limitations, and to evaluate alternatives of
  design.
- The investigation is not a specification **[D] [S]**. A record never becomes a requirement
  without a decision and a spec.
- What we have stays while it is correct, compatible and adequate for the evolution of
  the system **[D] [S]**.
- An architectural difference with PPC opens an entry in a table, not a task.
- **The absence of approved records does not stop the design [L].** It continues with the
  original documentation of IBM admitted in the project and the observations of ArcaOS.

**Two kinds of discrepancy [L]**

| Kind | What it is | What is done |
| --- | --- | --- |
| **Semantic** | In what an OS/2 program can observe (D-99), against the sources of compatibility (D-178), a spec or a decision | The affected part stops, and it is asked. PPC alone does not decide it: the order of section 3 applies |
| **Architectural, already approved** | In the structure, the mechanisms or the division of responsibilities, and recorded in a decision | It does not stop the development, and is not discussed again |
| **Architectural, new** | The same, and not in any decision | It is documented in the table of D-186 and evaluated with the criteria below. It does not automatically imply a refactoring. A decision that depends on it waits for the review |


The statement gives five criteria for **every architectural decision**, and not only for
those that come from PPC **[S]**. The designer had asked for two more, for the proposals of
change **[D]**, and the promoter added four **[L]**:

| Criterion | Question | From |
| --- | --- | --- |
| Problem | Which failure, limit or need of os2sel4 does it solve? Without one, there is no proposal | [P] |
| Capabilities of seL4 | Does it fit its capabilities, IPC and scheduling, or does it depend on the IBM microkernel? (D-10) | [S] [D] |
| Cost of implementation | Work, risk, and what must be tested again | [S] [D] |
| Compatibility | What changes for an OS/2 program? (D-99, D-178) | [S] [D] |
| Maintainability | More or fewer parts, states and special cases? | [S] [D] |
| Future evolution of OS/2 | Does it make the 64-bit API and other architectures easier or harder? (D-96, D-186) | [S] [D] |
| Robustness | How does it behave when a client, a device or a server fails? | [L] |
| Security | Which authority does each part receive, and what does it trust? | [L] |
| Testability | Can it be tested on the host, or in isolation, and repeated? | [L] |
| Ease of diagnosis | When it fails, can one see where and why? | [L] |
| Performance | Which measurement supports it? An estimate says that it is one | [D] |
| Modern hardware | Was the reason of 1995 a limit that no longer exists? | [D] |

«PPC did it this way» is context, and not an answer to any of them.

## 7. Restrictions

- No binary, dump, listing or project of a tool enters os2sel4 or the MCP.
- The investigation reads statically. To execute the binaries or to enable a decompiler
  needs a new permission of the promoter **[P]**; its own rules already ask for it.
- `docs/fuentes.md` can cite a record as evidence of architecture. A compatibility value
  (offset, ordinal, error code) still needs IBM or an observation **[P]**.
- For ArcaOS and any OS/2 for Intel, D-162 does not change **[P]**: the text of the
  designer speaks of the PPC investigation.
- If something that must not cross is found, its use stops, it is reported to the
  promoter, and the record is replaced. Whoever read it says so **[P]**.
- What the licence of the copy and the law allow is a question for the promoter. These
  rules reduce the risk of copying; they are not a legal opinion.

## 8. What changed

| Rule | Before | Since 27 December 2026 |
| --- | --- | --- |
| D-04 | Sources: IBM documentation and findings of REA as behaviour. The documents of the corpus chosen by the promoter are valid | The classes of section 3 are added. A record in the corpus does not have the rank of the IBM documentation |
| D-05 | REA observes, the conversation decides, Claude Code implements | No change. The roles of section 4 follow the same separation |
| D-162 | Forbids disassembling IBM binaries, in general | The same, except for the PPC investigation, under these rules |
| D-186 | The project follows PPC while it does not contradict its own decisions; every difference goes to a table before anything is recorded | PPC is the main architectural reference, and not a mandatory specification. The table stays for the IBM documentation. A difference known only from a record is noted, and does not stop the work |
| Rule of the promoter, 27 December | Interfaces only, without reaching disassembly; no code is exposed | The first part was replaced by the promoter **[L]**. **The second part stays** |
| Exception of the promoter, 27 December | The protocol already used is accepted | It covers the first delivery. The next ones follow these rules |

**On 28 December 2026** the promoter also approved: the restriction of access (D-162), the
limits of static evidence and the validation of `RE-P` (D-04), the two kinds of discrepancy
(D-186), four criteria more and the record of the statement (D-353, which also precises
D-96). `CLAUDE.md`, `docs/fuentes.md` and `docs/arquitectura.md` were adjusted.

## 9. Points decided

| # | Question | State |
| --- | --- | --- |
| 1 | Is reading instructions admitted for the next batches too? | **Answered by the promoter: yes** |
| 2 | Who may read `os2ppc-internals`? | **Answered by the promoter, 28 December: only he and the two agents** (section 4) |
| 3 | Does either of the two agents write for os2sel4? | **Answered by the promoter: no** (section 4) |
| 4 | Who reviews the records? | **Answered by the promoter: he does** |
| 5 | The order of sources of section 3 | Approved with the rules, as proposed |
| 6 | Does the MCP section hold only reviewed records? | Approved with the rules: yes |
| 7 | Does the statement of section 10 approve these rules, and who wrote it? | **Answered by the promoter:** it is the answer of the designer, and the rules are approved |
| 8 | Where is the statement kept? | **Answered by the promoter, 28 December:** in a new decision, D-353, cited by the others |

**The pilot.** Three draft records are in [ppc-records-draft](ppc-records-draft/README.md):
the locks of a file (`RE-C`), the separation of the console (`RE-I`) and the shutdown
(`RE-P`). They stay in draft until the promoter reviews them and the investigation gives the
version of OS/2 PPC and the complete hashes.

## 10. The statement of objective and principles

The text is in `docs/decisiones.md`, D-353. It was written by the designer. It is not
copied here.

### Against what was in force before the approval

| Statement | In force | Result |
| --- | --- | --- |
| Main reference, not mandatory | D-186: the project **follows** PPC while it does not contradict its own decisions; since 1 November 2026, it is «the architectural guide, not only a reference» | **It differed.** The statement gives more freedom. Resolved by the precision of D-186 |
| No difference justifies a refactoring by itself | D-186 asks for a table and a review before anything is recorded. `CLAUDE.md` asks to stop before a discrepancy | **Compatible, but not equal.** The statement does not say whether the stop remains. The precision of D-186 keeps it for the semantic discrepancies |
| Reverse engineering serves four purposes | D-04 admits findings as behaviour; D-162 forbids disassembly | **It differed.** Resolved by the precisions of D-04 and D-162. «Reverse engineering» is said in general; these rules read it as the PPC investigation |
| «To understand the semantics» | A compatibility value needs IBM or an observation (D-04, D-178) | Compatible if to understand is not to take values. The limit of section 3 stays |
| «Faithful implementation of OS/2» | Fidelity is the observable behaviour (D-99), at the level 4.5 of the API, with ArcaOS as oracle (D-178) | D-99 and D-178 do not change (D-353). PPC is another OS/2: for example, it offers VIO only in 32 bits (*First Look*, pp. 101-102). It is the reference for the architecture |
| «Implementation of OS/2» | D-96: the product is a 64-bit operating system with OS/2 compatibility, and not only an OS/2 personality; it has neutral services and a native ABI | **Resolved by D-353.** D-96 stays: os2sel4 is a modern implementation of OS/2, and not a generic system with a compatibility layer. The neutral services and the evolution to 64 bits are part of its architecture |
| «Open» | GPL version 2 (D-33) | Agrees, if it means the licence |
| «Modern», with seL4 | D-08, D-96 | Agrees |
| Solutions kept while correct, compatible and adequate | A closed decision changes only by another decision | Agrees, and gives the test |
| Five criteria for every architectural decision | D-186 asks three questions, on the cost of extension | Adds capabilities of seL4, cost, compatibility and maintainability. Performance and modern hardware, asked by the designer, are not in the statement: section 6 keeps them |
