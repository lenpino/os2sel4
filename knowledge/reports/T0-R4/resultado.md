# T0-R4 · Auditoría independiente de la reconstrucción LDT

Solicito aprobar la auditoría y autorizar una corrección acotada del piloto antes de declararlo semánticamente aceptado. Se recuperaron las 14 redacciones originales y las 103 citas. Hay un error de vigencia en D-205 (2), respaldo experimental parcial para D-275 (8) y omisiones de contexto que las siete consultas de R3-B no detectan. La reserva de CI sigue abierta.

## Corte y alcance

El objeto auditado es `70632a5948a7a0371f751b18a1060e949d401c05`. Su corte documental es `28c3608688ddc9df467828ae3b99958f97ef2553`. La revisión normativa abarcó D-205, D-211, D-275, D-277 y D-278. A8.2, los expedientes de bugs, la Spec H6b, las observaciones y las reglas de herramientas se leyeron para contrastar atribuciones concretas. El contrato de nomenclatura se consultó exclusivamente para diagnosticar la CI.

La independencia de esta revisión reside en el método y las fuentes. Se volvió a leer el registro original en los 97 commits de primer padre que lo modifican. Se reconstruyeron las filas sin importar el extractor de R2 ni el mapa de disposiciones de R3-B. Se contrastó el significado de cada tramo con las decisiones y con pasajes completos que faltan en los paquetes del piloto. La CLI original se ejecutó desde un archivo Git del commit auditado para observar qué devuelve realmente. La aprobación humana de las lecturas propuestas sigue correspondiendo al arquitecto. [Auditor reproducible](auditar.py) · [Lectura por disposición](lecturas.tsv)

| Objeto revisado | Cobertura y resultado |
| --- | --- |
| Historia | Las 14 redacciones coinciden con Git en contenido y posición. Los 111 tramos recomponen sus cuerpos. D-278 conserva seis puntos por revisión y cambia (1) y (6). |
| Identidad y vigencia | 41 claves dentro de las cinco decisiones, 45 textos distintos y un registro adicional para A8.2. Se contrastaron los 70 pares de disposición y ámbito. Un estado requiere corrección. Varios necesitan calificación de su alcance. |
| Procedencia | 103 de 103 citas aparecen exactamente una vez en su blob. El anexo enlaza cada una con sus usos y consigna qué afirmación sustenta. |
| Relaciones | Se revisaron los 22 enlaces, sus extremos y la justificación documental. Hay distinciones pendientes entre modificación normativa, proyección temática y cumplimiento experimental. |
| Referencia y recuperación | Se contrastaron los 46 testigos, las 19 expectativas de estado y las 8 de cambio. Se revisaron las 28 rutas obligatorias y las 14 complementarias, contadas por consulta. Nueve comprobaciones adicionales sobre fuentes primarias encontraron cuatro extractos ausentes. |

El [anexo de auditoría](auditoria.json) conserva resultados por identidad, revisión, ruta, línea y consulta. Las 41 claves incluyen preámbulos y opciones descartadas. Ese total mide la partición documental aprobada. Por sí solo no mide cuántas obligaciones independientes se han recuperado correctamente.

## Hallazgos y correcciones propuestas

**1. Vigencia incorrecta en la consulta de paginación.** El paquete entrega D-205 (2), `acceso-supervisor=current`, y califica la interpretación de «respaldada por texto». La cita original dice que supervisor «solo habilita los accesos implícitos de la CPU a la GDT». D-278 (4) dispone un mapeo supervisor para que la CPU lea los descriptores de la LDT. El grafo enlaza D-278 (4) con D-205 (1) y deja íntegra la exclusividad de (2). La respuesta ofrece así una afirmación anterior como instrucción actual. Se propone separar la ausencia de CPL 0, el acceso del host y el alcance de los accesos implícitos. La prueba de aceptación debería fallar si la exclusividad GDT aparece como vigente sin la precisión LDT. La naturaleza exacta del nuevo enlace debe revisarse antes de publicarlo. La enmienda provisional `e5db0d2` sobre los permisos EPT de las tablas del hilo tiene un alcance distinto y está bien conservada. [D-205 y D-278](../../../docs/decisiones.md) · [S10, estado provisional](../../../docs/specs/S10.md) · [H6b, aplicación de D-278](../../../docs/specs/H6b.md)

