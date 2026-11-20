# Diagnóstico de s10a · Contabilidad del proceso C

Solicito autorizar, en una intervención separada, la actualización de la prueba de agotamiento de S10 para verificar la contabilidad vigente tras H6b. El frame adicional del caso 1 es la primera página de la LDT del proceso C. La traza localiza su cargo en un compromiso de memoria interno de 4 KiB posterior a la creación del espacio. La expectativa de 67 corresponde a la creación del espacio antes de ese compromiso. [Informe de integración aprobado](resultado.md)

## Origen y cargo

`s10a` ejecuta `os2exec_proc_crear` y llama a `vmctl.space_stats` antes de cargar una imagen o arrancar un hilo de C. La prueba exige cero frames de usuario y exactamente `MAPA_FRAMES + EPOCA_FRAMES + 1` frames internos. Las constantes y las funciones que crean el espacio justifican los 67 anteriores.

| Recurso | Frames internos | Momento del cargo |
| --- | ---: | --- |
| Mapa de compromisos y permisos, D-86 | 64 | `mapeo_crear`, para el espacio de invitado |
| Páginas de épocas G y ranuras, D-213 | 2 | `mapeo_crear`, para el mismo espacio |
| Centinela de invalidación, D-212 | 1 | `mapeo_centinela`, dentro de `vmctl.space_create` |
| Página 0 de la LDT del proceso, D-275 y D-278 (5) | 1 | `os2exec_ldt_crear`, después de `vmctl.space_create` |
| Total al devolver `os2exec_proc_crear` | 68 | El punto de observación de la aserción de `s10a` |

[Constantes de la prueba](../../../test/s10a/s10atest.c:73) · [Aserción del caso 1](../../../test/s10a/s10atest.c:343) · [Creación del mapa y de las épocas](../../../servers/memory/mapeo.c:238) · [Centinela](../../../servers/memory/mapeo.c:633) · [D-278](../../../docs/decisiones.md:588)

La personalidad reserva 64 KiB a partir de `0xFFFF0000` con `INTERNAL | EXACT`. Para el descriptor inicial del selector `0x0007`, compromete sólo la primera página con `INTERNAL` y permiso de lectura. `vmctl.commit` exige que el atributo coincida con la reserva. El mapeo contabiliza ese objeto como `PRES_INTERNO`. `pres_nuevo` incrementa el cargo interno del espacio y el consumo de la reserva crítica. `vmctl.space_stats` lee ese contador y devuelve el de tablas por separado. Ésta es la conducta que H6b atribuye a D-211 y D-278 (5). [Creación del proceso](../../../lib/os2exec/proceso.c:467) · [Reserva y compromiso de LDT](../../../lib/os2exec/ldt.c:26) · [Validación del compromiso](../../../servers/memory/memory.c:205) · [Contabilidad](../../../servers/memory/presupuesto.c:207) · [H6b](../../../docs/specs/H6b.md:337)

## Observación directa y corte anterior

En la copia aislada de `60334d6`, la prueba instrumentada conservó su aserción y su orden de ejecución. La traza delegó a las funciones originales de creación, reserva y compromiso y consultó `vmctl.space_stats` después de cada llamada exitosa de C. El servidor sólo leyó los contadores en cada consulta. La compilación y la ejecución de `s10a` usaron VMware Fusion 1.17.0 y los submódulos fijados por ese corte.

| Llamada exitosa para C | Dirección y tamaño | Frames de usuario | Frames internos | Tablas |
| --- | --- | ---: | ---: | ---: |
| `space_create` | Espacio nuevo | 0 | 67 | 5 |
| `reserve` | `0xFFFF0000`, 65.536 bytes | 0 | 67 | 5 |
| `commit` | `0xFFFF0000`, 4.096 bytes, `INTERNAL` | 0 | 68 | 8 |

La traza informó cero frames retirados y recuperados en los tres puntos. La diferencia en tablas se contabiliza aparte. Tras la tercera fila, la aserción intacta emitió `S10A FALLA 1 frames internos de C (mapa, épocas y centinela) 0x44` y el ejecutor devolvió 1.

La línea base H6b R1 registra `4bb979f` en `out/baseline-H6b/COMMIT`. Su nota identifica que el código se ejecutó a partir de `fdf9fef` con los cambios de ese árbol. El COM2 conservado muestra `S10A caso 1 OK` y `S10A OK B`. Su caso 1 tenía la misma expectativa exacta y la creación OS/2 todavía carecía de la página inicial de LDT. `d7dfe40` introdujo la llamada y añadió la página al cálculo de la reserva mínima sin cambiar `test/s10a/s10atest.c`. La corrida anterior al traslado ya producía los 68. Entre `60334d6` y `1ba3399` no hay diferencias en el código de la prueba, la personalidad, memoria, monitor ni el ejecutor de `s10a`. [H6b R1, registro de la línea base](../../../docs/specs/H6b.md:291) · [Contabilidad de reserva mínima](../../../servers/memory/presupuesto.c:41)

