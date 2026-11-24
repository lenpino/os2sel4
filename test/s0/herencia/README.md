# HERENCIA (grupo L)

Herencia de handles, `DosSetFHState` y `DosDupHandle` (Spec H7, R0; D-124,
D-254, D-287). Los casos están en el comentario de `herencia.c`. Los números
de handle se escriben relativos al primer archivo que abre el padre (A).
Los archivos de trabajo van a `%TMP%` (o `C:\`) y se borran al final.

- **Importaciones:** `DosWrite`, `DosQuerySysInfo`, `DosExit`, `DosOpen`,
  `DosRead`, `DosClose`, `DosDelete`, `DosSetFilePtr`, `DosExecPgm` (283),
  `DosQueryFHState` (276), `DosSetFHState` (221) y `DosDupHandle` (260).
- **Dual:** sí. Todos los hijos son `EXEC_SYNC`; escriben en la salida del
  padre con `s0_nombre`, sin cabecera.
