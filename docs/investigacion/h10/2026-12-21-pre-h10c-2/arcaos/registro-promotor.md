# Operator's record of the second session

The operator sent, on 21 December 2026, the word «listo» and four
screenshots of the command window `STARTUP.CMD`. No written notes came. The
state of the VM, the outputs and the image were checked on the Mac by me
afterwards (`VBoxManage showvminfo`, `ls`, `shasum`).

## On the Mac after the session

```
VMState="poweroff"
"Floppy-0-0"="/Users/lenpino/os2lab/compartida/S0/S12-LLENO.IMG"
"IDE-0-1"="none"
SALIDA: CHKDSK1.TXT CHKDSK2.TXT EXE3.TXT LIB2.TXT SIG3.TXT VER.TXT
e.img sha256=6ddcb80edec669fd6a93883dc8ce9047d97d95d674150e5b04434a9c84d3e445
```

## Transcription of the screenshots

Screenshot 1 (end of r1, r2, r3, then `H10SH`):

```
[C:\H10PC]H10SIG3 r2 >> C:\H10PC\R2\SIG3.TXT
H10SIG3: case r2
KID r2: WAITING. Press Ctrl+C once now. Window of 20 s.
KID: signal received, number 1
KID r2: window over. Do not press anything.
PARENT: the child has returned. Do not press anything for 5 s.
H10SIG3: end of case r2

[C:\H10PC]H10SIG3 r3 >> C:\H10PC\R2\SIG3.TXT
H10SIG3: case r3
KID r3: WAITING. Press Ctrl+C once now. Window of 20 s.
PARENT: signal received, number 1
KID r3: now type z and Enter.
z
KID r3: window over. Do not press anything.
PARENT: the child has returned. Do not press anything for 5 s.
H10SIG3: end of case r3

[C:\H10PC]H10SH
[C:\H10PC]
[C:\H10PC]ver
H10SH 0.1 (os2sel4 H10 R1), OS/2 version 20.45
[C:\H10PC]
```

Screenshot 2 adds:

```
[C:\H10PC]H10KID sig sh.leer leer nada
ESPERANDO: pulse Ctrl+C una vez
H10SH: program ended, codeTerminate=3 codeResult=0
[C:\H10PC]
```

Screenshot 3 adds `[C:\H10PC]exit`, an empty line and the prompt
`[C:\H10PC]` of `CMD.EXE`.

Screenshot 4 adds:

```
[C:\H10PC]H10EXE3 a >> C:\H10PC\R2\EXE3.TXT
H10EXE3 a: start. Drive A: must have no diskette.
H10EXE3 a: a window may appear now. Note its text and choose the option that returns an error to the program.
H10EXE3 a: end
```
