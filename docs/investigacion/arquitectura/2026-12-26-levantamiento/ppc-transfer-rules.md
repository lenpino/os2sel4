# Proposal: rules for the transfer of knowledge from OS/2 PPC to os2sel4

27 December 2026. **This is a proposal, and nothing in it is in force.** The designer
asked for it, in the answer that the promoter forwarded that day, before any change to
the decisions or to the contrast. Until it is reviewed, `docs/decisiones.md`,
[ppc-contrast.md](ppc-contrast.md) and the rules of the project stay as they are.

**Two projects.** The *investigation* is the one that analyses the binaries
(`os2ppc-internals`, private). The *product* is os2sel4.

**Frame.** On 27 December 2026 the promoter also sent a statement of the objective and the
principles of os2sel4. Section 10 has its text, compares it with the rules in force, and
proposes where to keep it. It is not said yet who wrote it, nor whether it approves these
rules. This document is adjusted to it.

**Marks.** **[S]** comes from that statement. **[L]** is answered by the promoter, on 27
December 2026. **[D]** is asked by the designer. **[P]** is proposed here, to complete it.
A decision number is a rule in force.

## 1. Summary

1. The technique used in the investigation and the information that crosses are two
   things, with two rules **[D]**. Reading instructions is admitted there **[L]**. Here only
   functional and architectural descriptions arrive.
2. What crosses is a **transfer record**: a short description, written anew, with its
   class of evidence (section 5). The repository of the investigation does not cross
   **[P]**.
3. F7 and F8 are not repeated. They are the raw material of the first records **[D]**.
4. PPC is the main architectural reference, and not a mandatory specification. A
   difference alone does not justify a refactoring **[D] [S]**.
5. It needs changes in D-04, D-162 and D-186, and it replaces the rule of interfaces
   only (section 8). Of the points of section 9, the promoter answered three; the
   others are open, and the review of the designer is pending.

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

- The knowledge serves four purposes **[S]**: to understand the semantics, to recover
  architectural principles, to identify limitations, and to evaluate alternatives of
  design. A record says which one it serves **[P]**.
- The investigation is not a specification **[D] [S]**. A record never becomes a requirement
  without a decision and a spec.
- What we have stays while it is correct, compatible and adequate for the evolution of
  the system **[D] [S]**.
- A difference with PPC opens an entry in a table, not a task **[P]**.

The statement gives five criteria for **every architectural decision**, and not only for
those that come from PPC **[S]**. The designer had asked for two more, for the proposals of
change **[D]**. They are kept, marked:

| Criterion | Question | From |
| --- | --- | --- |
| Problem | Which failure, limit or need of os2sel4 does it solve? Without one, there is no proposal | [P] |
| Capabilities of seL4 | Does it fit its capabilities, IPC and scheduling, or does it depend on the IBM microkernel? (D-10) | [S] [D] |
| Cost of implementation | Work, risk, and what must be tested again | [S] [D] |
| Compatibility | What changes for an OS/2 program? (D-99, D-178) | [S] [D] |
| Maintainability | More or fewer parts, states and special cases? | [S] [D] |
| Future evolution of OS/2 | Does it make the 64-bit API and other architectures easier or harder? (D-96, D-186) | [S] [D] |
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

## 8. What would change

| Rule in force | Says | Would change to |
| --- | --- | --- |
| D-04 and its precision | Sources: IBM documentation and findings of REA as behaviour. The documents of the corpus chosen by the promoter are valid | The classes of section 3 are added. **Without this, everything that enters the MCP could be read as a valid source of the same rank as IBM** |
| D-05 | REA observes, the conversation decides, Claude Code implements | The same separation, with the roles of section 4 |
| D-162 | Forbids disassembling IBM binaries, in general | It stays, except for the PPC investigation, under these rules |
| D-186 | We follow PPC while it does not contradict our decisions; every difference goes to a table before anything is recorded | PPC is the main architectural reference, and is not followed as an obligation **[S]**. It is known in two ways, the IBM documentation and the records, which keep their class. A difference does not by itself justify a refactoring |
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
| D-186 (precision) | OS/2 for PowerPC is the main architectural reference of the project, and not a mandatory specification of implementation. It modifies the phrase «the project follows the architectural decisions of OS/2 PPC while they do not contradict its own»: the project consults them, and adopts them when they are suitable by the criteria of [the decision on the objective, section 10]. The reference is known by the documentation of IBM and by the transfer records (D-04, precision), which keep their class. The existing solutions stay while they are correct, compatible and adequate for the evolution of the system, and no difference with OS/2 PPC justifies a refactoring by itself. The obligation to consult it before a decision, the table of differences and the three questions on the cost of extension do not change. A difference known only from a transfer record is noted in the table, and does not stop the work. | Proposed |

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

| 7 | Does the statement of section 10 approve these rules, and who wrote it? | Open, for the promoter |
| 8 | Where is the statement kept? | Open. A new decision, cited by the others (section 10) |

**The pilot.** Three draft records are in [ppc-records-draft](ppc-records-draft/README.md):
the locks of a file (`RE-C`), the separation of the console (`RE-I`) and the shutdown
(`RE-P`). They let the designer judge the rules with examples.

