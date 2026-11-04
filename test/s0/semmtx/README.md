# SEMMTX (grupo H)

Observa el semáforo mutex privado (Spec SM, R0; D-216 a D-219). Solo el hilo 1
escribe; los demás hilos guardan lo que ven y el hilo 1 lo lee cuando
terminan. Toda espera del hilo 1 tiene un límite: un caso que se cuelga se
informa con `colgado` y sigue el siguiente.

| Caso | Qué observa |
| --- | --- |
| `hmtx` | Valores de HMTX de tres `DosCreateMutexSem`, tras cerrar el segundo y crear otro, y al crear uno más al final (el valor de cada uno se registra una sola vez, junto a su `*_crear`) |
| `estado` | `fState` = TRUE: `DosQueryMutexSem` (si el pid no es cero, tid y conteo), y otra vez tras liberar |
| `anidar` | El dueño pide el mutex hasta 65 535 veces (primera petición con error), una más, el conteo en `Query`, las liberaciones hasta 0 y una más |
| `no_dueno` | `DosReleaseMutexSem` desde un hilo que no es el dueño y sobre un mutex libre |
| `cierre_libre`, `cierre_doble`, `cierre_propio`, `cierre_otro`, `cierre_esperas` | `DosCloseMutexSem` sobre un mutex libre, sobre un handle ya cerrado, con dueño el propio hilo, con dueño otro hilo y con un hilo esperando |
| `muerto_sin`, `muerto_dos` | *Owner died*: el hilo dueño termina sin esperas y con dos esperas (`a`, luego `b`); código de cada espera, quién queda como dueño, conteo y `Query` antes y después (con el PID en bruto en hexadecimal, además de si es distinto de cero), qué recibe la espera siguiente y el código de `DosCloseMutexSem` al final (D-246) |
| `orden` | Tres hilos de la misma prioridad esperan con 50 ms de diferencia; orden en que obtienen el mutex |
| `plazo_<n>` | `DosRequestMutexSem` con 0, 1, 10, 31, 32 y 100 ms sobre un mutex ocupado: APIRET y diferencia de `QSV_MS_COUNT`, junto a la de `DosSleep(n)` |
| `carrera` | 200 veces, el hilo 1 libera con un desfase de 0 a 80 ms respecto del inicio de una espera de 40 ms; cada espera termina una sola vez, con 0 (y `Query` la muestra como dueña) o con 640 (y no es dueña); totales y violaciones (`mal`) |
| `tid_plazo` | Una espera termina con 640; se crea otro hilo (¿el mismo TID?); el hilo 1 libera: el hilo nuevo no queda como dueño |
| `tid_dueno` | Un hilo dueño termina; un hilo nuevo (¿el mismo TID?) llama a `DosReleaseMutexSem`: su APIRET |
| `nombre` | Un nombre y `DC_SEM_SHARED` |

Variante, en su propio proceso (D-160), compilada del mismo archivo:

| Variante | Programa | Qué observa |
| --- | --- | --- |
| `UNO` | `SEMMTXU.EXE` | El hilo 1 es dueño de un mutex que espera otro hilo y sale con `DosExit(EXIT_THREAD, 33)`; el otro hilo escribe 300 ms después lo que recibió y qué muestra `Query` (caso `uno`), y sale con 55: el `ERRORLEVEL` dice si el proceso siguió (D-210) |
| `PRIO` | `SEMMTXP.EXE` | Caso `orden_prio`: los tres hilos de `orden`, cada uno con otra prioridad fijada con `DosSetPriority` (`PRTYS_THREAD`, `PRTYC_REGULAR`, deltas 0, +30 y +15 para `a`, `b` y `c`); APIRET de cada `DosSetPriority` y orden en que obtienen el mutex |
| `PNULOC`, `PNULOQ` | `SEMMTXN.EXE CREATE` y `SEMMTXN.EXE QUERY` | Punteros de salida nulos (D-51, D-160), un proceso por caso y bajo el manejador de `lib/xcpt.c`: `DosCreateMutexSem` con `phmtx` nulo (`pnulo_create`) y `DosQueryMutexSem` de un mutex del hilo 1 con `ppid` nulo (`pnulo_query`). Se registra el APIRET o la excepción (`xcpt`, `dir`, `info0`, `info1`); tras `Query` se registran también `tid` y `count`, para ver si el API los escribió antes de fallar |

- **Dual:** sí. Hasta que las cinco APIs entren al mapa (R2 a R5),
  `scripts/s0-dual.sh` informa que no corre en os2sel4.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosSleep` (229), `DosCreateThread` (311), `DosWaitThread` (349),
  `DosCreateMutexSem` (331), `DosCloseMutexSem` (333),
  `DosRequestMutexSem` (334), `DosReleaseMutexSem` (335) y
  `DosQueryMutexSem` (336). Fila «Semáforo mutex» de `docs/fuentes.md`.
- **Variante `PRIO`:** el orden de despertar con prioridades distintas
  (`DosSetPriority`, ordinal 236, fila propia en `docs/fuentes.md`). Es solo
  informativo: os2sel4 no implementa `DosSetPriority`, así que va en su propio
  ejecutable (`SEMMTXP.EXE`, que `scripts/s0-dual.sh` no evalúa) y su regla
  `excluir` (sección `[PRIO]` de `reglas.txt`) cita D-217.
- **Reglas de comparación:** ver `reglas.txt`. Los valores de HMTX no se
  comparan (D-217); los códigos de retorno sí. El PID en bruto de `Query`
  (`*_pid`) se registra para el estudio de D-246 y no tiene regla: su valor
  difiere por naturaleza entre sistemas.
- **Riesgo:** si en ArcaOS un caso se cuelga sin que el límite lo evite
  (por ejemplo, `DosRequestMutexSem` con `SEM_INDEFINITE_WAIT` en `muerto_*`),
  se interrumpe con Ctrl+C y la falta de la línea `fin` lo indica.
