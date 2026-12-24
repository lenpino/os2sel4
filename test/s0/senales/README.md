# SENALES (grupo L)

Evidencia para H7b (Spec H7b, R0; D-301): la semántica síncrona de
`DosSetSignalExceptionFocus` (378) y `DosAcknowledgeSignalException` (418).
Ninguna señal se produce, así que toda confirmación se hace sin señal
pendiente. Los casos están en el comentario de `senales.c`.

Note of 24 December 2026: since H10d, os2sel4 delivers Ctrl+C as
`XCPT_SIGNAL` (D-348), and D-310 ended in the OS/2 sessions. The probe does
not change: it presses no key, so its cases still run without a pending
signal, and its expectations stay the same. The signals are proved by
`test/h10de/`, `test/h10ds/` and `test/h10dn/`.

- **`SENALES.EXE`:** un proceso con la secuencia completa: quitar el foco con
  el contador en 0, poner y quitar el foco en secuencia, `flag` 2,
  confirmación de 1, 3, 4, 0, 2, 5 y 0xFFFFFFFF sin foco y con foco, y
  `SIG_SETFOCUS` repetido hasta el primer error (tope de 200000 llamadas;
  `anidar tope_alcanzado=1` si se alcanza), seguido de `SIG_UNSETFOCUS`
  repetido hasta volver a 0. Antes de cada llamada a 378 el contador de
  salida vale 0xEEEEEEEE: si la API no lo escribe, se ve ese valor.
- **`SENALESP.EXE`** (`SENALES_PUNTERO`): `pulTimes` nulo, un
  proceso por variante bajo el manejador de `lib/xcpt.c`: `PNULO1`
  (`SIG_SETFOCUS`) y `PNULO0` (`SIG_UNSETFOCUS` con el contador en 0).
- **Importaciones:** `DosWrite`, `DosQuerySysInfo`, `DosExit`,
  `DosSetSignalExceptionFocus` (378) y `DosAcknowledgeSignalException`
  (418); `SENALESP.EXE` además `DosSetExceptionHandler` (354) y
  `DosUnsetExceptionHandler` (355). Fila de `docs/fuentes.md`:
  «Excepciones y señales (Spec H7b, R0)». Las constantes y los prototipos de
  378 y 418 están en `senales.c` y no en `lib/s0.h`: alargar `s0.h` cambia el
  orden de los datos estáticos que Open Watcom asigna en otras sondas, y sus
  binarios dejarían de ser los que corrieron en ArcaOS (D-293).
- **Dual:** las dos, desde H7b R4 (imagen `h7b`). Todos los valores se
  comparan, salvo `pnulo.dir` de `PNULO1`, una dirección de cada sistema
  (`reglas.txt`).
