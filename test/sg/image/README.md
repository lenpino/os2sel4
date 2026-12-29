# Image sg: the contrast of file management with ArcaOS

Spec SG; D-352. `scripts/build.sh B sg` builds it from `servers.toml` (B only):
the servers of `h10b`, and `SG.EXE` in the bootfs.

| File | Content |
| --- | --- |
| `sgi.c` | `SG.EXE`: the cases of the ArcaOS probes `sgr1.c` and `sgr3.c`, which it includes |
| `diferencias.toml` | Every difference with ArcaOS and its class |
| `servers.toml`, `CMakeLists.txt` | The image |

`SGR1.EXE` and `SGR3.EXE` themselves do not load before R4, because they import
`DosDeleteDir`. `SG.EXE` compiles the same source with that call giving 1.
`DosCreateDir` is a provisional entry that gives 1, so `scripts/sg.py` makes the
directories on the disk. The probes make every file, with its attributes and its
date. R4 removes what is left of this.

## Cases (R2 and R3)

- The groups a, b, e, f, g, h and i of `sgr1.c`, one process each, as in ArcaOS.
  The groups c, d and j are of R4, and z, the full root, too: it needs
  `DosCreateDir`.
- The 13 cases of `sgr3.c`, one process each.

One process per group matters. A `DosOpen` that fails leaves 0 in the handle, and
the probes then write on it and close it: it is the standard input of their
process. The text of those writes, `x` or `xy`, comes out in COM1 before the next
line of the probe, and the scripts accept it there.

`scripts/test-sg.sh B` builds the disk, boots the image in VMware Fusion and
compares COM1 with `docs/investigacion/sg/2026-12-28-sg-r1/arcaos/`
(`scripts/sg_contrastar.py`): the first session, the second one (`sgr2/K.TXT`)
for the cases of group f that the first one did not reach, and the third one.
Every difference must match a rule of `diferencias.toml`, and every rule must
match a difference. `scripts/ci.sh` does not include it before the close of the
spec (R5).