**2. Respaldo parcial para la medición de tiles.** D-275 (8), en `5828ac6`, atribuye a LDT2 los límites de tiles completos y del último parcial, lecturas para confirmar bases y la observación de atributos. La cita `ldt2` cubre las líneas 36–58. Documenta atributos y lecturas de base, pero el límite 0xFFFF del primer tile está en la línea 10 y el 0x8FFF del último tile parcial en la 32. La fuente existe y la decisión la cita correctamente. El extremo experimental del enlace `evidenced_by` queda corto para la afirmación completa. Se propone añadir los casos c192 y c100 con sus indicadores de éxito y validar separadamente límites, atributos y bases. [LDT2, captura original](../../../docs/investigacion/s0/2026-11-16b/LDT2.TXT) · [D-275](../../../docs/decisiones.md)

**3. Una cita localizable puede ser insuficiente y pasar la aceptación.** R4 reemplazó en memoria la cita de entorno del 17b por una única línea auténtica de LSL, 0xA36. El lote pasó el validador v1 y el evaluador del piloto aceptó sus 46 testigos. El extracto reducido había perdido el valor observado de DosQueryMem, 0xA37, necesario para demostrar la igualdad entre límite más uno y tamaño. El piloto publicado sí contiene ambos valores. El defecto comprobado está en la capacidad discriminatoria de la referencia. Se propone exigir ambos valores, sus indicadores de éxito y su pertenencia a la misma ejecución. Para el pedido de 5000 bytes conviene exigir también pedido, compromiso y límite en el mismo caso. [Captura del 17b](../../../docs/investigacion/s0/2026-11-17b/LDTD.TXT) · [Referencia auditada](../T0-R3-B/referencia.toml) · [Juicio individual sobre los 46 testigos](testigos.tsv)

**4. Dos consultas pierden condiciones que cambian la respuesta.** En retirada, A8.2 líneas 189–192 acredita los llamadores y sus operaciones. Las líneas 193–199 identifican al escritor final `ldt_escribir_tiles`, su acceso a la ventana y el requisito del cerrojo. H6b §4 precisa además que, si los argumentos de salida son ilegibles, no se retira nada. El paquete omite ambos extractos. Dentro de la misma Spec, la tabla de diseño en la línea 170 conserva «su pila y su bloque» y el resultado de R3 en las líneas 327–331 recoge solo la pila. Esa evidencia debe asociarse al expediente A8.2/D-278 que ya está abierto. En medición, falta la precondición de igual prioridad entre los hilos y su revisión si se introduce DosSetPriority. Se propone recuperar esos fragmentos por evento y por pregunta. Una medición en VM tampoco demuestra atomicidad de lectura de la CPU. [A8.2 y su lista de operaciones](../../../docs/reglas-arquitectura.toml) · [H6b, publicación, retirada y cerrojo](../../../docs/specs/H6b.md)

**5. La clase del enlace y la fecha de disponibilidad requieren precisión.** D-211 (1) y (d) definen reserva y mínimo generales. La etiqueta histórica `minimo-ldt` aplicada al enlace entre esos apartados es una proyección desde D-278 (5). El propio informe R3-B explica la proyección, mientras que el grafo presenta el vínculo con ese ámbito como explícito. La referencia a D-211 sí es expresa en D-278. La elección de (d) como destino pertenece a la interpretación del alcance. Se propone conservar por separado el mínimo general, su aplicación posterior a la LDT y el grado de respaldo del extremo exacto.

