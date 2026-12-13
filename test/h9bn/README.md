# Image h9bn: the native client of the H9b manifest (Spec H9, «H9b», R3)

Native image of D-332 (1 and 8), in A and B. `scripts/build.sh A|B h9bn`
builds it from `servers.toml`: the servers of production, as in
`idl/servers.toml`, with two changes, as in `test/h9a/`.

- `files` has the ports of the primary ATA channel (0x1F0 to 0x1F7 and
  0x3F6), without `irq`, and mounts the FAT16 volume of the disk as `disk`
  (`servers/files/disco.c`, `OS2_FILES_DISCO`).
- The personality is `h9bnper` (`h9bnper.c`), because the personality of
  production needs the monitor, and the monitor needs VT-x, which A does not
  have.

`idl/servers.toml`, the other images and their COM1 do not change.

| File | Content |
| --- | --- |
| `h9bnper.c` | Creates the native client `h9bnc` with its space and its window, installs the console as handle 1 (which creates its table in `objects`), starts it, waits for the fault that ends it and terminates it. Then `H9BN OK <config>` on COM2. |
| `h9bnc.c` | The cases of `H9BOS2.EXE` (`test/h9b/h9bos2.c`) through `objects.open`, `io.read` and `objects.close`, with the canonical path of `lib/os2name` and the open mode of `os2name_modo`. One line per case on COM2. |
| `h9bn.h` | Constants shared by both. |

## Manifest

```
H9BN <id> name="<OS/2 path>" chunk=<n> open=<status> action=<0x...> read=<status|-> reads=<n> close=<status|-> size=<n> sha256=<hex>
```

The fields are those of `test/h9b/README.md`, with neutral statuses
(`os_status_name`) instead of APIRETs. A path that `lib/os2name` refuses is
not sent to `objects`: its line says `open=os2name:<reason>` (case 6, `F:`,
gives `os2name:UNIDAD`). The first line is `H9BN inicio casos=123456` and the
last one `H9BN fin lineas=<n>`.

## Measurements (D-324)

`files` (`OS2_FILES_MEDIDA`) records the TSC cycles of each `objref.open` of
`/disk` and each `io.read` of a file of `disk`; `objects`
(`OS2_OBJECTS_MEDIDA`) records the cycles that `objects.open` waits in
`objref.open` of `/disk`. Both write them on COM2 (`files: medida`,
`objects: medida`) when `h9bnc` ends. `scripts/h9b_contrastar.py medidas`
gives the median and the 95th percentile in µs with the line `time: tsc hz`.
`scripts/compare-baseline.py` drops those lines, as the other measurements.

## Runs

`scripts/test-h9bn.sh A|B` (through `scripts/h9b_correr.sh`) rebuilds the
disk image from the template, boots `h9bn` once on it (A: QEMU with the disk
as master of the primary channel; B: Fusion with the disk in `ide0:0`) and
checks that the image did not change, that `files` mounted `disk`, that COM2
has no undeclared status, that `H9BN OK` appears, and the manifest against
the ArcaOS oracle after the map (`scripts/h9b_contrastar.py nativo`). In B it
also contrasts the three manifests of os2sel4 (`todos`): A native = B native,
and B native = B OS/2 after the map. The runs are kept in
`out/corridas/h9bn/<date and time>-<config>/`.
