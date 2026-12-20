# H10b: the integrated test

Spec H10, section H10b; D-344 (7): «an integrated test, on subdirectories
prepared in ArcaOS (creating directories is out of H10b): files created and
modified inside them, a program run through a relative path, a reboot, the
files read back, the host checker and `CHKDSK` in ArcaOS».

The image `h10bi` (B only) is built by `scripts/build.sh B h10bi`. It has
the servers of `h10b` with the letters of D-288 (`C:` ram, `D:` bootfs,
`E:` the FAT16 volume) and `libpath` `.` then `D:\`. `H10BI.EXE` of the
bootfs runs once per boot.

| File | Content |
| --- | --- |
| `h10bi.c` | `H10BI.EXE`: the cases, one `S0 H10BI.<case> <field>=<value>` line per datum on COM1 |
| `servers.toml`, `CMakeLists.txt` | The image |

## Steps

1. **ArcaOS, session 1.** `scripts/h10bi_arcaos.sh preparar` writes a fresh
   copy of the H9 template, `out/discos-h10bi/arcaos/e.img`, and puts
   `H10KID.EXE` in `Y:\H10BI`. In ArcaOS the disk is `E:`. The session
   prepares `C:\H10R1\BI`, creates `E:\H10I\DATOS` and `E:\H10I\PROG`,
   writes `E:\H10I\DATOS\VIEJO.TXT` with `ECHO`, and copies `H10KID.EXE` to
   `E:\H10I\PROG`.
2. **os2sel4.** `scripts/test-h10bi.sh B` copies that disk and boots
   `h10bi` twice over the copy:
   - Boot 1: from `E:\H10I\DATOS`, with relative names only, it creates
     `NUEVO.TXT` (3000 bytes, two clusters) and `..\PROG\LOG.TXT`, appends
     a line to `VIEJO.TXT`, and runs `..\PROG\H10KID.EXE`.
   - Boot 2: it reads the three files back.
   `scripts/h10bi.py comprobar` then checks the lines of both boots and
   runs the host checker of `test/comprobador/` on the disk. It also checks
   that the files hold in the image what boot 2 read.
3. **ArcaOS, session 2.** `scripts/h10bi_arcaos.sh chkdsk` copies the disk
   after boot 2. ArcaOS runs `CHKDSK E:` on it and reads the files back.

The instructions of both sessions are in
`docs/investigacion/h10/2026-12-20-h10b/arcaos.md`. To try the image before
session 1, `scripts/h10bi.py simular` writes a disk with the same
preparation, made without ArcaOS:
`scripts/test-h10bi.sh B out/discos-h10bi/simulado.img`. Only the disk of
the session counts for H10b.
