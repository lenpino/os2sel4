# T1 · Expediente de cierre técnico

**Estado.** D-T1-CIERRE aprueba el cierre técnico de T1 en `a8ce24e` y acepta el expediente documental `a76abe0`. La aprobación abarca R0–R4. La decisión posterior de operación local autoriza el uso del publicador en Git local con aprobación arquitectónica por candidato. T0 es la base de arranque y conserva su vigencia hasta la primera activación local aprobada. [Guía operativa](operacion.md)

## Cortes y expediente aprobados

| Referencia | OID Git completo | Significado |
| --- | --- | --- |
| Corte técnico de T1 | `a8ce24e699649e94f9c39c3070c22a3f26e22d91` | Mecanismo, adaptación retrospectiva, pruebas y artefactos de R4. |
| Corte de la CI funcional aceptada | `6ca598e283b60c23c7e0541a0afbf898970fcbc4` | Traslado documental de R2, con `scripts/ci.sh --run` en verde. |
| Expediente documental aceptado | `a76abe011ad77f4ff2e0eb7d8bcf13b39924ceb8` | Consolidación de R0–R4, guía operativa y propuesta de acreditación del canal. |
| Corte técnico de T0 | `f7276d649c5a58cb0b6927d87bd9e4b9078bc05a` | Corte de avance inicial de conocimiento ordinario. |
| Acta y base oficial de T0 | `da0c55ca53b6c129c5b247dbc63033ba88c164aa` | Acredita la publicación vigente y los artefactos históricos que la componen. |

## Cobertura de la CI funcional entre cortes

La ejecución completa de `scripts/ci.sh --run` corresponde a `6ca598e`. Git confirma que ese commit es ancestro de `a8ce24e` y que sus 27 cambios de archivo se limitan a las herramientas y pruebas de `knowledge/` y a la documentación, el ensayo y los artefactos de `docs/conocimiento/T1-R4/`. Permanecen idénticos el código funcional, los identificadores de submódulos, la cadena de herramientas fijada, las entradas de compilación, las pruebas funcionales y los scripts de CI. Esa identidad de entradas conserva la validez de la cobertura de las compilaciones A y B, las pruebas de host, el análisis y las 10 suites de QEMU y 23 de VMware Fusion de la corrida aceptada. [CI aceptada](../T1-R4/ci-despues-traslado.txt)

El control de nombres `kal42` examina también rutas versionadas fuera de los directorios excluidos. Se verificó directamente contra el árbol de `a8ce24e` con resultado satisfactorio. Las 135 pruebas de conocimiento, las verificaciones adicionales de consultas y la reproducción de las doce huellas aportan la evidencia específica del mecanismo en el corte técnico. [Resultado R4](../T1-R4/continuacion.md) · [Huellas de R4](../T1-R4/s12/huellas.json)

```sh
git merge-base --is-ancestor 6ca598e a8ce24e
git diff --exit-code 6ca598e a8ce24e -- . \
  ':(exclude)knowledge/**' ':(exclude)docs/conocimiento/T1-R4/**'
git ls-tree -r -z --name-only a8ce24e |
  python3 -I scripts/check_kal42.py names scripts/kal42-exceptions.txt
```

## Evidencia aprobada por ronda

| Ronda | Commit de entrega | Resultado |
| --- | --- | --- |
| R0 | `a39e9da` | Contrato operativo, estados, manifiesto, separación de autoridad y pruebas previstas. |
| R1 | `b7e8c18` | Delta determinista de una Spec acreditada con procedencia, delimitación de alcance y dependencias. |
| R2 | `b91b3d0` | Lote provisional v1 con vigencia por disposición, cobertura acotada, evidencia condicionada e incertidumbres. El caso sintético de D-278 conservó 72 ámbitos previos. |
| R3 | `7ec90ff` | Publicación por comparación atómica de la referencia Git, identidad independiente del contenido, recuperación, historial verificable y consultas fijadas a un commit. |
| R4 | `6ca598e` y `a8ce24e` | Traslado documental con blob idéntico. En el ensayo aislado de S12 se acreditó una base retrospectiva, se precisaron dos ámbitos de D-254 y se conservaron cinco. El corte histórico registra auditoría pendiente. La publicación, la recuperación y el rechazo de una base obsoleta se verificaron. Dos ejecuciones reprodujeron los 12 artefactos byte a byte. |

