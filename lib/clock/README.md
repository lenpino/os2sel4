# lib/clock

Reloj mapeado (Spec ST, R1; D-190): lee el reloj monotónico del sistema sin
IPC, desde la página de hora que el servidor `time` escribe una sola vez
antes de `task.ready` y que la root task mapea en solo lectura en toda tarea,
en `OS2SEL4_CLOCK_PAGE` (`0x7FFFE000`, `lib/boot/os2sel4_boot.h`).

| Archivo | Contenido |
| --- | --- |
| `clock.h` | Formato de la página (versión 1, `struct clock_page`, con los offsets de la spec comprobados por `_Static_assert`), `clock_now()`, `clock_read()`, `clock_publish()` (solo `time`), `clock_scale()`, `clock_mult_shift()` y conversiones (`clock_duration_ms`, `clock_ms_count`, `clock_add`). |
| `clock.c` | Código neutro: protocolo de secuencia, escala con producto de 128 bits y elección de `mult` y `shift`. |
| `arch/x86_64/counter.c` | `clock_arch_counter()`: `lfence` y `rdtsc`. |

- `ns = ns_base + ((contador − counter_base) × mult) >> shift`. `clock_mult_shift`
  elige el mayor `shift` ≤ 32 con el que `mult` cabe en 32 bits; el cociente
  se calcula en 64 bits (10^9 × 2^32 < 2^64), sin división de 128 bits.
- Secuencia: `seq` es impar mientras `time` escribe. El lector repite hasta
  ver el mismo valor par antes y después de leer los campos y el contador;
  cada vuelta lee el contador.
- `clock_now()` devuelve `NOT_SUPPORTED` si la página no es válida (bit 0 de
  `flags`, `magic` o `version`); no ocurre después del arranque de `time`,
  que es el primer servidor.
- Pruebas del host en `test/clock/` (conversión, protocolo de secuencia con
  escritor simulado y desborde del producto), con ASan, UBSan y la prueba de
  autonomía de `clock.c` (único símbolo externo: `clock_arch_counter`).
