# lib/os2tick

Cuadrícula de tics de la personalidad OS/2 (enmienda E1 de la Spec ST,
D-215). Es virtual y global, está anclada en el instante 0 del arranque y su
período T sale de `os2_timer_interval` en `[limits]` de `idl/servers.toml`
(310 décimas de ms, T = 31,0 ms), la misma fuente que da
`QSV_TIMER_INTERVAL` (`GEN_OS2_TIMER_INTERVAL` de `gen_cspace.h`). `time` y
`lib/clock` conservan su resolución completa: la granularidad es política de
la personalidad, no de `time` ni del ABI nativo.

| Archivo | Contenido |
| --- | --- |
| `os2tick.h` | `OS2TICK_PERIOD_NS`, `tick_floor()`, `tick_deadline()` y `tick_ms_count()`. |
| `os2tick.c` | Código neutro, sin símbolos externos. |

- `tick_floor(now)`: último punto de la cuadrícula en o antes de `now`.
- `tick_deadline(now, ms)`: vencimiento de `DosSleep(ms)` con ms > 0, el
  primer punto de la cuadrícula **estrictamente posterior** a
  `now + ms × 10^6` (D-215); si `now + ms` cae exactamente sobre un tic, da
  el siguiente. `ms` se pasa a 64 bits antes de escalar; un vencimiento que
  no cabe en 64 bits se satura a `UINT64_MAX`.
- `tick_ms_count(now)`: `QSV_MS_COUNT`, los milisegundos del último tic
  módulo 2^32 (avanza de a T).
- Pruebas del host en `test/os2tick/` (período, piso, vencimiento con el borde
  exacto sobre un tic, desborde de 32 bits de `ms`, saturación y módulo 2^32),
  con ASan, UBSan y la prueba de autonomía.
