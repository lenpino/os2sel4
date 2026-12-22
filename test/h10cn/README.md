# h10cn: line input with the native client (Spec H10, H10c)

Spec H10, H10c, criterion 4; D-347 (9); D-101. A and B.

The image has the core servers, files and pipes. console reads the PS/2
keyboard (`CONSOLA_PS2`, IRQ 1, ports 0x60 and 0x64) and writes on COM1.
The personality is `test/h9cn/h9cnper.c`, built with the names of h10cn and
`NATIVE_RIGHTS` with the READ right; it installs the console as handle 1 of
the native reader `h10cnc`, starts it and waits for the fault that ends it.

| File | Content |
| --- | --- |
| `h10cnc.c` | The native reader: `gen_io_read` on the console, by the message and by the window |
| `servers.toml` | The servers of the image |
| `CMakeLists.txt` | The image |

## Run

```
scripts/build.sh A h10cn && scripts/test-h10cn.sh A
scripts/build.sh B h10cn && scripts/test-h10cn.sh B
```

`scripts/ci.sh --run` runs `scripts/test-h10cn.sh` in A and B since the
maintenance after H10c. The keys go by QMP
in A and by the VNC of the VM on 127.0.0.1 in B, after the marker of each
case on COM2 («H10CN <case> cb=<n>»). `scripts/h10c.py comprobar h10cn`
checks the lines «H10CN <case> st=… n=… bytes="…" after=…» on COM2 and the
echo on COM1. The run is kept in `out/corridas/h10cn/`.

| Case | Buffer | Keys | Expected |
| --- | --- | --- | --- |
| n1.message | 128 bytes, in the message | `abc` Enter | `abc` CR LF |
| n2.window | 2000 bytes, by the window | 300 × `x`, Enter | 302 bytes |
| n3.short, n3.next | 3, then 128 | `abcdefgh` Enter | `abc`, then `defgh` CR LF at once |
| n4.zero, n4.next | 0, then 2000 | `z` Enter | 0 bytes after the line, then `z` CR LF at once |
| n5.ctrlz | 128 | `abc` Ctrl+Z `def` Enter | `abc` [PROV] |
| n6.limit | 2000 | 438 × `a`, Enter | 437 × `a` CR LF |

`after` is the byte that follows the data, which must still be the filler
0xEE.
