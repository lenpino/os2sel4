# lib/bloques: contrato de bloques y partición del disco

Spec H9, sección «H9a» (R2). Decisiones: D-320, D-322, D-323, D-331.

- `bloques.h` y `bloques.c`: el contrato de bloques. Un dispositivo de
  sectores de 512 bytes con `info`, `leer`, `escribir` y `vaciar`, un
  resultado propio (`BLQ_OK`, `BLQ_ERROR_DISPOSITIVO`, `BLQ_LIMITE`,
  `BLQ_FUERA_DE_RANGO`) y un registro de diagnóstico para todo resultado
  distinto de `BLQ_OK`. No conoce volúmenes, nombres, MBR ni FAT (D-320) y
  no limita `n`: la división en comandos es del backend (R3).
- `escribir` devuelve `BLQ_OK` solo cuando la escritura terminó y los datos
  están en el medio (D-323; precisión de D-331 del 11 de diciembre de 2026).
  Si el dispositivo tiene caché de escritura, el backend la vacía antes de
  responder. Un fallo de la escritura o de ese vaciado se devuelve tal cual,
  nunca como `BLQ_OK`. `vaciar` sigue siendo una operación explícita, y
  `escribir` no depende de que quien llama la invoque.
- `particion.h` y `particion.c`: lee el sector 0 a través del contrato,
  aplica las cinco reglas del MBR de D-331 (5), con un motivo por regla, y
  ofrece la partición como una vista que cumple el mismo contrato, con LBA
  relativo y rechazo de todo acceso fuera de ella. Nunca escribe la pista 0
  (sectores 0 a 62, D-322). No sabe nada de FAT.

- `submit.h`, `submit.c` (Spec SR, R2; 4.1; D-358, 7; in English): block requests that may
  complete later. Below, `struct blq_async`: a device takes a request with `submit` and completes
  it exactly once with `blq_wait_complete`, perhaps before `submit` returns, and the buffer is
  of the device until then. Above, `struct blq_wait_view` gives the contract of `bloques.h`, so
  a physical file system does not change: who waits, and how, is in `struct blq_waiter`, which
  `files` implements with the turns. A completion with another identifier is ignored and
  counted. `struct blq_immediate` adapts a device of `bloques.h`, as the port driver.

C autónomo, sin seL4 ni libc. Pruebas del host: `test/bloques/` (disco en
RAM con inyección de errores, el MBR de la plantilla
`test/fixtures/h9/plantilla/` y una mutación por regla). Los campos del MBR
que usa `particion.c` están en `docs/fuentes.md`.
