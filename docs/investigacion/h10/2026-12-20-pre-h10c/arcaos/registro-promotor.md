# Record of the promoter: ArcaOS session before H10c

What the promoter sent after the session of 21 December 2026, transcribed.
The notes asked for in sections 3.2, 3.3 and 3.4 of `../arcaos.md` had not
arrived when this record was written.

## 1. Terminal output on the Mac (section 5 of `../arcaos.md`)

```
VMState="poweroff"
8780c6ab7208016eacc1f4d07e68cc8621a101b25bac182fa5e27d945981769e  /Users/lenpino/os2sel4/out/discos-h10/prec/e.img
BUS.TXT  CHKDSK.TXT  EXE2.TXT  LEE2.TXT  LIB.TXT  LIBPATH.TXT  MOD.TXT  PIPE2.TXT  SHA256.TXT  SIG2.TXT  VER.TXT
```

The `storageattach` and `closemedium` commands printed nothing.

## 2. Screenshot: `H10LEE2` (section 3.1)

A command window titled `STARTUP.CMD`, prompt `[C:\H10PC]`. The command is
`H10LEE2 > C:\H10PC\LEE2.TXT`. The screen shows, in order:

- `H10LEE2: start. Type only after a line '>> TYPE NOW'.`
- Each case: its instruction, the line `>> TYPE NOW`, the echo of the keys,
  and the line `<< done: do not type. <case>`.
- d1: echo `abc`.
- d2: echo `abxX`. The instruction asked for `abcX`, Backspace, `d`.
- d3: echo `abc\`, then `xy` on the next line.
- d4: echo `^Z`.
- d5: an empty line.
- d6: echo `a`, spaces, `b`.
- d7: echo `abcdefgh`. d7b: no echo; its `<< done` line follows its
  `>> TYPE NOW` line at once.
- d8: the instruction «a read of 0 bytes. Type nothing; if no '<< done'
  line comes within 5 s, type z and press Enter», then echo `z`.
  d8b: no echo; its `<< done` line follows at once.
- d9: echo `abcd`. d9b: echo `z`.
- d10: `>> TYPE NOW`, an empty line, then «The external process was
  cancelled by a Ctrl+Break or another process.», then `^C`, then the
  prompt `[C:\H10PC]`.

No other screenshot was sent: the screens of `H10SIG2` (3.2), `H10SH`
(3.3) and `H10EXE2 a` (3.4) are not recorded.
