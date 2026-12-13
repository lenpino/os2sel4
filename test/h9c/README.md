# H9c: the OS/2 client of writing on the FAT16 volume

Spec H9, section «H9c» (R1); D-101, D-318 (precision of 11 December 2026)
and D-333 (4, 6 and 9).

R1 adds the OS/2 program `H9COS2.EXE`, which runs in ArcaOS on copies of the
H9 template (the oracle) and, in R3, in os2sel4 B. Its outcomes are observed,
not decided in advance (D-333, 4). The ArcaOS run of R1 is in
`docs/investigacion/h9/2026-12-13-h9c-r1/`.

| File | Content |
| --- | --- |
| `h9cos2.c` | `H9COS2.EXE`: cases a to h and the read-back mode v, one manifest line per operation group on standard output |

The SHA-256 is `test/h9b/h9bsha.c`, already tested on the host
(`test/h9b/test_h9bsha.c`).

## Build

`scripts/s0-build.sh` compiles `H9COS2.EXE` in the container with the Open
Watcom of `toolchain.lock`, like `H9BOS2.EXE`, into `out/s0/`. It links
`test/s0/lib/inicio.asm`, `h9cos2.c` and `test/h9b/h9bsha.c`, and not
`test/s0/lib/s0.c`. Its imports are `DosOpen` (273), `DosWrite` (282),
`DosSetFilePtr` (256), `DosResetBuffer` (254), `DosRead` (281) and
`DosClose` (257), plus `DosExit` (234), which `inicio.asm` calls at the
end. `DosResetBuffer` is declared in `h9cos2.c`, not in `s0.h`, so that no
other probe changes (D-293). `wdump -a out/s0/H9COS2.EXE` lists the
ordinals.

## Manifest

The first line is `H9C inicio casos=<selection>` and the last one is
`H9C fin lineas=<n>`, where `n` counts every line, the last one included.
Paths are escaped like `H9BOS2.EXE` (`\` is printed as `\x5C`); `-` stands
for a call not made; `action` is `0xEEEEEEEE` when `DosOpen` did not write
it. Two kinds of line:

```
H9C <id> name="<path>" open=<apiret> action=<0x...> cbfile=<n> writes=<n> write=<apiret> written=<n> short=<n> seeks=<n> seek=<apiret> pos=<n> reset=<apiret> close=<apiret> expected=<n> sha256=<hex>
H9C <id> name="<path>" chunk=<n> open=<apiret> action=<0x...> read=<apiret> reads=<n> close=<apiret> size=<n> zeros=<n> sha256=<hex>
```

- The first kind creates or replaces a file and writes it. `writes` counts
  the `DosWrite` calls and `write` is the APIRET of the last one; `written`
  adds their `pcbActual`, and `short` counts the calls that wrote less than
  asked. `seek` and `pos` are the APIRET and the new position of the last
  `DosSetFilePtr`. `expected` and `sha256` are the size and the hash of the
  content the file should have if every write took effect as asked (the
  program keeps a model of the file). For a file created with `cbFile` and
  never written, the model holds zeros, as a placeholder: the content of
  that region is what case d observes.
- The second kind reads a file whole, as `H9BOS2.EXE` does, and adds
  `zeros`, the number of bytes read that were 0.

Creations use `OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS`,
replacements `OPEN_ACTION_REPLACE_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW`, both
with `OPEN_ACCESS_READWRITE`; reads use `OPEN_ACTION_OPEN_IF_EXISTS |
OPEN_ACTION_FAIL_IF_NEW` with `OPEN_ACCESS_READONLY`. Every open adds
`OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE`, `FILE_NORMAL` and no
extended attributes.

## Cases

The command line selects cases by lower-case letter (`H9COS2 abcdef`,
`H9COS2 g`, `H9COS2 h`, `H9COS2 v`); with no argument, a to f run.

| Case | Ids | What it does |
| --- | --- | --- |
| a | `a.escritura`, `a.lectura` | `E:\H9CA.TXT` created and written in pieces of 1, 511, 512, 2047, 2048, 2049 and 4097 bytes (11 265 bytes, six clusters of 2048); `DosSetFilePtr` to 3000 and 1500 bytes overwritten in lower case, across the cluster boundary at 4096; `DosSetFilePtr` to the end; `DosResetBuffer`; close; read back whole |
| b | `b.minusculas`, `b.lectura_minusculas`, `b.lectura_mayusculas` | `E:\h9cb.txt` created in lower case with 10 bytes, read back under both cases. The case stored is read from the image |
| c | `c.nombre_largo`, `c.lectura` | `E:\NOMBRE-LARGO-H9C.TXT`, outside 8.3, created; written with 20 bytes and read back only if the creation succeeds |
| d | `d.cbfile`, `d.lectura` | `E:\H9CD.TXT` created with `cbFile` 5000 and never written, then read back |
| e | `e.reemplazo_varios`, `e.lectura_varios`, `e.reemplazo_nombre_l`, `e.lectura_nombre_l` | `E:\VARIOS.TXT` (22 400 bytes) replaced by 100 bytes; `E:\NOMBRE-L.TXT` (42 bytes, with extended attributes, word 0x14 = 1) replaced by 30 bytes |
| f | `f.<choice>.buscar`, `f.<choice>.crear`, `f.subdir.abrir`, `f.subdir.crear` | The choices of `lib/files/fat16.c` without an ArcaOS observation: `E:\A.B.TXT` (two dots), `E:\VACIA.` (empty extension), `E:\.TXT` (empty main part), `E:\ABCDEFG+H.TX` (an illegal byte in a name of twelve characters whose main part has nine) and `E:\NOMBRE+LARGO.TXT` (an illegal byte in a name of sixteen), each looked up and then created; `E:\H9CDIR`, a subdirectory made by `MD` in the session, opened as a file and opened with creation allowed |
| g | `g.raiz_llena`, `g.repetido`, `g.lectura_g0000` | `E:\G0000.TXT`, `E:\G0001.TXT`, ... created empty until `DosOpen` fails (at most 1000); the line gives the count, the failing name and its APIRET; the same name once more; `G0000.TXT` read back. Only on its own copy |
| h | `h.h9a.512`, `h.h9a.65536` | `E:\H9A.TXT` read whole; on the crafted copy its chain has three clusters for 40 bytes |
| v | `v.<file>` | Reads back every file that a to f create or replace, and `E:\H9A.TXT`, writing nothing: the second boot |

In R3, `H9COS2.EXE` runs on the template without a subdirectory, so case f
is not directly comparable with the oracle and is not contrasted (decision
of 13 December 2026, recorded in the R1 report).
