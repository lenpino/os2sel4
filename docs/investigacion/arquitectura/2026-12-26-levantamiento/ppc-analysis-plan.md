# Part 4: plan for the analysis of OS/2 PPC

This is only a plan. A functional mapping of the real components of OS/2 for
PowerPC is being made in parallel, by another project that analyses its binaries.
It was not available when this plan was written, on 26 December 2026.

**State on 27 December 2026.** A first batch arrived, as a repository and not yet
through the MCP. Its review, the answers to Q1-Q15 and the table of section 5 with
the column «mapping» are in [ppc-contrast.md](ppc-contrast.md). Most of that
batch was obtained by reading instructions. The promoter accepted that method on 27
December 2026, with the rules of [ppc-transfer-rules.md](ppc-transfer-rules.md). The text below is the plan as it was before the
delivery; the contrast corrects the column «Corpus» for Q5 and Q7.

**How it arrives** (the promoter, 26 December 2026). The local documentation MCP
(`os2-library`), which this project already uses as its reference, will have a
specific section with the information of that project. That project follows
os2sel4 and reviews the points that matter at each stage of its development. In
this plan, that has three effects, which are our reading and not the words of the
promoter:

- the material arrives **in batches, by stage**, and not as one delivery;
- the priorities of section 1 are the default order, and the stage in course
  decides which questions go first;
- the material will be next to the IBM documentation, in the same tool, so its
  origin must be visible in each result (section 3).

**Rule of use.** PPC is a guide, not source code (D-04, D-186). Only functional
descriptions that we write enter this repository. No binaries, disassembly,
decompiled code, or translation of that code enter it, not even as pseudocode or
as an attachment to a report.

## 1. Questions, by priority

They come from the [tensions](tensions.md). At the start of each stage, the
architect and the promoter choose the questions that the stage needs, and that
list is what the PPC project receives. A question that no stage needs waits,
whatever its priority. The next stage is not defined yet, so the order below is
only the default. «Corpus» says what the IBM
documentation already answers: *part*, *no* (not located in the searches made) or
*yes*.

| # | Question | Tension | Corpus |
| --- | --- | --- | --- |
| **Priority 1: they condition the next decisions** | | | |
| Q1 | In File Services, how many threads serve requests, what does each one wait for, and which locks protect a volume and an open file? | T1 | Part: several threads (First Look, p. 43) |
| Q2 | How does a read travel from the PFS to the device driver and back: who owns the buffer, who waits, and what can be served meanwhile? | T1, T4 | Part: the pager does it (pp. 42-43) |
| Q3 | What does the cache keep, when does it write, and who orders it to empty? | T1, T2 | Part (pp. 42, 69-71; PFS manual) |
| Q4 | How does the OS/2 Server load a module: who reads the file, in what units, and which other requests can it serve meanwhile? | T1, T3 | Part (pp. 65-66) |
| Q5 | Who starts the first shell, what happens when it ends, and who decides? | T2, T8 | No |
| Q6 | What is the real order of the shutdown, and what happens if a server does not answer? | T2 | Mostly: ordered messages, and it waits for each server, trusted to answer in release 1.0 (pp. 69-71) |
| Q7 | What happens when a system server fails? | T2 | Yes for release 1.0: no restart (p. 72). The mapping can confirm it |
| **Priority 2: they condition a stage** | | | |
| Q8 | Which drivers ran in the kernel and which in user space, and what is their interface with File Services? | T4 | Part (p. 31) |
| Q9 | How does the owner of a session receive keys and events, and how does the focus change? | T8 | Part (pp. 32-35) |
| Q10 | How does a server protect the data of a client from another client? | T4 | No |
| Q11 | Which calls does each client DLL solve by itself, and which go to a server? | T7, T9 | Part (pp. 56-58, 63) |
| Q12 | When are the pages of a module brought into memory, and when is a DLL without users unloaded? | T3 | Part (p. 62) |
| **Priority 3: useful, they block nothing** | | | |
| Q13 | How is an exception or a Ctrl+C delivered to a thread that waits in a server? | Contrast of D-297 and D-348 | Part for exceptions (pp. 64-65); no for Ctrl+C |
| Q14 | Which internal parts does the OS/2 Server have, and what do they share? | T10 | Part (pp. 53-54) |
| Q15 | Which part of the design was different from what IBM published? | All | No |

