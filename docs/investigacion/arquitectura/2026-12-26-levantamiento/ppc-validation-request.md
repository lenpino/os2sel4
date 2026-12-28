# Request to the investigation of OS/2 PPC: validation, and three records

28 December 2026. From os2sel4, for the analysis agent of `os2ppc-internals`. Approved by
the promoter on that day. It can be read alone: it needs no access to the os2sel4
repository. It refers to the delivery at commit `9bdd78f`.

**What is asked:** three data of the copy, the validation of a few findings, and three
records completed for the review of the promoter. **F7 and F8 are not repeated** outside
this list.

## 1. Data of the copy

1. The version of OS/2 PPC studied, and the origin of the copy.
2. A table of the binaries studied, with name, size and complete SHA-256. The records need
   at least: the file server program (its hash starts with `b9946757bede`), `DOSCALLS`
   (starts with `598cd0dc47eb`), the OS/2 Server, Presentation Manager, `OS2CHAR`, `EWS` and
   its client library, `VIDEOPMI`, the driver of the console, the programs of the start
   logo and of the start messages, the virtual terminal, the power driver and the separate
   utility of the shutdown.

## 2. Findings to validate

| Finding | Why its evidence is not enough | What would settle it |
| --- | --- | --- |
| H0037, H0052 | They cite only a report | The direct evidence of each one, by reference |
| H0081 | It does not come from the usual tool | The same passage read with a complete tool, or the reason why the other way is complete |
| H0106 | It depends entirely on the partial decoder | The same passage read with a complete tool, with checked operands |
| H0102, H0103, H0104, H0109, H0110 | The part that used the partial decoder | The same. For the callers of the operation that writes and dismounts, also the indirect calls, or the word «identified» stays |

To repeat the reading with the same method does not validate a finding: **the limitation of
the method must be resolved.** For each one, answer:

- result: confirmed, corrected, or not resolved;
- method used, and which limitation it resolves;
- class after the validation: it passes from `RE-P` to `RE-C` only if no limitation stays;
- where the evidence is kept, by reference. The evidence itself is not sent.

If a finding cannot be validated, say so. It stays `RE-P`, and that is a valid answer.

## 3. The three records

The drafts are `PPC-FS-001`, `PPC-CON-001` and `PPC-SHUT-001`. They are delivered with this
request.

| Record | What is missing |
| --- | --- |
| PPC-FS-001, locks of a file | Version; complete SHA-256 of the file server program. Check each statement against H0028 to H0030, H0032 and H0044 |
| PPC-CON-001, separation of the console | Version; SHA-256 of all its modules. Check each statement against H0115 to H0119 and H0122 |
| PPC-SHUT-001, end of the system | Version; complete SHA-256 of its binaries. The validation of section 2 for statements 1, 2 and the second part of 5, and the class that results |

Correct any statement that does not say what the finding supports. The table «Review» of
each record is for the promoter: leave it empty. The records stay in draft until his
approval.

**Later the same day** the promoter approved the three records with these data pending. This
request is prepared and not delivered. A corrected record goes back to him.

## 4. Rules for the text that is delivered

- Only functional and architectural descriptions, in own words.
- No code, instructions, disassembly, pseudocode, internal names, addresses, offsets,
  layouts of structures or message numbers. Names of modules and published APIs are allowed.
- One class for each statement: `IBM` (documentation, with printed page), `RE-I`
  (interfaces or configuration), `RE-C` (instructions, or text strings), `RE-P` (partial
  method), `INF` (inference), `HYP` (hypothesis).
- The evidence is static. Write «the code of the copy describes», and not «the system does».
- An absence is «not identified», with where and how it was searched.
- No proposal for os2sel4.

## 5. Not part of this request

The questions on the loader, the first shell, the sessions, the signals, the OS/2 Server and
the end of file of the console (points 3 to 8 of the list prepared for the next batch) wait
for another request. They are new study, and not validation.

**Delivery:** to the promoter, who passes it to os2sel4.
