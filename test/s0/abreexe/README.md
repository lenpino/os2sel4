# ABREEXE (grupo L)

El programa abre su propio ejecutable mientras corre y escribe los nombres
con que se ve (Spec H7, R0; P7, D-152, D-280). Los casos están en el
comentario de `abreexe.c`. Nunca abre el EXE para reemplazarlo ni escribe en
él. La variante `LOCAL` de `S0.CMD` copia el EXE a `<TMP>\S0ABRE` (o
`C:\S0ABRE`) y lo ejecuta por su ruta completa.

- **Importaciones:** `DosWrite`, `DosQuerySysInfo`, `DosExit`, `DosOpen`,
  `DosRead`, `DosClose`, `DosSetFilePtr`, `DosQueryModuleName` (320),
  `DosQueryCurrentDisk` (275) y `DosQueryCurrentDir` (274).
- **Dual:** sí. Las rutas son el dato que se compara para P7: sus reglas se
  fijan con la regla de resolución de rutas, no antes.