T5, T6 and T11 are ours: PPC does not answer them, except for the division
between `BOOT.CFG` and `CONFIG.SYS`, which is documented.

## 2. What we need for each component

Components, in the order of their use: File Services, OS/2 Server, bootstrap and
name server, Event/Window Services, device drivers of disk and keyboard, Pipe
Server, default pager, client DLLs.

One card for each, with these fields. An empty field is written «not known»:

| Field | Content |
| --- | --- |
| Responsibility | What it does, and what it leaves to others |
| Interfaces | Operations by function, who calls them, synchronous or not. No structure layouts unless a compatibility question needs them |
| State | What it owns, for how long, and who else can change it |
| Threads and synchronization | Number, creation, what each one waits for, what each lock protects, order between locks |
| Dependencies | Servers and kernel services that it calls, and in which paths |
| Start | Who starts it, what it needs, how it says that it is ready |
| Failures | What it detects, what it answers, what stays inconsistent |
| End | What it does when a client ends, and in a shutdown |
| Kernel dependence | Which part exists only because of the IBM microkernel |

## 3. Acceptance criteria

They apply to each batch. The first batch also decides whether the section of the
MCP is fit for use.

**Of the section in the MCP**

1. A result says that it comes from the analysis of binaries, and is never shown
   as IBM documentation.
2. A search can include only that section, or exclude it. Without this, the
   contrast of section 4 cannot start with the documentation alone.
3. Each entry has a stable identifier, and the index has a generation, so that a
   citation can be found again after the section changes.
4. A corrected or withdrawn entry says so, and does not disappear in silence.
5. It holds functional descriptions only. Raw output of the tools stays in the
   project that analyses the binaries, because a search would show it to whoever
   writes our specs and code.

How the section meets these points is for whoever builds it: this plan does not
propose a format.

**Of each batch**

1. The exact version of OS/2 PPC, and the origin of the copy.
2. For each binary: name, version, size and SHA-256.
3. An index that relates each statement to its evidence.
4. The scope: the stage and the questions that it answers, and which components
   were studied and which were not.

**Of each statement**

| Element | Requirement |
| --- | --- |
| Location | Identifier of the binary, and address or symbol |
| Method | Static reading, execution, table of imports, text strings, or other |
| Observed or inferred | Written apart. An inference names the observations that support it |
| Confidence | High: two independent methods or places. Medium: one direct observation. Low: inference |
| Reproduction | A third person can find the same place |

**Reasons to return a batch:** a statement without location; names of
functions given by the analyst but presented as symbols; an inference written as a
fact; decompiled code or pseudocode inside the descriptions.

A check of ten statements of the batch, chosen at random (all of them if there are
fewer), decides whether the rest is accepted. The person who made the mapping
must repeat them: we do not open the binaries. (Since 28 December 2026, F7 and F8 are not
repeated except to validate a finding without enough evidence.)

## 4. Contrast with the documentation of IBM

1. Write what the documentation says first, with document and printed page,
   following guide E7, **before** reading the mapping, and with its section
   excluded from the search. It avoids reading the document with the answer in
   mind. Cite the mapping by entry identifier and index generation.
2. Compare statement by statement, with one of these results: *agrees*, *the
   mapping gives more detail*, *contradiction*, *only in the documentation*, *only
   in the mapping*.
