# LANZA (grupo L)

Los tres programas de N4 (`WDUMP.EXE`, `EXE2BIN.EXE` y `WTOUCH.EXE` de Open
Watcom, sin cambios) como hijos con el handle 1 en un pipe anónimo (Spec H7,
R5; decisión del 30 de noviembre de 2026). Los casos están en el comentario
de `lanza.c`.

- **Importaciones:** `DosWrite`, `DosQuerySysInfo`, `DosExit`, `DosRead`,
  `DosClose`, `DosQueryHType`, `DosCreatePipe` (239), `DosSetFHState`
  (221), `DosDupHandle` (260), `DosExecPgm` (283) y `DosWaitChild` (280).
- **Hijos:** se buscan solo por el `PATH` del padre. En ArcaOS están en
  `S0\SUB`, que `S0.CMD` agrega al `PATH`; en os2sel4, en `D:\` de la imagen
  `h7` (`PATH=D:\`). `scripts/s0-build.sh` los copia de `$WATCOM/binp/`.
- **Dual:** sí. La salida de cada hijo va, escapada, en líneas de 64 bytes
  (`d000`, `d001`, ...), y se compara también byte a byte con la corrida de
  N4 de ArcaOS (`docs/investigacion/h5/2026-11-13/n4/arcaos/`).
