# Image h9cn: the native client of the H9c manifest (Spec H9, «H9c», R3)

Native image of D-101 and D-333, in A and B. `scripts/build.sh A|B h9cn`
builds it from `servers.toml`: the servers of production, as in
`test/h9bn/`, with `files` mounting the FAT16 volume of the disk as `disk`,
read/write (D-334, 12), and the personality `h9cnper`. No measurements.
`idl/servers.toml`, the other images and their COM1 do not change.

| File | Content |
| --- | --- |
| `h9cnper.c` | As `test/h9bn/h9bnper.c`: creates `h9cnc`, installs the console as handle 1, starts it, waits for the fault that ends it and terminates it. Then `H9CN OK <config>` on COM2 |
| `h9cnc.c` | Cases a to f and v of `H9COS2.EXE` (`test/h9c/h9cos2.c`) through `objects.open`, `io.write`, `io.seek`, `io.flush`, `io.read` and `objects.close`, with the canonical path of `lib/os2name`, the mode of `os2name_modo` and the disposition of the map of `DosOpen`. Boot 2 when `/disk/H9CA.TXT` exists |
| `h9cn.h` | Constants shared by both |

## Manifest

The two kinds of line of `H9COS2.EXE` (`test/h9c/README.md`), with the
prefix `H9CN` and neutral statuses (`os_status_name`) instead of APIRETs; a
path that `lib/os2name` refuses gives `open=os2name:<reason>`. The first
line is `H9CN inicio casos=abcdef` (boot 1) or `H9CN inicio casos=v` (boot
2), the last `H9CN fin lineas=<n>`.

## Runs

`scripts/test-h9cn.sh A|B` runs `scripts/h9c_correr.sh h9cn <config>
plantilla`: two boots over the H9 template, the host checks of each image,
and the manifest after the map against the ArcaOS oracle
(`scripts/h9c.py nativo`). In B it also contrasts the three manifests of
os2sel4: A native = B native, and B native = B OS/2 after the map. The runs
are kept in `out/corridas/h9cn/`.
