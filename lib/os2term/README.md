# `lib/os2term`

Fases y orden de la terminación de un proceso OS/2 (Spec S13, R1; D-150 con
su precisión del 5 de noviembre de 2026, D-225, D-250 y D-251). Módulo
neutro: C autónomo, sin seL4, sin el ABI de 32 bits y sin el estado del
servidor OS/2. El servidor OS/2 guarda una `struct os2term` por proceso y la
conduce; el trampolín de DOSCALLS pide las rutinas de a una por el protocolo
privado (`term_next` y `term_done`) y este módulo decide qué recibe.

| Archivo | Contenido |
| --- | --- |
| `os2term.h` | Fases (`NORMAL`, `INICIO`, `RUTINAS`, `LIBERACION`), clases de rutina y operaciones. |
| `os2term.c` | Implementación, sin símbolos externos. |

- **Fases.** `INICIO` es la fase 1: un segundo inicio se ignora, de modo que
  los inicios concurrentes producen una sola secuencia. `RUTINAS` es la fase
  2, y `LIBERACION`, la fase 3. Ninguna función vuelve a `NORMAL`: la
  terminación es irreversible (D-251, 7).
- **Lista (D-250, 7, provisional).** Las DLL cuya inicialización se llamó,
  incluida la que falló, en orden inverso al de inicialización; las que no
  se llamaron quedan fuera.
- **Entrega.** Cada rutina se entrega como mucho una vez, en el orden de la
  lista. `term_next` informa la rutina que acaba de ejecutarse, que debe ser
  la que está en curso (o 0 si no hay ninguna). Una excepción dentro de una
  rutina la cuenta como ejecutada (`os2term_interrumpida`, D-250, 6).
- **Liberación.** Solo en `LIBERACION`, a la que se llega con `term_done`
  después de entregar y terminar todas las rutinas, o con `os2term_fallo`
  (D-251, 7, y D-92).
- **Subfase de `DosExitList`.** Prevista y no implementada: se agregaría con
  su propia clase antes de las de `TERMINSTANCE` (D-250, 1), sin cambiar cómo
  se entregan estas.

Pruebas: `test/os2term` (ASan, UBSan, autonomía y una propiedad contra un
modelo de referencia).