**Clasificación.** La evidencia identifica una expectativa de prueba desactualizada en el caso 1. Los 68 se explican por una página de infraestructura requerida, atribuida a C desde una llamada concreta. El fallo no requiere una hipótesis de fuga ni una diferencia del entorno para explicar ese cargo. La traza termina en el caso 1 y deja abiertos los resultados de los casos restantes.

## Ciclo de vida y propuesta de corrección

La página 0 se conserva por espacio de proceso. Las restantes franjas de LDT se comprometen cuando aparece un objeto que las necesita. El bit de cada página impide un segundo cargo al cubrir otra vez esa franja. Para un error durante la creación de LDT, la personalidad pide terminar el proceso con `START_FAILED`. En una terminación normal, `proc` detiene la tarea antes de notificar a los participantes de salida. Memoria recorre las regiones del espacio, desmapea y libera los frames, y decrementa el cargo interno y el de la reserva crítica. Las tablas retenidas siguen su contabilidad separada. Este camino de destrucción se verificó en el código. La corrida instrumentada no alcanzó el control final de recuperación de recursos de `s10a`. [Compromiso por franja](../../../lib/os2exec/ldt.c:26) · [Orden de terminación](../../../servers/proc/procesos.c:138) · [Salida de memoria](../../../servers/memory/memory.c:326) · [Liberación de regiones](../../../servers/memory/mapeo.c:779) · [Devolución del cargo](../../../servers/memory/presupuesto.c:242)

La intervención propuesta se limita a `test/s10a/s10atest.c`, su ejecutor y el README de prueba, previa aprobación:

1. Comprobar en el caso 1 la composición exacta de los 68 frames, con la página de LDT como partida separada y cero frames de usuario. Preservar las comprobaciones de cuota, costo por hilo y rollbacks.
2. Revisar por separado el caso 4. El ejecutor exige que el intento al que le falta el último objeto falle específicamente en el centinela y el llenado actual calibra ese intento con la creación OS/2 completa. H6b añadió un compromiso después del centinela. Hay riesgo de que el agotamiento ocurra en la LDT. El fallo del caso 1 impidió comprobarlo dinámicamente. La propuesta es conservar una prueba explícita de agotamiento en el centinela al nivel de `vmctl.space_create` y añadir una comprobación separada de agotamiento y devolución de recursos al comprometer la página de LDT en la creación OS/2. Ambas deben acreditar la operación que falla. Aceptar un error genérico perdería esa propiedad. [Caso 4](../../../test/s10a/s10atest.c:405) · [Atribución exigida por el ejecutor](../../../scripts/test-s10a.sh:57)
3. Volver a ejecutar los cinco casos, comprobar el retorno de contadores y el resultado de `scripts/ci.sh --run` en todas sus etapas. Si aparece un defecto funcional en el camino de liberación o en el presupuesto, registrar su evidencia para una decisión separada.

## Reproducción y estado

Para reproducir el fallo observado, recupere `60334d6` en una copia aislada con los submódulos fijados y ejecute `scripts/build.sh B s10a` seguido de `scripts/test-s10a.sh B`. Para el diagnóstico ampliado se guardó el diff temporal de la prueba en `out/T0-diagnostico-s10a/traza-s10a.patch`. Su SHA-256 es `1de830cef99f79f79b69cf171cc5a534f468126ab1f8a9e50bb2a62a011ea480`. Aplique ese diff sólo en una copia descartable de `60334d6` y repita la compilación y ejecución. El resultado local se conserva en `out/T0-diagnostico-s10a/test-s10a-traza.log`, SHA-256 `a452f5972e679a86ce2bd482833cb85ea857f7a9e232795202d18f39b927fd54`. La línea base local `out/baseline-H6b/B-s10a.com2.log` tiene SHA-256 `35b39ec6508a4b53350c1e4f0b810e3e1157b5adfddd4650d2993231f0ca923b`.

El diagnóstico deja la integración de T0 en su estado aprobado. El cierre definitivo sigue pendiente de la disposición sobre `s10a` y de la CI completa posterior. A8.2/D-278 y BUG-001/BUG-008 permanecen abiertos. T1 requiere autorización expresa.