D-275 (8) pasa de «A confirmar» a «Confirmado». D-278 (6) dice que se cumplió la condición de (2). En ambos casos, `refines` recupera contexto útil pero no distingue adecuadamente el acto experimental. Se propone enlazar la evidencia a la condición comprobada y conservar la obligación que establecía qué medir. En el caso del selector, las dos capturas 17b ya documentan varias ejecuciones e hilos. La campaña del 18 vuelve a confirmarlo. Las capturas del 17b entraron en Git en `8452be5`, después de que `475fa2b` documentara sus resultados. Las del 18 se incorporaron en `b40448e`. Para una consulta histórica hay que distinguir el commit de la declaración, el del binario declarado en el manifiesto y el primer commit que permite recuperar la captura. [Revisión de los 22 enlaces](relaciones.tsv) · [Manifiesto 17b](../../../docs/investigacion/s0/2026-11-17b/RECOLECCION.txt) · [Manifiesto del 18](../../../docs/investigacion/s0/2026-11-18/RECOLECCION.txt)

## Dictamen sobre las citas y las consultas

La clasificación principal de las 103 citas es reproducible. Hay 37 con respaldo directo, 18 observaciones, 17 con respaldo condicionado, 14 filas históricas completas, 8 de contexto, 3 de procedencia, 3 que documentan lados del conflicto y 3 con respaldo parcial. Estas últimas son el texto D-205 (2) para su uso como vigente, el recorte LDT2 para D-275 (8) y la tabla recortada de A8.2 para atribuir la escritura. En los tres casos la transcripción es auténtica. El dictamen depende de qué se intenta probar con ella. [Citas, usos y dictámenes](auditoria.json) · [Lecturas de evidencia](evidencia.tsv)

| Consulta | Obligatorias / adicionales | Juicio independiente y efecto de las adicionales |
| --- | ---: | --- |
| Límites | 5 / 5 | LDT2 es pertinente y su extracto es insuficiente. Los manifiestos del 17 y 17b identifican las corridas de 5000 bytes y del entorno. El fixture aporta la expectativa normalizada. El manifiesto del 18 es diferible para la pregunta sobre la modificación histórica. |
| Selector | 5 / 6 | Las dos salidas del 17b y su manifiesto son relevantes para fechar el cumplimiento. La captura del 17 acredita la observación inicial. Su manifiesto puede omitirse de la respuesta breve si ya se identifica la corrida. El manifiesto del 18 sirve a la repetición posterior. |
| Retirada | 3 / 0 | Se recuperan los dos textos en conflicto y la serialización. Faltan las operaciones internas y la condición de argumentos legibles indicadas en el hallazgo 4. |
| Paginación | 2 / 0 | Se recuperan los bloques y la provisionalidad EPT. El error de vigencia afecta al contenido de una ruta que el piloto sí devuelve. |
| Reserva | 2 / 0 | Página 0, cargo bajo demanda y error 8 están sustentados. La cuota y el centinela explican el contexto. El etiquetado histórico del mínimo requiere la precisión del hallazgo 5. |
| Medición | 6 / 3 | Los tres manifiestos son útiles para identificar binarios y campañas. Ninguno acredita por sí solo un tiempo de cerrojo. El registro y la Spec sustentan las tres parejas de tiempos. Falta la precondición de planificación. |
| Atribución | 5 / 0 | Los commits de implementación y el informe específico sustentan la cadena de BUG-008. La ficha y la bitácora hacen visible la falta de verificación y cierre individualizados de BUG-001. |

La referencia de aceptación acierta al distinguir los estados del entorno, las dos tablas de selectores y el cargo de la página 0. Sus 19 expectativas de estado no interrogan la exclusividad de GDT. Sus 8 expectativas de cambio incluyen el cumplimiento del selector bajo el verbo `refines`, que también emplea el piloto. Alcanzar 28/28 rutas obligatorias acredita recuperación respecto de esa lista. Los controles adicionales muestran por qué ese resultado no certifica la suficiencia semántica. Las 14 adicionales se juzgaron por pregunta en el anexo. Se propone incorporar la pareja 17b al mínimo exigido para el selector histórico y relegar los dos manifiestos diferibles a referencias de detalle.

El candidato que relaciona la exclusión del bloque de arranque con D-275 (1) permanece separado. D-278 (3) nombra D-277. La medición no sustituye una decisión aprobada. **A8.2/D-278 y BUG-001/BUG-008 permanecen abiertos.** [Candidato separado](../../records/T0-R3-B/candidates.json) · [Bitácora](../../../docs/sesiones/2026-11-02.md) · [Informe individual de BUG-008](../../../docs/revision-bugs/cierre-bug008-2026-11-13.md)

