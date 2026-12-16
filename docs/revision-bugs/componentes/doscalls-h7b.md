# BUG-014 · H7b R3 · P2 · Abierto

- **Ubicación.** `fin` y `despachar` en
  [xcpt.c](../../../guest/doscalls/xcpt.c#L186).
- **Contrato.** H7b R3 y D-303 (3) conservan los `RESULTCODES` de la primera
  causa cuando hay una reentrada durante la terminación.
- **Reproducción.** [h7b_primera_causa.c](../../../test/review/h7b_primera_causa.c)
  ejecuta el despachador C con un TIB simulado. Una excepción queda sin
  resolver. En el aviso de terminación, el manejador vuelve a lanzar con una
  cadena inválida. La prueba captura los argumentos de `DOS_XCPT_END`.
- **Observación.** Se envía la causa 2 con número `0xE0015678` y EIP
  `0x1004`. Se esperaba la causa 1, el número original `0xE0011234` y EIP
  `0x1000`. La validación de la cadena llama a `fin` antes de que la
  excepción anidada llegue a `terminar_sin_resolver`. `fin` respeta el
  estado guardado de una salida normal y reenvía el diagnóstico nuevo
  durante una terminación por excepción.
- **Impacto.** Por inspección, la personalidad usa los 16 bits bajos del
  número recibido para `codeResult`. El padre puede recibir `0x5678`
  donde esperaba `0x1234`. El resultado en el padre quedó sin ejecutar.
- **Seguimiento.** Afecta a H7b R3 y al criterio de cierre 6 de H7b.
  Queda pendiente decidir si se corrige al reabrir la ronda o en mantenimiento.
