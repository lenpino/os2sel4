# T0-R5 · Consultas y preparación de contexto para LDT

Se solicita aprobar las consultas y sus resultados comparativos, y decidir por separado la integración con kal42. La interfaz local consulta el lote R4C aprobado en `8f407b1` y conserva como alcance normativo D-205, D-211, D-275, D-277 y D-278. [Interfaz de consulta](../../query/context.py) · [Alternativas de integración](kal42.md)

## Operaciones disponibles

| Consulta | Entrada y resultado |
| --- | --- |
| Entidad | Identificador de decisión, disposición o regla. `LDT` y `contrato-LDT` son vistas documentales del piloto con cita original. La revisión de una disposición puede indicarse con `@commit`. |
| Vigencia | Identificador o tema. Devuelve los ámbitos actuales, provisionales, históricos o disputados y las modificaciones documentadas. |
| Dependencias | Identificador o tema. Identifica enlaces entrantes y salientes con el verbo y alcance registrados. |
| Impacto | Cambio propuesto y objetivos explícitos. Identifica candidatos relacionados por el grafo y las vistas contextuales de Spec, contrato, componente o prueba. |
| Preparar | Objetivo y uno o más temas. Entrega el paquete para preparar una Spec. |
| Incertidumbres | Identificador o tema. Recupera conflictos, disposiciones disputadas y condiciones documentadas aún pendientes. |

Los temas son `limites`, `selector`, `retirada`, `paginacion`, `reserva`, `medicion` y `atribucion`. El esquema v1 define `focus` para el resultado principal de cada modo y un paquete con contexto requerido, contexto relacionado, incertidumbres y referencias. Cada entrada de disposición señala un ámbito, su estado y la cita original por commit, ruta y línea. Los vínculos de evidencia registrados se distinguen de las fuentes que aportan contexto de aplicación. Los extractos históricos conservan el texto exacto aunque el mismo párrafo contenga varias obligaciones con vigencias distintas. La inferencia pendiente sobre el bloque de arranque aparece con su estado de revisión. [Esquema](../../schema/v1/context.schema.json)

La consulta de retirada mantiene los argumentos legibles, el escritor final y el cerrojo. Medición incluye la precondición de igual prioridad y las exclusiones y desvíos de LDTD. La consulta de paginación conserva la política EPT, la sustitución parcial de D-205 y sus obligaciones supervivientes. El paquete de límites incluye las capturas necesarias para acreditar LDT2 y ambos valores del entorno dentro de una ejecución. El presupuesto de tokens no interviene en la selección.

```sh
python3 -B knowledge/query/context.py entidad D-278
python3 -B knowledge/query/context.py vigencia D-205/acceso-supervisor
python3 -B knowledge/query/context.py dependencias D-277
python3 -B knowledge/query/context.py impacto D-277 --objetivo 'Revisar la retirada por hilo'
python3 -B knowledge/query/context.py preparar retirada medicion --objetivo 'Preparar una operación que publica descriptores'
python3 -B knowledge/query/context.py incertidumbres LDT BUG-001
```

La opción `--output` publica el paquete de forma atómica en `out/` o en un directorio externo existente. La validación del esquema y la recuperación de las citas ocurren antes del reemplazo. La regresión conserva la publicación anterior al rechazar una solicitud fuera del piloto. Los datos publicados de R4C siguen siendo la base recuperable de las consultas.

## Comparación sobre las siete preguntas de preparación

La referencia de R4C define las siete preguntas, los 51 testigos, 24 estados, 9 cambios parciales, 2 conjuntos de observaciones y los expedientes esperados. Sus expectativas provienen de las fuentes primarias que se usaron para corregir el piloto. El evaluador de R5 las aplica a los paquetes sin generar la referencia a partir de la respuesta. Las seis pruebas nuevas cubren las operaciones, el cotejo de los siete paquetes, las incertidumbres, el rechazo de precondiciones relegadas, el reemplazo parcial incorrecto y la publicación. [Referencia aprobada de R4C](../T0-R4C/referencia.toml) · [Pruebas R5](../../tests/test_context.py)

La vía documental busca por identificador exacto en la historia integrada de Git, devuelve las filas completas que cambiaron y lee los documentos primarios complementarios enumerados por tema. El plan de lectura está declarado en el código y la selección de archivos se hace sin consultar la referencia de aceptación. Se usa el mismo objetivo por pregunta, corte documental y prueba de testigos y capturas para ambas vías. Las fuentes documentales se devuelven como texto primario. La vía de metadata añade estados y enlaces por ámbito. Por ello, las comprobaciones de 24 estados y 9 enlaces se informan aparte y no se usan para calcular una ventaja en recuperación literal. [Procedimiento comparativo](../../query/evaluate.py)

