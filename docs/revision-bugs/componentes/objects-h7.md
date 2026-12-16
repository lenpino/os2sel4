# BUG-013 · H7 R3 · P2 · Abierto

- **Ubicación.** `agregar` y `deshacer_herencia` en
  [objects.c](../../../servers/objects/objects.c#L74).
- **Contrato.** H7 R3 y D-287 (2) exigen heredar todos los handles elegibles o
  revertir todas las altas. Una respuesta inválida de `objref.add` deja
  indeterminado si el dueño registró la referencia.
- **Reproducción.** [h7_herencia.c](../../../test/review/h7_herencia.c) ejecuta
  `objects.inherit` con el segundo `objref.add` simulado devolviendo
  `OS_INTERNAL`. Verifica que se solicite la baja de ambas altas posibles. En un segundo
  caso ejecuta `objects.dup` a un índice libre con el mismo fallo en
  su única alta.
- **Observación.** `objects.inherit` devuelve `OS_INTERNAL`. Se observan dos
  altas solicitadas y una baja. `agregar` cancela la reserva del segundo
  handle y la reversión visita solo las entradas publicadas. La prueba
  confirma la omisión de la segunda baja. En la duplicación se solicita
  un alta y ninguna baja. Ambas operaciones usan `agregar`.
- **Impacto.** Si el dueño registró la referencia del alta fallida antes del fallo de
  respuesta, esta puede quedar retenida. En un pipe, una referencia de
  escritura retenida puede impedir el fin de datos. Ese efecto se deduce
  por inspección.
- **Seguimiento.** Afecta a H7 R3, ya cerrada. Queda pendiente decidir si se
  corrige al reabrir la ronda o en mantenimiento.