## Integración con kal42

**Causa localizada en la publicación de datos documentales bajo una ruta sometida al control léxico.** D-214 (5) conserva los nombres históricos del registro. SK R4 documenta que el control lee todo el texto y las rutas fuera de `docs/`, `out/` y `kernel/`. R2 publica extractos literales bajo `knowledge/`. El verificador ejecuta su criterio documentado y la extracción conserva el original. El caso mínimo reproduce el fallo aun con un solo campo JSON sin esquema. Se examinó también el archivo real y se cotejó cada valor señalado con su fuente Git. Hay seis nombres distintos en 28 campos que los contienen, incluidas repeticiones entre estructuras. [SK, resultado de R4](../../../docs/specs/SK.md) · [Verificador original](../../../scripts/check_kal42.py) · [Salida R2](../../records/T0-R2/extraction.json)

El caso mínimo usa el verificador y la lista de excepciones originales de `70632a5`. Toma de la tabla SK el nombre antiguo y el actual de la función de arranque. La entrada habitual de la propia lista satisface el control de excepciones sin apariciones. El segundo archivo aporta el único estímulo variable. Los cuatro casos se ejecutan en un directorio temporal.

| Estímulo | Ruta | Código observado |
| --- | --- | ---: |
| JSON con nombre actual | `knowledge/testigo.json` | 0 |
| El mismo JSON con nombre histórico | `knowledge/testigo.json` | 1 |
| Los mismos bytes históricos en la ubicación documental de control | `docs/testigo.json` | 0 |
| Identificador histórico en una declaración C de control | `lib/testigo.c` | 1 |

En R2, los 28 campos corresponden a 5 citas del lote, 7 textos de filas de decisión, 4 textos de excepción, 6 literales de referencia y 6 textos de procedencia de referencia. El extractor lee esos valores en las fuentes originales. Una normalización que cambie su ortografía rompería la prueba de correspondencia. La CI general en una copia aislada reprodujo el fallo sobre el único archivo de R2. Pasó portabilidad, se detuvo `test-host` y quedaron omitidos los builds A/B, el análisis y la comprobación de arquitectura. Los logs de esta ejecución están en `out/T0-R4/`.

**Decisión de integración propuesta.** Recomiendo evaluar, con autorización separada, una ubicación documental versionada para los artefactos de transcripción, junto con la migración de sus consumidores y una prueba que siga rechazando el nombre antiguo en código. Una alternativa es una representación por localizadores a blobs Git, con recuperación literal y prueba de identidad en lectura. Exige revisar el contrato de R2 y la recuperabilidad fuera de un clon con historia completa. Una excepción arquitectónica tendría que identificar el artefacto, el corte y la obligación pendiente. R4 no concede esa excepción. La reserva permanece como condición del cierre final de T0.

## Reproducción y puerta de aprobación

Desde la raíz de un clon con la historia de `70632a5`:

```sh
python3 -B knowledge/reports/T0-R4/auditar.py --kal42
python3 -B knowledge/reports/T0-R4/auditar.py
python3 -B -m unittest discover -s knowledge/tests
```

El modo ordinario compara el anexo byte a byte. `--publicar` reconstruye exclusivamente el anexo de R4, valida la cobertura de lecturas y usa el reemplazo atómico de T0. En una copia recuperada, cambiar la semilla de hash reprodujo los mismos bytes. Quitar la lectura obligatoria de LDT2 provocó error y conservó el anexo anterior. Las 56 pruebas de conocimiento pasaron. La contraprueba del entorno se ejecutó en memoria. Las observaciones de ArcaOS y los tiempos de VM proceden de las corridas históricas.

**Dictamen de puerta.** La auditoría y el diagnóstico están listos para revisión. El criterio positivo de T0-R4 sobre ausencia de errores conocidos de vigencia y procedencia queda pendiente de corrección y nueva comprobación de los casos afectados. Se solicita decisión sobre las correcciones documentadas y el tratamiento de la reserva de CI. R5 queda pendiente de autorización expresa.
