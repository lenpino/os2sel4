# Image sg: the contrast of file management with ArcaOS

Spec SG; D-352. `scripts/build.sh B sg` builds it from `servers.toml` (B only):
the servers of `h10b`, and `SG.EXE` in the bootfs.

| File | Content |
| --- | --- |
| `sgi.c` | `SG.EXE`: the cases of the ArcaOS probes `sgr1.c` and `sgr3.c`, which it includes |
| `diferencias.toml` | Every difference with ArcaOS and its class |
| `servers.toml`, `CMakeLists.txt` | The image |

The disk is the H9 template (`scripts/sg.py`). The probes make every directory and every
file, with its attributes and its date.

## Cases (R2 to R4)

- The eleven groups of `sgr1.c`, one process each, as in ArcaOS. The groups c, d, j and
  z, the full root, are of R4.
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
