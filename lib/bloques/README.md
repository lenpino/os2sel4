# lib/bloques: contrato de bloques y partición del disco

Spec H9, sección «H9a» (R2). Decisiones: D-320, D-322, D-323, D-331.

- `bloques.h` y `bloques.c`: el contrato de bloques. Un dispositivo de
  sectores de 512 bytes con `info`, `leer`, `escribir` y `vaciar`, un
  resultado propio (`BLQ_OK`, `BLQ_ERROR_DISPOSITIVO`, `BLQ_LIMITE`,
  `BLQ_FUERA_DE_RANGO`) y un registro de diagnóstico para todo resultado
  distinto de `BLQ_OK`. No conoce volúmenes, nombres, MBR ni FAT (D-320) y
  no limita `n`: la división en comandos es del backend (R3).
- `particion.h` y `particion.c`: lee el sector 0 a través del contrato,
  aplica las cinco reglas del MBR de D-331 (5), con un motivo por regla, y
  ofrece la partición como una vista que cumple el mismo contrato, con LBA
  relativo y rechazo de todo acceso fuera de ella. Nunca escribe la pista 0
  (sectores 0 a 62, D-322). No sabe nada de FAT.

C autónomo, sin seL4 ni libc. Pruebas del host: `test/bloques/` (disco en
RAM con inyección de errores, el MBR de la plantilla
`test/fixtures/h9/plantilla/` y una mutación por regla). Los campos del MBR
que usa `particion.c` están en `docs/fuentes.md`.
