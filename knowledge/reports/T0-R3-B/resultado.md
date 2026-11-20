# T0-R3-B · Reconstrucción semántica piloto de la LDT

Se solicita al arquitecto revisar el piloto, su referencia de aceptación y los dos expedientes abiertos. Las consultas recuperan ambas redacciones de D-278 y delimitan el cambio del entorno. La comparación documental pasa. La CI general conserva un fallo reproducible en el corte anterior.

## Cobertura documental y de disposiciones

El piloto parte de R3-A, `db4c1df`. Usa el historial extraído en R2, `59e1374`, y el corte documental `28c3608`. Conserva **14 redacciones completas**, su estado literal y sus localizadores. Verifica 103 citas únicas en sus blobs de Git, sobre 22 rutas y 32 combinaciones de ruta y revisión. La reconstrucción se circunscribe a las cinco decisiones autorizadas. A8.2 es el testigo externo del conflicto y los dos bugs sirven de control de atribución. [Lote e índices](../../records/T0-R3-B/ldt.json) · [Mapa de disposiciones](../../pilot/ldt_map.py)

| Decisión | Redacciones de fila | Claves lógicas | Apariciones en las redacciones | Textos distintos por clave |
| --- | ---: | ---: | ---: | ---: |
| D-205 | 3 | 6 | 17 | 6 |
| D-211 | 4 | 11 | 35 | 11 |
| D-275 | 3 | 11 | 33 | 13 |
| D-277 | 2 | 6 | 12 | 6 |
| D-278 | 2 | 7 | 14 | 9 |
| Total | 14 | 41 | 111 | 45 |

Las 41 claves incluyen preámbulos y alternativas descartadas para poder rearmar literalmente cada fila. En D-278 corresponden a un preámbulo y seis disposiciones numeradas. La prueba recompone el cuerpo completo de cada redacción desde los 111 extractos. En D-205 separa la modificación provisional escrita después del punto (4). En D-211 separa los tres presupuestos, la regla de agotamiento, la configuración experimental y las precisiones sobre centinela, contadores, ranuras, porcentajes y mínimo. La cobertura textual es completa para estas filas. La revisión independiente aún puede precisar una frontera semántica dentro de un punto compuesto. [Pruebas del piloto](../../tests/test_ldt.py)

**Identidad, vigencia y certeza.** Cada aparición tiene una clave de tema, una decisión y un commit completo. La ruta, línea, columna y longitud localizan su texto original. Cuando otro commit reproduce exactamente ese tramo, registra una aparición distinta con enlace al mismo texto. En `92caa81`, las cuatro filas anteriores a D-278 cambian su campo de estado y conservan su cuerpo. Las doce identidades numeradas de D-278 publicadas en R2 siguen recuperables en el historial. [Historial de fuente y validación](../../pilot/ldt.py)

El índice aplica la vigencia por ámbito dentro del piloto. Suma 46 registros de disposición textual al incluir la disposición externa de A8.2. En los 70 pares de disposición y ámbito, 50 conservan el estado actual, 9 están precisados, 5 sustituidos, 3 en conflicto, 2 históricos y 1 provisional. Los tres estados en conflicto corresponden al mismo expediente sobre retirada. Una medición actual documenta una observación con su alcance. El campo de interpretación identifica el respaldo textual o la incertidumbre, y las notas identifican pruebas pendientes y límites de implementación. La certeza de que una fuente dice algo puede ser alta aun cuando el contrato aplicable siga en disputa.

## Vigencia reconstruida

