# Image h10bn: the native client of H10b

Spec H10, section H10b; D-344 (7): «the native client covers subdirectories
and enumeration in A and B»; D-101. `scripts/build.sh A|B h10bn` builds it
from `servers.toml`: the servers of `h9cn` (`test/h9cn/`), with `files`
mounting the FAT16 volume of the disk as `disk`, read/write. The personality
is `test/h9cn/h9cnper.c` built with the names of h10bn (`NATIVE_CLIENT`
and `NATIVE_PREFIX`), so its binary in `h9cn` does not change.
`idl/servers.toml`, the other images and their COM1 do not change.

| File | Content |
| --- | --- |
| `h10bnc.c` | The client: neutral paths, without the facade, through `files.list`, `objects.open`, `io.write`, `io.read` and `objects.close` |
| `servers.toml`, `CMakeLists.txt` | The image |

## Cases

The disk is the one of `scripts/h10b.py disco-nativo`: the H9 template with
`\H10R1`, the probes of R1 and the directories of its cases, which the client
does not create. One boot:

- **Enumeration.** The client lists `/disk`, `/disk/H10R1`, `/disk/H10R1/A`,
  `/disk/H10R1/A/SUB`, `/disk/H10C` and `/disk/H10C/SUB`. A file, a missing
  directory and a missing intermediate directory must give `PATH_NOT_FOUND`.
- **Simultaneous searches.** Two cursors over `/disk/H10R1`, interleaved.
- **Files in subdirectories.** The client creates `/disk/H10C/SUB/NATIVO.TXT`
  (3000 bytes) and reads it back. A creation in a missing directory must
  give `PATH_NOT_FOUND`. Opening a directory as a file must give
  `ACCESS_DENIED` (D-334, 5), and a file used as a directory
  `PATH_NOT_FOUND`.
- **A directory changed during a search.** After two entries of
  `/disk/H10R1`, the client creates `DURANTE.TXT` and reads the rest. The
  result is documented, not decided in advance (D-344, 4). The cursor is a
  position, so a new entry after it is seen.

## Manifest

One line per datum on COM2: `H10BN <class> <field>=<value> ...`, with
neutral statuses (`os_status_name`). The first line is `H10BN inicio` and
the last `H10BN fin lineas=<n>`. The personality then writes
`H10BN OK <config>`.

## Runs

`scripts/test-h10bn.sh A|B` runs `scripts/h10bn_correr.sh`. It builds the
disk, boots once, and checks the lines with `scripts/h10bn.py comprobar`:

- the listings against the directories of the image before and after the
  boot;
- the statuses and sizes of the cases;
- the bytes of the written files in the image;
- the host checker of `test/comprobador/`.

In B the runner compares the manifest with that of the last run of A of
the same commit. The runs are kept in `out/corridas/h10bn/`.
`scripts/ci.sh --run` runs the test in A and then in B, since the
maintenance after H10b.