3. For a contradiction:
   - check that both speak of the same version. The *First Look* is from December
     1995 and describes the first release; the PFS manual is from December 1994;
   - check whether the document describes an intention and the binary the
     result;
   - keep both, with their evidence. Neither wins by default: the documentation
     shows the design, and the mapping shows what was built;
   - if it affects a decision of ours, stop and take it to the architect and the
     promoter with the table of D-186.
4. A negative result is only «not located in this scope».
5. No finding is promoted in the corpus or in E7 without human review.

## 5. Table of comparison

«PPC, mapping» stays empty until a batch is accepted, and fills by stages. «Proposal» stays empty until the
review: it is not filled by the person who does the analysis alone.

| Component | os2sel4 today | PPC, documentation | PPC, mapping | Conflict | Decision in force | Proposal |
| --- | --- | --- | --- | --- | --- | --- |
| File system | `files`: one thread, LFS and three PFS, no cache | One task, several threads; LFS, PFS and pager with a cache (pp. 40-43) | | Threads and cache | D-201, D-283, D-323, D-324 | |
| Disk driver | Inside `files`, polling | Behind the pager; user space, some drivers in the kernel (pp. 31, 42) | | Place | D-320 | |
| Loader | In `os2`, whole module, 440 bytes for each read | In the OS/2 Server, with the aim of a system service (pp. 65-66); pages by pagers (p. 62) | | Preloading | D-19, D-201, D-343 | |
| Personality server | `os2`: one thread, deferred replies | One task, several threads (pp. 53-54) | | Threads | D-201 | |
| Processes | `proc` neutral; tree in `os2` | Process table in the OS/2 Server (p. 59) | | Neutral `proc` is ours | D-112, D-197 | |
| Handles | Table in `objects`; cache in the monitor | Table in the client (pp. 56-58) | | Place of the table | D-122 to D-124 | |
| Pipes | Neutral server `pipes` | Neutral Pipe Server (pp. 48, 63) | | None known | D-285 | |
| Console and sessions | One session; drivers inside `console` | EWS with sessions, owners and queues; drivers apart (pp. 32-35) | | Sessions, place of the drivers | D-263, D-306, D-307 | |
| Memory | `memory` neutral; no pager | Kernel memory objects, default pager and OS/2 pager (pp. 60-62) | | Pagers | D-19, D-114 | |
| Time | `time` neutral; clock page | Direct calls to the microkernel (p. 64) | | seL4 has no such service | D-187 to D-190 | |
| Exceptions | Monitor, and `os2` decides | In the OS/2 Server: a thread for the exceptions of the microkernel, and a component for those that the API raises (pp. 64-65) | | Mechanism | D-105, D-297 | |
| Start | Root task, fixed order, static graph | Bootstrap task, `BOOT.CFG`, name server (pp. 67-69) | | Name server | D-53, D-201 | |
| Shutdown | None | Ordered, by the OS/2 Server (pp. 69-71) | | Missing in ours | None | |
| Failure of a server | The system stops | No restart in release 1.0 (p. 72) | | Different answer | D-58 | |

## 6. Phases

| Phase | Work | Depends on | Deliverable | Review |
| --- | --- | --- | --- | --- |
| P0 | Approve this plan, its questions and the legal points | — | Plan approved | Promoter and architect |
| P1 | Corpus only: cards of the components with what IBM documents, and column «documentation» complete | P0 | One card for each component; list of what the documentation does not answer | Architect |
| P2 | Questions of the stage, in the order that it needs | P0, and the stage defined | List of questions for the PPC project | Architect and promoter |
| P3 | **Blocked.** Acceptance of the batch with section 3 | P2, and the section in the MCP | Acceptance report: accepted, returned or partial | Promoter |
| P4 | **Blocked.** Contrast of the questions of the batch | P1 for those components, P3 | Column «mapping» of those components; list of contradictions | Architect |
| P5 | **Blocked.** Proposals, with the options of the related tensions reviewed | P4 | Table of D-186 for each conflict | Architect and promoter decide; only then is something recorded |