| Pregunta de preparación | Resultado al corte y antecedente que se conserva |
| --- | --- |
| ¿Cuáles son los límites por objeto? | D-275 (1, 2, 8) conserva la existencia del descriptor por tile comprometido o cargado, la ausencia para lo solo reservado y la delimitación del último tile. D-278 (1) distingue los objetos de módulo, exactos al byte, de las pilas, la reserva TIB y los objetos de DosAllocMem, que usan los bytes comprometidos menos uno. El caso de 5000 bytes da 0x1FFF. |
| ¿Qué cambió entre las dos redacciones de D-278? | En `92caa81`, (1) incluye el entorno entre los objetos redondeados y exige medirlo. En `475fa2b`, la segunda corrida establece límite exacto para el entorno. Siguen los criterios de módulo, pila, reserva TIB, DosAllocMem y bytes informados por os2mem.free. Los puntos (2) a (5) son idénticos. El punto (6) agrega otra pareja de tiempos y da por cumplida la condición del selector. |
| ¿Qué selector se usa? | D-278 (2) documenta el reemplazo de 0x0028 por 0x1528 para identificar la LDT en la GDT. D-275 (4) describe 0x0007 dentro de la LDT. La fila de fuentes conserva la condición de repetición como pendiente. D-278 (6) y las capturas posteriores registran su cumplimiento en los hilos y ejecuciones medidos. |
| ¿Qué se retira al terminar un hilo? | D-278 (3) asigna al proceso la reserva TIB, retira solo la pila y excluye el bloque de arranque. D-277 (2) y A8.2 conservan «su pila y su bloque». La consulta muestra ambas formulaciones y bloquea una conclusión única sobre la retirada. Continúan el escritor nombrado, el puntero preparado y el cerrojo sin IPC de D-277 (1–3). |
| ¿Qué mapea y protege cada capa? | D-278 (4) concreta para D-205 (1) el bloque de paginación de 4 MB en cada hilo, supervisor y de solo lectura. La política de protección sigue en EPT. H6b sitúa la región propia de 16 páginas en 0xFFFF0000. El cambio provisional de `e5db0d2` afecta al permiso EPT del directorio y la tabla del hilo. |
| ¿Qué paga la reserva crítica? | D-211 separa el mínimo de infraestructura, la cuota por espacio y el resto. Sus precisiones de S10 siguen aplicando al centinela y a la contabilidad. D-278 (5) incluye solo la página 0 de la LDT en el mínimo. Las demás se cargan a la reserva bajo demanda. Si faltan, DosAllocMem devuelve 8. |
| ¿Qué verifican las mediciones? | D-278 (6) registra 13,5/10,6 µs y 12,6/26,7 µs para publicar/retirar un objeto de 32 MB en las primeras corridas. H6b registra 28,8/10,9 µs en la tercera. La conclusión está limitada a esas ejecuciones en VM. |

En la consulta de reserva, `minimo-ldt` identifica la porción de la política general de D-211 que D-278 (5) precisa. La atribución a la LDT procede de D-278. D-211 por sí sola define el mínimo general. [D-211 y D-278](../../../docs/decisiones.md)

El registro contiene también un cambio anterior dentro de D-275. En `5828ac6`, (8) confirma la medición de LDT2 y (3) precisa qué objetos reciben código 0xFA y cómo interviene PAG_WRITE para DosAllocMem, incluido PAG_EXECUTE. Se conservan D, B y G a cero. Queda sin medir el objeto LX ejecutable sin indicador de lectura. El procedimiento ordena las redacciones por el historial integrado y exige evidencia de contenido para cada efecto. La fecha y la numeración carecen por sí solas de efecto normativo. [D-205, D-211, D-275, D-277 y D-278](../../../docs/decisiones.md) · [H6b, diseño y R3](../../../docs/specs/H6b.md) · [A8.2](../../../docs/reglas-arquitectura.toml) · [Fila del selector](../../../docs/fuentes.md)

Las 22 relaciones del lote comprenden 9 precisiones, 5 sustituciones parciales, 3 vínculos con observaciones, 1 referencia al antecedente D-275 en la cláusula del selector y 4 actos de evidencia para los bugs. Cada cambio tiene origen, destino, ámbito y cita verificable. Las correspondencias por igualdad literal en el historial se derivan con Git y el texto. La asignación del bloque de arranque de D-278 (3) específicamente a D-275 (1) queda como **inferencia pendiente** en un archivo independiente. D-278 (3) identifica explícitamente a D-277. [Candidato para revisión](../../records/T0-R3-B/candidates.json)

