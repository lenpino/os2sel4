# Host consistency checker of a FAT16 volume

Spec H9, «H9c», R2; D-333 (6) and D-334 (10). The rows are «H9c R2: the host
consistency checker» and the FAT rows of `docs/fuentes.md`.

An implementation of its own, written from `misc/fatspec.pdf`. It includes
no header of `lib/` and links nothing of it, so that it does not share the
mistakes of `lib/files/fat16.c` (`make independencia` checks the includes).

| File | Content |
| --- | --- |
| `comprobador.h`, `comprobador.c` | `comp_comprobar`: the checks over the bytes of a volume in memory, and a report with one count per kind of finding |
| `principal.c` | `comprobador IMAGEN [--inicio LBA]`: the checker on a disk image; the volume starts at the LBA of entry 1 of the MBR unless sector 0 is a boot sector |
| `test_comprobador.c` | The H9 template is consistent, and one mutation per rule gives its finding |

Checks: the BPB of a FAT16 volume with 512-byte sectors; `FAT[0]`; every
FAT copy equal to FAT1; every FAT entry a valid value; every entry of the
root and of its subdirectories (legal bytes, no lower case, reserved
attribute bits 0, «.» and «..», no repeated name, a volume label only in
the root and without data, a directory with size 0 and a cluster); every
chain (in range, no free or bad cluster inside, an end mark, the length
that the size of a file needs); no cluster reached twice; no cluster in use
that no entry reaches. Word 0x14 is not checked (D-330).

`make -C test/comprobador run` builds both programs and runs the tests in
the container; `scripts/test-host.sh` runs it. The command line exits with
0 without findings, 1 with findings and 2 if the image cannot be read.
