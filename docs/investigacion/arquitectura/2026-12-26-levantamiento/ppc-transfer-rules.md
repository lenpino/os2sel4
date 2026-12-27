# Proposal: rules for the transfer of knowledge from OS/2 PPC to os2sel4

27 December 2026. **This is a proposal, and nothing in it is in force.** The designer
asked for it, in the answer that the promoter forwarded that day, before any change to
the decisions or to the contrast. Until it is reviewed, `docs/decisiones.md`,
[ppc-contrast.md](ppc-contrast.md) and the rules of the project stay as they are.

**Two projects.** The *investigation* is the one that analyses the binaries
(`os2ppc-internals`, private). The *product* is os2sel4.

**Marks.** **[L]** is answered by the promoter, on 27 December 2026. **[D]** is asked by
the designer. **[P]** is proposed here, to complete it.
A decision number is a rule in force.

## 1. Summary

1. The technique used in the investigation and the information that crosses are two
   things, with two rules **[D]**. Reading instructions is admitted there **[L]**. Here only
   functional and architectural descriptions arrive.
2. What crosses is a **transfer record**: a short description, written anew, with its
   class of evidence (section 5). The repository of the investigation does not cross
   **[P]**.
3. F7 and F8 are not repeated. They are the raw material of the first records **[D]**.
4. PPC guides, and does not oblige. A difference alone does not justify a change **[D]**.
5. It needs changes in D-04, D-162 and D-186, and it replaces the rule of interfaces
   only (section 8). Of the six points of section 9, the promoter answered three; three
   are open, and the review of the designer is pending.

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
| `RE-C` | Observed by static reading of instructions, or of text strings in the data of the file | Architecture and behaviour of that copy | A compatibility value; what happens in execution |
| `RE-P` | Like `RE-C`, with a partial tool or without checking | A question, or a reason to look again | A design argument, until it is repeated |
| `INF` | Inference, with the observations that it uses | An argument, said as inference | A requirement |
| `HYP` | Hypothesis, with a way to test it | A question | Anything else |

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
| **Designer or architect** | Asks the questions, uses the reviewed records, decides for os2sel4 and writes its specs (D-05) | Take a record as a specification |
| **Investigation agent** | Analyses the binaries under the spec of its project; states the method and the class of each result | Write specs or code of os2sel4; draw decisions for it |
| **Analysis agent** | Analyses those results, sets the next spec of the investigation, and drafts the transfer records | Copy text of the reports without rewriting it |
| **Implementer** (Claude Code) | Works from approved specs and tests; can read the records | Read the investigation repository; use binaries or their tools |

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

**Who may read the investigation repository [P], not answered.** The promoter and the two
agents. The designer reads it only to settle a doubt about a record, and says
so in the review. Whoever writes specs or code does not read it.

**The case of this survey.** The assistant that wrote these documents read that
repository whole. **[P]** It can review and draft here, but the specs and the code of the
areas of F7 and F8 are done in sessions that start without that material. What remains
between sessions is only this folder and a note with these rules.

## 5. The transfer record

One record for each statement or small group of statements **[P]**:

| Field | Content |
| --- | --- |
| Identifier and title | Stable, for example `PPC-FS-003` |
| Statement | One to ten sentences, in our words, by responsibility and behaviour |
| Class | One of section 3, for each sentence if they differ |
| Origin | Commit, document and finding of the investigation; page, if IBM |
| Copy studied | Version of OS/2 PPC, and SHA-256 of the binary |
| Limits | What was not studied, conditions, and whether it was repeated |
| Against the documentation | Agrees, adds, contradicts, or not documented |
| State | Draft, reviewed, replaced by |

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
read in the original. If one fails, the record goes back.

**In the MCP [P].** The promoter said that the material will arrive in a section of
`os2-library`. That section should hold **only reviewed records**, not the reports, the
dictionary or the evidence. A search must show the class in each result, and be able to
leave the section out. It matters because everyone in this project searches the MCP before
working on OS/2: what enters there reaches the implementer.

**F7 and F8.** They are not redone. The analysis agent writes records from them, in the
order in which a decision needs them, and not all at once. `RE-P` results, which are most
of the shutdown, are repeated before they support a design argument **[P]**.

## 6. How it is used in os2sel4

- The investigation is not a specification **[D]**. A record never becomes a requirement
  without a decision and a spec.
- What we have stays while it is correct and adequate **[D]**.
- A difference with PPC opens an entry in a table, not a task **[P]**.

Each proposal of change answers the seven points that the designer asks **[D]**, and the
three of D-186, which the last one partly covers:

