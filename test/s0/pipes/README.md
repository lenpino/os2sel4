# PIPES (grupo L)

Pipes anónimos (Spec H7, R0; D-285). Los casos están en el comentario de
`pipes.c`. La capacidad se mide con escrituras de 1 byte desde un segundo
hilo, cuando el contador queda igual en dos controles seguidos de 300 ms.

- **Importaciones:** `DosWrite`, `DosQuerySysInfo`, `DosExit`, `DosRead`,
  `DosClose`, `DosQueryHType`, `DosCreateThread`, `DosWaitThread`,
  `DosSleep`, `DosCreatePipe` (239), `DosQueryFHState` (276),
  `DosSetFHState` (221), `DosDupHandle` (260), `DosExecPgm` (283) y
  `DosWaitChild` (280).
- **Dual:** sí. El caso `redir` redirige los handles 0 a 2 del hijo; entre
  la redirección y la restauración, el padre no escribe.
