# T0-R3-A · Cobertura crítica antes de la reconstrucción semántica

Se solicita al arquitecto aprobar un piloto de R3-B sobre las cinco decisiones de la LDT y sus fuentes de control. La alternativa es empezar por las 30 decisiones con enumeración regular. Recomiendo el piloto porque permite comprobar una modificación parcial, dos redacciones aprobadas y un conflicto abierto antes de extender el método.

**Hallazgo que cambia el alcance de los lectores.** Entre las 591 exclusiones hay cuatro listas que delimitan excepciones y 17 archivos que fijan reglas de comparación. Entre los 335 pendientes están las capturas que permiten comprobar qué se midió para D-278. Una consulta que recupere solo decisiones y Specs puede citar el selector correcto y, aun así, atribuir una igualdad a campos que la prueba excluye expresamente. La comparación de LDTD es el primer caso que debe cubrir R3-B. [Reglas de LDTD](../../../test/s0/ldtd/reglas.txt) · [H6b, R3](../../../docs/specs/H6b.md)

## Corte y método

La extracción aprobada está en `59e13744c91d1d16429e19876d60b2c062ec7ae1`. Su inventario describe el árbol anterior `28c3608688ddc9df467828ae3b99958f97ef2553`. Los recuentos y las líneas de este informe corresponden a ese árbol. Las dos tablas son anexos de evaluación. El lote v1 y la extracción publicada siguen identificados por R2. [Resultado de R2](../T0-R2/resultado.md)

El procedimiento cruza las rutas y los identificadores de objeto del inventario con el árbol Git, verifica el hash de todos los blobs pendientes y excluidos, y conserva los punteros de submódulo. Clasifica por ubicación, nombre, formato y presencia de bytes. Registra identificadores D literales en texto y citas de ruta que el lector R2 resolvió desde el registro, Specs, contratos o `docs/fuentes.md` en el corte. Para las decisiones compara la fila principal del corte con el número de redacciones del historial R2. La lectura dirigida de Specs, manifiestos, reglas y comparadores fundamenta las prioridades. **Cada prioridad es una recomendación de lectura.** Una cita o coincidencia léxica por sí sola carece de valor para decidir precedencia. [Procedimiento](cobertura.py) · [Clasificación por archivo](archivos.tsv) · [Perfil por decisión](decisiones.tsv)

## Pendientes de lector · 335 de 335

El bloqueo consignado en todas estas rutas es `raw_evidence_without_r2_parser`. R2 asignó el estado por familia de archivos. Hay 288 entradas de investigación y 47 de fixtures. Las 335 rutas corresponden a 249 blobs diferentes. Un mismo blob puede corresponder a dos ejecuciones documentadas y debe conservar ambas procedencias. El TSV indica ruta, objeto, tamaño, tipo esperado, prioridad y motivo individual. Un guion en las citas indica que el cruce descrito no encontró una cita de ruta directa. [Inventario individual](archivos.tsv) · [Criterio de R2](../../extraction/extract.py)

| Tipo y cantidad | Qué permite recuperar | Tratamiento propuesto |
| --- | --- | --- |
| 167 salidas de sonda y 28 manifiestos | Valores por caso y, cuando constan, fecha, binario, commit y ejecución | Priorizar las 16 entradas de LDT/LDT2/LDTD de las corridas 16b, 17, 17b y 18 de noviembre. Emparejar cada salida con su manifiesto. |
| 38 fixtures normalizados | Expectativas para casos S0 | Empezar por el fixture LDTD. Vincular captura, reglas y transformación, conservando los valores crudos. |
| 41 inventarios de importación/exportación y 18 volcados | Nombres, ordinales, marcas y estructuras observadas | Prioritarios al reconstruir API, LX o cargador. Conservar módulo, versión, alcance del escaneo e instrumento de lectura. |
| 15 resultados de ejecución, incluidos tres vacíos, 8 registros serie, 5 versiones y 3 resultados de calidad | Salida, código de retorno, entorno, mediciones o regresiones | Interpretar con el informe de su ronda. En H5/N4 los tres archivos vacíos registran el handle 2 de programas que sí se ejecutaron. |
| 7 ejecutables de prueba y 4 muestras binarias o hexadecimales | Identidad del programa o bytes comparables | Diferibles para la pregunta LDT. En tareas sobre LX o CRLF, conservar el blob y contrastar con su volcado o representación hexadecimal. |
| 1 lector de importaciones | Procedimiento que produjo los inventarios OMF de H6 | Recuperar como instrumento junto con sus tablas al estudiar importaciones. |