**Control BUG-001/BUG-008.** La implementación de BUG-001 se recupera en `3896fbd` y la de BUG-008 en `9c48bfc`. Para BUG-008 el informe individual de `e085c1c` permite enlazar detección del resultado en host y cierre a sus antecedentes, mediante dos extractos distintos. Para BUG-001 la bitácora agrupa ambos bugs y la ficha conserva su estado anterior. La consulta presenta la corrección acreditada y el expediente abierto para la verificación y el cierre individuales. [Bitácora](../../../docs/sesiones/2026-11-02.md) · [Ficha BUG-001](../../../docs/revision-bugs/componentes/os2exec.md) · [Informe BUG-008](../../../docs/revision-bugs/cierre-bug008-2026-11-13.md)

## Validez de la evidencia LDTD

- Los tres manifiestos identifican el commit y declaran el SHA-256 del binario de cada corrida. El lote conserva por separado el SHA-256 recalculado de cada salida. El 17 de noviembre hay una captura de 147 líneas. En la corrida 17b hay dos de 167 y el 18 hay dos de 168. Cada par de la misma corrida coincide byte a byte. Los tres manifiestos declaran binarios distintos. [17](../../../docs/investigacion/s0/2026-11-17/RECOLECCION.txt) · [17b](../../../docs/investigacion/s0/2026-11-17b/RECOLECCION.txt) · [18](../../../docs/investigacion/s0/2026-11-18/RECOLECCION.txt)
- La normalización con el comparador y las reglas del commit documental reproduce las 160 líneas del fixture. El normalizador elimina cabecera, contexto y fin. LDTD excluye el resultado de espera dependiente de planificación y los tres valores crudos del entorno. Las relaciones entre límite, tamaño y borde de página conservan valor de prueba. La regla exige el desvío de `lar_a` en os2sel4 y el valor documentado de `entorno.limite_es_tamano`. La divergencia de DosQueryMem sobre el entorno sigue pendiente de os2mem. [Normalizador](../../../scripts/s0-compare.py) · [Reglas](../../../test/s0/ldtd/reglas.txt) · [Fixture](../../../test/fixtures/s0/LDTD.txt)
- La variante dual usa la imagen B, VT-x y una sonda sin manejador de excepciones ni DOSCALLS 425/426. La prueba comprueba el fin de la sonda en COM1 y el arranque terminado en COM2. El paquete recuperable se apoya en H6b para el cierre dual. Como comprobación local adicional, el comparador dio 160 líneas iguales sobre `out/B-h6b/com1.log`, SHA-256 `05104b12f3299c5d709aacd62a2f7dcf9bc156b7ea0c9ecfaf43a1aa3dfc9173`. El serial histórico registra 28824 y 10894 ns para 33554432 bytes. Estos logs locales quedan fuera de los requisitos de reproducción desde Git. [Alcance del instrumento](../../../test/h6b/README.md) · [Cierre H6b](../../../docs/specs/H6b.md)

## Referencia de aceptación y calidad de recuperación

La referencia reúne testigos primarios anteriores al piloto. Incluye la Spec de cierre, ambas filas aprobadas de D-278, las capturas de ArcaOS, los archivos de reglas, la ficha histórica y el informe individual de cierre. Las expectativas se pueden inspeccionar y cambiar independientemente de la selección de documentos. El modo de consulta nunca lee la referencia. El evaluador coteja cada testigo con Git y con el paquete devuelto. Para los cambios comprueba además verbo, extremos, ámbitos y literal en la cita de la revisión que lo documenta. **La referencia queda sometida a validación humana.** La aprobación de R3-A aporta las seis preguntas y los dos expedientes de control. [Referencia revisable](referencia.toml) · [Evaluador](../../pilot/acceptance.py)

Pasaron **46 de 46 testigos, 19 de 19 expectativas de vigencia y 8 de 8 comprobaciones de alcance y procedencia**. Las siete consultas recuperan sus 28 rutas obligatorias contadas por pregunta, con cero omisiones críticas frente a esa referencia. Los controles negativos detectan un cambio total indebido, un ámbito ampliado, una cita auténtica que respalda otra disposición, el entorno histórico presentado como actual, la omisión de reglas y el cierre atribuido al bug equivocado.