P0 is done once. P1 can be complete from the start, or go ahead of each stage. P2
to P5 repeat at each stage, and P5 should end before the spec of that stage is
approved. If the batch is late, the promoter decides whether the stage waits or
goes on with the documentation alone, and the spec says which.

**What can advance with the corpus alone** (all of P1):

- The PFS manual, chapters of pager, buffers and vnode locking, for Q1 to Q3.
- `APIREF.INF`, `PHYFSREF.INF` and the *API Addendum*, for Q11.
- *First Look*, for the start, the shutdown and the sessions: Q5, Q6 and Q9.
- `os2ppc_first_look.pdf` was read here only in the sections cited in
  [tensions.md](tensions.md); a complete reading is pending.
- `os2_ppc_arq.pdf` has four pages of images without text: a person must read
  them.

**What does not have to wait for PPC:** the measurement of a growing write (T1),
the restart of the interpreter (T2 A), the behaviour of a server fault (T2 D), the
name of the product image (T5 A), the inventory of programs (T7 C) and the machine
for C (T6). If the first batch is delayed, these can be decided without closing a door.

## 7. Risks

| Risk | Sign | Answer |
| --- | --- | --- |
| Copying a solution that depends on the IBM microkernel | It uses memory objects, port sets, port-death notices, message queues in the kernel or thread migration | The field «Kernel dependence» of each card. Ask what problem it solves, and solve that problem with the means of seL4: synchronous endpoints, notifications, capabilities and our own fault handlers |
| Copying a solution made for performance in 1995 | Drivers in the kernel, one task for several services | Do not follow it without a measurement of ours; in seL4 a driver in the kernel is not an option |
| Taking the first release as a finished design | The documentation says «first release» or «release 1.0» | Separate the intention from the state of that release |
| Several threads in a server because PPC has them | T1 F appears as a conclusion of the analysis | D-201 asks for our own measurements; deferred replies may be enough |
| Clean room contamination | Code, pseudocode or names of internal functions in our texts | Whoever reads raw output does not write specs for that component; review of each card before the commit |
| An inference that becomes a fact when it is quoted | Citation without its level of confidence | The level travels with every citation |
| The analysis grows without end | Questions that no tension asks | Only Q1 to Q15; a new question needs a tension |
| A batch is late, or incomplete | P3 does not start | P1 and the list of section 6 go on |
| The mapping is taken for IBM documentation | A citation of the MCP without its origin | Points 1 and 2 of the section in the MCP; every citation names its origin |
| Contamination by an ordinary search | A search for another subject returns entries of the mapping to whoever writes code | Point 5 of the section; the rule that section 8 asks for |
| Only what we ask is studied | A batch that never brings a surprise | Each batch can add what was found outside its questions; Q15 stays open in all the stages |
| A decision rests on an entry that changes later | The generation cited is not the current one | Repeat the contrast of the entries cited by a decision when they change |

## 8. Points for the promoter

These are doubts, not legal opinions.

1. **D-162 forbids disassembling, or dumping the code pages of, IBM binaries.** D-04
   admits findings expressed as behaviour, and forbids decompiled code. Does the
   mapping need a decision that says who may do that work, where it is kept, and
   what may cross to the MCP and to this repository? **Answered in part on 27
   December:** the precisions of D-04 and D-162, and
   [ppc-transfer-rules.md](ppc-transfer-rules.md). Only the promoter and the agents
   of that project read its repository.
2. What do the licence of the copy of OS/2 PPC and the applicable law allow for
   this analysis? The corpus has images of the licence; I did not interpret them.
3. Can the mapping be read by the same person or assistant that later writes specs
   and code? With the MCP this is no longer a separate step: the rules of the
   project ask everyone to search it before working on OS/2.
4. The precision of D-04 (9 December 2026) accepts as valid sources the documents
   of the corpus that the promoter selects. Does it cover this section, or does
   the mapping need its own category? Until there is an answer, this plan treats
   it as neither IBM documentation nor an accepted source.