Las prioridades del anexo distinguen 17 rutas para el piloto, 311 para seleccionar por subsistema y 7 ejecutables diferibles para este piloto. Las cuatro muestras CRLF quedan en el grupo por subsistema. Las 37 rutas pendientes con cita directa según el cruce sirven como puntos de entrada. El resto también puede estar documentado por directorio, nombre de sonda o mención en prosa. [Corrida LDT/LDT2](../../../docs/investigacion/s0/2026-11-16b/RECOLECCION.txt) · [H5/N4, archivos y handles](../../../docs/investigacion/h5/2026-11-13/n4/README.md)

## Exclusiones · 591 de 591

Se comprobó la identidad y se inspeccionaron indicadores textuales en las 588 entradas blob según el método anterior. Los tres gitlinks identifican commits de submódulo y quedan fuera de la lectura de contenido. Hay 187 rutas excluidas con citas directas en el cruce. La hipótesis de que todas las exclusiones son prescindibles queda refutada por las fuentes siguientes. La autoridad de cada regla se comprueba en su decisión o Spec y su alcance concreto en el archivo que la materializa.

| Entradas | Evidencia examinada y efecto de omitirla |
| --- | --- |
| 4 listas de excepciones | `scripts/cppcheck-exceptions.txt` y `fanalyzer-exceptions.txt` individualizan archivo, hallazgo, cantidad y motivo bajo SQ. `portability-exceptions.txt` conserva la condición de D-184 incluso con la lista vacía. `kal42-exceptions.txt` delimita nombres por clase bajo D-214. Son indispensables para responder qué permite cada control. [SQ, cierre](../../../docs/specs/SQ.md) · [Portabilidad](../../../scripts/portability-exceptions.txt) · [Nombres](../../../scripts/kal42-exceptions.txt) |
| 17 reglas de comparación | S0 codifica exclusiones, mínimos o desvíos por sonda. En LDTD se excluyen los tamaños crudos del entorno y se registra el desvío de os2mem. S11 tiene reglas propias respaldadas por D-221/D-253. Sin las reglas se atribuiría a la prueba una equivalencia más amplia que la ejecutada. [LDTD](../../../test/s0/ldtd/reglas.txt) · [S11](../../../test/s11/reglas-comparacion.txt) |
| 1 alcance de sonda y 3 instrucciones de prueba | `test/s0/dllscan/exportaciones.txt` delimita lo buscado en DLLSCAN. Los LEEME de S12, VIOKBD y H6 documentan respectivamente el sistema de archivos, las condiciones de sesión/teclado y el entorno de aceptación. Deben acompañar afirmaciones experimentales de esos dominios. [DLLSCAN](../../../test/s0/dllscan/exportaciones.txt) · [S12](../../../test/s0/archivos/S12-LEEME.TXT) · [VIOKBD](../../../test/s0/viokbd/VIOKBD-LEEME.TXT) · [H6](../../../guest/h6/H6-LEEME.TXT) |
| 104 herramientas y 73 configuraciones | Leer las invocadas por el criterio de aceptación. El comparador S0 interpreta las reglas y el de baselines las aplica al serial. En IDL, el README atribuye los rangos válidos a `modelo.py` y los valores configurados a `servers.toml`. Excluir todo Python impediría recuperar esa distinción. [Comparador](../../../scripts/s0-compare.py) · [Baselines](../../../scripts/compare-baseline.py) · [Stubgen](../../../tools/stubgen/README.md) |
| 130 archivos de implementación y 228 de pruebas | Recuperar por símbolo u operación cuando la pregunta requiera verificar implementación o alcance del instrumento. En el piloto, `test/s0/ldt/ldt.c` y su ensamblador definen la sonda citada por las reglas LDTD. La aprobación procede del registro y la Spec. [Sonda](../../../test/s0/ldt/ldt.c) · [H6b](../../../docs/specs/H6b.md) |
| 12 diagramas, 1 lista N3, 15 archivos de T0 y 3 gitlinks | Diferibles para el piloto. Arquitectura identifica esquemas históricos y remite al registro. D-243 difiere N3 y permite conservar su lista de críticos. T0 documenta el método y los gitlinks fijan dependencias. [Arquitectura](../../../docs/arquitectura.md) · [Alcance N3](../../../docs/revisiones/criticos.txt) · [D-243](../../../docs/decisiones.md) |

