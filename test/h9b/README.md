# H9b: the OS/2 client of the FAT16 PFS

Spec H9, section «H9b» («Model», 5, and «Probe and manifest»); D-101,
D-318 (precision of 11 December 2026) and D-332 (1 and 5).

R1 added the OS/2 program and its hash; R3 added the image `h9b` (B only),
built by `scripts/build.sh B h9b` from `servers.toml` and `CMakeLists.txt`.

| File | Content |
| --- | --- |
| `h9bos2.c` | `H9BOS2.EXE`: the six cases of «Probe and manifest», one manifest line per case on standard output |
| `h9bsha.c`, `h9bsha.h` | SHA-256 (FIPS PUB 180-4) of the bytes read, portable C without a runtime |
| `servers.toml`, `CMakeLists.txt` | The image `h9b` (R3): the servers of production with the ports of the primary ATA channel in `files`, which mounts the volume `disk` (`servers/files/disco.c`), and `H9BOS2.EXE` in the bootfs, run once by the personality |
| `test_h9bsha.c`, `Makefile` | Host test of the SHA-256: the FIPS 180-4 examples and the three known files in ten piece sizes, with ASan and UBSan, plus the autonomy test of `h9bsha.c` (in `scripts/test-host.sh`) |

## Build

`scripts/s0-build.sh` compiles `H9BOS2.EXE` in the container with the Open
Watcom of `toolchain.lock`, like the S0 probes, into `out/s0/`. It links
`test/s0/lib/inicio.asm`, `h9bos2.c` and `h9bsha.c`, and not
`test/s0/lib/s0.c`. Its imports are therefore only `DosOpen` (273),
`DosRead` (281), `DosClose` (257) and `DosWrite` (282), plus `DosExit`
(234), which `inicio.asm` calls at the end. Each has its row in
`docs/fuentes.md`. `wdump -a out/s0/H9BOS2.EXE` lists the ordinals.

## Manifest

The first line is `H9B inicio casos=<selection>` and the last one is
`H9B fin lineas=<n>`, where `n` counts every line, the last one included.
Between them, one line per case:

```
H9B <id> name="<path>" chunk=<n> open=<apiret> action=<0x...> read=<apiret> reads=<n> close=<apiret> size=<n> sha256=<hex>
```

- `name`: the path given to `DosOpen`, escaped like `test/s0/lib/s0.c`
  (`\` is printed as `\x5C`).
- `chunk`: bytes asked for in each `DosRead`; 0 when the case does not read.
- `open`, `read`, `close`: the APIRET of the last call of each kind, in
  decimal; `-` when the call was not made. `read` is the APIRET of the read
  that ended the loop: 0 with 0 bytes at the end of the file.
- `action`: the `ulAction` of `DosOpen` as returned, or `0xEEEEEEEE` if
  `DosOpen` did not write it.
- `reads`: number of `DosRead` calls, the last one included.
- `size` and `sha256`: bytes read and their SHA-256 (the SHA-256 of the
  empty message when nothing was read). A loop that reaches 1 MB stops and
  adds `limit=1`.

Every open uses `OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW`,
`OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE` with the access of the
case, `cbFile` 0, `FILE_NORMAL` and no extended attributes.

## Cases

The command line selects cases by digit (`H9BOS2 12346`, `H9BOS2 5`); with
no argument, all six run in order.

| Case | Ids | What it does |
| --- | --- | --- |
| 1 | `1.h9a.<chunk>`, `1.varios.<chunk>`, `1.nombre_l.<chunk>` | `E:\H9A.TXT`, `E:\VARIOS.TXT` and `E:\NOMBRE-L.TXT`, each read whole in reads of 512, 2047, 2048, 2049, 4097 and 65536 bytes. The template has clusters of 2048 bytes, and `VARIOS.TXT` (22 400 bytes) spans 11 of them |
| 2 | `2.minusculas` | `E:\h9a.txt`: the known file named in lower case |
| 3 | `3.nombre_largo`, `3.falta` | `E:\NOMBRE-LARGO-H9A.TXT`, the long name of `NOMBRE-L.TXT`; `E:\FALTA.TXT`, not in the template |
| 4 | `4.ea_data_sf` | `E:\EA DATA. SF` |
| 5 | `5.escritura` | `E:\H9A.TXT` opened with `OPEN_ACCESS_WRITEONLY`, then closed. It never writes. In ArcaOS it runs only on a separate copy of the template; in os2sel4 its outcome is an expected difference (Spec H9, «H9b») |
| 6 | `6.sin_volumen` | `F:\H9A.TXT`: a letter without a volume |

The outcomes are observed, not decided in advance (D-332, 5). The ArcaOS
run of R1 is in `docs/investigacion/h9/2026-12-11-h9b-r1/`.

## The image h9b (R3)

`scripts/test-h9b.sh B` (through `scripts/h9b_correr.sh`) rebuilds the disk
image from `test/fixtures/h9/plantilla/` in `out/discos-h9b/`, boots `h9b` in
Fusion with the disk in `ide0:0`, waits for `H9B fin lineas=` on COM1 and
checks:

- the disk image has the SHA-256 of the template after the run;
- `files` mounted `disk`, and COM2 has no undeclared status and no failure of
  the device;
- the manifest (COM1) against the ArcaOS oracle of R1
  (`scripts/h9b_contrastar.py os2`): every field of every case, except the
  expected difference of case 5 (os2sel4 answers 5, the volume being
  read-only in H9b) and `ulAction` of the failed opens.

`E:` reaches `/disk/` through `lib/os2name` (D-332, 7). The image builds `os2`
with `OS2_ESTADISTICAS`, as the other OS/2 test images. The run is kept in
`out/corridas/h9b/<date and time>-B/`.