| Point | Question |
| --- | --- |
| Problem | Which failure, limit or need of os2sel4 does it solve? Without one, there is no proposal **[P]** |
| seL4 | Does it fit its capabilities, IPC and scheduling, or does it depend on the IBM microkernel? (D-10) |
| Modern hardware | Was the reason of 1995 a limit that no longer exists? |
| Maintainability | More or fewer parts, states and special cases? |
| Performance | Which measurement supports it? An estimate says that it is one |
| Compatibility | What changes for an OS/2 program? |
| Cost | Work, risk, and what must be tested again |
| 64 bits and other architectures | Does it make the extension easier or harder? (D-96, D-186) |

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

## 8. What would change

| Rule in force | Says | Would change to |
| --- | --- | --- |
| D-04 and its precision | Sources: IBM documentation and findings of REA as behaviour. The documents of the corpus chosen by the promoter are valid | The classes of section 3 are added. **Without this, everything that enters the MCP could be read as a valid source of the same rank as IBM** |
| D-05 | REA observes, the conversation decides, Claude Code implements | The same separation, with the roles of section 4 |
| D-162 | Forbids disassembling IBM binaries, in general | It stays, except for the PPC investigation, under these rules |
| D-186 | We follow PPC while it does not contradict our decisions; every difference goes to a table before anything is recorded | The guide is the IBM documentation. Records inform it. A difference does not by itself ask for a change |
| Rule of the promoter, 27 December | Interfaces only, without reaching disassembly; no code is exposed | **Already changed by the promoter [L]:** he admits the analysis of instructions for the next batches. **The second part stays** |
| Exception of the promoter, 27 December | The protocol already used is accepted | It covers the first delivery. For the next ones, the answer above applies |

It would also touch `CLAUDE.md` (clean room, investigation), the introduction of
`docs/fuentes.md` and the plan of this folder. The contrast would only change its marks
([EXC] to `RE-C`, [EXC-P] to `RE-P`, [IFC] and [CFG] to `RE-I`), and would point to records
as they exist.

### Final text proposed

Written as rows for `docs/decisiones.md`. **They are not recorded**: the review of the
designer is pending, and the words in brackets depend on a point that is open.

| ID | Decision | State |
| --- | --- | --- |
| D-04 (precision, transfer) | Sources from the investigation of OS/2 PPC. Functional and architectural descriptions derived from the static analysis of its binaries, including the reading of instructions, are admitted as a source of knowledge, only as transfer records reviewed by the promoter. Each statement shows its class: IBM documentation, interfaces (`RE-I`), instructions (`RE-C`), partial method (`RE-P`), inference or hypothesis. The presence of a record in the corpus does not give it the rank of the IBM documentation. A record does not support a compatibility value alone, and an `RE-P` statement does not support a design argument until it is repeated. Disassembled, decompiled or translated code, pseudocode and literal reconstructions of the implementation are not admitted, nor internal names, addresses or structure layouts. The rest of D-04, its amendment and its precision do not change. | Proposed |
| D-162 (precision) | The prohibition of disassembling, or of dumping pages of code or data, does not apply to the separate project that investigates OS/2 PPC. Its results reach os2sel4 only as transfer records (D-04, precision). Its agents do not write specs or code of os2sel4. [Whoever writes specs or code of os2sel4 does not read its repository.] For the work in os2sel4, and for any other IBM or ArcaOS binary, D-162 does not change. | Proposed |
| D-186 (precision) | The investigation of OS/2 PPC informs, and is not a specification. The existing solutions stay while they are correct and adequate, and a difference with PPC does not justify a refactoring by itself. Every proposal of change says which problem of os2sel4 it solves, and evaluates the characteristics of seL4, modern hardware, maintainability, performance, compatibility, cost and the evolution to 64 bits, besides the three questions of this decision. The procedure for the differences with the IBM documentation of OS/2 PPC does not change; a difference known only from a transfer record is noted in the table, and does not stop the work. | Proposed |

The last sentence of D-186 is mine **[P]**: today every difference stops the decision until
it is reviewed, and the records will add many.

## 9. Points to decide

| # | Question | Recommended |
| --- | --- | --- |
| 1 | Is reading instructions admitted for the next batches too? | **Answered by the promoter: yes** |
| 2 | Who may read `os2ppc-internals`? | Open. Section 4: not those who write specs or code |
| 3 | Does either of the two agents write for os2sel4? | **Answered by the promoter: no** (section 4) |
| 4 | Who reviews the records? | **Answered by the promoter: he does** |
| 5 | The order of sources of section 3 | Open, for the designer. As proposed |
| 6 | Does the MCP section hold only reviewed records? | Open, for the designer and the promoter. Yes |

**The pilot.** Three draft records are in [ppc-records-draft](ppc-records-draft/README.md):
the locks of a file (`RE-C`), the separation of the console (`RE-I`) and the shutdown
(`RE-P`). They let the designer judge the rules with examples.

**After the review.** With the approved text, the decisions are recorded where it
corresponds, the marks of the contrast change, and the promoter reviews the records.
