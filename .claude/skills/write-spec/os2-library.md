# The MCP `os2-library`: access and traps

Read it in step 2 of `write-spec`. The general rules of search and citation are in `CLAUDE.md`
(«Biblioteca de documentación», «Contexto operativo OS/2») and in
`docs/guias/E7-revision-independiente.md`.

## Access

It runs only in the iMac of the promoter. Try in this order, and check with a real query:

| Where you are | How |
| --- | --- |
| A session in the iMac | The tools `os2_search`, `os2_get_chunk`, `os2_get_context` and `os2_list_sources` of the server |
| The cloud, with the iMac linked | The same tools with the prefix `mcp__remote-devices__os2-library__`. They may be deferred: load them with ToolSearch. The linked computer can be another one, without the MCP: check its name |
| The cloud, without them | A Remote Control session in `~/os2sel4` of the iMac, read only. It receives the questions and returns the citations with their locators |

If none answers, tell the promoter what you tried. Meanwhile go on only with the scope and with what the
code shows.

## What not to open

`~/os2corpus/ppc-fichas-por-revisar/`, `~/os2corpus-restringido/`, the repository of the investigation,
and, in `docs/investigacion/arquitectura/2026-12-26-levantamiento/`, `ppc-contrast.md` and
`ppc-records-draft/`. They are not sources of the design.

## Traps (observed with version 1.5.0, 30 December 2026)

- **A search returns one result for each page, and a list of sources two,** whatever the `limit`.
  Advance `offset` until `next_offset` is `null`.
- **To list the records,** search «Título» in `words` mode with `source_path_prefix: "ppc-fichas"`, and
  go through all the pages. The records in English also say «Título». `ppc-fichas/`, `os2powerpc/` and
  `l4/` are filters of the MCP, not folders of the disk.
- **Search the records in Spanish and in English.**
- **Most records have two fragments,** and the limits can be in the second one. `os2_get_chunk` gives
  one, and its `has_more: false` only means the end of that fragment. If `chunks` in `os2_list_sources`
  is more than 1, use `os2_get_context` with `scope=source` and follow `next_context` to the end.
- **The class belongs to each statement, not to the record.** Cite that of the one that you use.
- **`words` needs all the words in the same fragment.** Use one to three, and try with fewer before you
  write «not located».
- **A long text arrives cut,** also with a large `max_chars`. Follow `continuation` while `has_more` is
  true; `metadata=compact` leaves more room for the text.
- **«Not located» needs a positive control** in the same scope. It does not mean «does not exist».
- **The seL4 manual of the corpus is older than the kernel** (16.0.0 and 17.0.0; D-342, 7). Search in
  it, check the statement in `kernel/seL4/manual/` or in the code of the kernel, and cite the version
  that you read.
- **E7 plan:** there is no `--task-type` for a design; use `document_research`. If it gives only a
  generic route, note it and go on with the MCP.

Write in the spec the version of the server, the index generation and the date. A long log of queries
goes in its report, in `docs/investigacion/`.
