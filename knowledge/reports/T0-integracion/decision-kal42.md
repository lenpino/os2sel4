# Decisión de integración de T0 con kal42

Solicito aprobar la alternativa 1, que traslada el artefacto literal de R2 a `docs/conocimiento/T0-R2/extraction.json` como ubicación canónica del árbol actual. La intervención propuesta conserva el mismo blob Git, la trazabilidad a cada fuente y el alcance vigente de kal42. La decisión técnica queda separada de la aprobación de R6 y del cierre definitivo de T0. [Alternativas de R6](../T0-R6/kal42.md) · [Auditoría R4](../T0-R4/resultado.md)

## Base reproducible

El artefacto identificado es `knowledge/records/T0-R2/extraction.json` en la referencia aprobada `7930927`. Tiene 5.320.416 bytes y coincide con el publicado en `59e1374`. El blob Git es `a39669cd947edfa4653777934f2f527ca125b691` y su SHA-256 es `fe8a96c8c4181206a0e8618a9aa8338e9560f3dd9c866cd667f937f3ce47b4a6`. El corte documental contenido en el lote es `28c3608688ddc9df467828ae3b99958f97ef2553`.

El control de SK lee los nombres fuera de `docs/`, `out/` y `kernel/`. El caso mínimo de R4 comprueba cuatro estímulos. El nombre actual pasa en un JSON de conocimiento. El histórico falla en esa misma ubicación y pasa bajo `docs/`. Una declaración C con el nombre histórico vuelve a fallar. En R2 se verificaron seis nombres distintos en 28 campos procedentes de las fuentes originales. La regla y el extractor cumplen sus responsabilidades respectivas. La incompatibilidad se produce en la ubicación de publicación. [Spec SK](../../../docs/specs/SK.md) · [Verificador](../../../scripts/check_kal42.py) · [Caso mínimo](../T0-R4/auditar.py)

## Alternativas y alcance de una intervención autorizada

### 1. Trasladar el artefacto a una ubicación documental versionada · Recomendada

- Mover únicamente `knowledge/records/T0-R2/extraction.json` a `docs/conocimiento/T0-R2/extraction.json`, con identidad de blob y SHA-256 iguales. La entrada original seguirá recuperable mediante `git show 59e1374:knowledge/records/T0-R2/extraction.json`. El manifiesto de integración documentará ambas rutas sin reescribir el manifiesto aprobado de R6.
- Actualizar `knowledge/tests/test_r2.py`, que lee el archivo publicado desde el árbol de trabajo. La prueba comprobará la regeneración a un temporal, igualdad con el archivo en destino e igualdad con el blob histórico. El extractor mantiene el argumento obligatorio `--output`. La guía de integración mostrará cuál es ahora la ruta canónica para esa opción.
- Mantener los consumos que leen el objeto por commit. El generador LDT, las consultas con cobertura R2 y el inventario de R3-A leen `59e1374` con la ruta de aquel commit. El auditor de R4 usa su propio corte histórico para que el caso mínimo siga siendo reproducible. Esas rutas son parte de su procedencia y funcionan después del traslado.
- Conservar los informes de rondas aprobadas como registro del corte que describen. Agregar en el área documental un índice vigente que enlaza el nuevo archivo y explica cómo abrir los informes y vínculos históricos desde sus commits. La comprobación de cierre validará el manifiesto R6 contra un árbol recuperado de `7930927` y el manifiesto de integración contra el árbol candidato.
- Incorporar una prueba acotada del traslado documental y de los casos negativos del control. La regla de nombres, sus excepciones y el mecanismo de CI conservan sus versiones y criterios. El alcance se limita al artefacto R2, su prueba de publicación, las nuevas pruebas de integración, el índice documental y el manifiesto e informe de integración. Los contratos y datos del piloto no requieren una migración de formato.

Esta vía mantiene la lectura directa del JSON en una copia documental sin exigir Git para abrirlo. También mantiene las lecturas históricas por commit. Su costo de integración es actualizar la ruta activa y orientar a consumidores externos que utilicen rutas del árbol actual. La revisión verificará que el diff contiene un traslado literal del archivo generado y que el código sigue sujeto al control de SK.

### 2. Publicar localizadores con recuperación literal

