# H10 R1: record of what ArcaOS showed on the screen

The screenshots of the session are not in the repository. This file is
their record: it transcribes the four screenshots that the promoter sent on
17 December 2026, taken at 20:28, 20:32, 20:39 and 20:43, and the terminal
output that the promoter pasted after the session. The window title is
`STARTUP.CMD` and the prompt is `[$p]`. Only what the files of `salida/` do
not hold is transcribed: the parts of the probes that write on handle 2,
the keys echoed by the console, and the messages of `CMD.EXE`.

## 1. Automatic part (screenshot of 20:28)

```
[C:\]ver

The Operating System/2 Version is 4.50

[C:\]md H10R1

[C:\]XCOPY Y:\H10R1\*.* C:\H10R1\ /S

Source files are being read...

Y:\H10R1\SHA256.TXT
Y:\H10R1\H10DLL.EXE
Y:\H10R1\SESION.TXT
Y:\H10R1\H10DIR.EXE
Y:\H10R1\H10VOL.EXE
Y:\H10R1\H10SH.EXE
Y:\H10R1\H10LEE.EXE
Y:\H10R1\H10PIPE.EXE
Y:\H10R1\H10SIG.EXE
Y:\H10R1\H10EXEC.EXE
Y:\H10R1\H10KID.EXE
Y:\H10R1\H10FIND.EXE
Y:\H10R1\G1\H10DA.DLL
Y:\H10R1\G2\H10DA.DLL

14 file(s) copied.

[C:\]cd H10R1
```

The commands of section 2 of `../arcaos.md` follow, from `VER > …` to
`H10SH < SESION.TXT > C:\H10R1\SH.TXT 2>&1`, each followed by the prompt
and by no message. The promoter typed `md H10R1` and `cd H10R1` instead of
`MD C:\H10R1`, `C:` and `CD \H10R1`; the current directory was `C:\`, so
the result is the same.

## 2. `H10LEE` (screenshots of 20:32 and 20:39)

The lines that start with `d1:` to `d10:` are written by the probe on
handle 2; the line below each one is the echo of the console.

```
[C:\H10R1]H10LEE > C:\H10R1\LEE.TXT
d1: escriba abc y pulse Enter
abc
d2: escriba abcX, pulse Retroceso una vez, escriba d y pulse Enter
abcd
d3: escriba abc, pulse Esc, escriba xy y pulse Enter
abc\
xy
d4: pulse Ctrl+Z y despues Enter
^Z
d5: pulse solo Enter

d6: escriba a, pulse Tab, escriba b y pulse Enter
a       b
d7: escriba abcdefgh y pulse Enter (el programa lee 4 bytes)
abcdefgh
d7b: no escriba nada; si el programa espera, escriba z y pulse Enter
z
d9: escriba abcd y pulse Enter (el programa lee 6 bytes)
d9b: no escriba nada; si el programa espera, escriba z y pulse Enter
z
d10: pulse Ctrl+C (si el programa termina, anotelo)

The external process was cancelled by a Ctrl+Break or another process.
^C

[C:\H10R1]
```

- In d2, the line shows `abcd`: the `X` is not on the screen.
- In d3, Esc shows `\` and moves to a new line, where `xy` is echoed.
- In d6, the Tab is shown as spaces up to the next tab stop.
- No echo of `abcd` appears after the d9 line.

## 3. `H10SIG` (screenshots of 20:39 and 20:43)

```
[C:\H10R1]H10SIG foco > C:\H10R1\SIGF.TXT
e.bucle.nada
ESPERANDO: pulse Ctrl+C una vez
e.dormir.nada
ESPERANDO: pulse Ctrl+C una vez
e.leer.nada
ESPERANDO: pulse Ctrl+C una vez

e.bucle.manejador
ESPERANDO: pulse Ctrl+C una vez
e.dormir.manejador
ESPERANDO: pulse Ctrl+C una vez
e.leer.manejador
ESPERANDO: pulse Ctrl+C una vez

e.bucle.foco
ESPERANDO: pulse Ctrl+C una vez
e.dormir.foco
ESPERANDO: pulse Ctrl+C una vez
e.leer.foco
ESPERANDO: pulse Ctrl+C una vez
H10SIG: fin

[C:\H10R1]H10SIG manejador > C:\H10R1\SIGM.TXT
e.bucle.nada
ESPERANDO: pulse Ctrl+C una vez
e.dormir.nada
ESPERANDO: pulse Ctrl+C una vez
e.leer.nada
ESPERANDO: pulse Ctrl+C una vez
H10SIG: fin
^C

[C:\H10R1]H10SIG nada > C:\H10R1\SIGN.TXT
e.bucle.nada
ESPERANDO: pulse Ctrl+C una vez

The external process was cancelled by a Ctrl+Break or another process.
^C

[C:\H10R1]
```

No `^C` is echoed during `H10SIG foco`. After `H10SIG manejador`, the
`^C` appears after `H10SIG: fin`.

## 4. `H10SH` by hand, `H10VOL`, `CHKDSK` and the copy (screenshot of 20:43)

```
[C:\H10R1]H10SH
[C:\H10R1]ver
H10SH 0.1 (os2sel4 H10 R1), OS/2 version 20.45
[C:\H10R1]dir g1
2026-12-17 20:25      <DIR>  .
2026-12-17 20:39      <DIR>  ..
2026-12-17 19:27         417 H10DA.DLL
1 file(s) 417 bytes, 2 dir(s)
[C:\H10R1]H10KID sig sh.bucle bucle nada
ESPERANDO: pulse Ctrl+C una vez
H10SH: program ended, codeTerminate=3 codeResult=0
[C:\H10R1]exit

[C:\H10R1]H10VOL > C:\H10R1\VOL.TXT

[C:\H10R1]CHKDSK E: > C:\H10R1\CHKDSK.TXT 2>&1

[C:\H10R1]MD Y:\H10R1\SALIDA

[C:\H10R1]COPY C:\H10R1\*.TXT Y:\H10R1\SALIDA\
C:\H10R1\B.TXT
…
C:\H10R1\VOL.TXT
        18 file(s) copied.
```

- Between `H10KID sig sh.bucle …` and `exit` there are no other lines.
  Steps 1 and 2 of section 3.3 of `../arcaos.md` (Ctrl+C at the prompt of
  `H10SH`, and `H10KID sig sh.leer leer nada`) do not appear on the
  screen.
- The date of `..` in `dir g1` is 20:39 here and 20:27 in `SH.TXT`.

## 5. On the Mac after the session (pasted by the promoter)

```
VMState="poweroff"
53210b9f6a959335366e717babef84c4e4f1b4d924bba885a521fc6b73e60359  /Users/lenpino/os2sel4/out/discos-h10/r1/e.img
B.TXT  CHKDSK.TXT  DIR.TXT  DLL.TXT  ENV.TXT  EXEC.TXT  FIND.TXT  LEE.TXT
LIBPATH.TXT  PIPE.TXT  SESION.TXT  SH.TXT  SHA256.TXT  SIGF.TXT  SIGM.TXT
SIGN.TXT  VER.TXT  VOL.TXT
```

The disk was detached (`storageattach … --medium none`) and its medium
closed (`closemedium`) before the SHA-256 was computed.
