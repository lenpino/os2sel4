# Survey of the architecture of os2sel4 before DP1

26 December 2026. Repository read at commit `2f220d2`, after the closing of H10.
Documentation only: no code, test, script or configuration changed, no
measurement was made and no decision is recorded. The architect and the promoter
review the findings and the options.

| Document | Content |
| --- | --- |
| [survey.md](survey.md) | Part 1: the real system |
| [tensions.md](tensions.md) | Part 2: eleven points of tension, with options |
| [arquitectura.md](../../../arquitectura.md) | Part 3: the architecture document, in English, and its diagrams |
| [ppc-analysis-plan.md](ppc-analysis-plan.md) | Part 4: plan for the analysis of OS/2 PPC, by stages; the mapping will arrive in a section of the local documentation MCP |
| [ppc-contrast.md](ppc-contrast.md) | Added on 27 December 2026: review of the first batch of the mapping, contrast with the IBM documentation and comparison table. It marks the method of each statement. Not a source for the architect or the developer |
| [ppc-transfer-rules.md](ppc-transfer-rules.md) | Added on 27 December 2026: rules for the transfer of knowledge from the OS/2 PPC investigation, approved that day and precised on 28 December |
| [ppc-validation-request.md](ppc-validation-request.md) | 28 December 2026: request to the analysis agent of the investigation. Data of the copy, validation of nine findings, and the three pilot records |
| [ppc-records-draft/](ppc-records-draft/README.md) | Added on 27 December 2026: three transfer records, to test those rules. Approved by the promoter on 28 December 2026, with data pending |

## Summary

1. **The division of the system is sound.** The graph of calls has no cycle, the
   declaration agrees with the code, data does not pass through `objects` or
   `os2`, and the neutral servers do not know OS/2, with one recorded exception.
2. **The disk is what limits the rest.** `files` works synchronously, so `objects`
   and `os2` wait for it. The walk of the FAT costs less than the hypothesis
   said. The largest cost found is another one: a `DosWrite` that adds a cluster
   reads the whole FAT, about 0.29 s on the H9 disk by calculation. Nobody has
   measured it.
3. **The system starts, but nobody owns what comes after:** the end of the
   interpreter, the shutdown and the fault of a server.
4. **The product has no description.** The configuration called production has
   neither a disk nor a first program; the only image with a prompt is a test.
5. **All the evidence with OS/2 programs comes from one platform,** with nested
   VT-x and one core.

The hypotheses of the architect: all seven are confirmed. The first one is
corrected in the cost of the FAT. Four tensions were added: memory limits,
isolation, the text session and the size of `os2.c`.

No defect of security or of data corruption was found that would stop the work.
One accepted condition deserves attention: the isolation between OS/2 processes
assumes that the monitors are correct (D-207; survey, 11.2; T4).

## Method

- The code was read first, and then the decisions, specs, reports and incidents.
  Each claim has its file and line, decision or report. The marks are in
  [survey.md](survey.md).
- A script checked that each cited file and line range exists. It does not check
  the meaning.
- `knowledge/query/context.py` was used first. Its coverage is **incomplete**: only
  D-205, D-211, D-275, D-277 and D-278 have an interpreted meaning; the other
  answers were raw extraction or «out of the pilot». The originals were read.
- OS/2 PPC: MCP `os2-library` 1.5.0, index generation
  `sha256:ac92b637819544dfd8d185cdad3ed618e229dbd70e25653050a540bc72362d0c`, and
  an E7 plan (`os2sel4-arch-survey-20261226`, not degraded). The provenance of the
  *First Look* is inferred in the index, and its text is not verified. Printed
  pages were deduced from the footers.
- Before rewriting `docs/arquitectura.md`, I looked for its dependents: links in
  the README, contracts, specs and two component READMEs; `scripts/revisar.py`,
  which only includes its text; and hashes in `docs/conocimiento/` and
  `knowledge/`, tied to old commits that already differed. Nothing breaks. The
  names of the linked diagrams were kept.

## Discrepancies

Recorded, not corrected. I do not say which side is right.

**Between the code and a decision or a contract**

| # | One side | The other |
| --- | --- | --- |
| 1 | D-58: a server fault stops the system | Without a debug kernel only the root task is suspended (`roottask/servicio.c:238-246`) |
| 2 | `docs/contratos/ejecucion-os2.md:37`, `91`, `126-127`: LDT selectors give `#GP`; the thread does not return after an exception; no `ERROR_INTERRUPT`; no exception chain | LDT since H6b (D-275), exceptions delivered since H7b (D-297), waits interrupted since H10d (D-348) |
| 3 | `docs/contratos/servicios-internos.md`, section 2: neutral states up to 13 | The IDL has states up to 24 |
| 4 | `idl/core/xfer.toml:4`: deferred operations that use the window are not allowed yet | `io.read` of `pipes` and `console` is deferred and uses the window |
| 5 | `calls` of `idl/servers.toml`: only `proc` and `os2` declare the root task | Every server calls `task.ready` |
| 6 | Rule A1: `memory` is neutral | `servers/memory/presupuesto.c` uses the layout of OS/2; it is the recorded exception |