[Contrato R0](../../../knowledge/reports/T1-R0/contrato.md) · [Extracción R1](../../../knowledge/reports/T1-R1/resultado.md) · [Integración R2](../../../knowledge/reports/T1-R2/resultado.md) · [Publicación R3](../../../knowledge/reports/T1-R3/resultado.md) · [Huellas de R4](../T1-R4/s12/huellas.json)

La preparación de este expediente comprobó los nueve commits de referencia y su ascendencia, las 12 huellas de R4, el blob del traslado y el resumen de CI. La lectura local de la publicación vigente resolvió el acta de T0. En este repositorio local `refs/knowledge/current` está ausente. Estas comprobaciones de expediente reutilizan la evidencia aprobada de pruebas y CI. [Manifiestos de S12](../T1-R4/s12/manifiestos.json)

## Cobertura, medición y riesgos

- La cobertura semántica oficial sigue limitada al piloto LDT de T0, con D-205, D-211, D-275, D-277 y D-278 dentro de sus ámbitos acreditados. Los niveles del inventario y la extracción siguen siendo consultables. Un ámbito ausente o vacío conserva su incertidumbre. Los resultados retrospectivos de S12 pertenecen al ensayo aislado. [Cobertura T0](../../../knowledge/reports/T0-integracion/cierre-T0.md) · [Manifiesto de la base de ensayo](../T1-R4/s12/base/manifest.json)
- Los tiempos de máquina se registraron por fase y fuera de los artefactos canónicos. Cada ejecución distingue el costo de construir y acreditar la base, el procesamiento incremental instrumentado y el tiempo total con contrapruebas. La comparación documental verifica el ámbito común con una salida operacional distinta. Tokens y revisión humana quedan como datos no disponibles. S12 acredita el funcionamiento en ese caso. La economía de ciclos recurrentes queda por medir. [Mediciones de S12](../T1-R4/mediciones-integrales-s12.json)
- A8.2/D-278 y BUG-001/BUG-008 siguen abiertos. La autoridad de sus fuentes permanece registrada. El primer fallo de IRQ en `s10n` se conserva como observación de estabilidad con causa indeterminada. Su ejecución satisfactoria posterior acredita la corrida de CI aceptada. [Expedientes T0](../../../knowledge/reports/T0-integracion/cierre-T0.md) · [Fallo observado](../T1-R4/ci-diagnostico.txt)
- El flujo entregado produce y publica candidatos ordinarios de tipo `spec_close`. El modelo prevé un seguimiento de auditoría con el mismo cierre, pero el publicador actual genera `spec_close` y R1 exige avance del cierre en su flujo ordinario. Queda pendiente acreditar un itinerario completo para ese seguimiento. Mientras tanto se conserva el informe posterior con su procedencia y la cobertura pendiente. [Límite documentado en R3](../../../knowledge/reports/T1-R3/resultado.md#límites-y-riesgos-pendientes)
- La sincronización remota depende de la confirmación manual del propietario para la publicación exacta. Cada repositorio local conserva su estado de vigencia. La reconstrucción histórica fuera de las dependencias necesarias conserva su propia autorización.

## Operación posterior al cierre

1. **Publicación local.** Para la primera actualización, acreditar una Spec ordinaria posterior al corte de avance de T0. Para cada actualización, el arquitecto aprueba el candidato exacto y su predecesora antes de la activación. Siguen vigentes la concurrencia, la trazabilidad y la recuperación locales.
2. **Sincronización.** El propietario revisa los cambios y realiza manualmente el `push`. Los agentes operan con Git local y tienen prohibido usar credenciales remotas, hacer `push` a Bitbucket o automatizar publicaciones. La acreditación de escritura remota automatizada queda fuera del camino crítico.

[Guía para futuras Specs](operacion.md) · [Antecedente del ensayo de canal compartido](acta-canal.md)