| Consulta | Rutas obligatorias recuperadas / rutas entregadas | Relaciones entregadas | Tokens estimados del paquete | Tokens estimados de documentos completos |
| --- | ---: | ---: | ---: | ---: |
| Límites | 5/10 | 7 | 4945 | 249998 |
| Selector | 5/11 | 3 | 3549 | 223311 |
| Retirada | 3/3 | 1 | 2706 | 192275 |
| Paginación | 2/2 | 2 | 2244 | 127089 |
| Reserva | 2/2 | 5 | 2912 | 162674 |
| Medición | 6/9 | 1 | 3358 | 251736 |
| Atribución | 5/5 | 4 | 1475 | 15017 |

El *recall* de rutas obligatorias es 28/28. La precisión estricta frente a esa misma lista es 28/42 (66,7 %). Las 14 apariciones adicionales corresponden a manifiestos, capturas complementarias, LDT2 y fixture. Esa diferencia cuantifica contexto adicional para revisar. La pertinencia de cada complemento para una tarea real queda a juicio del arquitecto.

El paquete medido es exactamente el JSON de consola de cada consulta, incluidos identificadores, citas, estados y fuentes. Se usa un estimador reproducible de cuatro caracteres Unicode por token, con redondeo superior. Las siete consultas suman 84747 caracteres y 21189 tokens estimados. La línea base carga una vez cada documento completo por ruta **y revisión** que aparece en esa consulta. Incluye redacciones históricas diferentes del registro y suma 1222100 tokens estimados entre consultas. El denominador depende de esa estrategia de lectura. Las cifras miden contexto devuelto, sin medir la facturación de un modelo. En una ejecución local, seleccionar el paquete con el índice ya cargado tomó entre 86 y 198 µs por consulta. El tiempo se imprime por separado para mantener la publicación determinista.

## Reproducción, estado y puerta de revisión

Se requieren Python 3.11 o posterior, Git y el historial de los cortes indicados. Desde la raíz del repositorio:

```sh
python3 -B knowledge/pilot/ldt.py history D-278
python3 -B knowledge/pilot/ldt.py query retirada
python3 -B knowledge/pilot/ldt.py evaluate
python3 -B knowledge/pilot/ldt.py build --output /tmp/t0-r3b-ldt.json
cmp /tmp/t0-r3b-ldt.json knowledge/records/T0-R3-B/ldt.json
python3 -B -m unittest discover -s knowledge/tests
```

Pasaron las 56 pruebas de conocimiento, incluidas 11 del piloto. La publicación construye el lote en memoria, valida los esquemas v1 y los localizadores Git, comprueba el fixture y la aceptación de consultas, y reemplaza un único archivo de forma atómica. El SHA-256 del lote es `e1e221d0eaad99926caab912863352f63b84e02b6414c9b91a8a5184ceba1985`. La regresión reconstruye los mismos bytes con otra semilla de hash y conserva los bytes anteriores tanto ante un candidato inválido como ante un fallo tardío de aceptación. [Publicador y consultas](../../pilot/ldt.py) · [Pruebas](../../tests/test_ldt.py)

**CI general.** Se ejecutó `scripts/ci.sh`. Portabilidad pasó. La etapa de host se detuvo en la regla de nombres `kal42` al leer citas históricas dentro de `knowledge/records/T0-R2/extraction.json`. La comprobación sobre un `git archive db4c1df` reproduce el mismo hallazgo. Las etapas de compilación A/B, análisis y arquitectura figuran como omitidas. El log de este intento queda en `out/T0-R3-B-ci/test-host.log`. La salida de CI que existía antes de la prueba se conservó. El tratamiento de las citas históricas frente a esta regla requiere una decisión fuera del piloto.

La revisión solicitada comprende el lote LDT, la referencia independiente y la pertinencia del contexto complementario. Los expedientes A8.2/D-278 y BUG-001/BUG-008 continúan abiertos. R4 requiere una autorización posterior.