**Between the code and its own comments or READMEs**

| # | Text | Code |
| --- | --- | --- |
| 7 | `monitor/monitor.c:5-8` and `989-995`: the thread does not return to the guest; there are no handlers | `entregar` delivers the exception (`monitor/monitor.c:1231-1262`) |
| 8 | `idl/servers.toml:4-5`: boot order without `files` and `pipes` | `boot_order` includes them |
| 9 | `idl/README.md` does not mention `files`, `pipes` or `time` | They are in `idl/core/` |
| 10 | `lib/files/README.md:18`: no subdirectories | Subdirectories since H10b (D-339) |
| 11 | `servers/files/README.md:77`, `servers/files/servidor.c:29`, `servers/files/disco.c:300-302`: disk only in the images of H9 | The images of H10 use it |
| 12 | `servers/memory/README.md:100`, `122`: 96 255 objects | 92 159 measured in H10a (report, 6.4) |
| 13 | `servers/memory/README.md:172`: only the console has a window | Also `files`, `pipes` and `os2` |
| 14 | `tools/stubgen/tests/test_h6.py:53`: 15 provisional entries of `DOSCALLS` | 10, and 1 of `NLS` |

## Corrections of `docs/arquitectura.md`

| Subject | Before | Now |
| --- | --- | --- |
| Date and scope | 15 November, D-01 to D-244 | 26 December, up to D-350 |
| Language and form | Spanish, 565 lines, by milestone | English, current state, links to specs and decisions |
| Servers | Six, without `files` and `pipes` in the list and in two diagrams | Eight, in boot order |
| LDT | «Does not exist yet» in one section, described in another | It exists for each process |
| Loader | Reads the CPIO directly | Reads through `files` (D-343) |
| Exceptions | The thread never returns; H7b not started | Delivered to the program (D-297) |
| Signals | Absent | Ctrl+C (D-348) |
| File systems | Two PFS; subdirectories and FAT16 not mentioned | Three, with FAT16 read and write, and subdirectories |
| Transfer window | Only `console` | `console`, `files`, `pipes` and `os2` |
| H9 | R1 in progress | Closed |
| H10 | Absent | Interpreter, directories, line input, Ctrl+C, image `h10` |
| Limits and open points | Spread in the text | «Known limits» and «Open tensions» |
| Table of state by spec | In the document | Removed: each spec has its result |
| Details of `time`, mutexes, DLL termination, text console, quality levels | In the document | In ST, SM, S13, H6, H6b and SQ, and in the component READMEs |
| Diagrams | Five in Spanish, partly stale | Context, components, path of a call, memory and monitor redrawn; boot and path of a file are new |

Three diagrams are no longer shown by the document and were not changed:
`procesos-archivos-pipes.svg`, `consola-texto.svg` and `generacion-stubs.svg`
(the last one is still linked by spec S2).

## Not reviewed

- **Nothing was run:** no build, test or measurement. Behaviour comes from reading
  and from earlier reports.
- **The generated code** was read by examples, not entirely; neither was
  `stubgen`.
- **Security:** it was a reading, not an audit. The FAT16 and LX parsers were not
  reviewed against hostile input.
- **The cost of a write** that grows a file is a calculation, not a measurement.
- **The bugs** of `docs/revision-bugs/` were not checked again one by one.
- **The seL4 manual** in the corpus is 16.0.0, and the kernel is 17.0.0.
- **OS/2 PPC:** only the cited sections of the *First Look* and of the PFS manual
  were read. `os2_ppc_arq.pdf` has images without text.
- **Configuration C** has no machine.

## Questions for the promoter

1. Which programs should work in the next stage? It decides T1, T3 and T7.
2. Is the product the console image with a screen, a keyboard and a disk (T5)?
3. When could there be a machine for configuration C (T6)?
4. Which threat must the system contain: errors, or attacks (T4)?
5. Which rule applies to the reverse engineering of OS/2 PPC, given D-04 and D-162,
   and to reading its results in the documentation MCP?
   See [ppc-analysis-plan.md, section 8](ppc-analysis-plan.md#8-points-for-the-promoter).
   Answered in part on 27 December 2026; what remains is in
   [ppc-contrast.md, section 8](ppc-contrast.md#8-what-the-promoter-must-answer).