- Mantener el JSON literal íntegro, con objeto y digest verificables, como archivo histórico recuperable en `59e1374`. Sustituir la publicación activa bajo `knowledge/records/T0-R2/` por una representación versionada de localizadores. Para cada texto, registrar commit, ruta, posición, longitud y un digest del literal. Asegurar recuperación del texto exacto, incluidos escapes y saltos de línea. Los campos que se repiten en estructuras distintas conservarán su significado y procedencia.
- Incorporar un esquema de publicación nuevo, un codificador desde la salida literal y un lector que reconstruya los bytes antes de entregarlos a consumidores. Adaptar `knowledge/extraction/extract.py`, las pruebas de R2 y las rutas activas de publicación y lectura de R2 en el piloto y la consulta de cobertura. Mantener las herramientas de cortes aprobados sobre los objetos históricos originales.
- Validar el formato nuevo y la igualdad de la materialización completa con el JSON literal. Un clon incompleto o una exportación sin objetos suficientes deberá indicar qué objeto falta y conservar la última publicación válida. Definir y comprobar un procedimiento de recuperación de esos objetos antes de aceptar la integración.

Esta opción introduce un contrato de publicación distinto y añade dependencia de objetos Git para el uso de la publicación activa. Su ventaja es separar localización y materialización. Requiere más cambios y pruebas que el traslado de un solo archivo.

### 3. Excepción acotada a un artefacto y versión

- Mantener la ruta y el JSON literal. Añadir a `scripts/check_kal42.py` una excepción estricta para la ruta canónica, el blob de la publicación identificada y el SHA-256 verificado de sus bytes. La excepción sólo se aplicaría tras validar esos datos. Cualquier modificación, publicación nueva o copia en otra ruta quedaría sometida a la comprobación ordinaria.
- Añadir pruebas del digest correcto y del rechazo ante sustitución de contenido, copia, cambio de ruta o infracción en código. Mantener la comprobación de nombres en las demás rutas y las excepciones de identificadores de SK. Registrar el permiso y su justificación en el manifiesto de integración.

La ruta y los consumidores actuales se conservan. El costo es introducir una excepción en el propio control. Cada versión del artefacto requiere revisión. Esta alternativa exige autorización explícita para cambiar el verificador y para exceptuar esos bytes. Una excepción por directorio, por extensión o por nombre de identificador tendría un alcance mayor y queda fuera de la intervención propuesta.

## Pruebas y puerta de aceptación posterior a la decisión

1. **Verificación positiva.** Materializar y cotejar la transcripción aprobada con `git show`, `cmp`, SHA-256 y el blob Git. Volver a extraer R2 desde `28c3608`, validar citas e índices y comprobar que los consumidores recuperan el mismo inventario y procedencia. Reejecutar el piloto y las 70 pruebas de conocimiento de R6 junto con las incorporadas por la intervención.
2. **Verificación negativa.** Ejecutar el verificador real con su lista original de excepciones sobre un árbol de prueba que contenga una infracción deliberada en código y sobre un JSON con la misma transcripción en una ruta controlada. Exigir una salida fallida que identifique cada archivo. Con la alternativa 2, añadir una fuente inaccesible y un localizador incorrecto. Con la alternativa 3, añadir un artefacto alterado y una copia fuera de la ruta exacta. Las pruebas inducidas usarán archivos temporales.
3. **Integración completa.** Ejecutar la CI original sobre el candidato en un espacio aislado, con submódulos en los commits fijados y el entorno de Docker del proyecto. Ejecutar `scripts/ci.sh --run` en macOS para que la misma corrida cubra `test-host`, `build-A`, `build-B`, `analisis`, `arquitectura`, `run-A` y `run-B`. QEMU y VMware Fusion deberán estar operativos. Conservar el resumen y los logs y verificar que cada etapa terminó correctamente. El ejecutor detiene las etapas posteriores tras un fallo. Una etapa omitida deja la aceptación pendiente. [Script de CI](../../../scripts/ci.sh) · [Convenciones](../../../CLAUDE.md)
4. **Informe final de aceptación.** Registrar commit candidato, alcance implementado, resultado de cada prueba, reproducibilidad y estado de CI. Vincular las dos rutas y los cortes de publicación y conservar A8.2/D-278, BUG-001/BUG-008 y las dos referencias potencialmente equívocas de R6 como pendientes. La propuesta T1 y la reconstrucción histórica general conservan sus puertas de autorización.

La alternativa 1 es la recomendada porque reutiliza la separación documental ya definida en SK y preserva el contrato de datos y la fidelidad literal. Solicito autorización expresa para el traslado y su alcance indicado, o la selección de otra alternativa antes de modificar la publicación.