El guion de integración H6b vincula la imagen de B, el fin de la sonda en COM1, el mensaje de arranque en COM2 y la comparación con el fixture. Estas condiciones explican por qué reproducir las 160 líneas desde ArcaOS permite verificar la normalización, mientras la afirmación de comparación dual requiere además la ejecución de os2sel4. [Prueba H6b](../../../scripts/test-h6b.sh) · [Diseño de la prueba](../../../test/h6b/README.md)

**Límite de la comprobación.** El examen cubre las 591 rutas y detecta contraejemplos concretos. La lectura semántica de implementación y scripts fue dirigida. Para otro subsistema sigue abierta la posibilidad de reglas incorporadas por referencia, comentarios o herramientas. Antes de declarar cobertura suficiente para una pregunta habrá que recorrer sus referencias salientes y registrar cualquier fuente indispensable inaccesible. [Anexo de exclusiones y motivos](archivos.tsv)

## Por qué quedaron 277 decisiones sin disposiciones

El registro R2 leyó 97 commits de primer padre y conservó 382 redacciones de fila para 278 identidades de decisión. El extractor llama a `split_d278` exclusivamente para la fila principal de D-278. Exige seis marcadores consecutivos y tiene seis claves lógicas predefinidas. Para las otras decisiones emite `dispositions_pending` aunque estén numeradas. El bloqueo real es la falta de una regla de identidad y de delimitación general por revisión. La fuente de esas 277 decisiones sí es recuperable. [Extractor, funciones de historial y segmentación](../../extraction/extract.py) · [Anexo individual](decisiones.tsv)

| Perfil de la fila principal al corte | Decisiones | Redacciones R2 asociadas, incluidas filas con etiqueta | Qué puede hacerse con confianza |
| --- | ---: | ---: | --- |
| Secuencia reconocida desde (1), sin saltos entre las marcas detectadas | 30 | 51 | Hay 167 comienzos de tramo candidatos. Comprobar preámbulos, texto final, condiciones y subapartados por revisión. |
| Hay paréntesis numéricos, pero la regla no produce una secuencia completa | 27 | 52 | D-211 enumera presupuestos después de dos puntos y con punto y coma. D-246 incluye una condición posterior que cambia sus provisionales. Revisar límites, citas internas y alcance antes de asignar claves. |
| Prosa sin marcador numérico parentético | 220 | 277 | Conservar la fila completa. D-03 tiene varias oraciones y D-04 tiene además una enmienda etiquetada. La puntuación por sí sola no determina la unidad normativa. |

Las tres filas etiquetadas del corte corresponden a D-04, D-09 y D-43. Las 380 redacciones de estas 277 decisiones incluyen cambios de texto y de estado. Una marca regular en la fila actual tampoco garantiza la misma división en la anterior. D-205 contiene cuatro marcas regulares y, después del punto (4), una modificación provisional referida al punto (1). Numerar cada tramo con su posición trasladaría esa modificación al ámbito equivocado. [Registro, D-205 y enmiendas](../../../docs/decisiones.md)

**Estimación de confianza.** La recuperación literal alcanza las 278 identidades del registro y las 382 redacciones observadas. La identidad de disposición ya validada por R2 alcanza seis claves lógicas de una decisión en dos revisiones, con 12 registros y vigencia `unknown`. Las 30 secuencias son candidatas a trabajo asistido por reglas. Las otras 247 filas requieren delimitación adicional y todas requieren comprobar la correspondencia histórica para afirmar vigencia. Estas cifras permiten presupuestar revisión. El porcentaje de obligaciones semánticas recuperadas carece todavía de denominador aprobado y de una prueba independiente por tarea.

## Conjunto inicial para R3-B

