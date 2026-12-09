# H9 R1: registro de lo observado por el promotor en VirtualBox y ArcaOS

Las capturas de LVM y MiniLVM no están en el repositorio. Este archivo es su
registro: copia el texto del mensaje del promotor del 9 de diciembre de
2026, con el que devolvió la imagen. El promotor hizo todos los pasos en la
VM y los informó; aquí no se agregó nada.

SHA-256 de `out/discos-h9/arcaos/h9-arcaos.img` al volver:
`9de4c4cf35d9f68a9fc43e73071b0da83357dcc3417d2b327f34d1c84c7214ec`.

1. Al conectar la imagen, VirtualBox reescribió la geometría del
   descriptor: de 16/255/63 pasó a 0/16/63, y al soltarla quedó en
   255/16/63, también en biosCylinders/Heads/Sectors. showmediuminfo no
   muestra la geometría. La .img no cambió hasta que arrancó ArcaOS.
2. Arranque sin mensajes; el disco vacío no recibe letra. LVM lo ve como
   [ D2 ], 125 MB libres, y no pide inicializarlo. D3 a D10 (96 MB cada uno,
   [ FS1 ] a [ FS8 ], «Logical, Available») no se identificaron y no se
   tocaron. E: estaba libre (ocupadas: C:, S:, T:, Y:, Z:).
3. LVM en modo texto: con «does not need to be bootable» y luego
   «compatibility volume», crea una partición LÓGICA sin preguntar
   (124 MB). Se descartó sin guardar. Con «can be made bootable», LVM no
   deja elegir D2 (inferencia: un volumen arrancable fuera del disco 1
   necesita Boot Manager). LVM no permite crear particiones desde la vista
   física.
4. Se usó MiniLVM («Installation Volume Manager»): «Standard (bootable)
   volume», 126 MB, «Use primary partition» marcado, sin «Allocate from end
   of free space», letra E:. Resultado: partición y volumen con el nombre
   H9R1, Primary, 125 MB. LVM1.TXT (antes) y LVM2.TXT (después) están en la
   imagen.
5. Antes de formatear, DIR E: (intérprete 4OS2) mostró el número de serie
   534E:4A52 y 31 MB libres, en lugar de un error de disco sin formato. Ese
   sector lo sobrescribió FORMAT.
6. HPFS: FORMAT terminó bien (128 488 KB en total, 125 042 KB disponibles).
   CHKDSK sin /F informa «found and corrected a minor file system error…
   Errors found» (CHK-HPFS.TXT). Con /F lo corrige y crea CHKDSK.LOG, que es
   binario (CHKDSK-H.LOG). El segundo CHKDSK queda limpio (CHK-HPF0.TXT). La
   salida de /F está en CHKHPFSF.TXT.
7. JFS: FORMAT funcionó sobre el volumen COMPATIBLE (128 488 KB en total,
   127 108 KB disponibles). CHKDSK: «File system is clean», con el aviso
   JFS0138 «Checking a mounted file system does not produce dependable
   results»; bloques de 4096 bytes, 32 122 bloques (CHK-JFS.TXT).
8. FAT, estado final: unidad de 2048 bytes, 64 110 unidades, número de
   serie CE2C-7403, sin etiqueta. CHK-FAT1.TXT y CHK-FAT2.TXT sin errores.
   Se crearon H9R1.TXT («os2sel4 H9 R1») y CONFIG.H9 (copia de CONFIG.SYS);
   la copia generó «EA DATA. SF» (6144 bytes, atributos extendidos de OS/2
   en FAT). COPY a FAT acortó los nombres a 8.3 y CHK-HPFS-F.TXT quedó
   sobrescrito; se recuperó como CHKHPFSF.TXT.
9. Lectura rápida del MBR (a verificar): firma 55AA; una partición primaria
   de tipo 0x06, ACTIVA (0x80), LBA 63, 256 977 sectores.

La verificación de los puntos 5, 8 y 9 contra la imagen está en el informe
(`../README.md`, secciones 5 y 8).
