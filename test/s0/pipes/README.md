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

## Ampliación de R3 (29 de noviembre de 2026)

El caso `crear` toma una instantánea de los handles 0 a 63 antes y después de
`DosCreatePipe` (`lib/s0mapa.h`) y escribe del extremo de lectura al extremo
de lectura + 16 (`mapa_antes_pipe` y `mapa_tras_pipe`). Sirve para ver qué es
el handle que queda entre los dos extremos (Spec H7, R3). No agrega
importaciones.