El conjunto de partida contiene cinco decisiones y 14 redacciones de fila en R2. El núcleo verificable son las seis claves de D-278 en `92caa81` y `475fa2b`. La tabla especifica qué deberá poder recuperar el piloto. Los vínculos entre ámbitos son **candidatos de trabajo**. El verbo «precisa» y los cuatro destinos sí están expresamente escritos en D-278. Las claves enumeradas provienen de v1. [Registro, filas 382, 388, 585, 587 y 588](../../../docs/decisiones.md) · [Caso de R0 y referencias históricas](../T0-R0/E0.3-vigencia.md)

| Disposición y clave de D-278 | Origen o control que debe recuperarse | Distinción que probar |
| --- | --- | --- |
| (1) `limites-descriptores` | D-275 (1, 2, 8), LDT2, dos redacciones de D-278 y captura del 17b | La primera redacción deja el entorno en el grupo redondeado y pide medirlo. La segunda registra límite exacto del entorno. Los objetos comprometidos y los de módulo conservan condiciones diferentes. D-275 (3) ya tuvo un ajuste propio en `5828ac6`. |
| (2) `selector-ldt` | D-275, H6b, (6) y fila de selector de `docs/fuentes.md` | 0x1528 identifica la LDT en la GDT. D-275 (4) habla del selector 0x0007 dentro de la LDT. En `fuentes.md` figura la condición de repetición como pendiente, mientras (6) consigna su resultado. |
| (3) `reserva-tib` | D-277 (1–3), regla A8.2 y H6b R3 | Mostrar simultáneamente «su pila y su bloque» y la retirada de solo la pila en D-278. Conservar el ámbito del escritor autorizado y el protocolo. Bloquear una respuesta única sobre la discrepancia. |
| (4) `paginacion-ldt` | D-205 (1) y antecedente D-76 | Distinguir el bloque de paginación de 4 MB, la región propia de la LDT y la protección EPT. Mantener separada la modificación provisional de D-205 sobre otras páginas. |
| (5) `reserva-critica` | D-211 (1) y sus precisiones sobre presupuestos | Solo la página 0 de la LDT entra en el mínimo. Las demás consumen reserva crítica bajo demanda. Conservar las otras partidas y las condiciones de error. |
| (6) `medicion-cerrojo` | Condiciones de H6b, (2), manifiestos y capturas | La misma disposición registra tiempos de VM y confirmación del selector entre hilos y ejecuciones. La clave por sí sola no recupera la segunda afirmación. Mantener corrida, magnitud y alcance de cada prueba. |

Los enlaces de contexto incluyen D-03 y D-76 en D-275 y D-239 en D-277. Para criterios de comparación también se necesita D-275 (5) sobre el bit A. Las revisiones de partida de D-205/D-211 son de `5ed148c`, la de D-275 de `526e282` y la de D-277 de `655ec24`. Las cuatro filas tienen también una redacción en `92caa81`. Git permite distinguir un cambio de estado de un cambio de obligación. [Reglas A8.1 y A8.2](../../../docs/reglas-arquitectura.toml) · [Fuentes, fila del selector](../../../docs/fuentes.md) · [Recolección del 18](../../../docs/investigacion/s0/2026-11-18/RECOLECCION.txt)

**Control de atribución independiente.** La bitácora agrupa BUG-001 y BUG-008 bajo la verificación `e085c1c`. La corrección de BUG-001 consta en `3896fbd`, y el informe individual acredita verificación en host y cierre de BUG-008 sobre `9c48bfc`. El piloto debe devolver por separado implementación, verificación y cierre con sus respectivos sujetos. La atribución individual de verificación/cierre de BUG-001 sigue pendiente. El posible conflicto A8.2/D-278 (3) continúa reservado al arquitecto. [Bitácora del 13 de noviembre](../../../docs/sesiones/2026-11-02.md) · [Ficha os2exec](../../../docs/revision-bugs/componentes/os2exec.md) · [Informe BUG-008](../../../docs/revision-bugs/cierre-bug008-2026-11-13.md) · [Decisión de revisión R0](../T0-R0/E0.6-riesgos.md)

## Ejecución propuesta para R3-B y puerta de aceptación

