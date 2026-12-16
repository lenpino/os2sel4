# BUG-016 · H8 R4 · P2 · Abierto

- **Ubicación.** [`text.key_status`](../../../servers/console/console.c#L892),
  [`set1_estado`](../../../lib/consola/arch/x86_64/set1.c#L83) y
  sus consumidores [KBDCALLS](../../../api/kbdcalls.toml#L67) y
  [TEXT32](../../../api/text32.toml#L268).
- **Contrato.** `text.key_status` devuelve el estado del teclado. En H8 R4,
  el traductor PS/2 mantiene Shift, Ctrl y los conmutadores Caps Lock e Insert.
- **Observación por inspección.** `KbdGetStatus` toma `KBDINFO.fsState`
  de `text.key_status`. El handler devuelve cero incondicionalmente.
  `KbdCharIn` y `KbdPeek` obtienen el estado guardado en cada evento.
- **Comprobación parcial.** La suite `test_set1` confirma que el modelo
  produce estados distintos de cero, incluido Insert (`0x0080`). Falta
  ejecutar `KbdGetStatus` en una imagen con PS/2 para observar la divergencia
  desde la API invitada.
- **Impacto.** Una aplicación que consulta el estado entre pulsaciones ve
  los modificadores y conmutadores apagados. Afecta a las imágenes con PS/2.
- **Seguimiento.** Afecta a H8 R4 y al contrato de estado de `text`.
  Queda pendiente decidir si se reabre la ronda o se corrige en mantenimiento.