| Pregunta | Testigos por vía | Rutas obligatorias / rutas de metadata | Rutas obligatorias / rutas documentales | Tokens de metadata | Tokens documentales |
| --- | ---: | ---: | ---: | ---: | ---: |
| Límites | 7 / 7 | 5 / 11 | 5 / 7 | 11.290 | 20.291 |
| Selector | 6 / 6 | 5 / 12 | 5 / 8 | 7.040 | 66.918 |
| Retirada | 9 / 9 | 3 / 3 | 3 / 3 | 5.840 | 19.022 |
| Paginación | 5 / 5 | 2 / 2 | 2 / 2 | 4.515 | 14.512 |
| Reserva | 5 / 5 | 2 / 2 | 2 / 2 | 5.029 | 13.342 |
| Medición | 14 / 14 | 6 / 12 | 6 / 7 | 7.644 | 23.180 |
| Atribución | 5 / 5 | 5 / 5 | 5 / 5 | 2.345 | 18.923 |
| Total | 51 / 51 | 28 / 47 | 28 / 34 | 43.703 | 176.188 |

Las dos vías recuperaron las **28 rutas obligatorias y las 2 capturas esperadas**, sin omisiones en esos controles. La precisión estricta por ruta, contada por pregunta, fue **59,6 %** para metadata y **82,4 %** para la lectura documental. El denominador incluye rutas adicionales de contexto y procedencia, cuya relevancia para otras tareas sigue abierta. La metadata devolvió 66 combinaciones de ruta y revisión frente a 55 en la lectura documental, y 26 relaciones sumadas por paquete. Su salida alcanzó los 24 estados y 9 cambios parciales esperados e identificó ambos expedientes. [Mediciones por consulta](mediciones.json)

Para estas siete preguntas, el total medido de tokens de metadata fue **75,2 % menor**. La comparación cuenta el JSON completo que se entrega en cada vía con `gpt-tokenizer 3.4.0` y `o200k_base` para **GPT-4o**, modelo de referencia elegido para medir el contexto. No incluye el envoltorio de API ni salida de un modelo. Las cifras se limitan a este plan de lectura y a estas preguntas. Las estimaciones de cuatro caracteres por token de rondas anteriores corresponden a otro formato de paquete y quedan como referencia histórica. [Estimación anterior](../T0-R3-B/resultado.md)

## Reproducción y puerta de revisión

La interfaz y las pruebas requieren Python 3.11 o posterior y Git con el corte aprobado. La medición usa además Node.js y un paquete temporal de `gpt-tokenizer@3.4.0`, sin servicio ni dependencia de ejecución para la CLI. El SHA-256 del tarball medido es `57004e95441a8aabc39296130c7263e9c5e440cee3f0b19111e561aefa3dada5`. Extraiga el tarball en un directorio temporal y pase su subdirectorio `package` a `--tokenizador`.

```sh
python3 -B -m unittest discover -s knowledge/tests
python3 -B knowledge/query/evaluate.py --tokenizador /ruta/temporal/package > /tmp/t0-r5-metricas.json
cmp /tmp/t0-r5-metricas.json knowledge/reports/T0-R5/mediciones.json
```

Pasaron 68 pruebas, 62 anteriores y 6 de R5. En una copia recuperada con una semilla de hash distinta se reprodujo el JSON comparativo byte a byte. En una corrida local, el armado por pregunta tomó de 1,487 a 555,863 ms para metadata y de 0,006 a 56,485 ms para lectura documental. El cronómetro de metadata incluye localizar citas y validar el esquema. La lectura documental usa el historial precargado y ambos intervalos excluyen tokenización. Estas cifras describen el armado en esa corrida. El modo `--tiempos` las mantiene separadas de la salida determinista. La comparación y las regresiones fueron ejecutadas por el agente implementador.

La CI original en copia aislada pasó portabilidad y se detuvo en `kal42` sobre las transcripciones de R2. Quedaron omitidos los builds A/B, análisis y arquitectura. El registro local de la corrida está en `out/T0-R5/`. A8.2/D-278 y BUG-001/BUG-008 siguen abiertos. R5 queda en revisión y R6 requiere autorización expresa.