**After the review.** With the approved text, the decisions are recorded where it
corresponds, the marks of the contrast change, and the promoter reviews the records.

## 10. The statement of objective and principles

Received from the promoter on 27 December 2026. The original rules; the translation
follows it.

> El objetivo de os2sel4 es construir una implementación moderna, abierta y fiel a OS/2,
> utilizando seL4 como microkernel.
>
> OS/2 for PowerPC constituye su principal referencia arquitectónica, pero no una
> especificación obligatoria de implementación.
>
> El conocimiento obtenido mediante ingeniería inversa se utilizará para comprender la
> semántica, recuperar principios arquitectónicos, identificar limitaciones y evaluar
> alternativas de diseño.
>
> Las soluciones existentes se conservarán mientras sean correctas, compatibles y
> adecuadas para la evolución del sistema.
>
> Ninguna diferencia respecto de OS/2 for PowerPC justificará por sí sola una
> refactorización.
>
> Las decisiones arquitectónicas deberán considerar las capacidades propias de seL4, el
> coste de implementación, la compatibilidad, la mantenibilidad y la evolución futura de
> OS/2.

Translation:

> The objective of os2sel4 is to build a modern, open and faithful implementation of OS/2,
> using seL4 as the microkernel.
>
> OS/2 for PowerPC is its main architectural reference, but not a mandatory specification
> of implementation.
>
> The knowledge obtained by reverse engineering will be used to understand the semantics,
> recover architectural principles, identify limitations and evaluate alternatives of
> design.
>
> The existing solutions will be kept while they are correct, compatible and adequate for
> the evolution of the system.
>
> No difference with respect to OS/2 for PowerPC will by itself justify a refactoring.
>
> The architectural decisions must consider the capabilities of seL4, the cost of
> implementation, the compatibility, the maintainability and the future evolution of OS/2.

### Against what is in force

| Statement | In force | Result |
| --- | --- | --- |
| Main reference, not mandatory | D-186: the project **follows** PPC while it does not contradict its own decisions; since 1 November 2026, it is «the architectural guide, not only a reference» | **Differs.** The statement gives more freedom. D-186 needs the precision of section 8 |
| No difference justifies a refactoring by itself | D-186 asks for a table and a review before anything is recorded. `CLAUDE.md` asks to stop before a discrepancy | **Compatible, but not equal.** The statement does not say whether the stop remains. The draft keeps it for the IBM documentation |
| Reverse engineering serves four purposes | D-04 admits findings as behaviour; D-162 forbids disassembly | **Differs.** It needs the precisions of section 8. «Reverse engineering» is said in general; these rules read it as the PPC investigation |
| «To understand the semantics» | A compatibility value needs IBM or an observation (D-04, D-178) | Compatible if to understand is not to take values. The limit of section 3 stays |
| «Faithful implementation of OS/2» | Fidelity is the observable behaviour (D-99), at the level 4.5 of the API, with ArcaOS as oracle (D-178) | **To be precise about.** PPC is another OS/2: for example, it offers VIO only in 32 bits (*First Look*, pp. 101-102). I propose: faithful in behaviour, by D-99 and D-178; PPC for the architecture |
| «Implementation of OS/2» | D-96: the product is a 64-bit operating system with OS/2 compatibility, and not only an OS/2 personality; it has neutral services and a native ABI | **To confirm.** They agree if D-96 does not change. Read alone, the phrase could reduce the product to the personality |
| «Open» | GPL version 2 (D-33) | Agrees, if it means the licence |
| «Modern», with seL4 | D-08, D-96 | Agrees |
| Solutions kept while correct, compatible and adequate | A closed decision changes only by another decision | Agrees, and gives the test |
| Five criteria for every architectural decision | D-186 asks three questions, on the cost of extension | Adds capabilities of seL4, cost, compatibility and maintainability. Performance and modern hardware, asked by the designer, are not in the statement: section 6 keeps them |

### Where to keep it

Only a proposal. **One place has the text, and the others cite it.**

| Place | Content |
| --- | --- |
| **A new decision in `docs/decisiones.md`** (recommended) | The complete statement, with its relation to D-96, D-99, D-178 and D-186. It is above a precision of D-186, because it speaks of the product and of every decision, and not only of PPC. That file is the source of truth of the design |
| `docs/arquitectura.md`, section 1 | One or two sentences with the citation. Today it says «OS/2 for PowerPC is the architectural guide (D-186)» |
| `CLAUDE.md`, direction of the architecture | The same change of words, and whether the stop before a discrepancy remains |
| `README.md` | Nothing by now. Its public goal, «a modern 64-bit operating system that runs OS/2 applications», already agrees with D-96 |

Draft of the row, with the number to be assigned:

| ID | Decision | State |
| --- | --- | --- |
| D-(new) | Objective and principles of the project. [The six sentences of the statement.] Precisions: (1) «faithful» refers to the observable behaviour (D-99) at the level of D-178; (2) D-96 does not change: the product is a 64-bit system with neutral services and OS/2 compatibility; (3) the transfer of knowledge from the investigation of OS/2 PPC follows D-04 and D-162 with their precisions. It modifies D-186 as its precision says. | Proposed |

The three precisions are mine **[P]**, and need the answer of the promoter.
