# T0 · Cierre definitivo y traspaso

**Estado: cerrada y aprobada.** La decisión arquitectónica de cierre fija `f7276d649c5a58cb0b6927d87bd9e4b9078bc05a` como corte técnico aprobado. Este registro documenta la aprobación y el punto de partida para futuras decisiones. [Contrato T0](../../../docs/specs/T0-conociminento.md)

## Integración aceptada

- El traslado documental de R2 en `1ba3399` conservó íntegros la transcripción y su origen. El verificador `kal42` original aceptó la ubicación documental y siguió rechazando infracciones deliberadas en código. [Informe y reproducción de la integración](resultado.md) · [Manifiesto del traslado](manifiesto.json)
- Los cinco casos de `s10a` pasaron. En el escenario ejecutado se observaron 67 frames internos antes del compromiso de la página inicial de LDT y 68 después, con cero frames de usuario durante el alta. La destrucción de C devolvió 72 frames, incluidos los cuatro de usuario comprometidos más tarde, y 12 tablas. Los fallos por agotamiento de LDT y del centinela se comprobaron por separado. [Corrección y registros de ejecución](correccion-s10a.md)
- Pasaron 71 pruebas de conocimiento. `scripts/ci.sh --run` terminó con `ci: OK`: host, portabilidad, `kal42`, compilaciones A/B, análisis estático, arquitectura y las 10 suites A y 23 suites B. La primera corrida se detuvo por una IRQ no observada en `s3`. Se conserva como observación de estabilidad con causa sin determinar. [Resultados de ambas corridas](correccion-s10a.md#ci-completa)

## Cobertura y uso

La cobertura semántica validada abarca D-205, D-211, D-275, D-277 y D-278. Las otras 273 decisiones identificadas por R2 conservan su nivel de extracción sin interpretación completa. El inventario de R2 contiene 1.224 entradas: 298 procesadas, 591 excluidas con motivo y 335 pendientes de lector en ese corte. Lea `coverage.targets` antes de interpretar un paquete. Un resultado vacío en un ámbito incompleto deja abierta la existencia de obligaciones. [Cobertura de R6](../T0-R6/resultado.md#capacidades-y-cobertura-verificadas) · [Guía de consultas](../T0-R6/guia.md)

En las siete consultas de R6, ambas vías recuperaron 51/51 testigos y 28/28 rutas obligatorias. La vía de metadata usó 44.620 tokens frente a 176.188 de la vía documental, una reducción del 74,7 %. La precisión estricta por ruta fue de 59,6 % y 82,4 %, respectivamente. Estas cifras miden la recuperación del piloto. El costo integral de una Spec queda por medir. De las 19 rutas complementarias, 13 fueron útiles, cuatro redundantes y dos potencialmente equívocas que quedan pendientes de revisión en T1. [Mediciones de R6](../T0-R6/mediciones.json) · [Revisión de precisión](../T0-R6/precision.md)

## Referencias recuperables

| Corte Git | Contenido |
| --- | --- |
| `b40448e` y `dd964f2` | Estado reconocido y entregables de R0. [Inventario](../T0-R0/E0.1-inventario.md) |
| `28c3608` y `59e1374` | Corte de extracción y publicación original de R2. [Informe R2](../T0-R2/resultado.md) |
| `7930927` | Línea base de consolidación y manifiesto R6. [Manifiesto R6](../T0-R6/manifiesto.json) |
| `60334d6` y `1ba3399` | Propuesta de traslado e integración documental aprobada. [Decisión de integración](decision-kal42.md) |
| `a9f8bc2` y `f7276d6` | Diagnóstico de `s10a` y corte técnico de aceptación final. [Diagnóstico](diagnostico-s10a.md) · [Corrección](correccion-s10a.md) |

El JSON está en `docs/conocimiento/T0-R2/extraction.json` desde `1ba3399`. Se recupera en su ubicación original con `git show 59e1374:knowledge/records/T0-R2/extraction.json`. Ambas versiones apuntan al blob `a39669cd947edfa4653777934f2f527ca125b691`. Verifique cada manifiesto en su corte de origen. [Verificación del JSON y reproducción](../../../docs/conocimiento/README.md)

## Traspaso

- **Operación del piloto.** Use la guía del arquitecto para localizar disposiciones y sus revisiones, leer las condiciones de aplicación, abrir las citas con `git show <commit>:<ruta>` y preparar el contexto de una Spec. [Guía del arquitecto](../T0-R6/guia.md)
- **Expedientes abiertos.** A8.2/D-278 conserva el posible conflicto sobre la retirada al terminar un hilo. BUG-001/BUG-008 conserva la incertidumbre sobre la atribución de evidencia individual de verificación y cierre de BUG-001. [Auditoría R4](../T0-R4/resultado.md) · [Guía de incertidumbres](../T0-R6/guia.md#interpretación-del-paquete)
- **Decisiones futuras.** T1 y la reconstrucción semántica histórica por lotes quedan pendientes de autorización arquitectónica. La propuesta distingue la actualización tras una Spec aprobada de la recuperación histórica. El ensayo inicial propuesto usa una Spec pequeña con cambio parcial, evidencia condicionada y atribución de bugs verificable o expresamente pendiente. La secuencia con la auditoría y la revisión de las dos rutas complementarias potencialmente equívocas quedan para esa etapa. [Propuesta T1](../T0-R6/T1.md)
