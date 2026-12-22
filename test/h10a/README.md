# H10a: the loader reads every module through files

Spec H10, section H10a; D-343 (8) and its precision of 17 December 2026.

The image `h10a` (B only) is built by `scripts/build.sh B h10a` from
`servers.toml` and `CMakeLists.txt`. It has the servers of `h9b`: `files`
mounts the FAT16 volume `disk` (E:) over the ATA PIO backend. The OS/2
personality has `libpath = ["E:\\", "D:\\"]` and runs `H10A.EXE` of the
bootfs once. `files` is built with `OS2_FILES_FALLA_LECTURA`: the device
refuses the read of any sector that starts with the 16-byte mark
`H10A-FALLA-LEER!` (`servers/files/disco.c`). Only `E:\FALLA.EXE` carries it.

| File | Content |
| --- | --- |
| `h10a.c` | `H10A.EXE`, in the bootfs: the cases, one `S0 H10A.<case> <field>=<value>` line per datum on COM1 |
| `h10auno.c`, `h10adll.c` | `H10AUNO.EXE` and its `H10ADLL.DLL`, both in E: only, so the DLL comes through LIBPATH |
| `h10ados.c` | `H10ADOS.EXE`, a second LX program of E:; `FALLA.EXE` is a copy with the mark in its second sector |
| `h10anod.c` | `H10ANOD.EXE`, which imports `H10AAUS.DLL`, a DLL that no volume has |
| `servers.toml`, `CMakeLists.txt` | The image |

`scripts/s0-build.sh` compiles the programs into `out/s0/h10a/`.
`scripts/h10a.py disco` writes them, `WTOUCH.EXE` of N4
(`out/s0/sub/WTOUCH.EXE`, unchanged), `CARGALAT.EXE`, `MALO.EXE` (a text)
and `FALLA.EXE` into a copy of the H9 template (`test/fixtures/h9/plantilla`).

## Cases

1. `uno`: `E:\H10AUNO.EXE` runs and calls its DLL; its module name is
   `E:\H10AUNO.EXE`.
2. `dos`: `E:\H10ADOS.EXE` runs with its arguments.
3. `wtouch`: `E:\WTOUCH.EXE`, without arguments as in H7 R5, ends with 1.
   Its `VIOCALLS.DLL` and `KBDCALLS.DLL` come from D: through LIBPATH.
4. `escritor`: with `E:\H10ADOS.EXE` open for writing by `H10A.EXE`,
   `DosExecPgm` gives 32 with the full path of the EXE in `pObjname`, as
   ArcaOS (I-10); after the close it runs (`escritor_despues`).
5. `malo`: `E:\MALO.EXE` is a text, not LX: 191 with the full path since
   the maintenance after H10c (D-203, precision of 21 December 2026; 193
   before).
6. `sin_dll`: `E:\H10ANOD.EXE`: 2 with the module `H10AAUS`.
7. `falla`: `E:\FALLA.EXE`: the device fails in the middle of the read.
   DosExecPgm gives 8 today; the value of this failure is not documented.
8. `repetido`: cases 5 to 7, 20 times each, then case 1 again.

After every case, `H10A.EXE` opens the file of the case for writing
(`retenido_rc`): 0 shows that no hold of the child remains (D-343, 5).

## Test

`scripts/test-h10a.sh B` runs `scripts/h10a_correr.sh B`. It rebuilds the
disk, boots the image in VMware Fusion with the disk in `ide0:0`, and keeps
the run in `out/corridas/h10a/<date and time>-B/`. The checks are those of
`scripts/h10a_comprobar.py`, whose expected values come from the spec. The
disk must keep its SHA-256. The image is not part of `scripts/ci.sh`: the
instructions of H10a leave `ci.sh` unchanged.