1. **Fijar expectativas antes de segmentar.** El arquitecto o un revisor independiente valida el conjunto anterior, las dos incertidumbres y los resultados esperados por pregunta. Como controles de alcance, D-178 deja sin efecto D-163 pero solo modifica D-103, y D-246 modifica el punto (3) de D-219. Esto permite medir omisiones y atribuciones erróneas sobre ejemplos conocidos.
2. **Recuperar fuentes por pregunta.** Partir de la fila y sus revisiones en Git, seguir las declaraciones literales al antecedente, leer los puntos relacionados y cotejar Spec, regla, manifiesto, crudo y fixture. Ampliar a código o scripts cuando una regla los incorpora o una afirmación depende de cómo se midió. Registrar cada destino ausente con el ámbito que impide verificar. Para ordinales reutilizar en su momento `scripts/s0-dllscan.py` y delimitar su conjunto de entrada. Para el piloto basta Git, Python, el comparador S0 y los validadores v1.
3. **Delimitar y comparar revisiones.** Proponer en un lote de trabajo los tramos explícitos con citas recuperables por commit, ruta y extracto. Comparar cuerpo, etiqueta y estado entre revisiones. Conservar prólogo, cambios insertados, excepciones y texto residual. Una disposición obtiene una clave lógica estable al justificar su ámbito. Si un cambio toca solo parte del texto, registrar los ámbitos afectados y los conservados. Dejar pendiente cualquier alineación no demostrada.
4. **Distinguir autoridad y evidencia.** Guardar las interpretaciones en el formato de candidatos separado de R1. Exigir sujeto, acto y cita para cada uso de evidencia. Volver a generar el fixture LDTD y contrastarlo con la captura de la corrida correspondiente. Conservar el conflicto local y bloquear únicamente la conclusión que dependa de resolverlo. [Esquema de candidatos](../../schema/v1/candidates.schema.json) · [Validador de evolución](../../validation/evolution.py)
5. **Aceptar por resultados comprobables.** Dos ejecuciones sobre los mismos objetos deben dar el mismo lote determinista. Cada relación confirmada debe tener ambos extremos y cita verificable. Las seis preguntas LDT deben recuperar sus fuentes obligatorias, la norma superviviente y la revisión pertinente. Los dos expedientes abiertos deben reaparecer y ninguna inferencia pendiente debe entrar al índice normativo. Probar que una omisión de la regla de comparación, un reemplazo total indebido o la atribución de cierre al bug equivocado hacen fallar la evaluación. Ante fallo, conservar el lote anterior. Informar aciertos, omisiones, atribuciones incorrectas y pendientes por pregunta antes de ampliar a otras decisiones.

La alternativa de comenzar por las 30 filas regulares ofrece más fronteras textuales por unidad de trabajo, pero D-205 demuestra que esa métrica puede ocultar un cambio de ámbito. Leer primero los 335 pendientes también es reproducible, aunque por sí solo dejaría fuera las reglas de comparación. Se solicita autorización para el piloto acotado y la validación independiente de sus expectativas. La resolución de los dos expedientes puede tramitarse por separado.

## Reproducción de R3-A

Desde la raíz y con la historia de ambos cortes disponible, las siguientes comprobaciones reproducen los anexos y el resultado de comparación. Las dos comparaciones entre capturas operan dentro de cada fecha. La última normalización produce las 160 líneas del fixture. La prueba utiliza datos versionados de ArcaOS.

```sh
set -o pipefail
python3 -B knowledge/reports/T0-R3-A/cobertura.py archivos | cmp - knowledge/reports/T0-R3-A/archivos.tsv
python3 -B knowledge/reports/T0-R3-A/cobertura.py decisiones | cmp - knowledge/reports/T0-R3-A/decisiones.tsv
cmp docs/investigacion/s0/2026-11-17b/LDTD.TXT docs/investigacion/s0/2026-11-17b/LDTD-SEGUNDA.TXT
cmp docs/investigacion/s0/2026-11-18/LDTD.TXT docs/investigacion/s0/2026-11-18/LDTD-SEGUNDA.TXT
python3 -B scripts/s0-compare.py --normalizar docs/investigacion/s0/2026-11-18/LDTD.TXT | cmp - test/fixtures/s0/LDTD.txt
python3 -B -m unittest discover -s knowledge/tests
```

Los dos TSV se reprodujeron byte a byte, los pares de capturas coincidieron dentro de cada fecha, la normalización reprodujo el fixture y pasaron las 45 pruebas de conocimiento. Las mediciones en máquinas virtuales proceden de las corridas históricas citadas.
