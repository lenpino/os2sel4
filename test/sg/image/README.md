# Image sg: the contrast of file management with ArcaOS

Spec SG; D-352. `scripts/build.sh B sg` builds it from `servers.toml` (B only):
the servers of `h10b`, and `SG.EXE` in the bootfs.

| File | Content |
| --- | --- |
| `sgi.c` | `SG.EXE`: the cases of the ArcaOS probes `sgr1.c` and `sgr3.c`, which it includes |
| `diferencias.toml` | Every difference with ArcaOS and its class |
| `servers.toml`, `CMakeLists.txt` | The image |

`SGR1.EXE` and `SGR3.EXE` themselves do not load yet, because they import
`DosMove` (R3) and `DosDeleteDir` (R4). `SG.EXE` compiles the same source with
both calls giving 1. `DosCreateDir`, `DosSetPathInfo` and `DosSetFileInfo` are
provisional entries that give 1, so `scripts/sg.py` makes the directories and
the read-only files on the disk. Each round removes what it makes unnecessary.

## Cases (R2)

The groups a, b and f of `sgr1.c`, the cases `i.ro_*` of group i over a file that
is read-only on the disk, and the 13 cases of `sgr3.c`, one process each.

`scripts/test-sg.sh B` builds the disk, boots the image in VMware Fusion and
compares COM1 with `docs/investigacion/sg/2026-12-28-sg-r1/arcaos/`
(`scripts/sg_contrastar.py`). Every difference must match a rule of
`diferencias.toml`, and every rule must match a difference. `scripts/ci.sh` does
not include it before the close of the spec (R5).
