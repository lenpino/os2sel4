# H9a R1: registro de la validación en ArcaOS

Transcripción de la captura que envió el promotor el 10 de diciembre de
2026 a las 22:57. Ventana `STARTUP.CMD`, indicador `[C:\]` (`CMD.EXE`). La
captura empieza en el `TYPE`; los comandos anteriores (`LVM /QUERY:ALL`,
`DIR E:` y `DIR E: /A`) están en sus salidas `LVM-V.TXT`, `DIR-V.TXT` y
`DIRA-V.TXT`.

```
[C:\]TYPE E:\H9A.TXT
os2sel4 H9a R1: archivo conocido corto

[C:\]TYPE E:\NOMBRE-L.TXT
os2sel4 H9a R1: archivo con nombre largo

[C:\]COPY E:\H9A.TXT Y:\H9A-VALIDACION\
        1 file(s) copied.

[C:\]COPY E:\VARIOS.TXT Y:\H9A-VALIDACION\
        1 file(s) copied.

[C:\]COPY E:\NOMBRE-L.TXT Y:\H9A-VALIDACION\
The extended attributes for the file or directory were
discarded because the target file system does not support them.
        1 file(s) copied.

[C:\]CHKDSK E: > C:\H9A\CHK-V.TXT

[C:\]COPY C:\H9A\*-V.TXT Y:\H9A-VALIDACION\
C:\H9A\CHK-V.TXT
C:\H9A\DIR-V.TXT
C:\H9A\DIRA-V.TXT
C:\H9A\LVM-V.TXT
        4 file(s) copied.
```

SHA-256 de `h9a-validacion.img` después de la sesión, informado por el
promotor y comprobado: `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`,
el mismo que antes y que el de la imagen reconstruida.
