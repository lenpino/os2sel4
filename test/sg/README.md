# ArcaOS probe of Spec SG, R1

Spec SG (`docs/specs/SG.md`), R1: what ArcaOS does with the file management
calls on a FAT16 volume. The probe runs only in ArcaOS, in the session of
`docs/investigacion/sg/2026-12-28-sg-r1/arcaos.md`, and writes lines in the
format of the S0 probes, `S0 SGR1.<case> <field>=<value>`. It records the
outcomes and assumes none.

| File | Content |
| --- | --- |
| `sgr1.c` | `SGR1.EXE`: eleven groups of cases, one per run |
| `sgr2.c` | `SGR2.EXE`: the cases of group f that did not run in the first session |
| `sg.h`, `sg.lnk` | The six calls that the other probes do not declare or import (row «Spec SG, R1» of `docs/fuentes.md`) |
| `RUN.CMD` | Runs every group, then `CHKDSK E:`, and copies the outputs to `Y:` |
| `sgr3.c` | `SGR3.EXE`: the cases that `SGR2.EXE` did not reach, one per run |
| `RUN2.CMD`, `RUN3.CMD` | The same for `SGR2.EXE` and `SGR3.EXE` |
| `SGR1.sha256`, `SGR2.sha256`, `SGR3.sha256` | The binaries of the three sessions |

| Group | Question of Spec SG | Precision of the review |
| --- | --- | --- |
| a | A file in use: nine modes, by the same process and by another; a process that ends without closing | 1 |
| b | Errors of `DosDelete` and `DosForceDelete` | — |
| c | `DosCreateDir`: errors, entry and contents of a new directory | — |
| d | `DosDeleteDir`: contents, current directories, a search in progress | 3 |
| e | `DosMove`: names, targets, drives, directories in use and circular moves | 1, 3 |
| f | `DosQueryPathInfo` and `DosQueryFileInfo`: levels, buffers, handles | 4 |
| g | `DosSetPathInfo` and `DosSetFileInfo`: dates, attributes, `flOptions`, modes | 6 |
| h | The date of the last write and ARCHIVE after each use of a file | 6 |
| i | Opens of read-only, hidden and system files, with replacement | 6 |
| j | A search whose directory is renamed or removed | 6 |
| z | `DosCreateDir` and `DosMove` with a full root | — |

`scripts/s0-build.sh` builds it into `out/s0/sg/`. `scripts/sg_r1.sh`, on
macOS, prepares the shared folder and the disk. No existing binary changes
(D-293): the probe links the unchanged objects `h10.o` and `h10pc.o`.
