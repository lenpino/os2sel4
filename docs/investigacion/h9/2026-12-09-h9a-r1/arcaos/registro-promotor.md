# H9a R1: registro de lo que mostró ArcaOS en la sesión limpia

La captura de pantalla de la ventana de comandos no está en el repositorio.
Este archivo es su registro: transcribe la captura que envió el promotor el
9 de diciembre de 2026 a las 23:34, al terminar la primera sesión. El título
de la ventana es `STARTUP.CMD` y el indicador es `[C:\]`. La carpeta
compartida «compartida» se ve en ArcaOS como `Y:`, no `X:`.

```
[C:\]LVM /QUERY:ALL > C:\H9A\LVM1.TXT
SYS0003: The system cannot find the path specified.

[C:\]mkdir H9A

[C:\]LVM /QUERY:ALL > C:\H9A\LVM1.TXT

[C:\]minilvm

[C:\]LVM /QUERY:ALL > C:\H9A\LVM2.TXT

[C:\]FORMAT E: /FS:FAT
The new type of file system is FAT.

Warning!  All data on hard disk E: will be lost!
Proceed with FORMAT (Y/N)? y
The Volume Serial Number is D185-DC03.

Enter up to 11 characters for the volume label
or press Enter for no volume label.

       131297280 bytes total disk space
       131297280 bytes available on disk

            2048 bytes in each allocation unit.
           64110 available allocation units on disk.


[C:\]CHKDSK E: > C:\H9A\CHK1.TXT

[C:\]COPY X:\H9A\H9A.TXT E:\
SYS0015: The system cannot find the specified drive.

[C:\]COPY Y:\H9A\H9A.TXT e:\
        1 file(s) copied.

[C:\]COPY Y:\H9A\VARIOS.TXT E:\
        1 file(s) copied.

[C:\]COPY Y:\H9A\NOMBRE-LARGO-H9A.TXT E:\
SYS0206: The file name or extension is too long.
        0 file(s) copied.

[C:\]CHKDSK E: > C:\H9A\CHK2.TXT

[C:\]DIR E: > C:\H9A\DIR.TXT

[C:\]COPY C:\H9A\*.TXT Y:\H9A-SALIDAS\
C:\H9A\CHK1.TXT
C:\H9A\CHK2.TXT
C:\H9A\DIR.TXT
C:\H9A\LVM1.TXT
C:\H9A\LVM2.TXT
        5 file(s) copied.
```

Lo que la captura no muestra: las pantallas de MiniLVM y el tamaño que
ofreció. `LVM2.TXT` registra el resultado: volumen `E: H9A`, compatible,
partición primaria de 125 MB en `[ D2 ]`.

Los comandos que fallaron (`SYS0003` y `SYS0015`) no escribieron en `E:`.

## Segunda sesión (10 de diciembre de 2026, `arcaos-2.md`)

Transcripción de la captura que envió el promotor a las 18:34. La captura
empieza con el final del primer `COPY` (`1 file(s) copied.`), que copió
`NOMBRE-LARGO-H9A.TXT` de `Y:\H9A` a `C:\H9A`.

```
[C:\]COPY C:\H9A\NOMBRE*.TXT E:\
C:\H9A\NOMBRE-LARGO-H9A.TXT
SYS0206: The file name or extension is too long.
        0 file(s) copied.

[C:\]CHKDSK E: > C:\H9A\CHK4.TXT

[C:\]DIR E: > C:\H9A\DIR3.TXT

[C:\]COPY C:\H9A\*.TXT Y:\H9A-SALIDAS\
C:\H9A\CHK1.TXT
C:\H9A\CHK2.TXT
C:\H9A\CHK3.TXT
C:\H9A\CHK4.TXT
C:\H9A\DIR.TXT
C:\H9A\DIR2.TXT
C:\H9A\DIR3.TXT
C:\H9A\LVM1.TXT
C:\H9A\LVM2.TXT
C:\H9A\NOMBRE-LARGO-H9A.TXT
        10 file(s) copied.
```

SHA-256 de `h9a-arcaos-2.img` después de la sesión, informado por el
promotor y comprobado: `2d9316ddd3c0e879b516201707ca416dc382a8d318b819262762c775c82e7d6b`,
el mismo que antes. La segunda sesión no cambió la imagen.

Intérprete, según informó el promotor el 10 de diciembre de 2026: la
primera sesión usó 4OS2 y la segunda, `CMD.EXE`. Por lo tanto, `SYS0206`
apareció con 4OS2 al copiar sin comodín desde `Y:`, y con `CMD.EXE` al
copiar con comodín desde `C:`.

## Tercera sesión (10 de diciembre de 2026, `arcaos-3.md`)

Transcripción de la captura que envió el promotor a las 18:52. La ventana
es de 4OS2 (logotipo «4OS2» en el título; indicador `{0}[c:\]`). La
captura no muestra el `VER` del paso 1. Los comandos `e:`, `dir` y `c:`
interactivos no estaban en las instrucciones; `dir` solo lee.

```
{0}[c:\] e:
{0}[e:\] c:
{0}[c:\] CHKDSK E: > C:\H9A\CHK5.TXT
{0}[c:\] DIR E: > C:\H9A\DIR4.TXT
{0}[c:\] COPY C:\H9A\NOMBRE*.TXT E:\
C:\H9A\NOMBRE-LARGO-H9A.TXT => e:\NOMBRE-L.TXT
     1 file copied
{0}[c:\] e:
{0}[e:\] dir

 Volume in drive E is unlabeled       Serial number is D185:DC03
 Directory of  e:\*

ea data. sf       4096  12-10-26  18:50 RHSA_
h9a.txt             40  12-09-26  23:21 ___A_
nombre-l.txt        42  12-09-26  23:21 ___A_
varios.txt       22400  12-09-26  23:21 ___A_
          26,578 bytes in 4 files and 0 dirs
          30,720 bytes allocated
     131,266,560 bytes (125MB) free
{0}[e:\] c:
{0}[c:\] CHKDSK E: > C:\H9A\CHK6.TXT
{0}[c:\] DIR E: > C:\H9A\DIR5.TXT
{0}[c:\] COPY C:\H9A\*.TXT Y:\H9A-SALIDAS\
(14 archivos, de CHK1.TXT a NOMBRE-LARGO-H9A.TXT)
     14 files copied
```

SHA-256 de `h9a-arcaos-2.img` después de la sesión, informado por el
promotor y comprobado: `9c070ee9c5edaae57c6925de792caa45d53d05c2e51023a0639d8ed0f6e22b66`.
